#include "global.h"
#include "bg.h"
#include "decompress.h"
#include "event_data.h"
#include "gpu_regs.h"
#include "menu.h"
#include "palette.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "match_call.h"
#include "field_message_box.h"
#include "text_window.h"
#include "script.h"
#include "field_name_box.h"
#include "constants/flags.h"
#include "constants/rgb.h"

static EWRAM_DATA u8 sFieldMessageBoxMode = 0;
static EWRAM_INIT u8 sBoxBoardSpriteId = SPRITE_NONE;
static EWRAM_INIT u8 sBoxBoardWindowSpriteId = SPRITE_NONE;
static EWRAM_DATA bool8 sMsgBoxRegsSaved = FALSE;
static EWRAM_DATA u16 sSavedBldCnt = 0;
static EWRAM_DATA u16 sSavedBldY = 0;
static EWRAM_DATA u16 sSavedWinIn = 0;
static EWRAM_DATA u16 sSavedWinOut = 0;
static EWRAM_DATA u16 sSavedDispCnt = 0;
EWRAM_DATA u8 gWalkAwayFromSignpostTimer = 0;

static void ExpandStringAndStartDrawFieldMessage(const u8 *, bool32);
static void StartDrawFieldMessage(void);
static void SpriteCb_ClearBox(struct Sprite *sprite);
static void DestroyBoxBoardSprites(void);
static void RestoreDialogueGpuRegs(void);

static const u16 gWhiteMsgBoxPalette[] =
{
    RGB_BLACK,
    RGB_BLACK,
    RGB(26, 26, 25),
    RGB(12, 12, 12),
    RGB(28, 1, 1),
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
    RGB_BLACK,
};

static const u16 gTransMsgBoxPalette[] =
{
    RGB_BLACK,
    RGB(31, 31, 31),
    RGB(111 / 8, 134 / 8, 146 / 8),
};

static const u32 gTextBoradGfx[] = INCGFX_U32("graphics/text_window/text_borad.png", ".4bpp.lz");
static const u16 gTextBoradPal[] = INCGFX_U16("graphics/text_window/text_borad.png", ".gbapal");
static const u32 gTextBorad_WindowGfx[] = INCGFX_U32("graphics/text_window/obj_windows.png", ".4bpp.lz");

static const struct CompressedSpriteSheet gTextBoradSpriteSheet[] =
{
    {
        .data = gTextBoradGfx,
        .size = 64 * 192 / 2,
        .tag = 0x4399
    },
    {
        .data = gTextBorad_WindowGfx,
        .size = 64 * 192 / 2,
        .tag = 0x4398
    },
};

static const struct SpritePalette gTextBoradSpritePalette =
{
    .data = gTextBoradPal,
    .tag = 0x4399
};

static const struct OamData sOamData_Board =
{
    .size = SPRITE_SIZE(64x64),
    .shape = SPRITE_SHAPE(64x64),
    .priority = 0,
};

static const struct OamData sOamData_BoardWindow =
{
    .size = SPRITE_SIZE(64x64),
    .shape = SPRITE_SHAPE(64x64),
    .priority = 0,
    .objMode = ST_OAM_OBJ_WINDOW,
};

static const struct SpriteTemplate gSpriteTemplate_BoxBorad =
{
    .tileTag = 0x4399,
    .paletteTag = 0x4399,
    .oam = &sOamData_Board,
    .anims = gDummySpriteAnimTable,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCb_ClearBox
};

static const struct SpriteTemplate gSpriteTemplate_BoxBoradWindows =
{
    .tileTag = 0x4398,
    .paletteTag = 0x4399,
    .oam = &sOamData_BoardWindow,
    .anims = gDummySpriteAnimTable,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCb_ClearBox
};

static const struct Subsprite sMsgBoard_Subsprites[] =
{
    {
        .x = -64,
        .y = 0,
        .shape = SPRITE_SHAPE(64x64),
        .size = SPRITE_SIZE(64x64),
        .tileOffset = 0,
        .priority = 1
    },
    {
        .x = 0,
        .y = 0,
        .shape = SPRITE_SHAPE(64x64),
        .size = SPRITE_SIZE(64x64),
        .tileOffset = 64,
        .priority = 1
    },
    {
        .x = 64,
        .y = 0,
        .shape = SPRITE_SHAPE(64x64),
        .size = SPRITE_SIZE(64x64),
        .tileOffset = 128,
        .priority = 1
    }
};

static const struct SubspriteTable sMsgBoard_SubspriteTables[] =
{
    {ARRAY_COUNT(sMsgBoard_Subsprites), sMsgBoard_Subsprites}
};

static void SpriteCb_ClearBox(struct Sprite *sprite)
{
}

