#include "global.h"
#include "bg.h"
#include "decompress.h"
#include "event_data.h"
#include "event_object_lock.h"
#include "event_object_movement.h"
#include "field_effect.h"
#include "gpu_regs.h"
#include "item.h"
#include "item_menu.h"
#include "item_use.h"
#include "main.h"
#include "malloc.h"
#include "menu.h"
#include "overworld.h"
#include "palette.h"
#include "region_map.h"
#include "scanline_effect.h"
#include "script.h"
#include "soar.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "strings.h"
#include "task.h"
#include "text.h"
#include "text_window.h"
#include "trig.h"
#include "window.h"
#include "constants/region_map_sections.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/vars.h"

// Mode-1 VRAM memory layout (non-overlapping):
// 0x0000 - 0x3FFF (charBase 0): BG2 8bpp region map tiles (up to 256 tiles)
// 0x4000 - 0x7FFF (charBase 1): BG0 4bpp UI window & font tiles
// 0x8000 - 0xBFFF (mapBase 16): BG2 128x128 affine tilemap (16 KB)
// 0xF800 - 0xFFFF (mapBase 31): BG0 32x32 text tilemap (2 KB)
#define BG2_IMAGE_OFFSET    0x0000
#define BG2_TILEMAP_OFFSET  0x8000

#define GFX_TAG_EON         9999

#define SOAR_FP(iPart, fPart) (((iPart) << 8) | (fPart))
#define IPART(n)              ((n) >> 8)

// Movement limits covering tndys's full region map (28x30 tiles + cursor min offset)
#define MIN_Z SOAR_FP(4, 0)
#define MAX_Z SOAR_FP(50, 0)
#define MIN_X SOAR_FP(0, 0)
#define MAX_X SOAR_FP(30 * 8, 0)
#define MIN_Y SOAR_FP(0, 0)
#define MAX_Y SOAR_FP(34 * 8, 0)

#define M7_D 128

#define spTiltAngle     data[0]
#define spBarrelRollDir data[1]
#define spDestAngle     data[2]
#define spFlipped       data[3]

#define TILT_MAX        0x1000
#define TILT_MIN        -0x1000
#define TILT_STEP       0x100
#define ROLL_TILT_STEP  (TILT_STEP * 8)

enum
{
    WIN_POPUP,
    WIN_PROMPT,
};

static void Task_StartSoarFromField(u8 taskId);
static void Task_WaitSoarFadeOut(u8 taskId);
static void CB2_LoadSoarGraphics(void);
static void SoarVBlankCallback(void);
static void SoarHBlankCallback(void);
static void CB2_HandleInput(void);
static void PromptLandCB2(void);
static void ProcessYesNoCB2(void);
static void WarpCB2(void);
static void CB2_FadeOut(void);
static void CleanupSoarState(void);

static const struct BgTemplate sSoarBgTemplates[] =
{
    {
        .bg = 0,
        .charBaseIndex = 1,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0,
    },
    {
        .bg = 2,
        .charBaseIndex = 0,
        .mapBaseIndex = 16,
        .screenSize = 3,
        .paletteMode = 1,
        .priority = 2,
        .baseTile = 0,
    },
};

static const struct WindowTemplate sSoarWindowTemplates[] =
{
    [WIN_POPUP] =
    {
        .bg = 0,
        .tilemapLeft = 1,
        .tilemapTop = 1,
        .width = 18,
        .height = 2,
        .paletteNum = 15,
        .baseBlock = 24,
    },
    [WIN_PROMPT] =
    {
        .bg = 0,
        .tilemapLeft = 2,
        .tilemapTop = 15,
        .width = 26,
        .height = 4,
        .paletteNum = 15,
        .baseBlock = 64,
    },
    DUMMY_WIN_TEMPLATE,
};

static const struct WindowTemplate sYesNo_WindowTemplates =
{
    .bg = 0,
    .tilemapLeft = 21,
    .tilemapTop = 9,
    .width = 5,
    .height = 4,
    .paletteNum = 15,
    .baseBlock = 168,
};

