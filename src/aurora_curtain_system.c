#include "global.h"
#include "agb_flash.h"
#include "aurora_curtain_system.h"
#include "bg.h"
#include "event_data.h"
#include "gba/flash_internal.h"
#include "gpu_regs.h"
#include "load_save.h"
#include "m4a.h"
#include "main.h"
#include "main_menu.h"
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
#include "strings.h"
#include "task.h"
#include "text.h"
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
#include "graphics.h"

#define MENU_VISIBLE_ROWS      4
#define AURORA_CURTAIN_FONT    FONT_SMALL
#define AURORA_CURTAIN_LINE_H  12

// SlideSaveIcon runs at the same horizontal/rotation speed as client_mgba.gba
// (2062 frames / 10 laps -> ~206 frames per lap), shortened to 2 laps (~6.8s)
// since there is no GameCube video playing alongside it.
#define SLIDE_SAVE_ICON_LAPS   2
#define SLIDE_SAVE_ICON_FRAMES 412

#define WISHMKR_OT_ID  20043
#define JIRACHI_LEVEL  5

enum
{
    WIN_MAIN,
    WIN_BOTTOM,
};

enum
{
    AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI, // externalEventFlags.receivedGCNJirachi
    AURORA_CURTAIN_EVENT_PLACEHOLDER_1,   // externalEventFlags.unknownFlag3
    AURORA_CURTAIN_EVENT_PLACEHOLDER_2,   // externalEventFlags.unknownFlag4
    AURORA_CURTAIN_EVENT_PLACEHOLDER_3,   // externalEventFlags.unknownFlag5
    AURORA_CURTAIN_EVENT_PLACEHOLDER_4,   // externalEventFlags.unknownFlag6
    AURORA_CURTAIN_EVENT_PLACEHOLDER_5,   // externalEventFlags.unknownFlag7
    AURORA_CURTAIN_EVENT_PLACEHOLDER_6,   // externalEventFlags.unknownFlag8
    AURORA_CURTAIN_EVENT_PLACEHOLDER_7,   // externalEventFlags.unknownFlag9
    AURORA_CURTAIN_EVENT_PLACEHOLDER_8,   // externalEventFlags.unknownFlag10
    AURORA_CURTAIN_EVENT_PLACEHOLDER_9,   // externalEventFlags.unknownFlag11
    AURORA_CURTAIN_EVENT_PLACEHOLDER_10,  // externalEventFlags.unknownFlag12
    AURORA_CURTAIN_EVENT_PLACEHOLDER_11,  // externalEventFlags.unknownFlag13
    AURORA_CURTAIN_EVENT_PLACEHOLDER_12,  // externalEventFlags.unknownFlag14
    AURORA_CURTAIN_EVENT_PLACEHOLDER_13,  // externalEventFlags.unknownFlag15
    AURORA_CURTAIN_EVENT_PLACEHOLDER_14,  // externalEventFlags.unknownFlag16
    AURORA_CURTAIN_EVENT_PLACEHOLDER_15,  // externalEventFlags.unknownFlag17
    AURORA_CURTAIN_EVENT_PLACEHOLDER_16,  // externalEventFlags.unknownFlag18
    AURORA_CURTAIN_EVENT_PLACEHOLDER_17,  // externalEventFlags.unknownFlag19
    AURORA_CURTAIN_EVENT_PLACEHOLDER_18,  // externalEventFlags.unknownFlag20
    AURORA_CURTAIN_EVENT_COUNT,
};

struct AuroraCurtainEventSpec
{
    const u8 *menuName;              // Label shown in the selector
    const u8 *monDisplayName;        // Name shown in delivery messages
    u16 enableFlag;                  // Flag required for this event to appear in the list (0 = always)
    const u32 *frontSpriteGfx;       // 64x64 4bpp front sprite (0x800 bytes)
    const u16 *frontSpritePal;       // 16-color palette (0x20 bytes)
    enum Species species;
    u8 level;
    const u8 *otName;
    u32 otId;
    u8 otGender;
    u8 metLocation;
    u8 metGame;
    u8 pokeball;
    u8 language;
    enum Item heldItem;              // Ignored when useWishmkrRng is TRUE (uses Ganlon/Salac Berry)
    enum Move moves[MAX_MON_MOVES];  // All MOVE_NONE = use species default level-up moveset
    bool8 useWishmkrRng;             // TRUE: 5-call Bonus Disc LCG seeded by SaveBlock2 checksum
    bool8 isShiny;                   // Used when useWishmkrRng is FALSE
    u8 fixedIv;                      // USE_RANDOM_IVS for random IVs, or 0..31 for fixed IVs
    bool8 coolRibbon;     // Stores the highest contest rank achieved in the Cool category.
    bool8 beautyRibbon;   // Stores the highest contest rank achieved in the Beauty category.
    bool8 cuteRibbon;     // Stores the highest contest rank achieved in the Cute category.
    bool8 smartRibbon;    // Stores the highest contest rank achieved in the Smart category.
    bool8 toughRibbon;    // Stores the highest contest rank achieved in the Tough category.
    bool8 championRibbon; // Given when defeating the Champion. Because both RSE and FRLG use it, later generations don't specify from which region it comes from.
    bool8 winningRibbon;  // Given at the Battle Tower's Level 50 challenge by winning a set of seven battles that extends the current streak to 56 or more.
    bool8 victoryRibbon;  // Given at the Battle Tower's Level 100 challenge by winning a set of seven battles that extends the current streak to 56 or more.
    bool8 artistRibbon;   // Given at the Contest Hall by winning a Master Rank contest with at least 800 points, and agreeing to have the Pokémon's portrait placed in the museum after being offered.
    bool8 effortRibbon;   // Given at Slateport's market to Pokémon with maximum EVs.
    bool8 marineRibbon;   // Never distributed.
    bool8 landRibbon;     // Never distributed.
    bool8 skyRibbon;      // Never distributed.
    bool8 countryRibbon;  // Distributed during Pokémon Festa '04 and '05 to tournament winners.
    bool8 nationalRibbon; // Given to purified Shadow Pokémon in Colosseum/XD.
    bool8 earthRibbon;    // Given to teams that have beaten Mt. Battle's 100-battle challenge in Colosseum/XD.
    bool8 worldRibbon;    // Distributed during Pokémon Festa '04 and '05 to tournament winners.
    bool8 isShadow;
    u8 cool;
    u8 beauty;
    u8 cute;
    u8 smart;
    u8 tough;
    u8 sheen;
};

enum
{
    DELIVERY_SUCCESS = 1,
    DELIVERY_ERROR_NO_SAVE_DATA_UNUSED,
    DELIVERY_ERROR_SAVE_CORRUPTED,
    DELIVERY_ERROR_NOT_POKEMON_CARTRIDGE,
    DELIVERY_ERROR_NO_SAVE_DATA,
    DELIVERY_ERROR_SAVE_FAILED,
    DELIVERY_ERROR_PROCEED_GAME,
    DELIVERY_ERROR_PARTY_FULL,
    DELIVERY_ERROR_NO_FLASH,
    DELIVERY_ERROR_ALREADY_DELIVERED,
    DELIVERY_ERROR_UNSUPPORTED_VERSION,
};