static void DestroyBoxBoardSprites(void)
{
    if (sBoxBoardSpriteId < MAX_SPRITES
     && gSprites[sBoxBoardSpriteId].inUse
     && gSprites[sBoxBoardSpriteId].callback == SpriteCb_ClearBox)
    {
        DestroySpriteAndFreeResources(&gSprites[sBoxBoardSpriteId]);
    }
    sBoxBoardSpriteId = SPRITE_NONE;

    if (sBoxBoardWindowSpriteId < MAX_SPRITES
     && gSprites[sBoxBoardWindowSpriteId].inUse
     && gSprites[sBoxBoardWindowSpriteId].callback == SpriteCb_ClearBox)
    {
        DestroySpriteAndFreeResources(&gSprites[sBoxBoardWindowSpriteId]);
    }
    sBoxBoardWindowSpriteId = SPRITE_NONE;
}

static void RestoreDialogueGpuRegs(void)
{
    if (sMsgBoxRegsSaved)
    {
        u16 dispCntMask = DISPCNT_OBJWIN_ON | DISPCNT_WIN0_ON | DISPCNT_WIN1_ON;
        SetGpuReg(REG_OFFSET_BLDCNT, sSavedBldCnt);
        SetGpuReg(REG_OFFSET_BLDY, sSavedBldY);
        SetGpuReg(REG_OFFSET_WININ, sSavedWinIn);
        SetGpuReg(REG_OFFSET_WINOUT, sSavedWinOut);
        SetGpuReg(REG_OFFSET_DISPCNT, (GetGpuReg(REG_OFFSET_DISPCNT) & ~dispCntMask) | (sSavedDispCnt & dispCntMask));
        sMsgBoxRegsSaved = FALSE;
    }
}

static void DrawDialogueFrameNoBoard(u8 windowId, bool8 copyToVram)
{
    LoadPalette(gTransMsgBoxPalette, BG_PLTT_ID(15) + 1, 2 * 3);

    if (FlagGet(FLAG_SHOW_BLACK_TEXT))
    {
        DestroyBoxBoardSprites();
        RestoreDialogueGpuRegs();
    }
    else
    {
        bool32 boardAlive = (sBoxBoardSpriteId < MAX_SPRITES
                          && gSprites[sBoxBoardSpriteId].inUse
                          && gSprites[sBoxBoardSpriteId].callback == SpriteCb_ClearBox);

        if (!sMsgBoxRegsSaved)
        {
            sSavedBldCnt = GetGpuReg(REG_OFFSET_BLDCNT);
            sSavedBldY = GetGpuReg(REG_OFFSET_BLDY);
            sSavedWinIn = GetGpuReg(REG_OFFSET_WININ);
            sSavedWinOut = GetGpuReg(REG_OFFSET_WINOUT);
            sSavedDispCnt = GetGpuReg(REG_OFFSET_DISPCNT);
            sMsgBoxRegsSaved = TRUE;
        }

        SetGpuReg(REG_OFFSET_BLDCNT, BLDCNT_TGT1_BG1 | BLDCNT_TGT1_BG2 | BLDCNT_TGT1_BG3 | BLDCNT_TGT1_OBJ | BLDCNT_EFFECT_DARKEN);
        SetGpuRegBits(REG_OFFSET_DISPCNT, DISPCNT_OBJWIN_ON);
        ClearGpuRegBits(REG_OFFSET_DISPCNT, DISPCNT_WIN0_ON | DISPCNT_WIN1_ON);

        SetGpuReg(REG_OFFSET_BLDY, 5);
        SetGpuReg(REG_OFFSET_WININ, WININ_WIN0_ALL);
        SetGpuReg(REG_OFFSET_WINOUT, WINOUT_WIN01_BG_ALL | WINOUT_WIN01_OBJ | WINOUT_WINOBJ_ALL);

        if (!boardAlive)
        {
            DestroyBoxBoardSprites();
            LoadCompressedSpriteSheet(&gTextBoradSpriteSheet[0]);
            LoadCompressedSpriteSheet(&gTextBoradSpriteSheet[1]);
            LoadSpritePalette(&gTextBoradSpritePalette);
            sBoxBoardSpriteId = CreateSprite(&gSpriteTemplate_BoxBorad, 64, 114, 0);
            SetSubspriteTables(&gSprites[sBoxBoardSpriteId], sMsgBoard_SubspriteTables);
            sBoxBoardWindowSpriteId = CreateSprite(&gSpriteTemplate_BoxBoradWindows, 64, 114, 0);
            SetSubspriteTables(&gSprites[sBoxBoardWindowSpriteId], sMsgBoard_SubspriteTables);
        }
    }
    FillWindowPixelBuffer(windowId, PIXEL_FILL(0));
    PutWindowTilemap(windowId);
    if (copyToVram == TRUE)
        CopyWindowToVram(windowId, COPYWIN_FULL);
}

void InitFieldMessageBox(void)
{
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_HIDDEN;
    sBoxBoardSpriteId = SPRITE_NONE;
    sBoxBoardWindowSpriteId = SPRITE_NONE;
    sMsgBoxRegsSaved = FALSE;
    gTextFlags.canABSpeedUpPrint = FALSE;
    gTextFlags.useAlternateDownArrow = FALSE;
    gTextFlags.autoScroll = FALSE;
    gTextFlags.forceMidTextSpeed = FALSE;
}

#define tState data[0]