// Eon rider sprites
static const u32 sEonLatiasBrendanTiles[] = INCGFX_U32("graphics/soar/latias_brendan.png", ".4bpp.lz");
static const u16 sEonLatiasBrendanPal[] = INCGFX_U16("graphics/soar/latias_brendan.png", ".gbapal");
static const u32 sEonLatiasMayTiles[] = INCGFX_U32("graphics/soar/latias_may.png", ".4bpp.lz");
static const u16 sEonLatiasMayPal[] = INCGFX_U16("graphics/soar/latias_may.png", ".gbapal");

static const u32 sEonLatiosBrendanTiles[] = INCGFX_U32("graphics/soar/latios_brendan.png", ".4bpp.lz");
static const u16 sEonLatiosBrendanPal[] = INCGFX_U16("graphics/soar/latios_brendan.png", ".gbapal");
static const u32 sEonLatiosMayTiles[] = INCGFX_U32("graphics/soar/latios_may.png", ".4bpp.lz");
static const u16 sEonLatiosMayPal[] = INCGFX_U16("graphics/soar/latios_may.png", ".gbapal");

static const struct OamData sEonSpriteOamData =
{
    .y = 0,
    .affineMode = ST_OAM_AFFINE_DOUBLE,
    .objMode = ST_OAM_OBJ_NORMAL,
    .mosaic = FALSE,
    .bpp = ST_OAM_4BPP,
    .shape = SPRITE_SHAPE(64x32),
    .x = 0,
    .matrixNum = 0,
    .size = SPRITE_SIZE(64x32),
    .tileNum = 0,
    .priority = 1,
    .paletteNum = 0,
    .affineParam = 0,
};

static const struct SpriteTemplate sEonSpriteTemplate =
{
    .tileTag = GFX_TAG_EON,
    .paletteTag = GFX_TAG_EON,
    .oam = &sEonSpriteOamData,
    .anims = gDummySpriteAnimTable,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCallbackDummy,
};

static const u8 sText_LandHere[] = _("Would you like to land here?");

static EWRAM_DATA s32 sPlayerPosX = 0;
static EWRAM_DATA s32 sPlayerPosY = 0;
static EWRAM_DATA s32 sPlayerPosZ = 0;
static EWRAM_DATA u8 sPlayerYaw = 0;
static EWRAM_DATA mapsec_u16_t sPrevMapSection = 0;
static EWRAM_DATA u8 sEonSpriteId = 0;
static EWRAM_DATA u8 *sBg0TilemapBuffer = NULL;

void ItemUseOnFieldCB_EonFlute(u8 taskId)
{
    LockPlayerFieldControls();
    FreezeObjectEvents();
    CopyItemName(gSpecialVar_ItemId, gStringVar2);
    StringExpandPlaceholders(gStringVar4, gText_PlayerUsedVar2);
    DisplayItemMessageOnField(taskId, gStringVar4, Task_StartSoarFromField);
}

static void Task_StartSoarFromField(u8 taskId)
{
    ClearDialogWindowAndFrame(0, TRUE);
    BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
    gTasks[taskId].func = Task_WaitSoarFadeOut;
}

static void Task_WaitSoarFadeOut(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        CleanupOverworldWindowsAndTilemaps();
        DestroyTask(taskId);
        SetMainCallback2(CB2_InitSoar);
    }
}

void CB2_InitSoar(void)
{
    u16 cursorX = 0;
    u16 cursorY = 0;
    bool8 inCave = FALSE;
    mapsec_u16_t startMapSection = MAPSEC_NONE;

    RegionMap_GetSectionCoordsFromCurrFieldPos(&startMapSection, &cursorX, &cursorY, &inCave);
    sPrevMapSection = MAPSEC_NONE;

    sPlayerPosX = SOAR_FP(cursorX * 8 + 4, 0);
    sPlayerPosY = SOAR_FP(cursorY * 8 + 4, 0);
    sPlayerPosZ = SOAR_FP(8, 0);
    sPlayerYaw = 0;

    FadeOutAndFadeInNewMapMusic(MUS_SH_SILKROAD, 2, 2);

    ScanlineEffect_Stop();
    ResetTasks();
    ResetSpriteData();
    ResetPaletteFade();
    FreeAllSpritePalettes();

    SetMainCallback2(CB2_LoadSoarGraphics);
}