enum
{
    STATE_WAIT_FADE_IN,
    STATE_SELECT_EVENT,
    STATE_TRY_DELIVER,
    STATE_SLIDE_SAVE_ICON,
    STATE_ANIMATE_MON,
    STATE_WAIT_RESULT_ACK,
    STATE_FADE_OUT_TO_MENU,
};

static EWRAM_DATA ALIGNED(4) struct OamData sOamBuffer[128] = {0};
static EWRAM_DATA u32 sAuroraCurtainRng = 0;
static EWRAM_DATA u16 sFirstSectorChecksum = 0;
static EWRAM_DATA u16 sAnimFrame = 0;
static EWRAM_DATA u8 sSaveIconAngle = 0;
static EWRAM_DATA u8 sSelectedEvent = 0;
static EWRAM_DATA u8 sMenuScroll = 0;
static EWRAM_DATA u8 sAvailableEvents[AURORA_CURTAIN_EVENT_COUNT] = {0};
static EWRAM_DATA u8 sAvailableEventCount = 0;
static EWRAM_DATA u8 sDeliveringEventId = 0;
static EWRAM_DATA s32 sDeliveryResult = 0;

static const struct BgTemplate sBgTemplates[] =
{
    {
        .bg = 0,
        .charBaseIndex = 0,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0
    },
    {
        .bg = 1,
        .charBaseIndex = 2,
        .mapBaseIndex = 28,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 1,
        .baseTile = 0
    }
};

static const struct WindowTemplate sWindowTemplates[] =
{
    [WIN_MAIN] = {
        .bg = 0,
        .tilemapLeft = 1,
        .tilemapTop = 2,
        .width = 27,
        .height = 7,
        .paletteNum = 15,
        .baseBlock = 1
    },
    [WIN_BOTTOM] = {
        .bg = 0,
        .tilemapLeft = 1,
        .tilemapTop = 17,
        .width = 28,
        .height = 3,
        .paletteNum = 15,
        .baseBlock = 190
    },
    DUMMY_WIN_TEMPLATE
};

static const u8 sTextColor_Normal[3] = { TEXT_COLOR_TRANSPARENT, TEXT_COLOR_WHITE, TEXT_COLOR_LIGHT_GRAY };
static const u8 sTextColor_Done[3]   = { TEXT_COLOR_TRANSPARENT, TEXT_COLOR_GREEN, TEXT_COLOR_LIGHT_GREEN };

static const u32 sBgTiles[] = INCGFX_U32("graphics/aurora_curtain_system/bg_tiles.png", ".4bpp");
static const u16 sBgPalettes[] = INCGFX_U16("graphics/aurora_curtain_system/bg_palettes.pal", ".gbapal");
static const u16 ALIGNED(4) sBgTilemap[] = INCBIN_U16("graphics/aurora_curtain_system/bg_tilemap.bin");
static const u32 sSaveIconSpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/save_icon.png", ".4bpp");
static const u16 sSaveIconSpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/save_icon.pal", ".gbapal");

static const u32 sJirachiSpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/jirachi_front.png", ".4bpp");
static const u16 sJirachiSpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/jirachi_front.pal", ".gbapal");

static const u32 sEvent01SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_01_front.png", ".4bpp");
static const u16 sEvent01SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_01_front.pal", ".gbapal");
static const u32 sEvent02SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_02_front.png", ".4bpp");
static const u16 sEvent02SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_02_front.pal", ".gbapal");
static const u32 sEvent03SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_03_front.png", ".4bpp");
static const u16 sEvent03SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_03_front.pal", ".gbapal");
static const u32 sEvent04SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_04_front.png", ".4bpp");
static const u16 sEvent04SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_04_front.pal", ".gbapal");
static const u32 sEvent05SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_05_front.png", ".4bpp");
static const u16 sEvent05SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_05_front.pal", ".gbapal");
static const u32 sEvent06SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_06_front.png", ".4bpp");
static const u16 sEvent06SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_06_front.pal", ".gbapal");
static const u32 sEvent07SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_07_front.png", ".4bpp");
static const u16 sEvent07SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_07_front.pal", ".gbapal");
static const u32 sEvent08SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_08_front.png", ".4bpp");
static const u16 sEvent08SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_08_front.pal", ".gbapal");
static const u32 sEvent09SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_09_front.png", ".4bpp");
static const u16 sEvent09SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_09_front.pal", ".gbapal");
static const u32 sEvent10SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_10_front.png", ".4bpp");
static const u16 sEvent10SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_10_front.pal", ".gbapal");
static const u32 sEvent11SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_11_front.png", ".4bpp");
static const u16 sEvent11SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_11_front.pal", ".gbapal");
static const u32 sEvent12SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_12_front.png", ".4bpp");
static const u16 sEvent12SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_12_front.pal", ".gbapal");
static const u32 sEvent13SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_13_front.png", ".4bpp");
static const u16 sEvent13SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_13_front.pal", ".gbapal");
static const u32 sEvent14SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_14_front.png", ".4bpp");
static const u16 sEvent14SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_14_front.pal", ".gbapal");
static const u32 sEvent15SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_15_front.png", ".4bpp");
static const u16 sEvent15SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_15_front.pal", ".gbapal");
static const u32 sEvent16SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_16_front.png", ".4bpp");
static const u16 sEvent16SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_16_front.pal", ".gbapal");
static const u32 sEvent17SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_17_front.png", ".4bpp");
static const u16 sEvent17SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_17_front.pal", ".gbapal");
static const u32 sEvent18SpriteGfx[] = INCGFX_U32("graphics/aurora_curtain_system/event_18_front.png", ".4bpp");
static const u16 sEvent18SpritePal[] = INCGFX_U16("graphics/aurora_curtain_system/event_18_front.pal", ".gbapal");

static const u8 sWishmkrOtName[] = _("WISHMKR");
static const u8 sPlaceholderOtName[] = _("EVENT");

#define PLACEHOLDER_EVENT_SPEC(numStr, nameStr, flag, gfx, pal) \
{                                                               \
    .menuName = COMPOUND_STRING("EVENT POKéMON " numStr),       \
    .monDisplayName = COMPOUND_STRING(nameStr),                 \
    .enableFlag = flag,                                         \
    .frontSpriteGfx = gfx,                                      \
    .frontSpritePal = pal,                                      \
    .species = SPECIES_JIRACHI,                                 \
    .level = 5,                                                 \
    .otName = sPlaceholderOtName,                               \
    .otId = 20043,                                              \
    .otGender = TRAINER_GENDER_MALE,                            \
    .metLocation = METLOC_FATEFUL_ENCOUNTER,                    \
    .metGame = VERSION_EMERALD,                                 \
    .pokeball = BALL_POKE,                                      \
    .language = LANGUAGE_ENGLISH,                               \
    .heldItem = ITEM_NONE,                                      \
    .moves = { MOVE_NONE, MOVE_NONE, MOVE_NONE, MOVE_NONE },    \
    .useWishmkrRng = FALSE,                                     \
    .isShiny = FALSE,                                           \
    .fixedIv = USE_RANDOM_IVS,                                  \
}

