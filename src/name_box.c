#include "global.h"
#include "palette.h"
#include "string_util.h"
#include "international_string_util.h"
#include "window.h"
#include "decompress.h"
#include "task.h"
#include "text.h"
#include "name_box.h"

#define NAMEBOX_TAG 0x2722

//  Usage:
//  namebox <text>  ->  displays the namebox with the given text
//  hidenamebox     ->  hides the namebox

static void LoadNameboxWindow(const struct WindowTemplate *window);
static void LoadNameboxTilemap(void);
static void CreateTask_DisplayNamebox(void);
static void Task_DisplayNamebox(u8 taskId);
static void LoadNameboxSprite(s8 x, s8 y);
static void AddTextPrinterForName(void);
static void ClearNameboxTiles(void);

static EWRAM_DATA u8 sNameboxWindowId = 0;
static EWRAM_INIT u8 sNameboxGfxId = MAX_SPRITES;

static const u32 sNamebox_Gfx[] = INCGFX_U32("graphics/text_window/name_box.png", ".4bpp.lz");
static const u16 sNamebox_Pal[] = INCGFX_U16("graphics/text_window/name_box.png", ".gbapal");

static const struct OamData sOam_Namebox =
{
    .x = 0,
    .y = 0,
    .affineMode = ST_OAM_AFFINE_OFF,
    .objMode = ST_OAM_OBJ_NORMAL,
    .bpp = ST_OAM_4BPP,
    .shape = SPRITE_SHAPE(64x32),
    .size = SPRITE_SIZE(64x32),
    .tileNum = 0,
    .priority = 1,
    .paletteNum = 0,
};

static const struct CompressedSpriteSheet sSpriteSheet_Namebox = {
    .data = sNamebox_Gfx,
    .size = 1024,
    .tag = NAMEBOX_TAG,
};

static const union AnimCmd sSpriteAnim_Namebox[] = {
    ANIMCMD_FRAME(0, 0),
    ANIMCMD_END
};

static const union AnimCmd *const sSpriteAnimTable_Namebox[] = {
    sSpriteAnim_Namebox,
};

static const struct SpriteTemplate sSpriteTemplate_Namebox = {
    .tileTag = NAMEBOX_TAG,
    .paletteTag = NAMEBOX_TAG,
    .oam = &sOam_Namebox,
    .anims = sSpriteAnimTable_Namebox,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCallbackDummy
};

static const struct SpritePalette sSpritePalette_Namebox = {
    .data = sNamebox_Pal,
    .tag = NAMEBOX_TAG,
};

static const struct WindowTemplate sNamebox_WindowTemplate =
{
    .bg = 0,
    .tilemapLeft = 1,
    .tilemapTop = 12,
    .width = 6,
    .height = 3,                // required to be at least two
    .paletteNum = 15,
    .baseBlock = 0x180          // placed before the msgbox tiles
};

void ShowHiganbanaNamebox(const u8 *str)
{
    if (IsHiganbanaNameboxDisplayed())
        ClearHiganbanaNamebox();

    LoadNameboxWindow(&sNamebox_WindowTemplate);
    StringExpandPlaceholders(gStringVar3, str);
    AddTextPrinterForName();
    CreateTask_DisplayNamebox();
}

bool8 IsHiganbanaNameboxDisplayed(void)
{
    if (sNameboxWindowId == 0)
        return FALSE;
    return TRUE;
}

void ClearHiganbanaNamebox(void)
{
    if (FuncIsActiveTask(Task_DisplayNamebox))
        DestroyTask(FindTaskIdByFunc(Task_DisplayNamebox));

    ClearNameboxTiles();
    RemoveWindow(sNameboxWindowId);
    sNameboxWindowId = 0;
    if (sNameboxGfxId != MAX_SPRITES)
    {
        DestroySpriteAndFreeResources(&gSprites[sNameboxGfxId]);
        sNameboxGfxId = MAX_SPRITES;
    }
}

#define tTimer data[0]

static void CreateTask_DisplayNamebox(void)
{
    u8 taskId = CreateTask(Task_DisplayNamebox, 0x50);
    gTasks[taskId].tTimer = 0x1;
}

static void Task_DisplayNamebox(u8 taskId)
{
    if (gTasks[taskId].tTimer)
    {
        gTasks[taskId].tTimer--;
    }
    else
    {
        LoadNameboxTilemap();
        LoadNameboxSprite(32, 104);
        DestroyTask(taskId);
    }
}

#undef tTimer

static void LoadNameboxWindow(const struct WindowTemplate *window)
{
    sNameboxWindowId = AddWindow(window);
    CopyWindowToVram(sNameboxWindowId, COPYWIN_FULL);
}

static void LoadNameboxTilemap(void)
{
    PutWindowTilemap(sNameboxWindowId);
}

static void LoadNameboxSprite(s8 x, s8 y)
{
    u8 spriteId;

    LoadCompressedSpriteSheet(&sSpriteSheet_Namebox);
    LoadSpritePalette(&sSpritePalette_Namebox);
    spriteId = CreateSprite(&sSpriteTemplate_Namebox, x, y, 0);
    if (spriteId == MAX_SPRITES)
        return;
    sNameboxGfxId = spriteId;
}

static void AddTextPrinterForName(void)
{
    struct TextPrinterTemplate printer = {0};
    u8 fontId = FONT_NORMAL;

    if (GetStringWidth(FONT_NORMAL, gStringVar3, 0) > 44)
        fontId = FONT_NARROW;

    printer.currentChar = gStringVar3;
    printer.windowId = sNameboxWindowId;
    printer.fontId = fontId;
    printer.x = GetStringCenterAlignXOffset(fontId, gStringVar3, 48);
    printer.y = 8;
    printer.currentX = printer.x;
    printer.currentY = printer.y;
    printer.color.foreground = GetFontAttribute(fontId, FONTATTR_COLOR_FOREGROUND);
    printer.color.background = TEXT_COLOR_TRANSPARENT;
    printer.color.shadow = GetFontAttribute(fontId, FONTATTR_COLOR_SHADOW);
    printer.letterSpacing = 0;
    printer.lineSpacing = 0;

    AddTextPrinter(&printer, TEXT_SKIP_DRAW, NULL);
}

static void ClearNameboxTiles(void)
{
    ClearWindowTilemap(sNameboxWindowId);
    FillWindowPixelBuffer(sNameboxWindowId, PIXEL_FILL(0));
    CopyWindowToVram(sNameboxWindowId, COPYWIN_FULL);
}