static void LoadEonGraphics(void)
{
    struct CompressedSpriteSheet eonSpriteSheet = { .size = 1024, .tag = GFX_TAG_EON };
    struct SpritePalette eonSpritePalette = { .tag = GFX_TAG_EON };

    if (VarGet(VAR_ROAMER_POKEMON) == 0)
    {
        if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
        {
            eonSpriteSheet.data = sEonLatiasBrendanTiles;
            eonSpritePalette.data = sEonLatiasBrendanPal;
        }
        else
        {
            eonSpriteSheet.data = sEonLatiasMayTiles;
            eonSpritePalette.data = sEonLatiasMayPal;
        }
    }
    else
    {
        if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
        {
            eonSpriteSheet.data = sEonLatiosBrendanTiles;
            eonSpritePalette.data = sEonLatiosBrendanPal;
        }
        else
        {
            eonSpriteSheet.data = sEonLatiosMayTiles;
            eonSpritePalette.data = sEonLatiosMayPal;
        }
    }

    LoadCompressedSpriteSheet(&eonSpriteSheet);
    LoadSpritePalette(&eonSpritePalette);
    sEonSpriteId = CreateSprite(&sEonSpriteTemplate, DISPLAY_WIDTH / 2, DISPLAY_HEIGHT / 2, 0);
    gSprites[sEonSpriteId].spTiltAngle = 0;
    gSprites[sEonSpriteId].spBarrelRollDir = 0;
    gSprites[sEonSpriteId].spDestAngle = 0;
    gSprites[sEonSpriteId].spFlipped = 0;
}

static void CB2_LoadSoarGraphics(void)
{
    switch (gMain.state)
    {
    case 0:
    {
        enum RegionMapType regionMapType = GetRegionMapType(gMapHeader.regionMapSectionId);
        u32 *tilemapBuffer;
        u32 i;

        SetVBlankCallback(NULL);
        SetHBlankCallback(NULL);
        SetGpuReg(REG_OFFSET_DISPCNT, 0);
        REG_DISPCNT = 0;

        DmaClearLarge32(3, (void *)BG_VRAM, BG_VRAM_SIZE, 0x1000);
        DmaClear32(3, (void *)OAM, OAM_SIZE);
        DmaClear16(3, (void *)PLTT, PLTT_SIZE);

        ResetBgsAndClearDma3BusyFlags(0);
        InitBgsFromTemplates(1, sSoarBgTemplates, ARRAY_COUNT(sSoarBgTemplates));

        TRY_FREE_AND_SET_NULL(sBg0TilemapBuffer);
        sBg0TilemapBuffer = AllocZeroed(BG_SCREEN_SIZE);
        SetBgTilemapBuffer(0, sBg0TilemapBuffer);

        // Load tndys's region map tiles into BG2 charbase 0
        DecompressDataWithHeaderVram(gRegionMapInfos[regionMapType].regionMapGfx, (void *)(BG_VRAM + BG2_IMAGE_OFFSET));

        // Decompress 64x64 affine tilemap into WRAM and copy into 128x128 BG2 screenbase 16
        tilemapBuffer = AllocZeroed(0x1000);
        if (tilemapBuffer != NULL)
        {
            const u32 *src = tilemapBuffer;
            u32 *dest = (u32 *)(BG_VRAM + BG2_TILEMAP_OFFSET);

            DecompressDataWithHeaderWram(gRegionMapInfos[regionMapType].regionMapTilemap, tilemapBuffer);
            for (i = 0; i < 64; i++)
            {
                DmaCopy32(3, src, dest, 64);
                src += 64 / sizeof(u32);
                dest += 128 / sizeof(u32);
            }
            Free(tilemapBuffer);
        }

        // Load tndys's region map palette
        LoadPalette(gRegionMapInfos[regionMapType].regionMapPalette, BG_PLTT_ID(7), 3 * PLTT_SIZE_4BPP);

        // Create Eon rider sprite
        LoadEonGraphics();

        // Sky backdrop color
        gPlttBufferUnfaded[0] = RGB(8, 8, 20);

        gMain.state++;
        break;
    }
    case 1:
        InitWindows(sSoarWindowTemplates);
        DeactivateAllTextPrinters();
        LoadUserWindowBorderGfx(WIN_POPUP, 1, BG_PLTT_ID(14));
        LoadMessageBoxGfx(WIN_POPUP, 10, BG_PLTT_ID(15));
        FillBgTilemapBufferRect_Palette0(0, 0, 0, 0, 32, 32);
        CopyBgTilemapBufferToVram(0);

        SetGpuReg(REG_OFFSET_BG0HOFS, 0);
        SetGpuReg(REG_OFFSET_BG0VOFS, 0);
        SetGpuReg(REG_OFFSET_BG0CNT, BGCNT_PRIORITY(0)
            | BGCNT_16COLOR
            | BGCNT_CHARBASE(1)
            | BGCNT_SCREENBASE(31)
            | BGCNT_TXT256x256);
        SetGpuReg(REG_OFFSET_BG2CNT, BGCNT_PRIORITY(2)
            | BGCNT_256COLOR
            | BGCNT_CHARBASE(0)
            | BGCNT_SCREENBASE(16)
            | BGCNT_AFF1024x1024
            | BGCNT_WRAP);
        SetGpuReg(REG_OFFSET_BLDCNT, 0);
        SetGpuReg(REG_OFFSET_BLDY, 0);
        SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_MODE_1 | DISPCNT_BG0_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP);

        SetVBlankCallback(SoarVBlankCallback);
        gMain.state++;
        break;
    case 2:
        EnableInterrupts(INTR_FLAG_VBLANK | INTR_FLAG_HBLANK);
        SetGpuRegBits(REG_OFFSET_DISPSTAT, DISPSTAT_HBLANK_INTR);
        SetHBlankCallback(SoarHBlankCallback);

        BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, RGB_BLACK);
        gMain.state++;
        break;
    case 3:
        if (!UpdatePaletteFade())
            SetMainCallback2(CB2_HandleInput);
        break;
    }

    BuildOamBuffer();
}