static const struct AuroraCurtainEventSpec sAuroraCurtainEvents[AURORA_CURTAIN_EVENT_COUNT] =
{
    [AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI] = {
        .menuName = COMPOUND_STRING("Broken Line of Forsaken Rites"),
        .monDisplayName = COMPOUND_STRING("Sanae"),
        .enableFlag = FLAG_SYS_GAME_CLEAR,
        .frontSpriteGfx = sJirachiSpriteGfx,
        .frontSpritePal = sJirachiSpritePal,
        .species = SPECIES_TH_SANAE_BROKEN_RITE,
        .level = 120,
        .otName = gText_Aichiya,
        .otId = 92538244,
        .otGender = TRAINER_GENDER_MALE,
        .metLocation = 254,
        .metGame = VERSION_IDENTIFIER_SPECIAL_GIFT,
        .pokeball = BALL_CHERISH,
        .language = LANGUAGE_ENGLISH,
        .heldItem = ITEM_LIFE_ORB,
        .moves = { MOVE_EX_SHADOW_STORM, MOVE_DEFECTIVE_MIRACLE, MOVE_GRIMOIRE_CALL, MOVE_MORNING_SUN },
        .useWishmkrRng = FALSE,
        .isShiny = TRUE,
        .fixedIv = MAX_PER_STAT_IVS,
        .coolRibbon = TRUE,
        .beautyRibbon = TRUE,
        .cuteRibbon = TRUE,
        .smartRibbon = TRUE,
        .toughRibbon = TRUE,
        .championRibbon = TRUE,
        .winningRibbon = TRUE,
        .victoryRibbon = TRUE,
        .artistRibbon = TRUE,
        .effortRibbon = TRUE,
        .marineRibbon = TRUE,
        .landRibbon = TRUE,
        .skyRibbon = TRUE,
        .countryRibbon = TRUE,
        .nationalRibbon = TRUE,
        .earthRibbon = TRUE,
        .worldRibbon = TRUE,
        .isShadow = TRUE,
        .cool = 255,
        .beauty = 255,
        .cute = 255,
        .smart = 255,
        .tough = 255,
        .sheen = 255,
    },
    // 18 placeholder event Pokemon mapped to externalEventFlags.unknownFlag3..unknownFlag20
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_1]  = PLACEHOLDER_EVENT_SPEC("01", "EVENT 1",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_01_ENABLED, sEvent01SpriteGfx, sEvent01SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_2]  = PLACEHOLDER_EVENT_SPEC("02", "EVENT 2",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_02_ENABLED, sEvent02SpriteGfx, sEvent02SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_3]  = PLACEHOLDER_EVENT_SPEC("03", "EVENT 3",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_03_ENABLED, sEvent03SpriteGfx, sEvent03SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_4]  = PLACEHOLDER_EVENT_SPEC("04", "EVENT 4",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_04_ENABLED, sEvent04SpriteGfx, sEvent04SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_5]  = PLACEHOLDER_EVENT_SPEC("05", "EVENT 5",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_05_ENABLED, sEvent05SpriteGfx, sEvent05SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_6]  = PLACEHOLDER_EVENT_SPEC("06", "EVENT 6",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_06_ENABLED, sEvent06SpriteGfx, sEvent06SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_7]  = PLACEHOLDER_EVENT_SPEC("07", "EVENT 7",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_07_ENABLED, sEvent07SpriteGfx, sEvent07SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_8]  = PLACEHOLDER_EVENT_SPEC("08", "EVENT 8",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_08_ENABLED, sEvent08SpriteGfx, sEvent08SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_9]  = PLACEHOLDER_EVENT_SPEC("09", "EVENT 9",  FLAG_GIVEWAY_EVENT_PLACEHOLDER_09_ENABLED, sEvent09SpriteGfx, sEvent09SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_10] = PLACEHOLDER_EVENT_SPEC("10", "EVENT 10", FLAG_GIVEWAY_EVENT_PLACEHOLDER_10_ENABLED, sEvent10SpriteGfx, sEvent10SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_11] = PLACEHOLDER_EVENT_SPEC("11", "EVENT 11", FLAG_GIVEWAY_EVENT_PLACEHOLDER_11_ENABLED, sEvent11SpriteGfx, sEvent11SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_12] = PLACEHOLDER_EVENT_SPEC("12", "EVENT 12", FLAG_GIVEWAY_EVENT_PLACEHOLDER_12_ENABLED, sEvent12SpriteGfx, sEvent12SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_13] = PLACEHOLDER_EVENT_SPEC("13", "EVENT 13", FLAG_GIVEWAY_EVENT_PLACEHOLDER_13_ENABLED, sEvent13SpriteGfx, sEvent13SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_14] = PLACEHOLDER_EVENT_SPEC("14", "EVENT 14", FLAG_GIVEWAY_EVENT_PLACEHOLDER_14_ENABLED, sEvent14SpriteGfx, sEvent14SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_15] = PLACEHOLDER_EVENT_SPEC("15", "EVENT 15", FLAG_GIVEWAY_EVENT_PLACEHOLDER_15_ENABLED, sEvent15SpriteGfx, sEvent15SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_16] = PLACEHOLDER_EVENT_SPEC("16", "EVENT 16", FLAG_GIVEWAY_EVENT_PLACEHOLDER_16_ENABLED, sEvent16SpriteGfx, sEvent16SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_17] = PLACEHOLDER_EVENT_SPEC("17", "EVENT 17", FLAG_GIVEWAY_EVENT_PLACEHOLDER_17_ENABLED, sEvent17SpriteGfx, sEvent17SpritePal),
    [AURORA_CURTAIN_EVENT_PLACEHOLDER_18] = PLACEHOLDER_EVENT_SPEC("18", "EVENT 18", FLAG_GIVEWAY_EVENT_PLACEHOLDER_18_ENABLED, sEvent18SpriteGfx, sEvent18SpritePal),
};

static const u8 sText_SelectEventHeader[] = _("AURORA CURTAIN SYSTEM");
static const u8 sText_CursorArrow[]       = _("{RIGHT_ARROW}");
static const u8 sText_Done[]              = _("Delivered!");
static const u8 sText_NoEventsAvailable[] = _("No connection available.");
static const u8 sText_SelectControls[]    = _("A: SELECT   B: BACK");
static const u8 sText_BackControl[]       = _("B: BACK");

static const u8 sText_ConnectCable[] = _(
    "The system is trying to communicate\n"
    "with someone in another world.\n"
    "Please do not turn off the power\n"
    "Game Boy Advance system.");

static const u8 sText_ReceivedJirachi[] = _(
    "You got a special D{STAR}Frag!\n"
    "Please take good care of the D{STAR}Frag.\n"
    "Please turn off the power of your\n"
    "Game Boy Advance system.");

static const u8 sText_ReceivedPrefix[] = _("You got ");
static const u8 sText_ReceivedSuffix[] = _(
    "!\n"
    "Please take good care of it.\n"
    "Please turn off the power of your\n"
    "Game Boy Advance system.");

static const u8 sText_NotPokemonCartridge[] = _(
    "Error: Unable to transfer a special D{STAR}Frag\n"
    "to a Pokémon Ruby or Sapphire\n"
    "Game Pak that is not a\n"
    "North American version.");

static const u8 sText_ErrorNoSaveData[] = _(
    "Error:\n"
    "There is no save file.");

static const u8 sText_ErrorProceedGame[] = _(
    "Notification:\n"
    "You don't have a NC{EMOJI_IRRITATED}PDA.\n"
    "You cannot receive a special D{STAR}Frag right now.");

