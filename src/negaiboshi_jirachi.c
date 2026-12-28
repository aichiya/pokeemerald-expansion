#include "global.h"
#include "bg.h"
#include "decompress.h"
#include "event_data.h"
#include "global.h"
#include "gpu_regs.h"
#include "load_save.h"
#include "m4a.h"
#include "main.h"
#include "malloc.h"
#include "menu.h"
#include "negaiboshi_jirachi.h"
#include "palette.h"
#include "pokedex.h"
#include "pokemon.h"
#include "random.h"
#include "rtc.h"
#include "save.h"
#include "scanline_effect.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "title_screen.h"
#include "trig.h"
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

#define NEGAIBOSHI_OT_ID            30719
#define NEGAIBOSHI_JIRACHI_LEVEL    5
#define NEGAIBOSHI_TEXT_FONT        FONT_SMALL
#define NEGAIBOSHI_LINE_HEIGHT      13
#define NEGAIBOSHI_RECEIVE_FRAMES   45

#define HIHALF(n) (((n) & 0xFFFF0000) >> 16)
#define LOHALF(n) ((n) & 0xFFFF)
#define GET_SHINY_VALUE(otId, personality) (HIHALF(otId) ^ LOHALF(otId) ^ HIHALF(personality) ^ LOHALF(personality))

enum
{
    WIN_NEGAIBOSHI_MSG,
};

enum
{
    STATE_WAIT_FADE_IN,
    STATE_CHECK_AND_PROMPT,
    STATE_WAIT_CONFIRM,
    STATE_RECEIVING_WAIT,
    STATE_GROW_JIRACHI,
    STATE_WAIT_EXIT_ACK,
    STATE_FADE_OUT,
};

enum
{
    NEGAIBOSHI_STATUS_OK,
    NEGAIBOSHI_STATUS_NO_FLASH,
    NEGAIBOSHI_STATUS_NO_SAVE,
    NEGAIBOSHI_STATUS_CORRUPT_SAVE,
    NEGAIBOSHI_STATUS_ALREADY_RECEIVED,
    NEGAIBOSHI_STATUS_PROCEED_GAME,
    NEGAIBOSHI_STATUS_PARTY_FULL,
    NEGAIBOSHI_STATUS_SAVE_FAILED,
};

static const struct BgTemplate sNegaiboshiBgTemplates[] =
{
    {
        .bg = 0,
        .charBaseIndex = 0,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0,
    },
    {
        .bg = 1,
        .charBaseIndex = 1,
        .mapBaseIndex = 28,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 1,
        .baseTile = 0,
    },
};

static const struct WindowTemplate sNegaiboshiWindowTemplates[] =
{
    [WIN_NEGAIBOSHI_MSG] =
    {
        .bg = 0,
        .tilemapLeft = 2,
        .tilemapTop = 13,
        .width = 26,
        .height = 6,
        .paletteNum = 0,
        .baseBlock = 1,
    },
    DUMMY_WIN_TEMPLATE,
};

static const u16 ALIGNED(4) sDeliveryBgPal[] = INCGFX_U16("graphics/negaiboshi_jirachi/delivery_bg.pal", ".gbapal");
static const u32 sFrameTilesGfx[] = INCGFX_U32("graphics/negaiboshi_jirachi/frame_tiles.png", ".4bpp");
static const u16 ALIGNED(4) sFrameTilemap[] = INCBIN_U16("graphics/negaiboshi_jirachi/frame_tilemap.bin");

static const u8 sNegaiboshiTextColor[3] = { 0, 12, 13 };

static const u8 sNegaiboshiNickname[] = _("ジラーチ");
static const u8 sNegaiboshiOtName[] = _("ネガイボシ");

static const u8 sText_NegaiboshiPrompt_MaleTrainer[] = _(
    "Receive [Nepgear], the sister of [Neptune]?\n"
    "A: Receive    B: Cancel");

static const u8 sText_NegaiboshiPrompt_FemaleTrainer[] = _(
    "Receive [Neptune], the sister of [Nepgear]?\n"
    "A: Receive    B: Cancel");

