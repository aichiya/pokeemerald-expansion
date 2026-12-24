#include "global.h"
#include "bg.h"
#include "channel_jirachi.h"
#include "decompress.h"
#include "event_data.h"
#include "gpu_regs.h"
#include "load_save.h"
#include "m4a.h"
#include "main.h"
#include "menu.h"
#include "palette.h"
#include "pokedex.h"
#include "pokemon.h"
#include "random.h"
#include "save.h"
#include "scanline_effect.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "title_screen.h"
#include "window.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokeball.h"
#include "constants/pokemon.h"
#include "constants/region_map_sections.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "constants/vars.h"
#include "constants/weather.h"

// Pokemon Channel Jirachi distribution (ported from poke-gcmb/pokechan).
// Runs in GBA Mode 0 with an 8bpp 240x160 tiled background (preserving the PNG's
// full 256-color palette in BG_PLTT) and OBJ sprites rendering the bottom dialog
// frame (tiles 0x280+) and internal-font text window (tiles 0x200..0x26F).

#define CHANNEL_OT_ID               40122
#define CHANNEL_JIRACHI_LEVEL       5
#define CHANNEL_DIALOG_ORIGIN_X     0
#define CHANNEL_DIALOG_ORIGIN_Y     112
#define CHANNEL_TEXT_WIN_WIDTH      28
#define CHANNEL_TEXT_WIN_HEIGHT     4
#define CHANNEL_TEXT_LINE_HEIGHT    14
#define CHANNEL_RECEIVE_WAIT_FRAMES 60

#define CHANNEL_OBJ_TEXT_VRAM_ADDR  (OBJ_VRAM0 + 0x4000) // OBJ tile 0x200
#define CHANNEL_OBJ_FRAME_VRAM_ADDR (OBJ_VRAM0 + 0x5000) // OBJ tile 0x280

enum
{
    WIN_CHANNEL_DIALOG,
};

enum
{
    STATE_FADE_IN,
    STATE_CHECK_AND_PROMPT,
    STATE_WAIT_CONFIRM,
    STATE_RECEIVING_WAIT,
    STATE_WAIT_EXIT_ACK,
    STATE_FADE_OUT,
};

enum
{
    CHANNEL_STATUS_OK,
    CHANNEL_STATUS_NO_FLASH,
    CHANNEL_STATUS_NO_SAVE,
    CHANNEL_STATUS_CORRUPT_SAVE,
    CHANNEL_STATUS_ALREADY_RECEIVED,
    CHANNEL_STATUS_PROCEED_GAME,
    CHANNEL_STATUS_PARTY_FULL,
    CHANNEL_STATUS_SAVE_FAILED,
};

struct ChannelSpritePiece
{
    u8 shape;
    u8 size;
    u8 flip;
    u8 paletteNum;
    s16 x;
    s16 y;
    u16 tileNum;
};

static const u32 sChannelSplashGfx[] = INCGFX_U32("graphics/channel_jirachi/splash.png", ".8bpp.lz");
static const u16 sChannelSplashPal[] = INCGFX_U16("graphics/channel_jirachi/splash.png", ".gbapal");
static const u32 sChannelFrameGfx[] = INCGFX_U32("graphics/channel_jirachi/frame.png", ".4bpp.lz");
static const u16 sChannelFramePal[] = INCGFX_U16("graphics/channel_jirachi/frame.pal", ".gbapal");
static const u16 sChannelPicturePal[] = INCGFX_U16("graphics/channel_jirachi/picture.pal", ".gbapal");

// Window template used solely to allocate a 28x4 tile pixel buffer in RAM;
// pixels are unpacked into Mode-3 OBJ VRAM tiles 0x200..0x26F.
static const struct WindowTemplate sChannelWindowTemplates[] =
{
    [WIN_CHANNEL_DIALOG] =
    {
        .bg = 0,
        .tilemapLeft = 0,
        .tilemapTop = 0,
        .width = CHANNEL_TEXT_WIN_WIDTH,
        .height = CHANNEL_TEXT_WIN_HEIGHT,
        .paletteNum = 0,
        .baseBlock = 0,
    },
    DUMMY_WIN_TEMPLATE,
};