static const u8 sText_ErrorProceedGameGeneric[] = _(
    "Notification:\n"
    "You don't have a NC{EMOJI_IRRITATED}PDA.\n"
    "You cannot receive this gift right now.");

static const u8 sText_Error6Pokemon[] = _(
    "Notification:\n"
    "Your party is full.\n"
    "Please make a room in your party.");

static const u8 sText_ErrorDestroyedFlashData[] = _(
    "Error:\n"
    "The save file is corrupted.");

static const u8 sText_FailedToSave[] = _("Error: Save failure.");

static const u8 sText_JirachiAlreadyDelivered[] = _(
    "Notification:\n"
    "You already have been given a special D{STAR}Frag\n"
    "as a gift. You can only receive one\n"
    "a special D{STAR}Frag per Game Pak.");

static const u8 sText_AlreadyReceivedPrefix[] = _(
    "Notification:\n"
    "You already received ");
static const u8 sText_AlreadyReceivedSuffix[] = _(
    "\nas a gift. You can only receive\n"
    "once from the same person from another world.");

static const u8 sText_UnsupportedVersion[] = _(
    "Notification:\n"
    "This version is not compatible.");

static void CB2_AuroraCurtainSystem(void);

static void VBlankCB(void)
{
    DmaCopy32(3, sOamBuffer, (void *)OAM, OAM_SIZE);
    TransferPlttBuffer();
}

static void ClearWindow(u8 windowId)
{
    FillWindowPixelBuffer(windowId, PIXEL_FILL(0));
    CopyWindowToVram(windowId, COPYWIN_GFX);
}

static void PrintCenteredLines(u8 windowId, u8 fontId, const u8 *str, u8 lineHeight)
{
    u8 lineBuf[64];
    u32 numLines = 1;
    const u8 *p;
    u32 winWidthPx = GetWindowAttribute(windowId, WINDOW_WIDTH) * 8;
    u32 winHeightPx = GetWindowAttribute(windowId, WINDOW_HEIGHT) * 8;
    s32 totalHeight;
    s32 y;

    FillWindowPixelBuffer(windowId, PIXEL_FILL(0));

    for (p = str; *p != EOS; p++)
    {
        if (*p == CHAR_NEWLINE)
            numLines++;
    }

    totalHeight = numLines * lineHeight;
    y = ((s32)winHeightPx - totalHeight) / 2;
    if (y < 0)
        y = 0;

    p = str;
    while (TRUE)
    {
        u32 len = 0;
        s32 strWidth, x;

        while (*p != EOS && *p != CHAR_NEWLINE && len < sizeof(lineBuf) - 1)
            lineBuf[len++] = *p++;
        lineBuf[len] = EOS;

        strWidth = GetStringWidth(fontId, lineBuf, 0);
        x = ((s32)winWidthPx - strWidth) / 2;
        if (x < 0)
            x = 0;

        AddTextPrinterParameterized4(windowId, fontId, x, y, 0, 0, sTextColor_Normal, TEXT_SKIP_DRAW, lineBuf);
        y += lineHeight;

        if (*p == CHAR_NEWLINE)
            p++;
        else
            break;
    }

    CopyWindowToVram(windowId, COPYWIN_GFX);
}

static bool8 IsAuroraCurtainEventReceived(u8 eventId)
{
    const struct ExternalEventFlags *flags = &gSaveBlock1Ptr->externalEventFlags;

    switch (eventId)
    {
    case AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI: return flags->receivedGCNJirachi != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_1:   return flags->unknownFlag3 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_2:   return flags->unknownFlag4 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_3:   return flags->unknownFlag5 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_4:   return flags->unknownFlag6 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_5:   return flags->unknownFlag7 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_6:   return flags->unknownFlag8 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_7:   return flags->unknownFlag9 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_8:   return flags->unknownFlag10 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_9:   return flags->unknownFlag11 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_10:  return flags->unknownFlag12 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_11:  return flags->unknownFlag13 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_12:  return flags->unknownFlag14 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_13:  return flags->unknownFlag15 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_14:  return flags->unknownFlag16 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_15:  return flags->unknownFlag17 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_16:  return flags->unknownFlag18 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_17:  return flags->unknownFlag19 != 0;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_18:  return flags->unknownFlag20 != 0;
    default:                                   return TRUE;
    }
}

static void SetAuroraCurtainEventReceived(u8 eventId)
{
    struct ExternalEventFlags *flags = &gSaveBlock1Ptr->externalEventFlags;

    switch (eventId)
    {
    case AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI: flags->receivedGCNJirachi = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_1:   flags->unknownFlag3 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_2:   flags->unknownFlag4 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_3:   flags->unknownFlag5 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_4:   flags->unknownFlag6 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_5:   flags->unknownFlag7 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_6:   flags->unknownFlag8 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_7:   flags->unknownFlag9 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_8:   flags->unknownFlag10 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_9:   flags->unknownFlag11 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_10:  flags->unknownFlag12 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_11:  flags->unknownFlag13 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_12:  flags->unknownFlag14 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_13:  flags->unknownFlag15 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_14:  flags->unknownFlag16 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_15:  flags->unknownFlag17 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_16:  flags->unknownFlag18 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_17:  flags->unknownFlag19 = TRUE; break;
    case AURORA_CURTAIN_EVENT_PLACEHOLDER_18:  flags->unknownFlag20 = TRUE; break;
    }
}

static void BuildAvailableEventsList(void)
{
    u32 i;

    sAvailableEventCount = 0;
    for (i = 0; i < AURORA_CURTAIN_EVENT_COUNT; i++)
    {
        u16 flag = sAuroraCurtainEvents[i].enableFlag;

        if (flag == 0 || FlagGet(flag))
            sAvailableEvents[sAvailableEventCount++] = i;
    }

    if (sAvailableEventCount == 0)
    {
        sSelectedEvent = 0;
        sMenuScroll = 0;
        return;
    }

    if (sSelectedEvent >= sAvailableEventCount)
        sSelectedEvent = sAvailableEventCount - 1;
    if (sMenuScroll > sSelectedEvent)
        sMenuScroll = sSelectedEvent;
    if (sAvailableEventCount <= MENU_VISIBLE_ROWS)
        sMenuScroll = 0;
    else if (sMenuScroll > sAvailableEventCount - MENU_VISIBLE_ROWS)
        sMenuScroll = sAvailableEventCount - MENU_VISIBLE_ROWS;
}