static void SoarVBlankCallback(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();

    REG_BG2X = 0;
    REG_BG2Y = 0;
    REG_BG2PA = 0;
    REG_BG2PB = 0;
    REG_BG2PC = 0;
    REG_BG2PD = 0;

    // Keep BG2 off for sky scanlines 0..31; SoarHBlankCallback enables it at scanline 32
    REG_DISPCNT = DISPCNT_MODE_1 | DISPCNT_BG0_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP;
}

static void SoarHBlankCallback(void)
{
    const u16 bldcntFog = BLDCNT_EFFECT_LIGHTEN | BLDCNT_TGT1_BD | BLDCNT_TGT1_BG2;
    u32 vcount = REG_VCOUNT;
    u32 currScanline;
    int sinYaw;
    int cosYaw;
    int lam, lcf, lsf, lxr, lyr;

    if (vcount == 0 || vcount > 160)
        return;

    currScanline = vcount - 1;
    if (currScanline < 32)
    {
        REG_DISPCNT &= ~DISPCNT_BG2_ON;
        REG_BLDCNT = bldcntFog;
        REG_BLDY = currScanline / 2;
        return;
    }

    if (currScanline == 32)
        REG_DISPCNT |= DISPCNT_BG2_ON;

    if (currScanline <= 16 * 6)
    {
        REG_BLDCNT = bldcntFog;
        REG_BLDY = 16 - (currScanline / 6);
    }
    else
    {
        REG_BLDCNT = 0;
        REG_BLDY = 0;
    }

    sinYaw = gSineTable[sPlayerYaw];
    cosYaw = gSineTable[sPlayerYaw + 64];

    // Denominator is currScanline - 31 (range 1..128), avoiding divide-by-zero on scanline 32
    lam = (sPlayerPosZ * ((1 << 16) / (int)(currScanline - 31))) >> 12;
    lcf = (lam * cosYaw) >> 8;
    lsf = (lam * sinYaw) >> 8;

    REG_BG2PA = lcf >> 4;
    REG_BG2PC = lsf >> 4;

    lxr = 120 * (lcf >> 4);
    lyr = (M7_D * lsf) >> 4;
    REG_BG2X = sPlayerPosX - lxr + lyr;

    lxr = 120 * (lsf >> 4);
    lyr = (M7_D * lcf) >> 4;
    REG_BG2Y = sPlayerPosY - lxr - lyr;
}