// Exact frame and interior layout from pokechan/src/scene.c
static const struct ChannelSpritePiece sChannelDialogPieces[] =
{
    // Frame (OBJ palette 0, tiles 0x280+)
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0,   0,  0, 0x280 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0,  32,  0, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0,  64,  0, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0,  96,  0, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0, 128,  0, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0, 160,  0, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  0,                            0, 192,  0, 0x284 },
    { SPRITE_SHAPE(16x8),  SPRITE_SIZE(16x8),  ST_OAM_HFLIP,                 0, 224,  0, 0x280 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0,   0, 40, 0x280 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0,  32, 40, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0,  64, 40, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0,  96, 40, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0, 128, 40, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0, 160, 40, 0x284 },
    { SPRITE_SHAPE(32x8),  SPRITE_SIZE(32x8),  ST_OAM_VFLIP,                 0, 192, 40, 0x284 },
    { SPRITE_SHAPE(16x8),  SPRITE_SIZE(16x8),  ST_OAM_HFLIP | ST_OAM_VFLIP,  0, 224, 40, 0x280 },
    { SPRITE_SHAPE(8x32),  SPRITE_SIZE(8x32),  0,                            0,   0,  8, 0x288 },
    { SPRITE_SHAPE(8x32),  SPRITE_SIZE(8x32),  ST_OAM_HFLIP,                 0, 232,  8, 0x288 },
    // Interior 224x32 text canvas (OBJ palette 1, seven 32x32 sprites at tiles 0x200..0x26F)
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1,   8,  8, 0x200 },
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1,  40,  8, 0x210 },
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1,  72,  8, 0x220 },
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1, 104,  8, 0x230 },
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1, 136,  8, 0x240 },
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1, 168,  8, 0x250 },
    { SPRITE_SHAPE(32x32), SPRITE_SIZE(32x32), 0,                            1, 200,  8, 0x260 },
};

// Matches picture.pal: 1 = white background, 2 = dark gray text, 3 = light gray shadow
static const u8 sChannelTextColor[3] = { 1, 2, 3 };

static const u8 sChannelOtName[] = _("Aichiya");

static const u8 sText_ChannelPrompt[] = _(
    "Ghost World Sanae wants to join your party!\n"
    "A: Receive    B: Cancel");

static const u8 sText_ChannelReceiving[] = _(
    "Sending Sanae to your party...\n"
    "Please do not turn off the power.");

static const u8 sText_ChannelReceived[] = _(
    "Sanae was added to your party!\n"
    "Press A or B to continue.");

static const u8 sText_ChannelNoFlash[] = _(
    "Flash memory could not be detected.\n"
    "Press A or B to return.");

static const u8 sText_ChannelNoSave[] = _(
    "No saved game data was found.\n"
    "Press A or B to return.");

static const u8 sText_ChannelCorruptSave[] = _(
    "The saved game data is corrupted.\n"
    "Press A or B to return.");

static const u8 sText_ChannelAlreadyReceived[] = _(
    "Sanae has already been received\n"
    "on this save file.");

static const u8 sText_ChannelProceedGame[] = _(
    "Obtain the NCꕤPDA first to\n"
    "receive Sanae.");

static const u8 sText_ChannelPartyFull[] = _(
    "Your party is full!\n"
    "Make room for Sanae first.");

static const u8 sText_ChannelSaveFailed[] = _(
    "Failed to save the game data.\n"
    "Please try again.");

static EWRAM_DATA ALIGNED(4) struct OamData sOamBuffer[128] = {0};
static EWRAM_DATA u32 sChannelRng = 0;
static EWRAM_DATA u16 sBldCnt = 0;
static EWRAM_DATA u16 sBldY = 0;
static EWRAM_DATA u16 sWaitTimer = 0;

static void CB2_ChannelJirachi(void);