static void DrawEventSelectionMenu(void)
{
    s32 i;
    u8 counterBuf[16];
    u8 *p;
    u32 winWidthPx = GetWindowAttribute(WIN_MAIN, WINDOW_WIDTH) * 8;
    s32 counterX;
    s32 doneX;

    FillWindowPixelBuffer(WIN_MAIN, PIXEL_FILL(0));

    if (sAvailableEventCount == 0)
    {
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_NoEventsAvailable, AURORA_CURTAIN_LINE_H);
        PrintCenteredLines(WIN_BOTTOM, AURORA_CURTAIN_FONT, sText_BackControl, AURORA_CURTAIN_LINE_H);
        return;
    }

    p = ConvertIntToDecimalStringN(counterBuf, sSelectedEvent + 1, STR_CONV_MODE_LEADING_ZEROS, 2);
    *p++ = CHAR_SLASH;
    ConvertIntToDecimalStringN(p, sAvailableEventCount, STR_CONV_MODE_LEADING_ZEROS, 2);

    AddTextPrinterParameterized4(WIN_MAIN, AURORA_CURTAIN_FONT, 4, 0, 0, 0, sTextColor_Normal, TEXT_SKIP_DRAW, sText_SelectEventHeader);
    counterX = (s32)winWidthPx - 4 - GetStringWidth(AURORA_CURTAIN_FONT, counterBuf, 0);
    AddTextPrinterParameterized4(WIN_MAIN, AURORA_CURTAIN_FONT, counterX, 0, 0, 0, sTextColor_Normal, TEXT_SKIP_DRAW, counterBuf);

    doneX = (s32)winWidthPx - 4 - GetStringWidth(AURORA_CURTAIN_FONT, sText_Done, 0);

    for (i = 0; i < MENU_VISIBLE_ROWS; i++)
    {
        u32 listIdx = sMenuScroll + i;
        u8 rowY = 12 + i * 11;
        u8 eventId;

        if (listIdx >= sAvailableEventCount)
            break;

        eventId = sAvailableEvents[listIdx];
        if (listIdx == sSelectedEvent)
            AddTextPrinterParameterized4(WIN_MAIN, AURORA_CURTAIN_FONT, 2, rowY, 0, 0, sTextColor_Normal, TEXT_SKIP_DRAW, sText_CursorArrow);
        AddTextPrinterParameterized4(WIN_MAIN, AURORA_CURTAIN_FONT, 12, rowY, 0, 0, sTextColor_Normal, TEXT_SKIP_DRAW, sAuroraCurtainEvents[eventId].menuName);
        if (IsAuroraCurtainEventReceived(eventId))
            AddTextPrinterParameterized4(WIN_MAIN, AURORA_CURTAIN_FONT, doneX, rowY, 0, 0, sTextColor_Done, TEXT_SKIP_DRAW, sText_Done);
    }

    CopyWindowToVram(WIN_MAIN, COPYWIN_GFX);
    PrintCenteredLines(WIN_BOTTOM, AURORA_CURTAIN_FONT, sText_SelectControls, AURORA_CURTAIN_LINE_H);
}

static void PrintReceivedMessage(u8 eventId)
{
    u8 buf[200];

    if (eventId == AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI)
    {
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_ReceivedJirachi, AURORA_CURTAIN_LINE_H);
        return;
    }

    StringCopy(buf, sText_ReceivedPrefix);
    StringAppend(buf, sAuroraCurtainEvents[eventId].monDisplayName);
    StringAppend(buf, sText_ReceivedSuffix);
    PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, buf, AURORA_CURTAIN_LINE_H);
}

static void PrintErrorMessage(s32 error, u8 eventId)
{
    u8 buf[160];

    switch (error)
    {
    case DELIVERY_ERROR_NOT_POKEMON_CARTRIDGE:
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_NotPokemonCartridge, AURORA_CURTAIN_LINE_H);
        break;
    case DELIVERY_ERROR_NO_SAVE_DATA:
    case DELIVERY_ERROR_NO_SAVE_DATA_UNUSED:
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_ErrorNoSaveData, AURORA_CURTAIN_LINE_H);
        break;
    case DELIVERY_ERROR_SAVE_FAILED:
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_FailedToSave, AURORA_CURTAIN_LINE_H);
        break;
    case DELIVERY_ERROR_PROCEED_GAME:
        if (eventId == AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI)
            PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_ErrorProceedGame, AURORA_CURTAIN_LINE_H);
        else
            PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_ErrorProceedGameGeneric, AURORA_CURTAIN_LINE_H);
        break;
    case DELIVERY_ERROR_PARTY_FULL:
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_Error6Pokemon, AURORA_CURTAIN_LINE_H);
        break;
    case DELIVERY_ERROR_SAVE_CORRUPTED:
    case DELIVERY_ERROR_NO_FLASH:
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_ErrorDestroyedFlashData, AURORA_CURTAIN_LINE_H);
        break;
    case DELIVERY_ERROR_ALREADY_DELIVERED:
        if (eventId == AURORA_CURTAIN_EVENT_WISHMKR_JIRACHI)
        {
            PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_JirachiAlreadyDelivered, AURORA_CURTAIN_LINE_H);
        }
        else
        {
            StringCopy(buf, sText_AlreadyReceivedPrefix);
            StringAppend(buf, sAuroraCurtainEvents[eventId].monDisplayName);
            StringAppend(buf, sText_AlreadyReceivedSuffix);
            PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, buf, AURORA_CURTAIN_LINE_H);
        }
        break;
    case DELIVERY_ERROR_UNSUPPORTED_VERSION:
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_UnsupportedVersion, AURORA_CURTAIN_LINE_H);
        break;
    }
}

static s32 SaveStatusToDeliveryError(u8 status)
{
    switch (status)
    {
    case SAVE_STATUS_EMPTY:
        return DELIVERY_ERROR_NO_SAVE_DATA;
    case SAVE_STATUS_NO_FLASH:
        return DELIVERY_ERROR_NO_FLASH;
    case SAVE_STATUS_CORRUPT:
    case SAVE_STATUS_ERROR:
    default:
        return DELIVERY_ERROR_SAVE_CORRUPTED;
    }
}

static s16 AuroraCurtain_Q_8_8_inv(s16 y)
{
    s32 x = 0x10000;

    if (y < 0)
        x = x / y;
    else
        x = -(x / -y);
    return (s16)x;
}

static void SetEventMonSpriteScale(s32 scale)
{
    s16 size = (s16)(scale * 4 + 1);
    s16 inv = AuroraCurtain_Q_8_8_inv(size);

    sOamBuffer[0].affineParam = (u16)inv;
    sOamBuffer[1].affineParam = 0;
    sOamBuffer[2].affineParam = 0;
    sOamBuffer[3].affineParam = (u16)inv;
}

static void SetEventMonSpritePos(s32 step, s32 size)
{
    s32 x = step * 3;
    s32 y = (80 - x) * (x - 80) / 120 + 120;

    sOamBuffer[0].x = (u32)(x - size / 2) & 0x1FF;
    sOamBuffer[0].y = (u32)(y - size / 2) & 0xFF;
}

static void LoadEventMonSpriteGfx(u8 eventId)
{
    const struct AuroraCurtainEventSpec *spec = &sAuroraCurtainEvents[eventId];

    DmaCopy32(3, spec->frontSpriteGfx, (void *)OBJ_VRAM0, 0x800);
    LoadPalette(spec->frontSpritePal, OBJ_PLTT_ID(0), PLTT_SIZE_4BPP);
}

static void ShowEventMonSprite(void)
{
    sOamBuffer[0].size = ST_OAM_SIZE_3;
    sOamBuffer[0].shape = ST_OAM_SQUARE;
    sOamBuffer[0].x = 88;
    sOamBuffer[0].y = 48;
    sOamBuffer[0].tileNum = 0;
    sOamBuffer[0].paletteNum = 0;
    sOamBuffer[0].priority = 0;
    sOamBuffer[0].affineMode = ST_OAM_AFFINE_NORMAL;
    sOamBuffer[0].matrixNum = 0;
    SetEventMonSpriteScale(1);
}