static const u8 sText_NegaiboshiReceiving_MaleTrainer[] = _(
    "Receiving [Nepgear]...\n"
    "Please do not turn off the power.");

static const u8 sText_NegaiboshiReceiving_FemaleTrainer[] = _(
    "Receiving [Neptune]...\n"
    "Please do not turn off the power.");

static const u8 sText_NegaiboshiReceived_MaleTrainer[] = _(
    "You received [Nepgear]!");

static const u8 sText_NegaiboshiReceived_FemaleTrainer[] = _(
    "You received [Neptune]!");

static const u8 sText_NegaiboshiReceivedDone_MaleTrainer[] = _(
    "You received [Nepgear]!\n"
    "Take good care of her!\n"
    "Press A or B to continue.");

static const u8 sText_NegaiboshiReceivedDone_FemaleTrainer[] = _(
    "You received [Neptune]!\n"
    "Take good care of her!\n"
    "Press A or B to continue.");

static const u8 sText_NegaiboshiNoFlash[] = _(
    "Flash memory could not be detected.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiNoSave[] = _(
    "No saved game data was found.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiCorruptSave[] = _(
    "The saved game data is corrupted.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiAlreadyReceived_MaleTrainer[] = _(
    "[Nepgear] has already been received\n"
    "on this save file.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiAlreadyReceived_FemaleTrainer[] = _(
    "[Neptune] has already been received\n"
    "on this save file.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiProceedGame_MaleTrainer[] = _(
    "You haven't progressed far enough\n"
    "to receive [Nepgear] yet.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiProceedGame_FemaleTrainer[] = _(
    "You haven't progressed far enough\n"
    "to receive [Neptune] yet.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiPartyFull_MaleTrainer[] = _(
    "Your party is full!\n"
    "Make room for [Nepgear] first.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiPartyFull_FemaleTrainer[] = _(
    "Your party is full!\n"
    "Make room for [Neptune] first.\n"
    "Press A or B to return.");

static const u8 sText_NegaiboshiSaveFailed[] = _(
    "Failed to save the game data.\n"
    "Please try again.\n"
    "Press A or B to return.");

static EWRAM_DATA ALIGNED(4) struct OamData sOamBuffer[128] = {0};
static EWRAM_DATA u32 sNegaiboshiRng = 0;
static EWRAM_DATA u16 sJirachiAngle = 0;
static EWRAM_DATA u16 sWaitTimer = 0;

static void CB2_NegaiboshiJirachi(void);

static void Negaiboshi_VBlankCB(void)
{
    DmaCopy32(3, sOamBuffer, (void *)OAM, OAM_SIZE);
    TransferPlttBuffer();
    ProcessSpriteCopyRequests();
}

static void PrintCenteredMessage(const u8 *str)
{
    u8 lineBuf[64];
    u32 numLines = 1;
    const u8 *p;
    u32 winWidthPx = GetWindowAttribute(WIN_NEGAIBOSHI_MSG, WINDOW_WIDTH) * 8;
    u32 winHeightPx = GetWindowAttribute(WIN_NEGAIBOSHI_MSG, WINDOW_HEIGHT) * 8;
    s32 totalHeight;
    s32 y;

    FillWindowPixelBuffer(WIN_NEGAIBOSHI_MSG, PIXEL_FILL(0));

    for (p = str; *p != EOS; p++)
    {
        if (*p == CHAR_NEWLINE)
            numLines++;
    }

    totalHeight = numLines * NEGAIBOSHI_LINE_HEIGHT;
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

        strWidth = GetStringWidth(NEGAIBOSHI_TEXT_FONT, lineBuf, 0);
        x = ((s32)winWidthPx - strWidth) / 2;
        if (x < 0)
            x = 0;

        AddTextPrinterParameterized4(
            WIN_NEGAIBOSHI_MSG,
            NEGAIBOSHI_TEXT_FONT,
            (u8)x,
            (u8)y,
            0,
            0,
            sNegaiboshiTextColor,
            TEXT_SKIP_DRAW,
            lineBuf);

        y += NEGAIBOSHI_LINE_HEIGHT;
        if (*p == EOS)
            break;
        p++;
    }

    CopyWindowToVram(WIN_NEGAIBOSHI_MSG, COPYWIN_FULL);
}