static void ChannelJirachi_VBlankCB(void)
{
    DmaCopy32(3, sOamBuffer, (void *)OAM, OAM_SIZE);
    TransferPlttBuffer();
    REG_BLDCNT = sBldCnt;
    REG_BLDY = sBldY;
}

static void SetChannelDialogVisible(bool8 visible)
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sChannelDialogPieces); i++)
    {
        const struct ChannelSpritePiece *piece = &sChannelDialogPieces[i];

        sOamBuffer[i].y = (u32)(CHANNEL_DIALOG_ORIGIN_Y + piece->y) & 0xFF;
        sOamBuffer[i].x = (u32)(CHANNEL_DIALOG_ORIGIN_X + piece->x) & 0x1FF;
        sOamBuffer[i].affineMode = visible ? ST_OAM_AFFINE_OFF : ST_OAM_AFFINE_ERASE;
        sOamBuffer[i].objMode = ST_OAM_OBJ_NORMAL;
        sOamBuffer[i].mosaic = FALSE;
        sOamBuffer[i].bpp = ST_OAM_4BPP;
        sOamBuffer[i].shape = piece->shape;
        sOamBuffer[i].size = piece->size;
        sOamBuffer[i].matrixNum = piece->flip;
        sOamBuffer[i].tileNum = piece->tileNum;
        sOamBuffer[i].priority = 0;
        sOamBuffer[i].paletteNum = piece->paletteNum;
    }
}

// Re-tiles the linear 28x4 window pixel buffer into seven 4x4-tile (32x32) OBJ sprites
// at OBJ_VRAM0 + 0x4000, matching pokechan/src/scene.c's UnpackReceivedGraphics layout.
static void UnpackWindowToObjVram(const u8 *src)
{
    u32 col;
    const u32 *s0 = (const u32 *)(src + 0x000);
    const u32 *s1 = (const u32 *)(src + 0x380);
    const u32 *s2 = (const u32 *)(src + 0x700);
    const u32 *s3 = (const u32 *)(src + 0xA80);
    u32 *d0 = (u32 *)(CHANNEL_OBJ_TEXT_VRAM_ADDR + 0x000);
    u32 *d1 = (u32 *)(CHANNEL_OBJ_TEXT_VRAM_ADDR + 0x080);
    u32 *d2 = (u32 *)(CHANNEL_OBJ_TEXT_VRAM_ADDR + 0x100);
    u32 *d3 = (u32 *)(CHANNEL_OBJ_TEXT_VRAM_ADDR + 0x180);

    for (col = 0; col < 7; col++)
    {
        DmaCopy32(3, s0, d0, 0x80);
        DmaCopy32(3, s1, d1, 0x80);
        DmaCopy32(3, s2, d2, 0x80);
        DmaCopy32(3, s3, d3, 0x80);

        s0 += 0x80 / sizeof(u32);
        s1 += 0x80 / sizeof(u32);
        s2 += 0x80 / sizeof(u32);
        s3 += 0x80 / sizeof(u32);
        d0 += 0x200 / sizeof(u32);
        d1 += 0x200 / sizeof(u32);
        d2 += 0x200 / sizeof(u32);
        d3 += 0x200 / sizeof(u32);
    }
}

static void ShowChannelMessage(const u8 *str)
{
    u8 lineBuf[64];
    u32 numLines = 1;
    const u8 *p;
    u32 winWidthPx = CHANNEL_TEXT_WIN_WIDTH * 8;
    u32 winHeightPx = CHANNEL_TEXT_WIN_HEIGHT * 8;
    s32 totalHeight;
    s32 y;

    FillWindowPixelBuffer(WIN_CHANNEL_DIALOG, PIXEL_FILL(1));

    for (p = str; *p != EOS; p++)
    {
        if (*p == CHAR_NEWLINE)
            numLines++;
    }

    totalHeight = numLines * CHANNEL_TEXT_LINE_HEIGHT;
    y = ((s32)winHeightPx - totalHeight) / 2;
    if (y < 0)
        y = 0;

    p = str;
    while (TRUE)
    {
        u32 len = 0;
        s32 strWidth;
        s32 x;

        while (*p != EOS && *p != CHAR_NEWLINE && len < sizeof(lineBuf) - 1)
            lineBuf[len++] = *p++;
        lineBuf[len] = EOS;

        strWidth = GetStringWidth(FONT_SMALL, lineBuf, 0);
        x = ((s32)winWidthPx - strWidth) / 2;
        if (x < 0)
            x = 0;

        AddTextPrinterParameterized4(
            WIN_CHANNEL_DIALOG,
            FONT_SMALL,
            (u8)x,
            (u8)y,
            0,
            0,
            sChannelTextColor,
            TEXT_SKIP_DRAW,
            lineBuf);

        y += CHANNEL_TEXT_LINE_HEIGHT;
        if (*p == EOS)
            break;
        p++;
    }

    UnpackWindowToObjVram(gWindows[WIN_CHANNEL_DIALOG].tileData);
    SetChannelDialogVisible(TRUE);
}