static void HideEventMonSprite(void)
{
    sOamBuffer[0].affineMode = ST_OAM_AFFINE_ERASE;
}

static void UpdateSaveIcon(s32 xStep, s32 angleStep)
{
    s16 cosVal = gSineTable[sSaveIconAngle + 64];
    s16 sinVal = gSineTable[sSaveIconAngle];

    sOamBuffer[1].x = (sOamBuffer[1].x + xStep) & 0x1FF;
    sSaveIconAngle += angleStep;
    sOamBuffer[4].affineParam = (u16)cosVal;
    sOamBuffer[5].affineParam = (u16)sinVal;
    sOamBuffer[6].affineParam = (u16)(-sinVal);
    sOamBuffer[7].affineParam = (u16)cosVal;
}

static void InitSaveIcon(void)
{
    sSaveIconAngle = 0;
    sOamBuffer[1].size = ST_OAM_SIZE_2;
    sOamBuffer[1].shape = ST_OAM_SQUARE;
    sOamBuffer[1].x = (u32)(-32) & 0x1FF;
    sOamBuffer[1].y = 100;
    sOamBuffer[1].tileNum = 64;
    sOamBuffer[1].paletteNum = 1;
    sOamBuffer[1].priority = 0;
    sOamBuffer[1].affineMode = ST_OAM_AFFINE_NORMAL;
    sOamBuffer[1].matrixNum = 1;
    sOamBuffer[4].affineParam = 0x100;
    sOamBuffer[5].affineParam = 0;
    sOamBuffer[6].affineParam = 0;
    sOamBuffer[7].affineParam = 0x100;
}

static void HideSaveIcon(void)
{
    sOamBuffer[1].affineMode = ST_OAM_AFFINE_ERASE;
}

static void AuroraCurtainSeedRng(u16 seed)
{
    sAuroraCurtainRng = seed;
}

static u16 AuroraCurtainRandom(void)
{
    sAuroraCurtainRng = 1103515245 * sAuroraCurtainRng + 24691;
    return (u16)(sAuroraCurtainRng >> 16);
}

static u16 CalculateSaveBlockChecksum(const void *data, u16 size)
{
    u16 i;
    u32 checksum = 0;
    const u32 *words = data;

    for (i = 0; i < (size / 4); i++)
        checksum += words[i];

    return (u16)((checksum >> 16) + checksum);
}

static u16 ReadFirstSectorChecksum(void)
{
    u16 i;
    u16 slotOffset = NUM_SECTORS_PER_SLOT * (gSaveCounter % NUM_SAVE_SLOTS);

    for (i = 0; i < NUM_SECTORS_PER_SLOT; i++)
    {
        ReadFlash(i + slotOffset, 0, gSaveDataBuffer.data, SECTOR_SIZE);
        if (gSaveDataBuffer.signature == SECTOR_SIGNATURE
         && gSaveDataBuffer.id == SECTOR_ID_SAVEBLOCK2)
            return gSaveDataBuffer.checksum;
    }

    return CalculateSaveBlockChecksum(gSaveBlock2Ptr, sizeof(struct SaveBlock2));
}

static void CreateEventMon(struct Pokemon *mon, const struct AuroraCurtainEventSpec *spec, u16 seed)
{
    u32 personality;
    u16 ivWord1 = 0;
    u16 ivWord2 = 0;
    u16 heldItem = spec->heldItem;
    u8 otGender = spec->otGender;
    u8 metLocation = spec->metLocation;
    u8 metLevel = spec->level;
    u8 metGame = spec->metGame;
    u8 pokeball = spec->pokeball;
    u8 language = spec->language;
    bool8 hasCustomMoves = FALSE;
    u32 i;
    u8 coolAssign = spec->cool;
    u8 beautyAssign = spec->beauty;
    u8 cuteAssign = spec->cute;
    u8 smartAssign = spec->smart;
    u8 toughAssign = spec->tough;
    u8 sheenAssign = spec->sheen;

    // Preserve overworld weather and gift-mon flags/vars so CreateMon
    // cannot mutate unrelated player save data from the main menu.
    u8 savedWeather = gSaveBlock1Ptr->weather;
    bool8 savedForceShiny = FlagGet(FLAG_FORCE_SHINY);
    bool8 savedShadowFlag = FlagGet(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    u16 savedGiftMetLoc = VarGet(VAR_GIFTMON_METLOC_SETTING);
    u16 savedGiftOt = VarGet(VAR_GIFTMON_OT_SETTING);
    u16 savedGiftVersion = VarGet(VAR_GIFTMON_VERSION_SETTING);

    if (spec->useWishmkrRng)
    {
        // Exact Wishmaker Jirachi RNG sequence seeded from SaveBlock2's checksum:
        // 1-2: PID (high, low), 3-4: IVs, 5: Ganlon/Salac Berry.
        u32 pidHi, pidLo;

        AuroraCurtainSeedRng(seed);
        pidHi = AuroraCurtainRandom();
        pidLo = AuroraCurtainRandom();
        personality = (pidHi << 16) | pidLo;
        ivWord1 = AuroraCurtainRandom();
        ivWord2 = AuroraCurtainRandom();
        if (((s32)AuroraCurtainRandom() / 3) & 1)
            heldItem = ITEM_GANLON_BERRY;
        else
            heldItem = ITEM_SALAC_BERRY;
    }
    else
    {
        personality = Random32();
        if (spec->isShiny)
        {
            u32 low = personality & 0xFFFF;
            u32 high = (spec->otId >> 16) ^ (spec->otId & 0xFFFF) ^ low;
            personality = (high << 16) | low;
        }
    }

    gSaveBlock1Ptr->weather = WEATHER_NONE;
    FlagClear(FLAG_FORCE_SHINY);
    FlagClear(FLAG_ENABLE_SHADOW_FLAG_WHEN_CATCHING);
    VarSet(VAR_GIFTMON_METLOC_SETTING, 0);
    VarSet(VAR_GIFTMON_OT_SETTING, 0);
    VarSet(VAR_GIFTMON_VERSION_SETTING, 0);

    CreateMon(mon, spec->species, spec->level, personality, OTID_STRUCT_PRESET(spec->otId));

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

    if (spec->useWishmkrRng)
    {
        u8 iv;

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
    }
    else
    {
        SetBoxMonIVs(&mon->box, spec->fixedIv);
    }

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        if (spec->moves[i] != MOVE_NONE)
        {
            hasCustomMoves = TRUE;
            break;
        }
    }
    if (hasCustomMoves)
    {
        for (i = 0; i < MAX_MON_MOVES; i++)
            SetMonMoveSlot(mon, spec->moves[i], i);
    }

    if (spec->otName != NULL)
        SetMonData(mon, MON_DATA_OT_NAME, spec->otName);
    SetMonData(mon, MON_DATA_OT_GENDER, &otGender);
    SetMonData(mon, MON_DATA_LANGUAGE, &language);
    SetMonData(mon, MON_DATA_MET_LOCATION, &metLocation);
    SetMonData(mon, MON_DATA_MET_LEVEL, &metLevel);
    SetMonData(mon, MON_DATA_MET_GAME, &metGame);
    SetMonData(mon, MON_DATA_POKEBALL, &pokeball);
    SetMonData(mon, MON_DATA_HELD_ITEM, &heldItem);

    SetMonData(mon, MON_DATA_COOL, &coolAssign);
    SetMonData(mon, MON_DATA_BEAUTY, &beautyAssign);
    SetMonData(mon, MON_DATA_CUTE, &cuteAssign);
    SetMonData(mon, MON_DATA_SMART, &smartAssign);
    SetMonData(mon, MON_DATA_TOUGH, &toughAssign);
    SetMonData(mon, MON_DATA_SHEEN, &sheenAssign);

    u8 assignContestRibbon = 4;
    u8 assignRibbon = TRUE;
    u8 assignShadow = TRUE;
    if (spec->coolRibbon)
        SetMonData(mon, MON_DATA_COOL_RIBBON, &assignContestRibbon);
    if (spec->beautyRibbon)
        SetMonData(mon, MON_DATA_BEAUTY_RIBBON, &assignContestRibbon);
    if (spec->cuteRibbon)
        SetMonData(mon, MON_DATA_CUTE_RIBBON, &assignContestRibbon);
    if (spec->smartRibbon)
        SetMonData(mon, MON_DATA_SMART_RIBBON, &assignContestRibbon);
    if (spec->toughRibbon)
        SetMonData(mon, MON_DATA_TOUGH_RIBBON, &assignContestRibbon);
    if (spec->championRibbon)
        SetMonData(mon, MON_DATA_CHAMPION_RIBBON, &assignRibbon);
    if (spec->winningRibbon)
        SetMonData(mon, MON_DATA_WINNING_RIBBON, &assignRibbon);
    if (spec->victoryRibbon)
        SetMonData(mon, MON_DATA_VICTORY_RIBBON, &assignRibbon);
    if (spec->artistRibbon)
        SetMonData(mon, MON_DATA_ARTIST_RIBBON, &assignRibbon);
    if (spec->effortRibbon)
        SetMonData(mon, MON_DATA_EFFORT_RIBBON, &assignRibbon);
    if (spec->marineRibbon)
        SetMonData(mon, MON_DATA_MARINE_RIBBON, &assignRibbon);
    if (spec->landRibbon)
        SetMonData(mon, MON_DATA_LAND_RIBBON, &assignRibbon);
    if (spec->skyRibbon)
        SetMonData(mon, MON_DATA_SKY_RIBBON, &assignRibbon);
    if (spec->countryRibbon)
        SetMonData(mon, MON_DATA_COUNTRY_RIBBON, &assignRibbon);
    if (spec->nationalRibbon)
        SetMonData(mon, MON_DATA_NATIONAL_RIBBON, &assignRibbon);
    if (spec->earthRibbon)
        SetMonData(mon, MON_DATA_EARTH_RIBBON, &assignRibbon);
    if (spec->worldRibbon)
        SetMonData(mon, MON_DATA_WORLD_RIBBON, &assignRibbon);
    if (spec->isShadow)
        SetMonData(mon, MON_DATA_IS_SHADOW, &assignShadow);

    gSaveBlock1Ptr->giftRibbons[0] = 58;
    gSaveBlock1Ptr->giftRibbons[1] = 59;
    gSaveBlock1Ptr->giftRibbons[2] = 60;
    gSaveBlock1Ptr->giftRibbons[3] = 61;
    gSaveBlock1Ptr->giftRibbons[4] = 62;
    gSaveBlock1Ptr->giftRibbons[5] = 63;
    gSaveBlock1Ptr->giftRibbons[6] = 64;
    VarSet(VAR_GIFTMON1_IDENTIFIER, 254);
    
    CalculateMonStats(mon);
}