static void LoadJirachiSpriteGfx(struct Pokemon *mon)
{
    enum Species species = GetMonData(mon, MON_DATA_SPECIES);
    u32 personality = GetMonData(mon, MON_DATA_PERSONALITY);
    u32 *spriteBuf = AllocZeroed(0x2000);

    if (spriteBuf != NULL)
    {
        HandleLoadSpecialPokePic(TRUE, spriteBuf, species, personality);
        DmaCopy32(3, spriteBuf, (void *)OBJ_VRAM0, 0x800);
        Free(spriteBuf);
    }
    LoadPalette(GetMonFrontSpritePal(mon), OBJ_PLTT_ID(0), PLTT_SIZE_4BPP);
}

static void UpdateJirachiSpriteAffine(u16 angle)
{
    s32 scale = angle;
    u8 rot = (u8)angle;

    if (scale <= 0)
    {
        sOamBuffer[0].affineMode = ST_OAM_AFFINE_ERASE;
        return;
    }

    if (scale > 0x100)
        scale = 0x100;

    sOamBuffer[0].y = 24;
    sOamBuffer[0].x = 88;
    sOamBuffer[0].size = ST_OAM_SIZE_3;
    sOamBuffer[0].shape = ST_OAM_SQUARE;
    sOamBuffer[0].tileNum = 0;
    sOamBuffer[0].paletteNum = 0;
    sOamBuffer[0].priority = 0;
    sOamBuffer[0].affineMode = ST_OAM_AFFINE_NORMAL;
    sOamBuffer[0].matrixNum = 0;

    if (rot != 0)
    {
        s32 cosVal = gSineTable[(rot + 64) & 0xFF];
        s32 sinVal = gSineTable[rot];

        sOamBuffer[0].affineParam = (u16)((cosVal << 8) / scale);
        sOamBuffer[1].affineParam = (u16)(((-sinVal) << 8) / scale);
        sOamBuffer[2].affineParam = (u16)((sinVal << 8) / scale);
        sOamBuffer[3].affineParam = (u16)((cosVal << 8) / scale);
    }
    else
    {
        u16 invScale = (u16)(0x10000 / scale);

        sOamBuffer[0].affineParam = invScale;
        sOamBuffer[1].affineParam = 0;
        sOamBuffer[2].affineParam = 0;
        sOamBuffer[3].affineParam = invScale;
    }
}

static void HideJirachiSprite(void)
{
    sOamBuffer[0].affineMode = ST_OAM_AFFINE_ERASE;
}

static u16 NegaiboshiRandom(void)
{
    sNegaiboshiRng = 1103515245 * sNegaiboshiRng + 24691;
    return (u16)(sNegaiboshiRng >> 16);
}

static u32 GetLocalMinuteCount(void)
{
    RtcCalcLocalTime();
    return (u32)(gLocalTime.days * 1440 + gLocalTime.hours * 60 + gLocalTime.minutes);
}