static void UpdateEonSpriteRotation(struct Sprite *sprite)
{
    switch (sprite->spBarrelRollDir)
    {
    case 0: // no barrel roll
        if (sprite->spTiltAngle < sprite->spDestAngle)
            sprite->spTiltAngle += TILT_STEP;
        else if (sprite->spTiltAngle > sprite->spDestAngle)
            sprite->spTiltAngle -= TILT_STEP;
        break;
    case 1: // increase angle
        if (sprite->spTiltAngle < TILT_MIN) // rotation is past 180 degrees
        {
            sprite->spTiltAngle += ROLL_TILT_STEP;
            if (sprite->spTiltAngle >= TILT_MIN)
                sprite->spBarrelRollDir = 0;
            break;
        }
        sprite->spTiltAngle += ROLL_TILT_STEP;
        break;
    case -1: // decrease angle
        if (sprite->spTiltAngle > TILT_MAX) // rotation is past 180 degrees
        {
            sprite->spTiltAngle -= ROLL_TILT_STEP;
            if (sprite->spTiltAngle <= TILT_MAX)
                sprite->spBarrelRollDir = 0;
            break;
        }
        sprite->spTiltAngle -= ROLL_TILT_STEP;
        break;
    }

    SetOamMatrixRotationScaling(sprite->oam.matrixNum, 1 << 8, 1 << 8, -sprite->spTiltAngle);
}

static void StartBarrelRoll(void)
{
    struct Sprite *sprite = &gSprites[sEonSpriteId];

    if (sprite->spBarrelRollDir == 0)
    {
        sprite->spFlipped = 0;
        if (sprite->spDestAngle >= 0)
            sprite->spBarrelRollDir = 1;
        else
            sprite->spBarrelRollDir = -1;
    }
}

static void UpdateMapSectionPopup(void)
{
    mapsec_u16_t mapSection = GetRegionMapSecIdAt(IPART(sPlayerPosX) / 8, IPART(sPlayerPosY) / 8);

    if (mapSection != sPrevMapSection)
    {
        if (mapSection == MAPSEC_NONE)
        {
            ClearStdWindowAndFrameToTransparent(WIN_POPUP, TRUE);
        }
        else
        {
            GetMapName(gStringVar4, mapSection, 0);
            FillWindowPixelBuffer(WIN_POPUP, PIXEL_FILL(1));
            DrawStdFrameWithCustomTileAndPalette(WIN_POPUP, FALSE, 1, 14);
            AddTextPrinterParameterized(WIN_POPUP, FONT_NORMAL, gStringVar4, 4, 1, TEXT_SKIP_DRAW, NULL);
            CopyWindowToVram(WIN_POPUP, COPYWIN_FULL);
        }
        sPrevMapSection = mapSection;
    }
}

static void ExitSoar(void)
{
    PlaySE(SE_PC_OFF);
    BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
    SetMainCallback2(CB2_FadeOut);
}