static s32 TryGiveEventMon(u8 eventId)
{
    u8 saveStatus;
    u32 partyCount;
    enum NationalDexOrder dexNum;
    const struct AuroraCurtainEventSpec *spec = &sAuroraCurtainEvents[eventId];
    struct Pokemon *destMon;

    if (gFlashMemoryPresent != TRUE)
        return DELIVERY_ERROR_NO_FLASH;

    saveStatus = LoadGameSave(SAVE_NORMAL);
    if (saveStatus != SAVE_STATUS_OK)
        return SaveStatusToDeliveryError(saveStatus);

    sFirstSectorChecksum = ReadFirstSectorChecksum();

    if (IsAuroraCurtainEventReceived(eventId))
        return DELIVERY_ERROR_ALREADY_DELIVERED;

    if (!FlagGet(FLAG_SYS_POKEDEX_GET))
        return DELIVERY_ERROR_PROCEED_GAME;

    partyCount = gPartiesCount[B_TRAINER_PLAYER];
    if (partyCount > PARTY_SIZE)
        return DELIVERY_ERROR_SAVE_CORRUPTED;
    if (partyCount == 0)
        return DELIVERY_ERROR_PROCEED_GAME;
    if (partyCount >= PARTY_SIZE)
        return DELIVERY_ERROR_PARTY_FULL;

    destMon = &gParties[B_TRAINER_PLAYER][partyCount];
    CreateEventMon(destMon, spec, sFirstSectorChecksum);
    gPartiesCount[B_TRAINER_PLAYER] = partyCount + 1;

    dexNum = SpeciesToNationalPokedexNum(spec->species);
    if (dexNum != NATIONAL_DEX_NONE)
    {
        GetSetPokedexFlag(dexNum, FLAG_SET_SEEN);
        GetSetPokedexFlag(dexNum, FLAG_SET_CAUGHT);
    }

    SetAuroraCurtainEventReceived(eventId);

    gSoftResetDisabled = TRUE;
    HandleSavingData(SAVE_NORMAL);
    gSoftResetDisabled = FALSE;

    if (gDamagedSaveSectors != 0)
    {
        LoadGameSave(SAVE_NORMAL);
        return DELIVERY_ERROR_SAVE_FAILED;
    }

    LoadEventMonSpriteGfx(eventId);
    return DELIVERY_SUCCESS;
}