static void CreateNegaiboshiJirachi(struct Pokemon *mon)
{
    u32 minuteCount = GetLocalMinuteCount();
    u32 otId; // NEGAIBOSHI_OT_ID;
    u32 personality;
    u16 ivWord1;
    u16 ivWord2;
    u16 heldItem;
    u16 species;
    u8 iv;
    u8 otGender; // TRAINER_GENDER_MALE;
    u8 metLocation = MAPSEC_ETC_WORLD_OF_NEGATIVE;
    u8 metLevel = 5; // NEGAIBOSHI_JIRACHI_LEVEL;
    u8 metGame = VERSION_IDENTIFIER_NEGA; // VERSION_RUBY;
    u8 pokeball = BALL_STRANGE; // BALL_POKE;
    u8 language = GAME_LANGUAGE; // LANGUAGE_JAPANESE;
    u8 fatefulEncounter = TRUE;
    u8 assignRibbon = TRUE;

    if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
    {
        otGender = TRAINER_GENDER_FEMALE;
        species = SPECIES_ETC_NEPGEAR_NORMAL;
    }
    else
    {
        otGender = TRAINER_GENDER_MALE;
        species = SPECIES_ETC_NEPTUNE_NORMAL;
    }

    // Preserve tndys custom shiny/shadow/giftmon overworld settings
    u8 savedWeather = gSaveBlock1Ptr->weather;
    bool8 savedForceShiny = FlagGet(FLAG_FORCE_SHINY);
    bool8 savedShadowFlag = FlagGet(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    u16 savedGiftMetLoc = VarGet(VAR_GIFTMON_METLOC_SETTING);
    u16 savedGiftOt = VarGet(VAR_GIFTMON_OT_SETTING);
    u16 savedGiftVersion = VarGet(VAR_GIFTMON_VERSION_SETTING);

    otId = gSaveBlock2Ptr->playerTrainerId[0]
        | (gSaveBlock2Ptr->playerTrainerId[1] << 8)
        | (gSaveBlock2Ptr->playerTrainerId[2] << 16)
        | (gSaveBlock2Ptr->playerTrainerId[3] << 24);                         

    sNegaiboshiRng = ((minuteCount >> 16) ^ (minuteCount & 0xFFFF)) ^ Random32() ^ gMain.vblankCounter1;
    personality = ((u32)NegaiboshiRandom() << 16) | NegaiboshiRandom();
 //   while (GET_SHINY_VALUE(otId, personality) < 8)
 //       personality++;

    ivWord1 = NegaiboshiRandom();
    ivWord2 = NegaiboshiRandom();

    if (!((u16)(minuteCount % 4) & 1))
        heldItem = ITEM_GANLON_BERRY;
    else
        heldItem = ITEM_SALAC_BERRY;

    gSaveBlock1Ptr->weather = WEATHER_NONE;
    FlagClear(FLAG_FORCE_SHINY);
    FlagClear(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    VarSet(VAR_GIFTMON_METLOC_SETTING, 0);
    VarSet(VAR_GIFTMON_OT_SETTING, 0);
    VarSet(VAR_GIFTMON_VERSION_SETTING, 0);

    CreateMon(mon, species, metLevel, personality, OTID_STRUCT_PRESET(otId));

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

    iv = (u8)(ivWord1 & MAX_IV_MASK);
    SetMonData(mon, MON_DATA_HP_IV, &iv);
    iv = (u8)((ivWord1 >> 5) & MAX_IV_MASK);
    SetMonData(mon, MON_DATA_ATK_IV, &iv);
    iv = (u8)((ivWord1 >> 10) & MAX_IV_MASK);
    SetMonData(mon, MON_DATA_DEF_IV, &iv);

    iv = (u8)(ivWord2 & MAX_IV_MASK);
    SetMonData(mon, MON_DATA_SPEED_IV, &iv);
    iv = (u8)((ivWord2 >> 5) & MAX_IV_MASK);
    SetMonData(mon, MON_DATA_SPATK_IV, &iv);
    iv = (u8)((ivWord2 >> 10) & MAX_IV_MASK);
    SetMonData(mon, MON_DATA_SPDEF_IV, &iv);

//    SetMonData(mon, MON_DATA_NICKNAME, sNegaiboshiNickname);
//    SetMonData(mon, MON_DATA_OT_NAME, sNegaiboshiOtName);
    SetMonData(mon, MON_DATA_OT_ID, gSaveBlock2Ptr->playerTrainerId);
    SetMonData(mon, MON_DATA_OT_GENDER, &otGender);
    SetMonData(mon, MON_DATA_LANGUAGE, &language);
    SetMonData(mon, MON_DATA_MET_LOCATION, &metLocation);
    SetMonData(mon, MON_DATA_MET_LEVEL, &metLevel);
    SetMonData(mon, MON_DATA_MET_GAME, &metGame);
    SetMonData(mon, MON_DATA_POKEBALL, &pokeball);
    SetMonData(mon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(mon, MON_DATA_MODERN_FATEFUL_ENCOUNTER, &fatefulEncounter);

    SetMonData(mon, MON_DATA_WORLD_RIBBON, &assignRibbon);
    
    if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
    {
        SetMonMoveSlot(mon, MOVE_BINARY_CRUSHER, 0);
        SetMonMoveSlot(mon, MOVE_CLASSIC_ICE_BEAM, 1);
        SetMonMoveSlot(mon, MOVE_CROSS_DIVIDE, 2);
        SetMonMoveSlot(mon, MOVE_ROAR_OF_TIME, 3);
    }
    else
    {
        SetMonMoveSlot(mon, MOVE_NEPTUNE_BREAK, 0);
        SetMonMoveSlot(mon, MOVE_PLASMA_BLADE, 1);
        SetMonMoveSlot(mon, MOVE_CROSS_DIVIDE, 2);
        SetMonMoveSlot(mon, MOVE_SPACIAL_REND, 3);
    }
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

static u8 CheckNegaiboshiEligibility(void)
{
    u8 saveStatus;
    u32 partyCount;

    if (gFlashMemoryPresent != TRUE)
        return NEGAIBOSHI_STATUS_NO_FLASH;

    saveStatus = LoadGameSave(SAVE_NORMAL);
    if (saveStatus == SAVE_STATUS_EMPTY)
        return NEGAIBOSHI_STATUS_NO_SAVE;
    if (saveStatus == SAVE_STATUS_NO_FLASH)
        return NEGAIBOSHI_STATUS_NO_FLASH;
    if (saveStatus != SAVE_STATUS_OK)
        return NEGAIBOSHI_STATUS_CORRUPT_SAVE;

    if (FlagGet(FLAG_UNUSED_0x4A8))
        return NEGAIBOSHI_STATUS_ALREADY_RECEIVED;

    if (!FlagGet(FLAG_SYS_POKEDEX_GET))
        return NEGAIBOSHI_STATUS_PROCEED_GAME;

    partyCount = gPartiesCount[B_TRAINER_PLAYER];
    if (partyCount > PARTY_SIZE)
        return NEGAIBOSHI_STATUS_CORRUPT_SAVE;
    if (partyCount == 0)
        return NEGAIBOSHI_STATUS_PROCEED_GAME;
    if (partyCount >= PARTY_SIZE)
        return NEGAIBOSHI_STATUS_PARTY_FULL;

    return NEGAIBOSHI_STATUS_OK;
}

static u8 DeliverNegaiboshiJirachi(void)
{
    u8 status = CheckNegaiboshiEligibility();
    u32 partyCount;
    enum NationalDexOrder dexNum;
    struct Pokemon *destMon;

    if (status != NEGAIBOSHI_STATUS_OK)
        return status;

    partyCount = gPartiesCount[B_TRAINER_PLAYER];
    destMon = &gParties[B_TRAINER_PLAYER][partyCount];
    CreateNegaiboshiJirachi(destMon);
    gPartiesCount[B_TRAINER_PLAYER] = partyCount + 1;

    if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
        dexNum = SpeciesToNationalPokedexNum(SPECIES_ETC_NEPGEAR_NORMAL);
    else
        dexNum = SpeciesToNationalPokedexNum(SPECIES_ETC_NEPTUNE_NORMAL);

    if (dexNum != NATIONAL_DEX_NONE)
    {
        GetSetPokedexFlag(dexNum, FLAG_SET_SEEN);
        GetSetPokedexFlag(dexNum, FLAG_SET_CAUGHT);
    }

    FlagSet(FLAG_UNUSED_0x4A8);

    gSoftResetDisabled = TRUE;
    HandleSavingData(SAVE_NORMAL);
    gSoftResetDisabled = FALSE;

    if (gDamagedSaveSectors != 0)
    {
        LoadGameSave(SAVE_NORMAL);
        return NEGAIBOSHI_STATUS_SAVE_FAILED;
    }

    LoadJirachiSpriteGfx(destMon);
    return NEGAIBOSHI_STATUS_OK;
}

static const u8 *GetNegaiboshiErrorMessage(u8 status)
{
    switch (status)
    {
    case NEGAIBOSHI_STATUS_NO_FLASH:
        return sText_NegaiboshiNoFlash;
    case NEGAIBOSHI_STATUS_NO_SAVE:
        return sText_NegaiboshiNoSave;
    case NEGAIBOSHI_STATUS_ALREADY_RECEIVED:
        if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
            return sText_NegaiboshiAlreadyReceived_MaleTrainer;
        else
            return sText_NegaiboshiAlreadyReceived_FemaleTrainer;
    case NEGAIBOSHI_STATUS_PROCEED_GAME:
        if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
            return sText_NegaiboshiProceedGame_MaleTrainer;
        else
            return sText_NegaiboshiProceedGame_FemaleTrainer;
    case NEGAIBOSHI_STATUS_PARTY_FULL:
        if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
            return sText_NegaiboshiPartyFull_MaleTrainer;
        else
            return sText_NegaiboshiPartyFull_FemaleTrainer;
    case NEGAIBOSHI_STATUS_SAVE_FAILED:
        return sText_NegaiboshiSaveFailed;
    case NEGAIBOSHI_STATUS_CORRUPT_SAVE:
    default:
        return sText_NegaiboshiCorruptSave;
    }
}

void CB2_InitNegaiboshiJirachi(void)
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

    SetGpuReg(REG_OFFSET_DISPCNT, 0);
    SetGpuReg(REG_OFFSET_BG0HOFS, 0);
    SetGpuReg(REG_OFFSET_BG0VOFS, 0);
    SetGpuReg(REG_OFFSET_BG1HOFS, 0);
    SetGpuReg(REG_OFFSET_BG1VOFS, 0);
    SetGpuReg(REG_OFFSET_WIN0H, 0);
    SetGpuReg(REG_OFFSET_WIN0V, 0);
    SetGpuReg(REG_OFFSET_WININ, 0);
    SetGpuReg(REG_OFFSET_WINOUT, 0);
    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);

    DmaFill32(3, 0, (void *)VRAM, VRAM_SIZE);
    DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
    DmaFill16(3, 0, (void *)PLTT, PLTT_SIZE);

    for (i = 0; i < 128; i++)
    {
        sOamBuffer[i] = (struct OamData){0};
        sOamBuffer[i].affineMode = ST_OAM_AFFINE_ERASE;
    }

    InitBgsFromTemplates(0, sNegaiboshiBgTemplates, ARRAY_COUNT(sNegaiboshiBgTemplates));
    ChangeBgX(0, 0, BG_COORD_SET);
    ChangeBgY(0, 0, BG_COORD_SET);
    ChangeBgX(1, 0, BG_COORD_SET);
    ChangeBgY(1, 0, BG_COORD_SET);
    InitWindows(sNegaiboshiWindowTemplates);
    DeactivateAllTextPrinters();

    DmaCopy32(3, sFrameTilesGfx, (void *)BG_CHAR_ADDR(1), sizeof(sFrameTilesGfx));
    DmaCopy16(3, sFrameTilemap, (void *)BG_SCREEN_ADDR(28), sizeof(sFrameTilemap));
    LoadPalette(sDeliveryBgPal, BG_PLTT_ID(0), sizeof(sDeliveryBgPal));

    FillBgTilemapBufferRect_Palette0(0, 0, 0, 0, DISPLAY_TILE_WIDTH, DISPLAY_TILE_HEIGHT);
    PutWindowTilemap(WIN_NEGAIBOSHI_MSG);
    FillWindowPixelBuffer(WIN_NEGAIBOSHI_MSG, PIXEL_FILL(0));
    CopyWindowToVram(WIN_NEGAIBOSHI_MSG, COPYWIN_FULL);
    DmaCopy32(3, sOamBuffer, (void *)OAM, OAM_SIZE);

    sJirachiAngle = 0;
    sWaitTimer = 0;

    BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, RGB_BLACK);
    UpdatePaletteFade();
    TransferPlttBuffer();

    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON);
    ShowBg(0);
    ShowBg(1);

    EnableInterrupts(INTR_FLAG_VBLANK);
    SetVBlankCallback(Negaiboshi_VBlankCB);
    SetMainCallback2(CB2_NegaiboshiJirachi);
    gMain.state = STATE_WAIT_FADE_IN;
}