static u16 ChannelXdRngNext(void)
{
    sChannelRng = sChannelRng * 0x343FD + 0x269EC3;
    return (u16)(sChannelRng >> 16);
}

static void CreateChannelJirachi(struct Pokemon *mon)
{
    u16 sid;
    u16 pidHi;
    u16 pidLo;
    u32 personality;
    u32 otId;
    u16 heldItem;
    u8 metGame;
    u8 otGender;
    u8 iv;
    u8 metLocation = 254;
    u8 metLevel = MAX_LEVEL;
    u8 pokeball = BALL_CHERISH;
    u8 language = GAME_LANGUAGE;
    u8 fatefulEncounter = TRUE;
    bool8 isShadow = TRUE;
    u8 assignContestRibbon = 4;
    u8 assignRibbon = TRUE;
    u16 assignMove = MOVE_NONE;
    u8 assignContestStats = 255;
    bool8 isShiny = TRUE;

    // Preserve tndys custom shiny/shadow/giftmon overworld settings
    u8 savedWeather = gSaveBlock1Ptr->weather;
    bool8 savedForceShiny = FlagGet(FLAG_FORCE_SHINY);
    bool8 savedShadowFlag = FlagGet(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    u16 savedGiftMetLoc = VarGet(VAR_GIFTMON_METLOC_SETTING);
    u16 savedGiftOt = VarGet(VAR_GIFTMON_OT_SETTING);
    u16 savedGiftVersion = VarGet(VAR_GIFTMON_VERSION_SETTING);

    // Authentic PAL Pokemon Channel Jirachi XDRNG sequence:
    // 1: SID, 2: PID high, 3: PID low (with Channel bit-15 parity adjustment),
    // 4: Held Berry (Salac/Ganlon), 5: Origin Game (Ruby/Sapphire), 6: OT Gender,
    // 7-12: HP, Atk, Def, Speed, SpAtk, SpDef IVs (top 5 bits each).
//    sChannelRng = Random32() ^ (gMain.vblankCounter1 << 16) ^ gMain.vblankCounter2;
//    sid = ChannelXdRngNext();
//    pidHi = ChannelXdRngNext();
//    pidLo = ChannelXdRngNext();
//    if (((pidLo > 7) ? 0 : 1) != ((pidHi ^ CHANNEL_OT_ID ^ sid) >> 15))
//        pidHi ^= 0x8000;
//    personality = ((u32)pidHi << 16) | pidLo;
//    otId = ((u32)sid << 16) | CHANNEL_OT_ID;

    otId = 92538244;
    personality = Random32();
    if (isShiny)
    {
        u32 low = personality & 0xFFFF;
        u32 high = (otId >> 16) ^ (otId & 0xFFFF) ^ low;
        personality = (high << 16) | low;
    }

    heldItem = ITEM_LIFE_ORB; // (ChannelXdRngNext() >> 15) ? ITEM_GANLON_BERRY : ITEM_SALAC_BERRY;
    metGame = VERSION_IDENTIFIER_SPECIAL_GIFT; // (ChannelXdRngNext() >> 15) ? VERSION_RUBY : VERSION_SAPPHIRE;
    otGender = TRAINER_GENDER_MALE; // (ChannelXdRngNext() >> 15) ? TRAINER_GENDER_FEMALE : TRAINER_GENDER_MALE;

    gSaveBlock1Ptr->weather = WEATHER_NONE;
    FlagClear(FLAG_FORCE_SHINY);
    FlagClear(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    VarSet(VAR_GIFTMON_METLOC_SETTING, 0);
    VarSet(VAR_GIFTMON_OT_SETTING, 0);
    VarSet(VAR_GIFTMON_VERSION_SETTING, 0);

//    CreateMon(mon, SPECIES_JIRACHI, CHANNEL_JIRACHI_LEVEL, personality, OTID_STRUCT_PRESET(otId));
    CreateMon(mon, SPECIES_TH_SANAE_BROKEN_RITE, metLevel, personality, OTID_STRUCT_PRESET(otId));

    gSaveBlock1Ptr->weather = savedWeather;
    if (savedForceShiny)
        FlagSet(FLAG_FORCE_SHINY);
    else
        FlagClear(FLAG_FORCE_SHINY);
    if (savedShadowFlag)
        FlagSet(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    else
        FlagClear(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    VarSet(VAR_GIFTMON_METLOC_SETTING, savedGiftMetLoc);
    VarSet(VAR_GIFTMON_OT_SETTING, savedGiftOt);
    VarSet(VAR_GIFTMON_VERSION_SETTING, savedGiftVersion);

    iv = 31; // (u8)(ChannelXdRngNext() >> 11);
    SetMonData(mon, MON_DATA_HP_IV, &iv);
//    iv = (u8)(ChannelXdRngNext() >> 11);
    SetMonData(mon, MON_DATA_ATK_IV, &iv);
//    iv = (u8)(ChannelXdRngNext() >> 11);
    SetMonData(mon, MON_DATA_DEF_IV, &iv);
//    iv = (u8)(ChannelXdRngNext() >> 11);
    SetMonData(mon, MON_DATA_SPEED_IV, &iv);
//    iv = (u8)(ChannelXdRngNext() >> 11);
    SetMonData(mon, MON_DATA_SPATK_IV, &iv);
//    iv = (u8)(ChannelXdRngNext() >> 11);
    SetMonData(mon, MON_DATA_SPDEF_IV, &iv);

    SetMonMoveSlot(mon, MOVE_EX_SHADOW_STORM, 0);
    SetMonMoveSlot(mon, MOVE_DEFECTIVE_MIRACLE, 1);
    SetMonMoveSlot(mon, MOVE_GRIMOIRE_CALL, 2);
    SetMonMoveSlot(mon, MOVE_MORNING_SUN, 3);

    SetMonData(mon, MON_DATA_OT_NAME, sChannelOtName);
    SetMonData(mon, MON_DATA_OT_GENDER, &otGender);
    SetMonData(mon, MON_DATA_LANGUAGE, &language);
    SetMonData(mon, MON_DATA_MET_LOCATION, &metLocation);
    SetMonData(mon, MON_DATA_MET_LEVEL, &metLevel);
    SetMonData(mon, MON_DATA_MET_GAME, &metGame);
    SetMonData(mon, MON_DATA_POKEBALL, &pokeball);
    SetMonData(mon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(mon, MON_DATA_MODERN_FATEFUL_ENCOUNTER, &fatefulEncounter);
    SetMonData(mon, MON_DATA_IS_SHADOW, &isShadow);

    SetMonData(mon, MON_DATA_COOL, &assignContestStats);
    SetMonData(mon, MON_DATA_BEAUTY, &assignContestStats);
    SetMonData(mon, MON_DATA_CUTE, &assignContestStats);
    SetMonData(mon, MON_DATA_SMART, &assignContestStats);
    SetMonData(mon, MON_DATA_TOUGH, &assignContestStats);
    SetMonData(mon, MON_DATA_SHEEN, &assignContestStats);

    SetMonData(mon, MON_DATA_COOL_RIBBON, &assignContestRibbon);
    SetMonData(mon, MON_DATA_BEAUTY_RIBBON, &assignContestRibbon);
    SetMonData(mon, MON_DATA_CUTE_RIBBON, &assignContestRibbon);
    SetMonData(mon, MON_DATA_SMART_RIBBON, &assignContestRibbon);
    SetMonData(mon, MON_DATA_TOUGH_RIBBON, &assignContestRibbon);
    SetMonData(mon, MON_DATA_CHAMPION_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_WINNING_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_VICTORY_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_ARTIST_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_EFFORT_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_MARINE_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_LAND_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_SKY_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_COUNTRY_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_NATIONAL_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_EARTH_RIBBON, &assignRibbon);
    SetMonData(mon, MON_DATA_WORLD_RIBBON, &assignRibbon);

    gSaveBlock1Ptr->giftRibbons[0] = 58;
    gSaveBlock1Ptr->giftRibbons[1] = 59;
    gSaveBlock1Ptr->giftRibbons[2] = 60;
    gSaveBlock1Ptr->giftRibbons[3] = 61;
    gSaveBlock1Ptr->giftRibbons[4] = 62;
    gSaveBlock1Ptr->giftRibbons[5] = 63;
    gSaveBlock1Ptr->giftRibbons[6] = 64;
    VarSet(VAR_GIFTMON1_IDENTIFIER, 254);
    VarSet(VAR_GIFTMON2_IDENTIFIER, 10);

    CalculateMonStats(mon);
}

static u8 CheckChannelEligibility(void)
{
    u8 saveStatus;
    u32 partyCount;

    if (gFlashMemoryPresent != TRUE)
        return CHANNEL_STATUS_NO_FLASH;

    saveStatus = LoadGameSave(SAVE_NORMAL);
    if (saveStatus == SAVE_STATUS_EMPTY)
        return CHANNEL_STATUS_NO_SAVE;
    if (saveStatus == SAVE_STATUS_NO_FLASH)
        return CHANNEL_STATUS_NO_FLASH;
    if (saveStatus != SAVE_STATUS_OK)
        return CHANNEL_STATUS_CORRUPT_SAVE;

    if (gSaveBlock1Ptr->externalEventFlags.unknownFlag1 != 0)
        return CHANNEL_STATUS_ALREADY_RECEIVED;

    if (!FlagGet(FLAG_SYS_POKEDEX_GET))
        return CHANNEL_STATUS_PROCEED_GAME;

    partyCount = gPartiesCount[B_TRAINER_PLAYER];
    if (partyCount > PARTY_SIZE)
        return CHANNEL_STATUS_CORRUPT_SAVE;
    if (partyCount == 0)
        return CHANNEL_STATUS_PROCEED_GAME;
    if (partyCount >= PARTY_SIZE)
        return CHANNEL_STATUS_PARTY_FULL;

    return CHANNEL_STATUS_OK;
}

static u8 DeliverChannelJirachi(void)
{
    u8 status = CheckChannelEligibility();
    u32 partyCount;
    enum NationalDexOrder dexNum;
    struct Pokemon *destMon;

    if (status != CHANNEL_STATUS_OK)
        return status;

    partyCount = gPartiesCount[B_TRAINER_PLAYER];
    destMon = &gParties[B_TRAINER_PLAYER][partyCount];
    CreateChannelJirachi(destMon);
    gPartiesCount[B_TRAINER_PLAYER] = partyCount + 1;

    dexNum = SpeciesToNationalPokedexNum(SPECIES_JIRACHI);
    if (dexNum != NATIONAL_DEX_NONE)
    {
        GetSetPokedexFlag(dexNum, FLAG_SET_SEEN);
        GetSetPokedexFlag(dexNum, FLAG_SET_CAUGHT);
    }

    gSaveBlock1Ptr->externalEventFlags.unknownFlag1 = TRUE;

    gSoftResetDisabled = TRUE;
    HandleSavingData(SAVE_NORMAL);
    gSoftResetDisabled = FALSE;

    if (gDamagedSaveSectors != 0)
    {
        LoadGameSave(SAVE_NORMAL);
        return CHANNEL_STATUS_SAVE_FAILED;
    }

    return CHANNEL_STATUS_OK;
}

static const u8 *GetChannelErrorMessage(u8 status)
{
    switch (status)
    {
    case CHANNEL_STATUS_NO_FLASH:
        return sText_ChannelNoFlash;
    case CHANNEL_STATUS_NO_SAVE:
        return sText_ChannelNoSave;
    case CHANNEL_STATUS_ALREADY_RECEIVED:
        return sText_ChannelAlreadyReceived;
    case CHANNEL_STATUS_PROCEED_GAME:
        return sText_ChannelProceedGame;
    case CHANNEL_STATUS_PARTY_FULL:
        return sText_ChannelPartyFull;
    case CHANNEL_STATUS_SAVE_FAILED:
        return sText_ChannelSaveFailed;
    case CHANNEL_STATUS_CORRUPT_SAVE:
    default:
        return sText_ChannelCorruptSave;
    }
}

void CB2_InitChannelJirachi(void)
{
    u32 i;

    SetVBlankCallback(NULL);
    SetHBlankCallback(NULL);
    SetSerialCallback(NULL);
    StopMapMusic();
    m4aMPlayAllStop();

    ResetSpriteData();
    FreeAllSpritePalettes();
    ResetTasks();
    ScanlineEffect_Stop();
    ResetPaletteFade();
    ResetBgsAndClearDma3BusyFlags(0);

    sBldCnt = BLDCNT_TGT1_ALL | BLDCNT_EFFECT_DARKEN;
    sBldY = 16;
    sWaitTimer = 0;

    SetGpuReg(REG_OFFSET_DISPCNT, 0);
    SetGpuReg(REG_OFFSET_BG2HOFS, 0);
    SetGpuReg(REG_OFFSET_BG2VOFS, 0);
    SetGpuReg(REG_OFFSET_BG2CNT, BGCNT_PRIORITY(2)
        | BGCNT_256COLOR
        | BGCNT_CHARBASE(0)
        | BGCNT_SCREENBASE(31)
        | BGCNT_TXT256x256);
    SetGpuReg(REG_OFFSET_WIN0H, 0);
    SetGpuReg(REG_OFFSET_WIN0V, 0);
    SetGpuReg(REG_OFFSET_WININ, 0);
    SetGpuReg(REG_OFFSET_WINOUT, 0);
    SetGpuReg(REG_OFFSET_BLDCNT, sBldCnt);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, sBldY);
    REG_BLDCNT = sBldCnt;
    REG_BLDY = sBldY;

    DmaFill32(3, 0, (void *)VRAM, VRAM_SIZE);
    DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
    DmaFill16(3, 0, (void *)PLTT, PLTT_SIZE);

    for (i = 0; i < 128; i++)
    {
        sOamBuffer[i] = (struct OamData){0};
        sOamBuffer[i].affineMode = ST_OAM_AFFINE_ERASE;
    }

    InitWindows(sChannelWindowTemplates);
    DeactivateAllTextPrinters();

    // Load 8bpp 240x160 PNG background tiles (600 tiles at charbase 0), sequential
    // 30x20 tilemap at screenbase 31, and the original PNG palette into BG_PLTT.
    DecompressDataWithHeaderVram(sChannelSplashGfx, (void *)BG_CHAR_ADDR(0));
    {
        u16 *tilemap = (u16 *)BG_SCREEN_ADDR(31);
        u32 x, y;

        for (y = 0; y < 20; y++)
            for (x = 0; x < 30; x++)
                tilemap[y * 32 + x] = y * 30 + x;
    }
    LoadPalette(sChannelSplashPal, BG_PLTT_ID(0), sizeof(sChannelSplashPal));

    // Load dialog frame tiles and OBJ palettes 0 (frame) & 1 (text)
    DecompressDataWithHeaderVram(sChannelFrameGfx, (void *)CHANNEL_OBJ_FRAME_VRAM_ADDR);
    LoadPalette(sChannelFramePal, OBJ_PLTT_ID(0), PLTT_SIZE_4BPP);
    LoadPalette(sChannelPicturePal, OBJ_PLTT_ID(1), PLTT_SIZE_4BPP);
    TransferPlttBuffer();

    SetChannelDialogVisible(FALSE);
    DmaCopy32(3, sOamBuffer, (void *)OAM, OAM_SIZE);

    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG2_ON | DISPCNT_OBJ_ON);
    EnableInterrupts(INTR_FLAG_VBLANK);
    SetVBlankCallback(ChannelJirachi_VBlankCB);
    SetMainCallback2(CB2_ChannelJirachi);
    gMain.state = STATE_FADE_IN;
}

static void CB2_ChannelJirachi(void)
{
    switch (gMain.state)
    {
    case STATE_FADE_IN:
        if (sBldY > 0)
        {
            sBldY--;
        }
        else
        {
            sBldCnt = 0;
            m4aSongNumStart(MUS_TH_KIMI_TO_MATA_YUME_NO_NAKA_DE_TEST);
            gMain.state = STATE_CHECK_AND_PROMPT;
        }
        break;
    case STATE_CHECK_AND_PROMPT:
    {
        u8 status = CheckChannelEligibility();

        if (status == CHANNEL_STATUS_OK)
        {
            ShowChannelMessage(sText_ChannelPrompt);
            gMain.state = STATE_WAIT_CONFIRM;
        }
        else
        {
            ShowChannelMessage(GetChannelErrorMessage(status));
            gMain.state = STATE_WAIT_EXIT_ACK;
        }
        break;
    }
    case STATE_WAIT_CONFIRM:
        if (JOY_NEW(A_BUTTON))
        {
            PlaySE(SE_SELECT);
            ShowChannelMessage(sText_ChannelReceiving);
            sWaitTimer = CHANNEL_RECEIVE_WAIT_FRAMES;
            gMain.state = STATE_RECEIVING_WAIT;
        }
        else if (JOY_NEW(B_BUTTON))
        {
            PlaySE(SE_SELECT);
            sBldCnt = BLDCNT_TGT1_ALL | BLDCNT_EFFECT_DARKEN;
            sBldY = 0;
            gMain.state = STATE_FADE_OUT;
        }
        break;
    case STATE_RECEIVING_WAIT:
        if (sWaitTimer > 0)
        {
            sWaitTimer--;
        }
        else
        {
            u8 status = DeliverChannelJirachi();

            if (status == CHANNEL_STATUS_OK)
            {
                PlayFanfare(MUS_OBTAIN_ITEM);
                ShowChannelMessage(sText_ChannelReceived);
            }
            else
            {
                PlaySE(SE_BOO);
                ShowChannelMessage(GetChannelErrorMessage(status));
            }
            gMain.state = STATE_WAIT_EXIT_ACK;
        }
        break;
    case STATE_WAIT_EXIT_ACK:
        if (JOY_NEW(A_BUTTON | B_BUTTON))
        {
            PlaySE(SE_SELECT);
            sBldCnt = BLDCNT_TGT1_ALL | BLDCNT_EFFECT_DARKEN;
            sBldY = 0;
            gMain.state = STATE_FADE_OUT;
        }
        break;
    case STATE_FADE_OUT:
        if (sBldY < 16)
        {
            sBldY++;
        }
        else
        {
            SetVBlankCallback(NULL);
            StopMapMusic();
            m4aMPlayAllStop();
            FreeAllWindowBuffers();

            sBldCnt = 0;
            sBldY = 0;
            REG_BLDCNT = 0;
            REG_BLDY = 0;
            SetGpuReg(REG_OFFSET_BLDCNT, 0);
            SetGpuReg(REG_OFFSET_BLDY, 0);
            SetGpuReg(REG_OFFSET_DISPCNT, 0);

            DmaFill32(3, 0, (void *)VRAM, VRAM_SIZE);
            DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
            DmaFill16(3, 0, (void *)PLTT, PLTT_SIZE);

            SetMainCallback2(CB2_InitTitleScreen);
        }
        break;
    }
}