static void HandleSelectionInput(void)
{
    bool8 changed = FALSE;

    if (JOY_NEW(B_BUTTON))
    {
        PlaySE(SE_SELECT);
        BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
        gMain.state = STATE_FADE_OUT_TO_MENU;
        return;
    }

    if (sAvailableEventCount == 0)
        return;

    if (JOY_NEW(DPAD_UP))
    {
        if (sAvailableEventCount > 1)
        {
            if (sSelectedEvent == 0)
            {
                sSelectedEvent = sAvailableEventCount - 1;
                sMenuScroll = (sAvailableEventCount > MENU_VISIBLE_ROWS)
                    ? (sAvailableEventCount - MENU_VISIBLE_ROWS)
                    : 0;
            }
            else
            {
                sSelectedEvent--;
                if (sSelectedEvent < sMenuScroll)
                    sMenuScroll = sSelectedEvent;
            }
            changed = TRUE;
        }
    }
    else if (JOY_NEW(DPAD_DOWN))
    {
        if (sAvailableEventCount > 1)
        {
            if (sSelectedEvent >= sAvailableEventCount - 1)
            {
                sSelectedEvent = 0;
                sMenuScroll = 0;
            }
            else
            {
                sSelectedEvent++;
                if (sSelectedEvent >= sMenuScroll + MENU_VISIBLE_ROWS)
                    sMenuScroll = sSelectedEvent - MENU_VISIBLE_ROWS + 1;
            }
            changed = TRUE;
        }
    }
    else if (JOY_NEW(DPAD_LEFT))
    {
        if (sSelectedEvent > 0)
        {
            if (sSelectedEvent >= MENU_VISIBLE_ROWS)
                sSelectedEvent -= MENU_VISIBLE_ROWS;
            else
                sSelectedEvent = 0;
            if (sSelectedEvent < sMenuScroll)
                sMenuScroll = sSelectedEvent;
            changed = TRUE;
        }
    }
    else if (JOY_NEW(DPAD_RIGHT))
    {
        if (sSelectedEvent < sAvailableEventCount - 1)
        {
            if (sSelectedEvent + MENU_VISIBLE_ROWS < sAvailableEventCount)
                sSelectedEvent += MENU_VISIBLE_ROWS;
            else
                sSelectedEvent = sAvailableEventCount - 1;
            if (sSelectedEvent >= sMenuScroll + MENU_VISIBLE_ROWS)
                sMenuScroll = sSelectedEvent - MENU_VISIBLE_ROWS + 1;
            changed = TRUE;
        }
    }
    else if (JOY_NEW(A_BUTTON))
    {
        PlaySE(SE_SELECT);
        sDeliveringEventId = sAvailableEvents[sSelectedEvent];
        ClearWindow(WIN_BOTTOM);
        PrintCenteredLines(WIN_MAIN, AURORA_CURTAIN_FONT, sText_ConnectCable, AURORA_CURTAIN_LINE_H);
        InitSaveIcon();
        gMain.state = STATE_TRY_DELIVER;
        return;
    }

    if (changed)
    {
        PlaySE(SE_SELECT);
        DrawEventSelectionMenu();
    }
}

void CB2_InitAuroraCurtainSystem(void)
{
    s32 i;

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

    for (i = 0; i < 128; i++)
    {
        sOamBuffer[i] = (struct OamData){0};
        sOamBuffer[i].affineMode = ST_OAM_AFFINE_ERASE;
    }

    InitBgsFromTemplates(0, sBgTemplates, ARRAY_COUNT(sBgTemplates));
    ChangeBgX(0, 0, BG_COORD_SET);
    ChangeBgY(0, 0, BG_COORD_SET);
    ChangeBgX(1, 0, BG_COORD_SET);
    ChangeBgY(1, 0, BG_COORD_SET);
    InitWindows(sWindowTemplates);
    DeactivateAllTextPrinters();

    DmaCopy32(3, sBgTiles, (void *)BG_CHAR_ADDR(2), 0x1000);
    DmaCopy32(3, sBgTilemap, (void *)BG_SCREEN_ADDR(28), 32 * 20 * sizeof(u16));
    DmaCopy32(3, sJirachiSpriteGfx, (void *)OBJ_VRAM0, 0x800);
    DmaCopy32(3, sSaveIconSpriteGfx, (void *)(OBJ_VRAM0 + 0x800), 0x200);

    LoadPalette(sBgPalettes, BG_PLTT_ID(0), BG_PLTT_SIZE);
    Menu_LoadStdPalAt(BG_PLTT_ID(15));
    LoadPalette(sBgPalettes, OBJ_PLTT_ID(0), OBJ_PLTT_SIZE);
    LoadPalette(sJirachiSpritePal, OBJ_PLTT_ID(0), PLTT_SIZE_4BPP);
    LoadPalette(sSaveIconSpritePal, OBJ_PLTT_ID(1), PLTT_SIZE_4BPP);

    sAnimFrame = 0;
    sDeliveryResult = 0;
    sSelectedEvent = 0;
    sMenuScroll = 0;
    sDeliveringEventId = 0;

    FillBgTilemapBufferRect_Palette0(0, 0, 0, 0, DISPLAY_TILE_WIDTH, DISPLAY_TILE_HEIGHT);
    PutWindowTilemap(WIN_MAIN);
    PutWindowTilemap(WIN_BOTTOM);
    BuildAvailableEventsList();
    DrawEventSelectionMenu();
    CopyWindowToVram(WIN_MAIN, COPYWIN_FULL);
    CopyWindowToVram(WIN_BOTTOM, COPYWIN_FULL);
    DmaCopy32(3, sOamBuffer, (void *)OAM, OAM_SIZE);

    BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, RGB_BLACK);
    UpdatePaletteFade();
    TransferPlttBuffer();

    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_OBJ_ON);
    ShowBg(0);
    ShowBg(1);

    SetVBlankCallback(VBlankCB);
    SetMainCallback2(CB2_AuroraCurtainSystem);
}

static void CB2_AuroraCurtainSystem(void)
{
    switch (gMain.state)
    {
    case STATE_WAIT_FADE_IN:
        if (!gPaletteFade.active)
        {
            m4aSongNumStart(MUS_BW_ENTRALINK);
            gMain.state = STATE_SELECT_EVENT;
        }
        break;
    case STATE_SELECT_EVENT:
        HandleSelectionInput();
        break;
    case STATE_TRY_DELIVER:
        sDeliveryResult = TryGiveEventMon(sDeliveringEventId);

        if (sDeliveryResult == DELIVERY_SUCCESS)
        {
            InitSaveIcon();
            sAnimFrame = 0;
            gMain.state = STATE_SLIDE_SAVE_ICON;
        }
        else
        {
            HideSaveIcon();
            PrintErrorMessage(sDeliveryResult, sDeliveringEventId);
            gMain.state = STATE_WAIT_RESULT_ACK;
        }
        break;
    case STATE_SLIDE_SAVE_ICON:
        if (sAnimFrame < SLIDE_SAVE_ICON_FRAMES)
        {
            s32 pos;

            UpdateSaveIcon(0, 0);
            pos = (SLIDE_SAVE_ICON_LAPS * 300 * sAnimFrame / SLIDE_SAVE_ICON_FRAMES) % 300;
            sOamBuffer[1].x = (u32)(pos - 32) & 0x1FF;
            sSaveIconAngle = (u8)((pos << 8) / 300);
            sAnimFrame++;
        }
        else
        {
            HideSaveIcon();
            ShowEventMonSprite();
            sAnimFrame = 1;
            gMain.state = STATE_ANIMATE_MON;
        }
        break;
    case STATE_ANIMATE_MON:
        if (sAnimFrame < 40)
        {
            SetEventMonSpriteScale((sAnimFrame << 6) / 40 + 1);
            SetEventMonSpritePos(sAnimFrame, 64);
            sAnimFrame++;
        }
        else
        {
            sOamBuffer[0].affineMode = ST_OAM_AFFINE_OFF;
            PrintReceivedMessage(sDeliveringEventId);
            gMain.state = STATE_WAIT_RESULT_ACK;
        }
        break;
    case STATE_WAIT_RESULT_ACK:
        if (JOY_NEW(A_BUTTON | B_BUTTON))
        {
            PlaySE(SE_SELECT);
            HideEventMonSprite();
            HideSaveIcon();
            BuildAvailableEventsList();
            DrawEventSelectionMenu();
            gMain.state = STATE_SELECT_EVENT;
        }
        break;
    case STATE_FADE_OUT_TO_MENU:
        if (!gPaletteFade.active)
        {
            FreeAllWindowBuffers();
            SetMainCallback2(CB2_InitMainMenu);
        }
        break;
    }

    UpdatePaletteFade();
}