static void CB2_NegaiboshiJirachi(void)
{
    switch (gMain.state)
    {
    case STATE_WAIT_FADE_IN:
        if (!gPaletteFade.active)
        {
            m4aSongNumStart(MUS_NEP_OUTSIDE_THE_DIMENSION);
            gMain.state = STATE_CHECK_AND_PROMPT;
        }
        break;
    case STATE_CHECK_AND_PROMPT:
    {
        u8 status = CheckNegaiboshiEligibility();

        if (status == NEGAIBOSHI_STATUS_OK)
        {
            if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
                PrintCenteredMessage(sText_NegaiboshiPrompt_MaleTrainer);
            else
                PrintCenteredMessage(sText_NegaiboshiPrompt_FemaleTrainer);
            gMain.state = STATE_WAIT_CONFIRM;
        }
        else
        {
            PrintCenteredMessage(GetNegaiboshiErrorMessage(status));
            gMain.state = STATE_WAIT_EXIT_ACK;
        }
        break;
    }
    case STATE_WAIT_CONFIRM:
        if (JOY_NEW(A_BUTTON))
        {
            PlaySE(SE_SELECT);
            if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
                PrintCenteredMessage(sText_NegaiboshiReceiving_MaleTrainer);
            else
                PrintCenteredMessage(sText_NegaiboshiReceiving_FemaleTrainer);
            sWaitTimer = NEGAIBOSHI_RECEIVE_FRAMES;
            gMain.state = STATE_RECEIVING_WAIT;
        }
        else if (JOY_NEW(B_BUTTON))
        {
            PlaySE(SE_SELECT);
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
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
            u8 status = DeliverNegaiboshiJirachi();

            if (status == NEGAIBOSHI_STATUS_OK)
            {
                PlayFanfare(MUS_OBTAIN_ITEM);
                if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
                    PrintCenteredMessage(sText_NegaiboshiReceived_MaleTrainer);
                else
                    PrintCenteredMessage(sText_NegaiboshiReceived_FemaleTrainer);
                sJirachiAngle = 0;
                gMain.state = STATE_GROW_JIRACHI;
            }
            else
            {
                PlaySE(SE_BOO);
                PrintCenteredMessage(GetNegaiboshiErrorMessage(status));
                gMain.state = STATE_WAIT_EXIT_ACK;
            }
        }
        break;
    case STATE_GROW_JIRACHI:
        sJirachiAngle += 4;
        if (sJirachiAngle > 0x100)
        {
            UpdateJirachiSpriteAffine(0x100);
            if (gSaveBlock2Ptr->playerGender == TRAINER_GENDER_MALE)
                PrintCenteredMessage(sText_NegaiboshiReceivedDone_MaleTrainer);
            else
                PrintCenteredMessage(sText_NegaiboshiReceivedDone_FemaleTrainer);
            gMain.state = STATE_WAIT_EXIT_ACK;
        }
        else
        {
            UpdateJirachiSpriteAffine(sJirachiAngle);
        }
        break;
    case STATE_WAIT_EXIT_ACK:
        if (JOY_NEW(A_BUTTON | B_BUTTON))
        {
            PlaySE(SE_SELECT);
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
            gMain.state = STATE_FADE_OUT;
        }
        break;
    case STATE_FADE_OUT:
        if (!gPaletteFade.active)
        {
            HideJirachiSprite();
            SetVBlankCallback(NULL);
            StopMapMusic();
            m4aMPlayAllStop();
            FreeAllWindowBuffers();
            SetGpuReg(REG_OFFSET_DISPCNT, 0);
            DmaFill32(3, 0, (void *)VRAM, VRAM_SIZE);
            DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
            SetMainCallback2(CB2_InitTitleScreen);
        }
        break;
    }

    UpdatePaletteFade();
}