static void Task_DrawFieldMessage(u8 taskId)
{
    struct Task *task = &gTasks[taskId];

    switch (task->tState)
    {
    case 0:
        if (gMsgIsSignPost)
            LoadSignPostWindowFrameGfx();
        else
            LoadMessageBoxAndBorderGfx();
        task->tState++;
        break;
    case 1:
    {
        u32 nameboxWinId = GetNameboxWindowId();
        if (FlagGet(FLAG_SHOW_BLACK_TEXT))
        {
            LoadPalette(gWhiteMsgBoxPalette, BG_PLTT_ID(15), sizeof(gWhiteMsgBoxPalette));
        }
        DrawDialogueFrameNoBoard(0, TRUE);
        if (nameboxWinId != WINDOW_NONE && !FlagGet(FLAG_SHOW_BLACK_TEXT))
            DrawNamebox(nameboxWinId, NAME_BOX_BASE_TILE_NUM - NAME_BOX_BASE_TILES_TOTAL, TRUE);
        task->tState++;
        break;
    }
    case 2:
        if (RunTextPrintersAndIsPrinter0Active() != TRUE)
        {
            sFieldMessageBoxMode = FIELD_MESSAGE_BOX_HIDDEN;
            DestroyTask(taskId);
        }
    }
}

#undef tState

static void CreateTask_DrawFieldMessage(void)
{
    CreateTask(Task_DrawFieldMessage, 0x50);
}

static void DestroyTask_DrawFieldMessage(void)
{
    u8 taskId = FindTaskIdByFunc(Task_DrawFieldMessage);
    if (taskId != TASK_NONE)
        DestroyTask(taskId);
}

bool8 ShowFieldMessage(const u8 *str)
{
    if (sFieldMessageBoxMode != FIELD_MESSAGE_BOX_HIDDEN)
        return FALSE;
    ExpandStringAndStartDrawFieldMessage(str, TRUE);
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_NORMAL;
    return TRUE;
}

static void Task_HidePokenavMessageWhenDone(u8 taskId)
{
    if (!IsMatchCallTaskActive())
    {
        sFieldMessageBoxMode = FIELD_MESSAGE_BOX_HIDDEN;
        DestroyTask(taskId);
    }
}

bool8 ShowPokenavFieldMessage(const u8 *str)
{
    if (sFieldMessageBoxMode != FIELD_MESSAGE_BOX_HIDDEN)
        return FALSE;
    StringExpandPlaceholders(gStringVar4, str);
    CreateTask(Task_HidePokenavMessageWhenDone, 0);
    StartMatchCallFromScript(str);
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_NORMAL;
    return TRUE;
}

bool8 ShowFieldAutoScrollMessage(const u8 *str)
{
    if (sFieldMessageBoxMode != FIELD_MESSAGE_BOX_HIDDEN)
        return FALSE;
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_AUTO_SCROLL;
    ExpandStringAndStartDrawFieldMessage(str, FALSE);
    return TRUE;
}

static bool8 UNUSED ForceShowFieldAutoScrollMessage(const u8 *str)
{
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_AUTO_SCROLL;
    ExpandStringAndStartDrawFieldMessage(str, TRUE);
    return TRUE;
}

// Same as ShowFieldMessage, but instead of accepting a
// string arg it just prints whats already in gStringVar4
bool8 ShowFieldMessageFromBuffer(void)
{
    if (sFieldMessageBoxMode != FIELD_MESSAGE_BOX_HIDDEN)
        return FALSE;
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_NORMAL;
    StartDrawFieldMessage();
    return TRUE;
}

static void ExpandStringAndStartDrawFieldMessage(const u8 *str, bool32 allowSkippingDelayWithButtonPress)
{
    StringExpandPlaceholders(gStringVar4, str);
    TrySpawnNamebox(gStringVar4, NAME_BOX_BASE_TILE_NUM);
    AddTextPrinterForMessage_3(allowSkippingDelayWithButtonPress);
    CreateTask_DrawFieldMessage();
}

static void StartDrawFieldMessage(void)
{
    AddTextPrinterForMessage_3(TRUE);
    CreateTask_DrawFieldMessage();
}

void HideFieldMessageBox(void)
{
    DestroyTask_DrawFieldMessage();
    ClearDialogWindowAndFrame(0, TRUE);
    DestroyNamebox();
    DestroyBoxBoardSprites();
    RestoreDialogueGpuRegs();
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_HIDDEN;
}

u8 GetFieldMessageBoxMode(void)
{
    return sFieldMessageBoxMode;
}

bool8 IsFieldMessageBoxHidden(void)
{
    if (sFieldMessageBoxMode == FIELD_MESSAGE_BOX_HIDDEN)
        return TRUE;
    return FALSE;
}

static void UNUSED ReplaceFieldMessageWithFrame(void)
{
    DestroyTask_DrawFieldMessage();
    DrawStdWindowFrame(0, TRUE);
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_HIDDEN;
}

void StopFieldMessage(void)
{
    DestroyTask_DrawFieldMessage();
    sFieldMessageBoxMode = FIELD_MESSAGE_BOX_HIDDEN;
}