static void CB2_HandleInput(void)
{
    int sinYaw;
    int cosYaw;

    if ((gMain.newKeys & A_BUTTON)
     && sPrevMapSection != MAPSEC_NONE
     && (GetMapsecType(sPrevMapSection) == MAPSECTYPE_CITY_CANFLY
      || GetMapsecType(sPrevMapSection) == MAPSECTYPE_BATTLE_FRONTIER))
    {
        PlaySE(SE_SELECT);

        FillWindowPixelBuffer(WIN_PROMPT, PIXEL_FILL(1));
        DrawDialogFrameWithCustomTileAndPalette(WIN_PROMPT, FALSE, 10, 15);
        AddTextPrinterParameterized(WIN_PROMPT, FONT_NORMAL, sText_LandHere, 0, 1, TEXT_SKIP_DRAW, NULL);
        CopyWindowToVram(WIN_PROMPT, COPYWIN_FULL);

        SetMainCallback2(PromptLandCB2);
        return;
    }

    if (gMain.newKeys & START_BUTTON)
    {
        ExitSoar();
        return;
    }

    if (gMain.newKeys & R_BUTTON)
        StartBarrelRoll();

    gSprites[sEonSpriteId].spDestAngle = 0;

    if (gMain.heldKeys & DPAD_LEFT)
    {
        sPlayerYaw--;
        gSprites[sEonSpriteId].spDestAngle = TILT_MIN;
    }
    if (gMain.heldKeys & DPAD_RIGHT)
    {
        sPlayerYaw++;
        gSprites[sEonSpriteId].spDestAngle = TILT_MAX;
    }
    if (gMain.heldKeys & DPAD_UP)
    {
        sPlayerPosZ += 0x10;
        if (sPlayerPosZ > MAX_Z)
            sPlayerPosZ = MAX_Z;
    }
    if (gMain.heldKeys & DPAD_DOWN)
    {
        sPlayerPosZ -= 0x10;
        if (sPlayerPosZ < MIN_Z)
            sPlayerPosZ = MIN_Z;
    }

    UpdateEonSpriteRotation(&gSprites[sEonSpriteId]);

    sinYaw = gSineTable[sPlayerYaw];
    cosYaw = gSineTable[sPlayerYaw + 64];

    sPlayerPosX += sinYaw / 8;
    sPlayerPosY -= cosYaw / 8;

    if (gMain.heldKeys & L_BUTTON)
    {
        sPlayerPosX += sinYaw / 8;
        sPlayerPosY -= cosYaw / 8;
    }

    if (sPlayerPosX < MIN_X)
        sPlayerPosX = MIN_X;
    else if (sPlayerPosX > MAX_X)
        sPlayerPosX = MAX_X;

    if (sPlayerPosY < MIN_Y)
        sPlayerPosY = MIN_Y;
    else if (sPlayerPosY > MAX_Y)
        sPlayerPosY = MAX_Y;

    UpdateMapSectionPopup();
    BuildOamBuffer();
}

static void PromptLandCB2(void)
{
    if (!IsTextPrinterActiveOnWindow(WIN_PROMPT))
    {
        CreateYesNoMenu(&sYesNo_WindowTemplates, 1, 14, 0);
        SetMainCallback2(ProcessYesNoCB2);
    }
    UpdateEonSpriteRotation(&gSprites[sEonSpriteId]);
    BuildOamBuffer();
}

static void ProcessYesNoCB2(void)
{
    switch (Menu_ProcessInputNoWrapClearOnChoose())
    {
    case 0:
        BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
        ClearDialogWindowAndFrameToTransparent(WIN_PROMPT, TRUE);
        SetMainCallback2(WarpCB2);
        break;
    case -1:
    case 1:
        ClearDialogWindowAndFrameToTransparent(WIN_PROMPT, TRUE);
        SetMainCallback2(CB2_HandleInput);
        break;
    }
    BuildOamBuffer();
}

static void CleanupSoarState(void)
{
    SetHBlankCallback(NULL);
    SetVBlankCallback(NULL);
    DisableInterrupts(INTR_FLAG_HBLANK);
    ClearGpuRegBits(REG_OFFSET_DISPSTAT, DISPSTAT_HBLANK_INTR);

    REG_BLDCNT = 0;
    REG_BLDY = 0;
    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    SetGpuReg(REG_OFFSET_DISPCNT, 0);

    FreeAllWindowBuffers();
    TRY_FREE_AND_SET_NULL(sBg0TilemapBuffer);
    ResetSpriteData();
    FreeAllSpritePalettes();
}

static void WarpCB2(void)
{
    if (!UpdatePaletteFade())
    {
        u16 cursorX = IPART(sPlayerPosX) / 8;
        u16 cursorY = IPART(sPlayerPosY) / 8;

        CleanupSoarState();
        SetFlyDestinationFromCoords(sPrevMapSection, cursorX, cursorY);
        Fldeff_FlyLand();
    }
    else
    {
        BuildOamBuffer();
    }
}

static void CB2_FadeOut(void)
{
    if (!UpdatePaletteFade())
    {
        CleanupSoarState();
        Overworld_PlaySpecialMapMusic();
        SetMainCallback2(CB2_ReturnToFieldFadeFromBlack);
    }
    else
    {
        BuildOamBuffer();
    }
}
