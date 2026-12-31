#include "global.h"
#include "frontier_util.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "bg.h"
#include "berry.h"
#include "clock.h"
#include "coins.h"
#include "contest.h"
#include "contest_util.h"
#include "contest_painting.h"
#include "data.h"
#include "decompress.h"
#include "decoration.h"
#include "decoration_inventory.h"
#include "event_data.h"
#include "field_door.h"
#include "field_effect.h"
#include "field_move.h"
#include "event_object_lock.h"
#include "event_object_movement.h"
#include "event_scripts.h"
#include "evolution_scene.h"
#include "fake_rtc.h"
#include "field_message_box.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "field_specials.h"
#include "field_tasks.h"
#include "field_weather.h"
#include "fieldmap.h"
#include "follower_npc.h"
#include "gpu_regs.h"
#include "item.h"
#include "lilycove_lady.h"
#include "main.h"
#include "map_preview_screen.h"
#include "menu.h"
#include "money.h"
#include "move.h"
#include "move_relearner.h"
#include "mystery_event_script.h"
#include "name_box.h"
#include "palette.h"
#include "party_menu.h"
#include "pokedex.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "overworld.h"
#include "rotating_tile_puzzle.h"
#include "rtc.h"
#include "safari_zone.h"
#include "scanline_effect.h"
#include "script.h"
#include "script_menu.h"
#include "script_movement.h"
#include "script_pokemon_util.h"
#include "shop.h"
#include "slot_machine.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "text.h"
#include "text_window.h"
#include "trainer_pokemon_sprites.h"
#include "trainer_see.h"
#include "tv.h"
#include "window.h"
#include "list_menu.h"
#include "malloc.h"
#include "bxpy.h"
#include "battle.h"
#include "constants/comparison_operators.h"
#include "constants/event_objects.h"
#include "constants/map_types.h"
#include "constants/party_menu.h"

typedef u16 (*SpecialFunc)(void);
typedef void (*NativeFunc)(struct ScriptContext *ctx);

EWRAM_DATA const u8 *gRamScriptRetAddr = NULL;
static EWRAM_DATA u32 sAddressOffset = 0; // For relative addressing in vgoto etc., used by saved scripts (e.g. Mystery Event)
static EWRAM_DATA u16 sPauseCounter = 0;
static EWRAM_DATA u16 sMovingNpcId = 0;
static EWRAM_DATA u16 sMovingNpcMapGroup = 0;
static EWRAM_DATA u16 sMovingNpcMapNum = 0;
static EWRAM_DATA u16 sFieldEffectScriptId = 0;

static u8 sBrailleWindowId;
static bool8 sIsScriptedWildDouble;

extern const SpecialFunc gSpecials[];
extern const u8 *gStdScripts[];
extern const u8 *gStdScripts_End[];

static void CloseBrailleWindow(void);
static void DynamicMultichoiceSortList(struct ListMenuItem *items, u32 count);

static const u8 sScriptConditionTable[COMPARISON_OPERATORS_COUNT][3] =
{
//                              <  =  >
    [LESS_THAN] =              {1, 0, 0},
    [EQUAL] =                  {0, 1, 0},
    [GREATER_THAN] =           {0, 0, 1},
    [LESS_THAN_OR_EQUAL] =     {1, 1, 0},
    [GREATER_THAN_OR_EQUAL] =  {0, 1, 1},
    [NOT_EQUAL] =              {1, 0, 1},
};


bool8 ScrCmd_nop(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    return FALSE;
}

bool8 ScrCmd_nop1(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    return FALSE;
}

bool8 ScrCmd_end(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    FlagClear(FLAG_SAFE_FOLLOWER_MOVEMENT);
    StopScript(ctx);
    return FALSE;
}

bool8 ScrCmd_gotonative(struct ScriptContext *ctx)
{
    bool8 (*addr)(void) = (bool8 (*)(void))ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);
    Script_CheckEffectInstrumentedGotoNative(addr);

    SetupNativeScript(ctx, addr);
    return TRUE;
}

bool8 ScrCmd_special(struct ScriptContext *ctx)
{
    u16 index = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1);
    Script_CheckEffectInstrumentedSpecial(index);

    gSpecials[index]();
    return FALSE;
}

bool8 ScrCmd_specialvar(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    u16 index = ScriptReadHalfword(ctx);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);
    Script_CheckEffectInstrumentedSpecial(index);

    *ptr = gSpecials[index]();
    return FALSE;
}

bool8 ScrCmd_callnative(struct ScriptContext *ctx)
{
    NativeFunc func = (NativeFunc)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);
    Script_CheckEffectInstrumentedCallNative(func);

    ctx->waitAfterCallNative = FALSE;
    func(ctx);
    return ctx->waitAfterCallNative;
}

bool8 ScrCmd_waitstate(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_goto(struct ScriptContext *ctx)
{
    const u8 *ptr = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    ScriptJump(ctx, ptr);
    return FALSE;
}

bool8 ScrCmd_return(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    ScriptReturn(ctx);
    return FALSE;
}

bool8 ScrCmd_call(struct ScriptContext *ctx)
{
    const u8 *ptr = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    ScriptCall(ctx, ptr);
    return FALSE;
}

bool8 ScrCmd_goto_if(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    const u8 *ptr = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (sScriptConditionTable[condition][ctx->comparisonResult] == 1)
        ScriptJump(ctx, ptr);
    return FALSE;
}

bool8 ScrCmd_call_if(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    const u8 *ptr = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (sScriptConditionTable[condition][ctx->comparisonResult] == 1)
        ScriptCall(ctx, ptr);
    return FALSE;
}

bool8 ScrCmd_setvaddress(struct ScriptContext *ctx)
{
    u32 addr1 = (u32)ctx->scriptPtr - 1;
    u32 addr2 = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    sAddressOffset = addr2 - addr1;
    return FALSE;
}

bool8 ScrCmd_vgoto(struct ScriptContext *ctx)
{
    u32 addr = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    ScriptJump(ctx, (u8 *)(addr - sAddressOffset));
    return FALSE;
}

bool8 ScrCmd_vcall(struct ScriptContext *ctx)
{
    u32 addr = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    ScriptCall(ctx, (u8 *)(addr - sAddressOffset));
    return FALSE;
}

bool8 ScrCmd_vgoto_if(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    const u8 *ptr = (const u8 *)(ScriptReadWord(ctx) - sAddressOffset);

    Script_RequestEffects(SCREFF_V1);

    if (sScriptConditionTable[condition][ctx->comparisonResult] == 1)
        ScriptJump(ctx, ptr);
    return FALSE;
}

bool8 ScrCmd_vcall_if(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    const u8 *ptr = (const u8 *)(ScriptReadWord(ctx) - sAddressOffset);

    Script_RequestEffects(SCREFF_V1);

    if (sScriptConditionTable[condition][ctx->comparisonResult] == 1)
        ScriptCall(ctx, ptr);
    return FALSE;
}

bool8 ScrCmd_gotostd(struct ScriptContext *ctx)
{
    u8 index = ScriptReadByte(ctx);
    const u8 **ptr = &gStdScripts[index];

    Script_RequestEffects(SCREFF_V1);

    if (ptr < gStdScripts_End)
        ScriptJump(ctx, *ptr);
    return FALSE;
}

bool8 ScrCmd_callstd(struct ScriptContext *ctx)
{
    u8 index = ScriptReadByte(ctx);
    const u8 **ptr = &gStdScripts[index];

    Script_RequestEffects(SCREFF_V1);

    if (ptr < gStdScripts_End)
        ScriptCall(ctx, *ptr);
    return FALSE;
}

bool8 ScrCmd_gotostd_if(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    u8 index = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (sScriptConditionTable[condition][ctx->comparisonResult] == 1)
    {
        const u8 **ptr = &gStdScripts[index];
        if (ptr < gStdScripts_End)
            ScriptJump(ctx, *ptr);
    }
    return FALSE;
}

bool8 ScrCmd_callstd_if(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    u8 index = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (sScriptConditionTable[condition][ctx->comparisonResult] == 1)
    {
        const u8 **ptr = &gStdScripts[index];
        if (ptr < gStdScripts_End)
            ScriptCall(ctx, *ptr);
    }
    return FALSE;
}

bool8 ScrCmd_returnram(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    ScriptJump(ctx, gRamScriptRetAddr);
    return FALSE;
}

bool8 ScrCmd_endram(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FlagClear(FLAG_SAFE_FOLLOWER_MOVEMENT);
    ClearRamScript();
    StopScript(ctx);
    return TRUE;
}

bool8 ScrCmd_setmysteryeventstatus(struct ScriptContext *ctx)
{
    u8 status = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    SetMysteryEventScriptStatus(status);
    return FALSE;
}

bool8 ScrCmd_loadword(struct ScriptContext *ctx)
{
    u8 index = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->data[index] = ScriptReadWord(ctx);
    return FALSE;
}

bool8 ScrCmd_loadbytefromptr(struct ScriptContext *ctx)
{
    u8 index = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->data[index] = *(const u8 *)ScriptReadWord(ctx);
    return FALSE;
}

bool8 ScrCmd_setptr(struct ScriptContext *ctx)
{
    u8 value = ScriptReadByte(ctx);

    // TODO: Check if 'ptr' is within a save block?
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    *(u8 *)ScriptReadWord(ctx) = value;
    return FALSE;
}

bool8 ScrCmd_loadbyte(struct ScriptContext *ctx)
{
    u8 index = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->data[index] = ScriptReadByte(ctx);
    return FALSE;
}

bool8 ScrCmd_setptrbyte(struct ScriptContext *ctx)
{
    u8 index = ScriptReadByte(ctx);

    // TODO: Check if 'ptr' is within a save block?
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    *(u8 *)ScriptReadWord(ctx) = ctx->data[index];
    return FALSE;
}

bool8 ScrCmd_copylocal(struct ScriptContext *ctx)
{
    u8 destIndex = ScriptReadByte(ctx);
    u8 srcIndex = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->data[destIndex] = ctx->data[srcIndex];
    return FALSE;
}

bool8 ScrCmd_copybyte(struct ScriptContext *ctx)
{
    u8 *ptr = (u8 *)ScriptReadWord(ctx);

    // TODO: Check if 'ptr' is within a save block?
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    *ptr = *(const u8 *)ScriptReadWord(ctx);
    return FALSE;
}

bool8 ScrCmd_setvar(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    *ptr = ScriptReadHalfword(ctx);
    return FALSE;
}

bool8 ScrCmd_copyvar(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    assertf(varId != 0, "variable %d set to 0", varId);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    *ptr = *GetVarPointer(ScriptReadHalfword(ctx));
    return FALSE;
}

bool8 ScrCmd_setorcopyvar(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    *ptr = VarGet(ScriptReadHalfword(ctx));
    return FALSE;
}

u8 Compare(u16 a, u16 b)
{
    if (a < b)
        return 0;
    if (a == b)
        return 1;
    return 2;
}

bool8 ScrCmd_compare_local_to_local(struct ScriptContext *ctx)
{
    const u8 value1 = ctx->data[ScriptReadByte(ctx)];
    const u8 value2 = ctx->data[ScriptReadByte(ctx)];

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_local_to_value(struct ScriptContext *ctx)
{
    const u8 value1 = ctx->data[ScriptReadByte(ctx)];
    const u8 value2 = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_local_to_ptr(struct ScriptContext *ctx)
{
    const u8 value1 = ctx->data[ScriptReadByte(ctx)];
    const u8 value2 = *(const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_ptr_to_local(struct ScriptContext *ctx)
{
    const u8 value1 = *(const u8 *)ScriptReadWord(ctx);
    const u8 value2 = ctx->data[ScriptReadByte(ctx)];

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_ptr_to_value(struct ScriptContext *ctx)
{
    const u8 value1 = *(const u8 *)ScriptReadWord(ctx);
    const u8 value2 = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_ptr_to_ptr(struct ScriptContext *ctx)
{
    const u8 value1 = *(const u8 *)ScriptReadWord(ctx);
    const u8 value2 = *(const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_var_to_value(struct ScriptContext *ctx)
{
    const u16 value1 = *GetVarPointer(ScriptReadHalfword(ctx));
    const u16 value2 = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(value1, value2);
    return FALSE;
}

bool8 ScrCmd_compare_var_to_var(struct ScriptContext *ctx)
{
    const u16 *ptr1 = GetVarPointer(ScriptReadHalfword(ctx));
    const u16 *ptr2 = GetVarPointer(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = Compare(*ptr1, *ptr2);
    return FALSE;
}

// Note: addvar doesn't support adding from a variable in vanilla. If you were to
// add a VarGet() to the above, make sure you change the `addvar VAR_*, -1`
// in the contest scripts to `subvar VAR_*, 1`, else contests will break.
bool8 ScrCmd_addvar(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    *ptr += ScriptReadHalfword(ctx);
    return FALSE;
}

bool8 ScrCmd_subvar(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    *ptr -= VarGet(ScriptReadHalfword(ctx));
    return FALSE;
}

bool8 ScrCmd_random(struct ScriptContext *ctx)
{
    u16 max = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = Random() % max;
    return FALSE;
}

bool8 ScrCmd_additem(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u32 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    gSpecialVar_Result = AddBagItem(itemId, quantity);
    return FALSE;
}

bool8 ScrCmd_removeitem(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u32 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    gSpecialVar_Result = RemoveBagItem(itemId, quantity);
    return FALSE;
}

bool8 ScrCmd_checkitemspace(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u32 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = CheckBagHasSpace(itemId, quantity);
    return FALSE;
}

bool8 ScrCmd_checkitem(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u32 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = CheckBagHasItem(itemId, quantity);
    return FALSE;
}

bool8 ScrCmd_checkitemtype(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = GetItemPocket(itemId);
    return FALSE;
}

bool8 ScrCmd_addpcitem(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u16 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    gSpecialVar_Result = AddPCItem(itemId, quantity);
    return FALSE;
}

bool8 ScrCmd_checkpcitem(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u16 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = CheckPCHasItem(itemId, quantity);
    return FALSE;
}

bool8 ScrCmd_adddecoration(struct ScriptContext *ctx)
{
    u32 decorId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    gSpecialVar_Result = DecorationAdd(decorId);
    return FALSE;
}

bool8 ScrCmd_removedecoration(struct ScriptContext *ctx)
{
    u32 decorId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    gSpecialVar_Result = DecorationRemove(decorId);
    return FALSE;
}

bool8 ScrCmd_checkdecorspace(struct ScriptContext *ctx)
{
    u32 decorId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = DecorationCheckSpace(decorId);
    return FALSE;
}

bool8 ScrCmd_checkdecor(struct ScriptContext *ctx)
{
    u32 decorId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = CheckHasDecoration(decorId);
    return FALSE;
}

bool8 ScrCmd_setflag(struct ScriptContext *ctx)
{
    u32 flagId = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FlagSet(flagId);
    return FALSE;
}

bool8 ScrCmd_clearflag(struct ScriptContext *ctx)
{
    u32 flagId = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FlagClear(flagId);
    return FALSE;
}

bool8 ScrCmd_checkflag(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = FlagGet(ScriptReadHalfword(ctx));
    return FALSE;
}

bool8 ScrCmd_incrementgamestat(struct ScriptContext *ctx)
{
    u32 statId = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    IncrementGameStat(statId);
    return FALSE;
}

bool8 ScrCmd_animateflash(struct ScriptContext *ctx)
{
    u32 level = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    AnimateFlash(level);
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_setflashlevel(struct ScriptContext *ctx)
{
    u32 level = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetFlashLevel(level);
    return FALSE;
}

static bool8 IsPaletteNotActive(void)
{
    if (!gPaletteFade.active)
        return TRUE;
    else
        return FALSE;
}

bool8 ScrCmd_fadescreen(struct ScriptContext *ctx)
{
    u32 mode = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    FadeScreen(mode, 0);
    SetupNativeScript(ctx, IsPaletteNotActive);
    return TRUE;
}

bool8 ScrCmd_fadescreenspeed(struct ScriptContext *ctx)
{
    u8 mode = ScriptReadByte(ctx);
    u8 speed = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    FadeScreen(mode, speed);
    SetupNativeScript(ctx, IsPaletteNotActive);
    return TRUE;
}

bool8 ScrCmd_fadescreenswapbuffers(struct ScriptContext *ctx)
{
    u8 mode = ScriptReadByte(ctx);
    u8 nowait = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    switch (mode)
    {
    case FADE_FROM_BLACK:
        SetGpuReg(REG_OFFSET_BLDALPHA, BLDALPHA_BLEND(0, 0));
        break;
    case FADE_FROM_WHITE:
        // Restore last weather blend before fading in,
        // since BLDALPHA was modified by fade-out
        SetGpuReg(REG_OFFSET_BLDALPHA,
                  BLDALPHA_BLEND(gWeatherPtr->currBlendEVA, gWeatherPtr->currBlendEVB));
        break;
    }

    FadeScreenHardware(mode, 0);

    if (nowait)
        return FALSE;
    SetupNativeScript(ctx, IsPaletteNotActive);
    return TRUE;
}

static bool8 RunPauseTimer(void)
{
    if (--sPauseCounter == 0)
        return TRUE;
    else
        return FALSE;
}

bool8 ScrCmd_delay(struct ScriptContext *ctx)
{
    u32 frames = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    sPauseCounter = frames;
    SetupNativeScript(ctx, RunPauseTimer);
    return TRUE;
}

bool8 ScrCmd_initclock(struct ScriptContext *ctx)
{
    u8 hour = VarGet(ScriptReadHalfword(ctx));
    u8 minute = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    RtcInitLocalTimeOffset(hour, minute);
    return FALSE;
}

bool8 ScrCmd_dotimebasedevents(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    DoTimeBasedEvents();
    return FALSE;
}

bool8 ScrCmd_gettime(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    RtcCalcLocalTime();
    gSpecialVar_0x8000 = gLocalTime.hours;
    gSpecialVar_0x8001 = gLocalTime.minutes;
    gSpecialVar_0x8002 = gLocalTime.seconds;
    return FALSE;
}

bool8 ScrCmd_gettimeofday(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_0x8000 = GetTimeOfDay();
    return FALSE;
}

bool8 ScrCmd_setweather(struct ScriptContext *ctx)
{
    u16 weather = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetSavedWeather(weather);
    return FALSE;
}

bool8 ScrCmd_resetweather(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetSavedWeatherFromCurrMapHeader();
    return FALSE;
}

bool8 ScrCmd_doweather(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    DoCurrentWeather();
    return FALSE;
}

bool8 ScrCmd_setstepcallback(struct ScriptContext *ctx)
{
    u32 callbackId = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    ActivatePerStepCallback(callbackId);
    return FALSE;
}

bool8 ScrCmd_setmaplayoutindex(struct ScriptContext *ctx)
{
    u16 value = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetCurrentMapLayout(value);
    return FALSE;
}

bool8 ScrCmd_warp(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    DoWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

bool8 ScrCmd_warpsilent(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    DoDiveWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

bool8 ScrCmd_warpdoor(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    DoDoorWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

bool8 ScrCmd_warphole(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    s16 x;
    s16 y;

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    PlayerGetDestCoords(&x, &y);
    if (mapGroup == MAP_GROUP(MAP_UNDEFINED) && mapNum == MAP_NUM(MAP_UNDEFINED))
        SetWarpDestinationToFixedHoleWarp(x - MAP_OFFSET, y - MAP_OFFSET);
    else
        SetWarpDestination(mapGroup, mapNum, WARP_ID_NONE, x - MAP_OFFSET, y - MAP_OFFSET);
    DoFallWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

// RS mossdeep gym warp, unused in Emerald
bool8 ScrCmd_warpteleport(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    DoTeleportTileWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

bool8 ScrCmd_warpmossdeepgym(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    DoMossdeepGymWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

bool8 ScrCmd_setwarp(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    return FALSE;
}

bool8 ScrCmd_setdynamicwarp(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetDynamicWarpWithCoords(0, mapGroup, mapNum, warpId, x, y);
    return FALSE;
}

bool8 ScrCmd_setdivewarp(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    SetFixedDiveWarp(mapGroup, mapNum, warpId, x, y);
    return FALSE;
}

bool8 ScrCmd_setholewarp(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    SetFixedHoleWarp(mapGroup, mapNum, warpId, x, y);
    return FALSE;
}

bool8 ScrCmd_setescapewarp(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetEscapeWarp(mapGroup, mapNum, warpId, x, y);
    return FALSE;
}

bool8 ScrCmd_getplayerxy(struct ScriptContext *ctx)
{
    u32 varIdX = ScriptReadHalfword(ctx);
    u32 varIdY = ScriptReadHalfword(ctx);
    u16 *pX = GetVarPointer(varIdX);
    u16 *pY = GetVarPointer(varIdY);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varIdX);
    Script_RequestWriteVar(varIdY);

    *pX = gSaveBlock1Ptr->pos.x;
    *pY = gSaveBlock1Ptr->pos.y;
    return FALSE;
}

bool8 ScrCmd_getpartysize(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = CalculatePlayerPartyCount();
    return FALSE;
}

bool8 ScrCmd_playse(struct ScriptContext *ctx)
{
    u32 songId = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    PlaySE(songId);
    return FALSE;
}

static bool8 WaitForSoundEffectFinish(void)
{
    if (!IsSEPlaying())
        return TRUE;
    else
        return FALSE;
}

bool8 ScrCmd_waitse(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetupNativeScript(ctx, WaitForSoundEffectFinish);
    return TRUE;
}

bool8 ScrCmd_playfanfare(struct ScriptContext *ctx)
{
    u32 songId = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    PlayFanfare(songId);
    return FALSE;
}

static bool8 WaitForFanfareFinish(void)
{
    return IsFanfareTaskInactive();
}

bool8 ScrCmd_waitfanfare(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetupNativeScript(ctx, WaitForFanfareFinish);
    return TRUE;
}

bool8 ScrCmd_playbgm(struct ScriptContext *ctx)
{
    u16 songId = ScriptReadHalfword(ctx);
    bool8 save = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    if (save == TRUE)
        Overworld_SetSavedMusic(songId);
    PlayNewMapMusic(songId);
    return FALSE;
}

bool8 ScrCmd_savebgm(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    Overworld_SetSavedMusic(ScriptReadHalfword(ctx));
    return FALSE;
}

bool8 ScrCmd_fadedefaultbgm(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    Overworld_ChangeMusicToDefault();
    return FALSE;
}

bool8 ScrCmd_fadenewbgm(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    Overworld_ChangeMusicTo(ScriptReadHalfword(ctx));
    return FALSE;
}

bool8 ScrCmd_fadeoutbgm(struct ScriptContext *ctx)
{
    u8 speed = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    if (speed != 0)
        FadeOutBGMTemporarily(4 * speed);
    else
        FadeOutBGMTemporarily(4);
    SetupNativeScript(ctx, IsBGMPausedOrStopped);
    return TRUE;
}

bool8 ScrCmd_fadeinbgm(struct ScriptContext *ctx)
{
    u8 speed = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    if (speed != 0)
        FadeInBGM(4 * speed);
    else
        FadeInBGM(4);
    return FALSE;
}

struct ObjectEvent *ScriptHideFollower(void)
{
    struct ObjectEvent *obj = GetFollowerObject();

    if (obj == NULL || obj->invisible)
        return NULL;

    ClearObjectEventMovement(obj, &gSprites[obj->spriteId]);
    gSprites[obj->spriteId].animCmdIndex = 0; // Reset start frame of animation
    // Note: ScriptMovement_ returns TRUE on error
    if (ScriptMovement_StartObjectMovementScript(obj->localId, obj->mapGroup, obj->mapNum, EnterPokeballMovement))
        return NULL;
    return obj;
}

bool8 ScrCmd_applymovement(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    const u8 *movementScript = (const u8 *)ScriptReadWord(ctx);
    struct ObjectEvent *objEvent;
    u8 objectEventId;

    if (TryGetObjectEventIdByLocalIdAndMap(localId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup, &objectEventId))
    {
        errorf("Trying to apply movement for local id %d on current map but no object found", localId);
        return FALSE;
    }
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    // When applying script movements to follower, it may have frozen animation that must be cleared
    if ((localId == OBJ_EVENT_ID_FOLLOWER && (objEvent = GetFollowerObject()) && objEvent->frozen)
            || ((objEvent = &gObjectEvents[objectEventId]) && IS_OW_MON_OBJ(objEvent)))
    {
        ClearObjectEventMovement(objEvent, &gSprites[objEvent->spriteId]);
        gSprites[objEvent->spriteId].animCmdIndex = 0; // Reset start frame of animation
    }

    gObjectEvents[objectEventId].directionOverwrite = DIR_NONE;
    ScriptMovement_StartObjectMovementScript(localId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup, movementScript);
    sMovingNpcId = localId;
    if (localId != OBJ_EVENT_ID_FOLLOWER
     && !FlagGet(FLAG_SAFE_FOLLOWER_MOVEMENT)
     && (movementScript < Common_Movement_FollowerSafeStart || movementScript > Common_Movement_FollowerSafeEnd))
    {
        ScriptHideFollower();
    }
    return FALSE;
}

bool8 ScrCmd_applymovementat(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    const void *movementScript = (const void *)ScriptReadWord(ctx);
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 objectEventId;

    if (TryGetObjectEventIdByLocalIdAndMap(localId, mapNum, mapGroup, &objectEventId))
    {
        errorf("Trying to apply movement for local id %d on map %d but no object found", localId, (mapNum | mapGroup << 8));
        return FALSE;
    }

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    gObjectEvents[objectEventId].directionOverwrite = DIR_NONE;
    ScriptMovement_StartObjectMovementScript(localId, mapNum, mapGroup, movementScript);
    sMovingNpcId = localId;
    return FALSE;
}

static bool8 WaitForMovementFinish(void)
{
    if (ScriptMovement_IsObjectMovementFinished(sMovingNpcId, sMovingNpcMapNum, sMovingNpcMapGroup))
    {
        struct ObjectEvent *objEvent = GetFollowerObject();
        // If the follower is still entering the pokeball, wait for it to finish too
        // This prevents a `release` after this script command from getting the follower stuck in an intermediate state
        if (sMovingNpcId != OBJ_EVENT_ID_FOLLOWER && objEvent && ObjectEventGetHeldMovementActionId(objEvent) == MOVEMENT_ACTION_ENTER_POKEBALL)
            return ScriptMovement_IsObjectMovementFinished(objEvent->localId, objEvent->mapNum, objEvent->mapGroup);
        return TRUE;
    }
    return FALSE;
}

bool8 ScrCmd_waitmovement(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (localId != LOCALID_NONE)
        sMovingNpcId = localId;
    sMovingNpcMapGroup = gSaveBlock1Ptr->location.mapGroup;
    sMovingNpcMapNum = gSaveBlock1Ptr->location.mapNum;
    SetupNativeScript(ctx, WaitForMovementFinish);
    return TRUE;
}

bool8 ScrCmd_waitmovementat(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup;
    u8 mapNum;

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (localId != LOCALID_NONE)
        sMovingNpcId = localId;
    mapGroup = ScriptReadByte(ctx);
    mapNum = ScriptReadByte(ctx);
    sMovingNpcMapGroup = mapGroup;
    sMovingNpcMapNum = mapNum;
    SetupNativeScript(ctx, WaitForMovementFinish);
    return TRUE;
}

static bool8 WaitForAllMovementFinish(void)
{
    return ScriptMovement_IsAllObjectMovementFinished();
}

void Script_waitmovementall(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);
    SetupNativeScript(ctx, WaitForAllMovementFinish);
    ctx->waitAfterCallNative = TRUE;
}

bool8 ScrCmd_removeobject(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    RemoveObjectEventByLocalIdAndMap(localId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup);
    return FALSE;
}

bool8 ScrCmd_removeobjectat(struct ScriptContext *ctx)
{
    u16 objectId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    RemoveObjectEventByLocalIdAndMap(objectId, mapNum, mapGroup);
    return FALSE;
}

bool8 ScrCmd_addobject(struct ScriptContext *ctx)
{
    u16 objectId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    TrySpawnObjectEvent(objectId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup);
    return FALSE;
}

bool8 ScrCmd_addobjectat(struct ScriptContext *ctx)
{
    u16 objectId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    TrySpawnObjectEvent(objectId, mapNum, mapGroup);
    return FALSE;
}

bool8 ScrCmd_setobjectxy(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    // Don't do follower NPC post-warp position set after setobjectxy.
    if (localId == OBJ_EVENT_ID_NPC_FOLLOWER)
        SetFollowerNPCData(FNPC_DATA_COME_OUT_DOOR, FNPC_DOOR_NO_POS_SET);

    TryMoveObjectEventToMapCoords(localId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup, x, y);
    return FALSE;
}

bool8 ScrCmd_setobjectxyperm(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetObjEventTemplateCoords(localId, x, y);
    return FALSE;
}

bool8 ScrCmd_copyobjectxytoperm(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    TryOverrideObjectEventTemplateCoords(localId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup);
    return FALSE;
}

bool8 ScrCmd_showobjectat(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetObjectInvisibility(localId, mapNum, mapGroup, FALSE);
    return FALSE;
}

bool8 ScrCmd_hideobjectat(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetObjectInvisibility(localId, mapNum, mapGroup, TRUE);
    return FALSE;
}

bool8 ScrCmd_setobjectsubpriority(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 priority = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetObjectSubpriority(localId, mapNum, mapGroup, priority + 83);
    return FALSE;
}

bool8 ScrCmd_resetobjectsubpriority(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ResetObjectSubpriority(localId, mapNum, mapGroup);
    return FALSE;
}

bool8 ScrCmd_faceplayer(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);
    if (PlayerHasFollowerNPC()
     && gObjectEvents[GetFollowerNPCObjectId()].invisible == FALSE
     && gSelectedObjectEvent == GetFollowerNPCObjectId())
    {
        struct ObjectEvent *npcFollower = &gObjectEvents[GetFollowerNPCObjectId()];

        switch (DetermineFollowerNPCDirection(&gObjectEvents[gPlayerAvatar.objectEventId], npcFollower))
        {
        case DIR_NORTH:
            ScriptMovement_StartObjectMovementScript(OBJ_EVENT_ID_NPC_FOLLOWER, npcFollower->mapGroup, npcFollower->mapNum, Common_Movement_FaceUp);
            break;
        case DIR_SOUTH:
            ScriptMovement_StartObjectMovementScript(OBJ_EVENT_ID_NPC_FOLLOWER, npcFollower->mapGroup, npcFollower->mapNum, Common_Movement_FaceDown);
            break;
        case DIR_EAST:
            ScriptMovement_StartObjectMovementScript(OBJ_EVENT_ID_NPC_FOLLOWER, npcFollower->mapGroup, npcFollower->mapNum, Common_Movement_FaceRight);
            break;
        case DIR_WEST:
            ScriptMovement_StartObjectMovementScript(OBJ_EVENT_ID_NPC_FOLLOWER, npcFollower->mapGroup, npcFollower->mapNum, Common_Movement_FaceLeft);
            break;
        default:
            break;
        }
        return FALSE;
    }
    if (gObjectEvents[gSelectedObjectEvent].active)
        ObjectEventFaceOppositeDirection(&gObjectEvents[gSelectedObjectEvent], GetPlayerFacingDirection());
    return FALSE;
}

bool8 ScrCmd_turnobject(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    enum Direction direction = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ObjectEventTurnByLocalIdAndMap(localId, gSaveBlock1Ptr->location.mapNum, gSaveBlock1Ptr->location.mapGroup, direction);
    return FALSE;
}

bool8 ScrCmd_setobjectmovementtype(struct ScriptContext *ctx)
{
    u16 localId = VarGet(ScriptReadHalfword(ctx));
    u8 movementType = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetObjEventTemplateMovementType(localId, movementType);
    return FALSE;
}

bool8 ScrCmd_createvobject(struct ScriptContext *ctx)
{
    u16 graphicsId = ScriptReadHalfword(ctx);
    u8 virtualObjId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));
    u8 elevation = ScriptReadByte(ctx);
    enum Direction direction = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    CreateVirtualObject(graphicsId, virtualObjId, x, y, elevation, direction);
    return FALSE;
}

bool8 ScrCmd_turnvobject(struct ScriptContext *ctx)
{
    u8 virtualObjId = ScriptReadByte(ctx);
    enum Direction direction = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    TurnVirtualObject(virtualObjId, direction);
    return FALSE;
}

// lockall freezes all object events except the player immediately.
// The player is frozen after waiting for their current movement to finish.
bool8 ScrCmd_lockall(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (IsOverworldLinkActive())
    {
        return FALSE;
    }
    else
    {
        struct ObjectEvent *followerObj = GetFollowerObject();
        FreezeObjects_WaitForPlayer();
        SetupNativeScript(ctx, IsFreezePlayerFinished);
        if (FlagGet(FLAG_SAFE_FOLLOWER_MOVEMENT) && followerObj) // Unfreeze follower object (conditionally)
            UnfreezeObjectEvent(followerObj);
        return TRUE;
    }
}

// lock freezes all object events except the player, follower, and the selected object immediately.
// The player and selected object are frozen after waiting for their current movement to finish.
bool8 ScrCmd_lock(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (IsOverworldLinkActive())
    {
        return FALSE;
    }
    else
    {
        struct ObjectEvent *followerObj = GetFollowerObject();
        if (gObjectEvents[gSelectedObjectEvent].active)
        {
            FreezeObjects_WaitForPlayerAndSelected();
            SetupNativeScript(ctx, IsFreezeSelectedObjectAndPlayerFinished);
            // follower is being talked to; keep it frozen
            if (gObjectEvents[gSelectedObjectEvent].localId == OBJ_EVENT_ID_FOLLOWER)
                followerObj = NULL;
        }
        else
        {
            FreezeObjects_WaitForPlayer();
            SetupNativeScript(ctx, IsFreezePlayerFinished);
        }
        if (followerObj) // Unfreeze follower object
            UnfreezeObjectEvent(followerObj);
        return TRUE;
    }
}

bool8 ScrCmd_releaseall(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    u8 playerObjectId;
    struct ObjectEvent *followerObject = GetFollowerObject();
    // Release follower from movement iff it exists and is in the shadowing state
    if (followerObject && gSprites[followerObject->spriteId].data[1] == 0)
        ClearObjectEventMovement(followerObject, &gSprites[followerObject->spriteId]);

    HideFieldMessageBox();
    playerObjectId = GetObjectEventIdByLocalIdAndMap(LOCALID_PLAYER, 0, 0);
    ObjectEventClearHeldMovementIfFinished(&gObjectEvents[playerObjectId]);
    ScriptMovement_UnfreezeObjectEvents();
    UnfreezeObjectEvents();
    gMsgBoxIsCancelable = FALSE;
    return FALSE;
}

bool8 ScrCmd_release(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    u8 playerObjectId;
    struct ObjectEvent *followerObject = GetFollowerObject();
    // Release follower from movement iff it exists and is in the shadowing state
    if (followerObject && gSprites[followerObject->spriteId].data[1] == 0)
        ClearObjectEventMovement(followerObject, &gSprites[followerObject->spriteId]);

    HideFieldMessageBox();
    if (gObjectEvents[gSelectedObjectEvent].active)
        ObjectEventClearHeldMovementIfFinished(&gObjectEvents[gSelectedObjectEvent]);
    playerObjectId = GetObjectEventIdByLocalIdAndMap(LOCALID_PLAYER, 0, 0);
    ObjectEventClearHeldMovementIfFinished(&gObjectEvents[playerObjectId]);
    ScriptMovement_UnfreezeObjectEvents();
    UnfreezeObjectEvents();
    gMsgBoxIsCancelable = FALSE;
    return FALSE;
}

bool8 ScrCmd_message(struct ScriptContext *ctx)
{
    const u8 *msg = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (msg == NULL)
        msg = (const u8 *)ctx->data[0];
    ShowFieldMessage(msg);
    return FALSE;
}

bool8 ScrCmd_pokenavcall(struct ScriptContext *ctx)
{
    const u8 *msg = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (msg == NULL)
        msg = (const u8 *)ctx->data[0];
    ShowPokenavFieldMessage(msg);
    return FALSE;
}

bool8 ScrCmd_messageautoscroll(struct ScriptContext *ctx)
{
    const u8 *msg = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (msg == NULL)
        msg = (const u8 *)ctx->data[0];
    gTextFlags.autoScroll = TRUE;
    gTextFlags.forceMidTextSpeed = TRUE;
    ShowFieldAutoScrollMessage(msg);
    return FALSE;
}

// Prints all at once. Skips waiting for player input. Only used by link contests
bool8 ScrCmd_messageinstant(struct ScriptContext *ctx)
{
    const u8 *msg = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (msg == NULL)
        msg = (const u8 *)ctx->data[0];
    LoadMessageBoxAndBorderGfx();
    DrawDialogueFrame(0, TRUE);
    AddTextPrinterParameterized(0, FONT_NORMAL, msg, 0, 1, 0, NULL);
    return FALSE;
}

bool8 ScrCmd_waitmessage(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetupNativeScript(ctx, IsFieldMessageBoxHidden);
    return TRUE;
}

bool8 ScrCmd_closemessage(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    HideFieldMessageBox();
    return FALSE;
}

static bool8 WaitForAorBPress(void)
{
    if (JOY_NEW(A_BUTTON))
        return TRUE;
    if (JOY_NEW(B_BUTTON))
        return TRUE;
    return FALSE;
}

bool8 ScrCmd_waitbuttonpress(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetupNativeScript(ctx, WaitForAorBPress);
    return TRUE;
}

bool8 ScrCmd_yesnobox(struct ScriptContext *ctx)
{
    u8 left = ScriptReadByte(ctx);
    u8 top = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (ScriptMenu_YesNo(left, top) == TRUE)
    {
        ScriptContext_Stop();
        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

static void DynamicMultichoiceSortList(struct ListMenuItem *items, u32 count)
{
    u32 i,j;
    struct ListMenuItem tmp;
    for (i = 0; i < count - 1; ++i)
    {
        for (j = 0; j < count - i - 1; ++j)
        {
            if (items[j].id > items[j+1].id)
            {
                tmp = items[j];
                items[j] = items[j+1];
                items[j+1] = tmp;
            }
        }
    }
}

#define DYN_MULTICHOICE_DEFAULT_MAX_BEFORE_SCROLL 6

bool8 ScrCmd_dynmultichoice(struct ScriptContext *ctx)
{
    u32 i;
    u32 left = VarGet(ScriptReadHalfword(ctx));
    u32 top = VarGet(ScriptReadHalfword(ctx));
    bool32 ignoreBPress = ScriptReadByte(ctx);
    u32 maxBeforeScroll = ScriptReadByte(ctx);
    bool32 shouldSort = ScriptReadByte(ctx);
    u32 initialSelected = VarGet(ScriptReadHalfword(ctx));
    u32 callbackSet = ScriptReadByte(ctx);
    u32 initialRow = 0;
    // Read vararg
    u32 argc = ScriptReadByte(ctx);
    struct ListMenuItem *items;

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (argc == 0)
        return FALSE;

    if (maxBeforeScroll == 0xFF)
        maxBeforeScroll = DYN_MULTICHOICE_DEFAULT_MAX_BEFORE_SCROLL;

    if ((const u8*) ScriptPeekWord(ctx) != NULL)
    {
        items = AllocZeroed(sizeof(struct ListMenuItem) * argc);
        for (i = 0; i < argc; ++i)
        {
            u8 *nameBuffer = Alloc(100);
            const u8 *arg = (const u8 *) ScriptReadWord(ctx);
            StringExpandPlaceholders(nameBuffer, arg);
            items[i].name = nameBuffer;
            items[i].id = i;
            if (i == initialSelected)
                initialRow = i;
        }
    }
    else
    {
        argc = MultichoiceDynamic_StackSize();
        items = AllocZeroed(sizeof(struct ListMenuItem) * argc);
        for (i = 0; i < argc; ++i)
        {
            struct ListMenuItem *currentItem = MultichoiceDynamic_PeekElementAt(i);
            items[i] = *currentItem;
            if (currentItem->id == initialSelected)
                initialRow = i;
        }
        if (shouldSort)
            DynamicMultichoiceSortList(items, argc);
        MultichoiceDynamic_DestroyStack();
    }

    if (ScriptMenu_MultichoiceDynamic(left, top, argc, items, ignoreBPress, maxBeforeScroll, initialRow, callbackSet))
    {
        ScriptContext_Stop();
        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

bool8 ScrCmd_dynmultipush(struct ScriptContext *ctx)
{
    const u8 *name = (const u8*) ScriptReadWord(ctx);
    u32 id = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    u8 *nameBuffer = Alloc(100);
    struct ListMenuItem item;
    StringExpandPlaceholders(nameBuffer, name);
    item.name = nameBuffer;
    item.id = id;
    MultichoiceDynamic_PushElement(item);
    return FALSE;
}

bool8 ScrCmd_multichoice(struct ScriptContext *ctx)
{
    u8 left = ScriptReadByte(ctx);
    u8 top = ScriptReadByte(ctx);
    u8 multichoiceId = ScriptReadByte(ctx);
    bool8 ignoreBPress = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (ScriptMenu_Multichoice(left, top, multichoiceId, ignoreBPress) == TRUE)
    {
        ScriptContext_Stop();
        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

bool8 ScrCmd_multichoicedefault(struct ScriptContext *ctx)
{
    u8 left = ScriptReadByte(ctx);
    u8 top = ScriptReadByte(ctx);
    u8 multichoiceId = ScriptReadByte(ctx);
    u8 defaultChoice = ScriptReadByte(ctx);
    bool8 ignoreBPress = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (ScriptMenu_MultichoiceWithDefault(left, top, multichoiceId, ignoreBPress, defaultChoice) == TRUE)
    {
        ScriptContext_Stop();
        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

bool8 ScrCmd_drawbox(struct ScriptContext *ctx)
{
    /*u8 left = ScriptReadByte(ctx);
    u8 top = ScriptReadByte(ctx);
    u8 right = ScriptReadByte(ctx);
    u8 bottom = ScriptReadByte(ctx);

    MenuDrawTextWindow(left, top, right, bottom);*/
    return FALSE;
}

bool8 ScrCmd_multichoicegrid(struct ScriptContext *ctx)
{
    u8 left = ScriptReadByte(ctx);
    u8 top = ScriptReadByte(ctx);
    u8 multichoiceId = ScriptReadByte(ctx);
    u8 numColumns = ScriptReadByte(ctx);
    bool8 ignoreBPress = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (ScriptMenu_MultichoiceGrid(left, top, multichoiceId, ignoreBPress, numColumns) == TRUE)
    {
        ScriptContext_Stop();
        return TRUE;
    }
    else
    {
        return FALSE;
    }
}

bool8 ScrCmd_erasebox(struct ScriptContext *ctx)
{
    u8 UNUSED left = ScriptReadByte(ctx);
    u8 UNUSED top = ScriptReadByte(ctx);
    u8 UNUSED right = ScriptReadByte(ctx);
    u8 UNUSED bottom = ScriptReadByte(ctx);

    // Menu_EraseWindowRect(left, top, right, bottom);
    return FALSE;
}

bool8 ScrCmd_drawboxtext(struct ScriptContext *ctx)
{
    u8 UNUSED left = ScriptReadByte(ctx);
    u8 UNUSED top = ScriptReadByte(ctx);
    u8 UNUSED multichoiceId = ScriptReadByte(ctx);
    bool8 UNUSED ignoreBPress = ScriptReadByte(ctx);

    /*if (Multichoice(left, top, multichoiceId, ignoreBPress) == TRUE)
    {
        ScriptContext_Stop();
        return TRUE;
    }*/
    return FALSE;
}

bool8 ScrCmd_showmonpic(struct ScriptContext *ctx)
{
    enum Species species = VarGet(ScriptReadHalfword(ctx));
    u8 x = ScriptReadByte(ctx);
    u8 y = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ScriptMenu_ShowPokemonPic(species, x, y);
    return FALSE;
}

bool8 ScrCmd_hidemonpic(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    // The hide function returns a pointer to a function
    // that returns true once the pic is hidden
    bool8 (*func)(void) = ScriptMenu_HidePokemonPic();

    if (func == NULL)
        return FALSE;
    SetupNativeScript(ctx, func);
    return TRUE;
}

bool8 ScrCmd_showcontestpainting(struct ScriptContext *ctx)
{
    u8 contestWinnerId = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    // Artist's painting is temporary and already has its data loaded
    if (contestWinnerId != CONTEST_WINNER_ARTIST)
        SetContestWinnerForPainting(contestWinnerId);

    ShowContestPainting();
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_braillemessage(struct ScriptContext *ctx)
{
    u8 *ptr = (u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    struct WindowTemplate winTemplate;
    s32 i;
    u8 width, height;
    u8 xWindow, yWindow, xText, yText;
    u8 temp;

    // + 6 for the 6 bytes at the start of a braille message (brailleformat macro)
    // In RS these bytes are used to position the text and window, but
    // in Emerald they are unused and position is calculated below instead
    StringExpandPlaceholders(gStringVar4, ptr + 6);

    width = GetStringWidth(FONT_BRAILLE, gStringVar4, -1) / 8u;

    if (width > 28)
        width = 28;

    for (i = 0, height = 4; gStringVar4[i] != EOS;)
    {
        if (gStringVar4[i++] == CHAR_NEWLINE)
            height += 3;
    }

    if (height > 18)
        height = 18;

    temp = width + 2;
    xWindow = (30 - temp) / 2;

    temp = height + 2;
    yText = (20 - temp) / 2;

    xText = xWindow;
    xWindow += 1;

    yWindow = yText;
    yText += 2;

    xText = (xWindow - xText - 1) * 8 + 3;
    yText = (yText - yWindow - 1) * 8;

    winTemplate = CreateWindowTemplate(0, xWindow, yWindow + 1, width, height, 0xF, 0x1);
    sBrailleWindowId = AddWindow(&winTemplate);
    LoadUserWindowBorderGfx(sBrailleWindowId, 0x214, BG_PLTT_ID(14));
    DrawStdWindowFrame(sBrailleWindowId, FALSE);
    PutWindowTilemap(sBrailleWindowId);
    FillWindowPixelBuffer(sBrailleWindowId, PIXEL_FILL(1));
    AddTextPrinterParameterized(sBrailleWindowId, FONT_BRAILLE, gStringVar4, xText, yText, TEXT_SKIP_DRAW, NULL);
    CopyWindowToVram(sBrailleWindowId, COPYWIN_FULL);
    return FALSE;
}

bool8 ScrCmd_closebraillemessage(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    CloseBrailleWindow();
    return FALSE;
}

bool8 ScrCmd_vmessage(struct ScriptContext *ctx)
{
    u32 msg = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ShowFieldMessage((u8 *)(msg - sAddressOffset));
    return FALSE;
}

bool8 ScrCmd_bufferspeciesname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    enum Species species = VarGet(ScriptReadHalfword(ctx)) & OBJ_EVENT_MON_SPECIES_MASK; // ignore possible shiny / form bits

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), GetSpeciesName(species));
    return FALSE;
}

bool8 ScrCmd_bufferleadmonspeciesname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    u8 *dest = GetStringVar(stringVarIndex);
    u8 partyIndex = GetLeadMonIndex();
    enum Species species = GetMonData(&gParties[B_TRAINER_PLAYER][partyIndex], MON_DATA_SPECIES);
    StringCopy(dest, GetSpeciesName(species));
    return FALSE;
}

void BufferFirstLiveMonNickname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    GetMonData(GetFirstLiveMon(), MON_DATA_NICKNAME, GetStringVar(stringVarIndex));
    StringGet_Nickname(GetStringVar(stringVarIndex));
}

bool8 ScrCmd_bufferpartymonnick(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u16 partyIndex = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    GetMonData(&gParties[B_TRAINER_PLAYER][partyIndex], MON_DATA_NICKNAME, GetStringVar(stringVarIndex));
    StringGet_Nickname(GetStringVar(stringVarIndex));
    return FALSE;
}

bool8 ScrCmd_bufferitemname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    CopyItemName(itemId, GetStringVar(stringVarIndex));
    return FALSE;
}

bool8 ScrCmd_bufferitemnameplural(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));
    u16 quantity = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    CopyItemNameHandlePlural(itemId, GetStringVar(stringVarIndex), quantity);
    return FALSE;
}

bool8 ScrCmd_bufferdecorationname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u16 decorId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), gDecorations[decorId].name);
    return FALSE;
}

bool8 ScrCmd_buffermovename(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    enum Move move = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), GetMoveName(move));
    return FALSE;
}

bool8 ScrCmd_buffernumberstring(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u16 num = VarGet(ScriptReadHalfword(ctx));
    u8 numDigits = CountDigits(num);

    Script_RequestEffects(SCREFF_V1);

    ConvertIntToDecimalStringN(GetStringVar(stringVarIndex), num, STR_CONV_MODE_LEFT_ALIGN, numDigits);
    return FALSE;
}

bool8 ScrCmd_bufferstdstring(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u16 index = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), gStdStrings[index]);
    return FALSE;
}

bool8 ScrCmd_buffercontestname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u16 category = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    BufferContestName(GetStringVar(stringVarIndex), category);
    return FALSE;
}

bool8 ScrCmd_bufferstring(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    const u8 *text = (u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), text);
    return FALSE;
}

bool8 ScrCmd_vbuffermessage(struct ScriptContext *ctx)
{
    const u8 *ptr = (u8 *)(ScriptReadWord(ctx) - sAddressOffset);

    Script_RequestEffects(SCREFF_V1);

    StringExpandPlaceholders(gStringVar4, ptr);
    return FALSE;
}

bool8 ScrCmd_vbufferstring(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u32 addr = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    const u8 *src = (u8 *)(addr - sAddressOffset);
    u8 *dest = GetStringVar(stringVarIndex);
    StringCopy(dest, src);
    return FALSE;
}

bool8 ScrCmd_bufferboxname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    u16 boxId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), GetBoxNamePtr(boxId));
    return FALSE;
}

bool8 ScrCmd_giveegg(struct ScriptContext *ctx)
{
    enum Species species = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    gSpecialVar_Result = ScriptGiveEgg(species);
    return FALSE;
}

bool8 ScrCmd_setmonmove(struct ScriptContext *ctx)
{
    u8 partyIndex = ScriptReadByte(ctx);
    u8 slot = ScriptReadByte(ctx);
    enum Move move = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    ScriptSetMonMoveSlot(partyIndex, move, slot);
    return FALSE;
}

bool8 ScrCmd_checkfieldmove(struct ScriptContext *ctx)
{
    enum FieldMove fieldMove = ScriptReadByte(ctx);
    bool32 doUnlockedCheck = ScriptReadByte(ctx);
    enum Move move;

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = PARTY_SIZE;
    if (doUnlockedCheck && !IsFieldMoveUnlocked(fieldMove))
        return FALSE;

    move = FieldMove_GetMoveId(fieldMove);
    for (enum PartySlot i = PARTY_SLOT_0; i < PARTY_SIZE; i++)
    {
        enum Species species = GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES);
        if (!species)
            break;
        if (!GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_IS_EGG) && MonKnowsMove(&gParties[B_TRAINER_PLAYER][i], move) == TRUE)
        {
            gSpecialVar_Result = i;
            gSpecialVar_0x8004 = species;
            break;
        }
    }

    return FALSE;
}

bool8 ScrCmd_addmoney(struct ScriptContext *ctx)
{
    u32 amount = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    AddMoney(&gSaveBlock1Ptr->money, amount);
    return FALSE;
}

bool8 ScrCmd_removemoney(struct ScriptContext *ctx)
{
    u32 amount = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    RemoveMoney(&gSaveBlock1Ptr->money, amount);
    return FALSE;
}

bool8 ScrCmd_checkmoney(struct ScriptContext *ctx)
{
    u32 amount = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = IsEnoughMoney(&gSaveBlock1Ptr->money, amount);

    return FALSE;
}

bool8 ScrCmd_showmoneybox(struct ScriptContext *ctx)
{
    u8 x = ScriptReadByte(ctx);
    u8 y = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    DrawMoneyBox(GetMoney(&gSaveBlock1Ptr->money), x, y);
    return FALSE;
}

bool8 ScrCmd_hidemoneybox(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    HideMoneyBox();
    return FALSE;
}

bool8 ScrCmd_updatemoneybox(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ChangeAmountInMoneyBox(GetMoney(&gSaveBlock1Ptr->money));
    return FALSE;
}

bool8 ScrCmd_showcoinsbox(struct ScriptContext *ctx)
{
    u8 x = ScriptReadByte(ctx);
    u8 y = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ShowCoinsWindow(GetCoins(), x, y);
    return FALSE;
}

bool8 ScrCmd_hidecoinsbox(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    HideCoinsWindow();
    return FALSE;
}

bool8 ScrCmd_updatecoinsbox(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    PrintCoinsString(GetCoins());
    return FALSE;
}

bool8 ScrCmd_trainerbattle(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_TRAINERBATTLE);

    ConfigureTrainerBattle(ctx);
    return FALSE;
}

bool8 ScrCmd_dotrainerbattle(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    BattleSetup_StartTrainerBattle();
    return TRUE;
}

bool8 ScrCmd_gotopostbattlescript(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    ctx->scriptPtr = BattleSetup_GetScriptAddrAfterBattle();
    return FALSE;
}

bool8 ScrCmd_gotobeatenscript(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    ctx->scriptPtr = BattleSetup_GetTrainerPostBattleScript();
    return FALSE;
}

bool8 ScrCmd_checktrainerflag(struct ScriptContext *ctx)
{
    u16 index = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    ctx->comparisonResult = HasTrainerBeenFought(index);
    return FALSE;
}

bool8 ScrCmd_settrainerflag(struct ScriptContext *ctx)
{
    u16 index = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetTrainerFlag(index);
    return FALSE;
}

bool8 ScrCmd_cleartrainerflag(struct ScriptContext *ctx)
{
    u16 index = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    ClearTrainerFlag(index);
    return FALSE;
}

bool8 ScrCmd_setwildbattle(struct ScriptContext *ctx)
{
    enum Species species = ScriptReadHalfword(ctx);
    u8 level = ScriptReadByte(ctx);
    enum Item item = ScriptReadHalfword(ctx);
    enum Species species2 = ScriptReadHalfword(ctx);
    u8 level2 = ScriptReadByte(ctx);
    enum Item item2 = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (species2 == SPECIES_NONE)
    {
        CreateScriptedWildMon(species, level, item);
        sIsScriptedWildDouble = FALSE;
    }
    else
    {
        CreateScriptedDoubleWildMon(species, level, item, species2, level2, item2);
        sIsScriptedWildDouble = TRUE;
    }

    return FALSE;
}

bool8 ScrCmd_dowildbattle(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (sIsScriptedWildDouble == FALSE)
        BattleSetup_StartScriptedWildBattle();
    else
        BattleSetup_StartScriptedDoubleWildBattle();

    ScriptContext_Stop();

    return TRUE;
}

bool8 ScrCmd_pokemart(struct ScriptContext *ctx)
{
    const void *ptr = (void *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    CreatePokemartMenu(ptr);
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_pokemartdecoration(struct ScriptContext *ctx)
{
    const void *ptr = (void *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    CreateDecorationShop1Menu(ptr);
    ScriptContext_Stop();
    return TRUE;
}

// Changes clerk dialogue slightly from above. See MART_TYPE_DECOR2
bool8 ScrCmd_pokemartdecoration2(struct ScriptContext *ctx)
{
    const void *ptr = (void *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    CreateDecorationShop2Menu(ptr);
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_playslotmachine(struct ScriptContext *ctx)
{
    u8 machineId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    PlaySlotMachine(machineId, CB2_ReturnToFieldContinueScriptPlayMapMusic);
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_setberrytree(struct ScriptContext *ctx)
{
    u8 treeId = ScriptReadByte(ctx);
    enum BerryId berryId = ScriptReadByte(ctx);
    u8 growthStage = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    PlantBerryTree(treeId, berryId, growthStage, FALSE);
    return FALSE;
}

bool8 ScrCmd_getpokenewsactive(struct ScriptContext *ctx)
{
    u16 newsKind = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = IsPokeNewsActive(newsKind);
    return FALSE;
}

bool8 ScrCmd_choosecontestmon(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ChooseContestMon();
    ScriptContext_Stop();
    return TRUE;
}


bool8 ScrCmd_startcontest(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    StartContest();
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_showcontestresults(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ShowContestResults();
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_contestlinktransfer(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    ContestLinkTransfer(gSpecialVar_ContestCategory);
    ScriptContext_Stop();
    return TRUE;
}

bool8 ScrCmd_dofieldeffect(struct ScriptContext *ctx)
{
    u16 effectId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    sFieldEffectScriptId = effectId;
    FieldEffectStart(sFieldEffectScriptId);
    return FALSE;
}

bool8 ScrCmd_setfieldeffectargument(struct ScriptContext *ctx)
{
    u8 argNum = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    gFieldEffectArguments[argNum] = (s16)VarGet(ScriptReadHalfword(ctx));
    return FALSE;
}

static bool8 WaitForFieldEffectFinish(void)
{
    if (!FieldEffectActiveListContains(sFieldEffectScriptId))
        return TRUE;
    else
        return FALSE;
}

bool8 ScrCmd_waitfieldeffect(struct ScriptContext *ctx)
{
    u32 scriptId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    sFieldEffectScriptId = scriptId;
    SetupNativeScript(ctx, WaitForFieldEffectFinish);
    return TRUE;
}

bool8 ScrCmd_setrespawn(struct ScriptContext *ctx)
{
    u16 healLocationId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetLastHealLocationWarp(healLocationId);
    return FALSE;
}

bool8 ScrCmd_checkplayergender(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = gSaveBlock2Ptr->playerGender;
    return FALSE;
}

bool8 ScrCmd_playmoncry(struct ScriptContext *ctx)
{
    enum Species species = VarGet(ScriptReadHalfword(ctx));
    u16 mode = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    PlayCry_Script(species, mode);
    return FALSE;
}

void PlayFirstMonCry(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    PlayCry_Script(GetMonData(GetFirstLiveMon(), MON_DATA_SPECIES), CRY_MODE_NORMAL);
}

bool8 ScrCmd_waitmoncry(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetupNativeScript(ctx, IsCryFinished);
    return TRUE;
}

bool8 ScrCmd_setmetatile(struct ScriptContext *ctx)
{
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));
    u16 metatileId = VarGet(ScriptReadHalfword(ctx));
    bool16 isImpassable = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    x += MAP_OFFSET;
    y += MAP_OFFSET;
    if (!isImpassable)
        MapGridSetMetatileIdAt(x, y, metatileId);
    else
        MapGridSetMetatileIdAt(x, y, metatileId | MAPGRID_IMPASSABLE);
    return FALSE;
}

void NativeFunc_SetMetatileInRange(struct ScriptContext *ctx)
{
    u8 xmin = ScriptReadByte(ctx);
    u8 ymin = ScriptReadByte(ctx);
    u8 xmax = ScriptReadByte(ctx);
    u8 ymax = ScriptReadByte(ctx);
    u16 metatileId = VarGet(ScriptReadHalfword(ctx));
    bool8 hasCollision = ScriptReadByte(ctx);
    u8 elevation = ScriptReadByte(ctx);
    u32 temp;

    if (xmin > xmax)
        SWAP(xmin, xmax, temp);

    if (ymin > ymax)
        SWAP(ymin, ymax, temp);
    xmin += MAP_OFFSET;
    ymin += MAP_OFFSET;
    xmax += MAP_OFFSET;
    ymax += MAP_OFFSET;

    // try set impassable
    if (hasCollision)
        metatileId |= MAPGRID_COLLISION_MASK;

    // set elevation
    if (elevation < 15)
        metatileId |= (elevation << MAPGRID_ELEVATION_SHIFT);

    for (u32 i = xmin; i <= xmax; i++)
    {
        for (u32 j = ymin; j <= ymax; j++)
            MapGridSetMetatileEntryAt(i, j, metatileId);
    }
}

bool8 ScrCmd_opendoor(struct ScriptContext *ctx)
{
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    x += MAP_OFFSET;
    y += MAP_OFFSET;
    PlaySE(GetDoorSoundEffect(x, y));
    FieldAnimateDoorOpen(x, y);
    return FALSE;
}

bool8 ScrCmd_closedoor(struct ScriptContext *ctx)
{
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    x += MAP_OFFSET;
    y += MAP_OFFSET;
    FieldAnimateDoorClose(x, y);
    return FALSE;
}

static bool8 IsDoorAnimationStopped(void)
{
    if (!FieldIsDoorAnimationRunning())
        return TRUE;
    else
        return FALSE;
}

bool8 ScrCmd_waitdooranim(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    SetupNativeScript(ctx, IsDoorAnimationStopped);
    return TRUE;
}

bool8 ScrCmd_setdooropen(struct ScriptContext *ctx)
{
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    x += MAP_OFFSET;
    y += MAP_OFFSET;
    FieldSetDoorOpened(x, y);
    return FALSE;
}

bool8 ScrCmd_setdoorclosed(struct ScriptContext *ctx)
{
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    x += MAP_OFFSET;
    y += MAP_OFFSET;
    FieldSetDoorClosed(x, y);
    return FALSE;
}

// Below two are functions for elevators in RS, do nothing in Emerald
bool8 ScrCmd_addelevmenuitem(struct ScriptContext *ctx)
{
    u8 UNUSED v3 = ScriptReadByte(ctx);
    u16 UNUSED v5 = VarGet(ScriptReadHalfword(ctx));
    u16 UNUSED v7 = VarGet(ScriptReadHalfword(ctx));
    u16 UNUSED v9 = VarGet(ScriptReadHalfword(ctx));

    //ScriptAddElevatorMenuItem(v3, v5, v7, v9);
    return FALSE;
}

bool8 ScrCmd_showelevmenu(struct ScriptContext *ctx)
{
    /*ScriptShowElevatorMenu();
    ScriptContext_Stop();
    return TRUE;*/
    return FALSE;
}

bool8 ScrCmd_checkcoins(struct ScriptContext *ctx)
{
    u32 varId = ScriptReadHalfword(ctx);
    u16 *ptr = GetVarPointer(varId);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    *ptr = GetCoins();
    return FALSE;
}

bool8 ScrCmd_addcoins(struct ScriptContext *ctx)
{
    u16 coins = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    if (AddCoins(coins) == TRUE)
        gSpecialVar_Result = FALSE;
    else
        gSpecialVar_Result = TRUE;
    return FALSE;
}

bool8 ScrCmd_removecoins(struct ScriptContext *ctx)
{
    u16 coins = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    if (RemoveCoins(coins) == TRUE)
        gSpecialVar_Result = FALSE;
    else
        gSpecialVar_Result = TRUE;
    return FALSE;
}

bool8 ScrCmd_moverotatingtileobjects(struct ScriptContext *ctx)
{
    u16 puzzleNumber = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    sMovingNpcId = MoveRotatingTileObjects(puzzleNumber);
    return FALSE;
}

bool8 ScrCmd_turnrotatingtileobjects(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    TurnRotatingTileObjects();
    return FALSE;
}

bool8 ScrCmd_initrotatingtilepuzzle(struct ScriptContext *ctx)
{
    u16 isTrickHouse = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    InitRotatingTilePuzzle(isTrickHouse);
    return FALSE;
}

bool8 ScrCmd_freerotatingtilepuzzle(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    FreeRotatingTilePuzzle();
    return FALSE;
}

bool8 ScrCmd_selectapproachingtrainer(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    gSelectedObjectEvent = GetCurrentApproachingTrainerObjectEventId();
    return FALSE;
}

bool8 ScrCmd_lockfortrainer(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if (IsOverworldLinkActive())
    {
        return FALSE;
    }
    else
    {
        if (gObjectEvents[gSelectedObjectEvent].active)
        {
            FreezeForApproachingTrainers();
            SetupNativeScript(ctx, IsFreezeObjectAndPlayerFinished);
        }
        return TRUE;
    }
}

// This command will set a Pokémon's modernFatefulEncounter bit; there is no similar command to clear it.
bool8 ScrCmd_setmodernfatefulencounter(struct ScriptContext *ctx)
{
    bool8 isModernFatefulEncounter = TRUE;
    u16 partyIndex = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    SetMonData(&gParties[B_TRAINER_PLAYER][partyIndex], MON_DATA_MODERN_FATEFUL_ENCOUNTER, &isModernFatefulEncounter);
    return FALSE;
}

bool8 ScrCmd_checkmodernfatefulencounter(struct ScriptContext *ctx)
{
    u16 partyIndex = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = GetMonData(&gParties[B_TRAINER_PLAYER][partyIndex], MON_DATA_MODERN_FATEFUL_ENCOUNTER);
    return FALSE;
}

bool8 ScrCmd_trywondercardscript(struct ScriptContext *ctx)
{
    const u8 *script = GetSavedRamScriptIfValid();

    if (script)
    {
        Script_RequestEffects(SCREFF_V1);

        gRamScriptRetAddr = ctx->scriptPtr;
        ScriptJump(ctx, script);
    }
    return FALSE;
}

// This warp is only used by the Union Room.
// For the warp used by the Aqua Hideout, see DoTeleportTileWarp
bool8 ScrCmd_warpspinenter(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    SetSpinStartFacingDir(GetPlayerFacingDirection());
    DoSpinEnterWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

bool8 ScrCmd_setmonmetlocation(struct ScriptContext *ctx)
{
    u16 partyIndex = VarGet(ScriptReadHalfword(ctx));
    u8 location = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    if (partyIndex < PARTY_SIZE)
        SetMonData(&gParties[B_TRAINER_PLAYER][partyIndex], MON_DATA_MET_LOCATION, &location);
    return FALSE;
}

static void CloseBrailleWindow(void)
{
    ClearStdWindowAndFrame(sBrailleWindowId, TRUE);
    RemoveWindow(sBrailleWindowId);
}

bool8 ScrCmd_buffertrainerclassname(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    enum TrainerClassID trainerClassId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), GetTrainerClassNameFromId(trainerClassId));
    return FALSE;
}

bool8 ScrCmd_buffertrainername(struct ScriptContext *ctx)
{
    u8 stringVarIndex = ScriptReadByte(ctx);
    enum TrainerClassID trainerClassId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    StringCopy(GetStringVar(stringVarIndex), GetTrainerNameFromId(trainerClassId));
    return FALSE;
}

void SetMovingNpcId(u16 npcId)
{
    sMovingNpcId = npcId;
}

bool8 ScrCmd_warpwhitefade(struct ScriptContext *ctx)
{
    u8 mapGroup = ScriptReadByte(ctx);
    u8 mapNum = ScriptReadByte(ctx);
    u8 warpId = ScriptReadByte(ctx);
    u16 x = VarGet(ScriptReadHalfword(ctx));
    u16 y = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE | SCREFF_HARDWARE);

    SetWarpDestination(mapGroup, mapNum, warpId, x, y);
    DoWhiteFadeWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

void ScriptSetDoubleBattleFlag(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    sIsScriptedWildDouble = TRUE;
}

bool8 ScrCmd_removeallitem(struct ScriptContext *ctx)
{
    enum Item itemId = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    u32 count = CountTotalItemQuantityInBag(itemId);
    gSpecialVar_Result = count;
    RemoveBagItem(itemId, count);

    return FALSE;
}

bool8 ScrCmd_getobjectxy(struct ScriptContext *ctx)
{
    u32 localId = VarGet(ScriptReadHalfword(ctx));
    u32 useTemplate = VarGet(ScriptReadHalfword(ctx));
    u32 varIdX = ScriptReadHalfword(ctx);
    u32 varIdY = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varIdX);
    Script_RequestWriteVar(varIdY);

    u16 *pX = GetVarPointer(varIdX);
    u16 *pY = GetVarPointer(varIdY);
    GetObjectPosition(pX, pY, localId, useTemplate);

    return FALSE;
}

bool8 ScrCmd_checkobjectat(struct ScriptContext *ctx)
{
    u32 x = VarGet(ScriptReadHalfword(ctx)) + MAP_OFFSET;
    u32 y = VarGet(ScriptReadHalfword(ctx)) + MAP_OFFSET;
    u32 varId = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    u16 *varPointer = GetVarPointer(varId);

    *varPointer = CheckObjectAtXY(x, y);

    return FALSE;
}

bool8 Scrcmd_getsetpokedexflag(struct ScriptContext *ctx)
{
    enum NationalDexOrder natDexNum = SpeciesToNationalPokedexNum(VarGet(ScriptReadHalfword(ctx)));
    u32 desiredFlag = VarGet(ScriptReadHalfword(ctx));

    if (desiredFlag == FLAG_SET_CAUGHT || desiredFlag == FLAG_SET_SEEN)
        Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);
    else
        Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = GetSetPokedexFlag(natDexNum, desiredFlag);

    if (desiredFlag == FLAG_SET_CAUGHT)
        GetSetPokedexFlag(natDexNum, FLAG_SET_SEEN);

    return FALSE;
}

bool8 Scrcmd_checkspecies(struct ScriptContext *ctx)
{
    enum Species givenSpecies = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = CheckPartyHasSpecies(givenSpecies);

    return FALSE;
}

bool8 Scrcmd_checkspecies_choose(struct ScriptContext *ctx)
{
    enum Species givenSpecies = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gSpecialVar_Result = (GetMonData(&gParties[B_TRAINER_PLAYER][gSpecialVar_0x8004], MON_DATA_SPECIES) == givenSpecies);

    return FALSE;
}

bool8 Scrcmd_getobjectfacingdirection(struct ScriptContext *ctx)
{
    u32 objectId = VarGet(ScriptReadHalfword(ctx));
    u32 varId = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1);
    Script_RequestWriteVar(varId);

    u16 *varPointer = GetVarPointer(varId);

    *varPointer = gObjectEvents[GetObjectEventIdByLocalId(objectId)].facingDirection;

    return FALSE;
}

bool8 ScrCmd_hidefollower(struct ScriptContext *ctx)
{
    bool16 wait = VarGet(ScriptReadHalfword(ctx));
    struct ObjectEvent *obj;

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    if ((obj = ScriptHideFollower()) != NULL && wait)
    {
        sMovingNpcId = obj->localId;
        sMovingNpcMapGroup = obj->mapGroup;
        sMovingNpcMapNum = obj->mapNum;
        SetupNativeScript(ctx, WaitForMovementFinish);
    }

    // Just in case, prevent `applymovement`
    // from hiding the follower again
    if (obj)
        FlagSet(FLAG_SAFE_FOLLOWER_MOVEMENT);

    // execute next script command with no delay
    return TRUE;
}

bool8 ScrCmd_addtime(struct ScriptContext *ctx)
{
    u32 days = ScriptReadWord(ctx);
    u32 hours = ScriptReadWord(ctx);
    u32 minutes = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FakeRtc_AdvanceTimeBy(days, hours, minutes, 0);

    return FALSE;
}

bool8 ScrCmd_adddays(struct ScriptContext *ctx)
{
    u32 days = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FakeRtc_AdvanceTimeBy(days, 0, 0, 0);

    return FALSE;
}

bool8 ScrCmd_addhours(struct ScriptContext *ctx)
{
    u32 hours = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FakeRtc_AdvanceTimeBy(0, hours, 0, 0);

    return FALSE;
}

bool8 ScrCmd_addminutes(struct ScriptContext *ctx)
{
    u32 minutes = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FakeRtc_AdvanceTimeBy(0, 0, minutes, 0);

    return FALSE;
}

bool8 ScrCmd_fwdtime(struct ScriptContext *ctx)
{
    u32 hours = ScriptReadWord(ctx);
    u32 minutes = ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FakeRtc_ForwardTimeTo(hours, minutes, 0);

    return FALSE;
}

bool8 ScrCmd_fwdweekday(struct ScriptContext *ctx)
{
    if (!OW_USE_FAKE_RTC)
        return FALSE;

    struct SiiRtcInfo *rtc = FakeRtc_GetCurrentTime();

    u32 weekdayTarget = ScriptReadWord(ctx);
    u32 daysToAdd = ((weekdayTarget - rtc->dayOfWeek) + WEEKDAY_COUNT) % WEEKDAY_COUNT;

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    FakeRtc_AdvanceTimeBy(daysToAdd, 0, 0, 0);
    return FALSE;
}

static bool32 EventEvolution(enum PartySlot partyIndex)
{
    bool32 canStopEvo = gSpecialVar_0x8000;
    enum Species targetSpecies = GetEvolutionTargetSpecies(&gParties[B_TRAINER_PLAYER][partyIndex], EVO_MODE_SCRIPT_TRIGGER, gSpecialVar_0x8005, NULL, &canStopEvo, CHECK_EVO);
    if (targetSpecies == SPECIES_NONE)
    {
        gSpecialVar_Result = EVO_EVENT_IMPOSSIBLE;
        return FALSE;
    }
    gSpecialVar_Result = EVO_EVENT_SUCCESSFUL;
    GetEvolutionTargetSpecies(&gParties[B_TRAINER_PLAYER][partyIndex], EVO_MODE_SCRIPT_TRIGGER, gSpecialVar_0x8005, NULL, &canStopEvo, DO_EVO);
    BeginEvolutionScene(&gParties[B_TRAINER_PLAYER][partyIndex], targetSpecies, canStopEvo, partyIndex);
    ScriptContext_Stop();
    return TRUE;
}

static void TriggerMultipleEvolutions_Repeatable(void)
{
    u32 triedEvolvingCopy = gTriedEvolving;
    if (gSpecialVar_Result == EVO_EVENT_SUCCESSFUL)
        gSpecialVar_0x8006++;

    gCB2_AfterEvolution = TriggerMultipleEvolutions_Repeatable;
    for (enum PartySlot i = PARTY_SLOT_0; i < gPartiesCount[B_TRAINER_PLAYER]; i++)
    {
        if (!(gTriedEvolving & (1u << i)))
        {
            gTriedEvolving |= 1u << i;
            if (EventEvolution(i))
                return;
        }
    }

    gSpecialVar_Result = gSpecialVar_0x8006;
    if (triedEvolvingCopy != 0)
        SetMainCallback2(CB2_ReturnToFieldContinueScript);

    gTriedEvolving = 0;
}

void Script_TriggerMultipleEvolutions(struct ScriptContext *ctx)
{
    ctx->waitAfterCallNative = TRUE;
    TriggerMultipleEvolutions_Repeatable();
}

void Script_TriggerUniqueEvolution(struct ScriptContext *ctx)
{
    ctx->waitAfterCallNative = TRUE;
    if (gSpecialVar_0x8004 == PARTY_SLOT_CANCEL)
    {
        gSpecialVar_Result = EVO_EVENT_IMPOSSIBLE;
        return;
    }
    assertf(gSpecialVar_0x8004 < PARTY_SIZE, "TriggerEvolution script called with invalid partyIndex %d", gSpecialVar_0x8004)
    {
        gSpecialVar_Result = EVO_EVENT_IMPOSSIBLE;
        return;
    }
    gCB2_AfterEvolution = CB2_ReturnToFieldContinueScript;
    EventEvolution((enum PartySlot)gSpecialVar_0x8004);
}

void Script_EndTrainerCanSeeIf(struct ScriptContext *ctx)
{
    enum ComparisonOperators condition = ScriptReadByte(ctx);
    if (ctx->breakOnTrainerBattle && sScriptConditionTable[condition][ctx->comparisonResult] == 1)
        StopScript(ctx);
}

bool8 ScrCmd_setmoverelearnerstate(struct ScriptContext *ctx)
{
    enum MoveRelearnerStates state = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1);

    gMoveRelearnerState = state;
    return FALSE;
}

bool8 ScrCmd_setstartingstatus(struct ScriptContext *ctx)
{
    enum StartingStatus status = ScriptReadByte(ctx);

    SetStartingStatus(status);

    return FALSE;
}

bool8 ScrCmd_textcolor(struct ScriptContext * ctx)
{
    // gSpecialVar_PrevTextColor = gSpecialVar_TextColor;
    u16 UNUSED gSpecialVar_TextColor = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_HARDWARE);

    return FALSE;
}

bool8 ScrCmd_setworldmapflag(struct ScriptContext * ctx)
{
    u16 value = ScriptReadHalfword(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);
    MapPreview_SetFlag(value);
    return FALSE;
}

bool8 ScrCmd_getbraillestringwidth(struct ScriptContext * ctx)
{
    u8 *msg = (u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (msg == NULL)
        msg = (u8 *)ctx->data[0];

    gSpecialVar_0x8004 = GetStringWidth(FONT_BRAILLE, msg, -1);
    return FALSE;
}

bool8 ScrCmd_safari_enter(struct ScriptContext * ctx)
{
    u8 value = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);
    EnterSafariMode(value);
    return FALSE;
}

bool8 ScrCmd_safari_exit(struct ScriptContext * ctx)
{
    u8 doWarp = ScriptReadByte(ctx);

    ExitSafariMode();
    if (doWarp)
    {
        DoWarp();
        ResetInitialPlayerAvatarState();
        return TRUE;
    }
    return FALSE;
}

bool8 ScrCmd_bringxpicky(struct ScriptContext *ctx)
{
    enum BXPYBattleTypes battleType = ScriptReadHalfword(ctx);
    u32 bringSize = ScriptReadHalfword(ctx);
    u32 pickSize = ScriptReadHalfword(ctx);
    u32 trainerA = VarGet(ScriptReadHalfword(ctx));
    const u8 *loseTextA = (const u8 *)ScriptReadWord(ctx);
    u32 trainerB = VarGet(ScriptReadHalfword(ctx));
    const u8 *loseTextB = (const u8 *)ScriptReadWord(ctx);
    u32 partner = VarGet(ScriptReadHalfword(ctx));

    Script_RequestEffects(SCREFF_V1 | SCREFF_SAVE);

    BXPY_Init(battleType, bringSize, pickSize, trainerA, loseTextA, trainerB, loseTextB, partner);
    return FALSE;
}

bool8 ScrCmd_signmsg(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    gMsgIsSignPost = TRUE;
    return FALSE;
}

bool8 ScrCmd_normalmsg(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    gMsgIsSignPost = FALSE;
    return FALSE;
}

bool8 ScrCmd_shownpcpic(struct ScriptContext *ctx)
{
    u16 species = VarGet(ScriptReadHalfword(ctx));
    u8 x = ScriptReadByte(ctx);
    u8 y = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    FlagSet(FLAG_SHOW_NPC_PICTURE);
    ScriptMenu_ShowPokemonPic(species, x, y);
    return FALSE;
}

bool8 ScrCmd_shownpcpic2(struct ScriptContext *ctx)
{
    u16 species = VarGet(ScriptReadHalfword(ctx));
    u8 x = ScriptReadByte(ctx);
    u8 y = ScriptReadByte(ctx);
    u8 isLeft = ScriptReadByte(ctx);

    Script_RequestEffects(SCREFF_V1);

    FlagSet(FLAG_SHOW_NPC_PICTURE);
    ScriptMenu_ShowPokemonPicSlot2(species, x, y, isLeft);
    return FALSE;
}

bool8 ScrCmd_hidenpc2(struct ScriptContext *ctx)
{
    // The hide function returns a pointer to a function
    // that returns true once the pic is hidden
    bool8 (*func)(void) = ScriptMenu_HidePokemonPicSlot2();

    Script_RequestEffects(SCREFF_V1);

    if (func == NULL)
        return FALSE;
    SetupNativeScript(ctx, func);
    return TRUE;
}

bool8 ScrCmd_blacktext(struct ScriptContext *ctx)
{
    u8 x = ScriptReadByte(ctx);
    u8 y = ScriptReadByte(ctx);
    const u8 *msg = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    FlagSet(FLAG_SHOW_BLACK_TEXT);
    ChangeBgX(0, x << 8, BG_COORD_SET);
    ChangeBgY(0, y << 8, BG_COORD_SET);

    ShowFieldMessage(msg);

    return FALSE;
}

bool8 ScrCmd_closeblacktext(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    LoadMessageBoxAndBorderGfx();
    ChangeBgX(0, 0, BG_COORD_SET);
    ChangeBgY(0, 0, BG_COORD_SET);
    FlagClear(FLAG_SHOW_BLACK_TEXT);
    return FALSE;
}

bool8 ScrCmd_namebox(struct ScriptContext *ctx)
{
    const u8 *name = (const u8 *)ScriptReadWord(ctx);

    Script_RequestEffects(SCREFF_V1);

    if (name == NULL)
        return FALSE;

    ShowHiganbanaNamebox(name);
    return FALSE;
}

bool8 ScrCmd_hidenamebox(struct ScriptContext *ctx)
{
    Script_RequestEffects(SCREFF_V1);

    if (IsHiganbanaNameboxDisplayed())
        ClearHiganbanaNamebox();
    return FALSE;
}

static const struct BgTemplate sCGBgTemplates[] =
{
    {
        .bg = 0,
        .charBaseIndex = 3,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0
    },
    {
        .bg = 2,
        .charBaseIndex = 0,
        .mapBaseIndex = 29,
        .screenSize = 0,
        .paletteMode = 1,
        .priority = 3,
        .baseTile = 0
    },
};

static const struct WindowTemplate sCGWindowTemplates[] =
{
    {
        .bg = 0,
        .tilemapLeft = 3,
        .tilemapTop = 15,
        .width = 24,
        .height = 4,
        .paletteNum = 15,
        .baseBlock = 0x010
    },
    DUMMY_WIN_TEMPLATE,
};

#define PLAY_CG             (0)
#define PLAY_MESSAGE        (1)
#define WAIT_BUTTON         (2)
#define PLAY_FADE           (3)
#define PLAY_END            (4)
#define PAUSE_TIME          (5)

static const u32 sDefaultCG_TileMap[] = INCGFX_U32("graphics/cg/raw.bin", ".lz");
static const u32 sCGA1_Tiles[] = INCGFX_U32("graphics/cg/A1.png", ".8bpp.lz");
static const u16 sCGA1_Pal[] = INCGFX_U16("graphics/cg/A1.png", ".gbapal");
static const u32 sCGA2_Tiles[] = INCGFX_U32("graphics/cg/A2.png", ".8bpp.lz");
static const u16 sCGA2_Pal[] = INCGFX_U16("graphics/cg/A2.png", ".gbapal");
static const u32 sCG1_Tiles[] = INCGFX_U32("graphics/cg/1.png", ".8bpp.lz");
static const u16 sCG1_Pal[] = INCGFX_U16("graphics/cg/1.png", ".gbapal");
static const u32 sCG2_Tiles[] = INCGFX_U32("graphics/cg/2.png", ".8bpp.lz");
static const u16 sCG2_Pal[] = INCGFX_U16("graphics/cg/2.png", ".gbapal");
static const u32 sCG3_Tiles[] = INCGFX_U32("graphics/cg/3.png", ".8bpp.lz");
static const u16 sCG3_Pal[] = INCGFX_U16("graphics/cg/3.png", ".gbapal");
static const u32 sCG4_Tiles[] = INCGFX_U32("graphics/cg/4.png", ".8bpp.lz");
static const u16 sCG4_Pal[] = INCGFX_U16("graphics/cg/4.png", ".gbapal");
static const u32 sCGS1_Tiles[] = INCGFX_U32("graphics/cg/S1.png", ".8bpp.lz");
static const u16 sCGS1_Pal[] = INCGFX_U16("graphics/cg/S1.png", ".gbapal");
static const u32 sCGS2_Tiles[] = INCGFX_U32("graphics/cg/S2.png", ".8bpp.lz");
static const u16 sCGS2_Pal[] = INCGFX_U16("graphics/cg/S2.png", ".gbapal");
static const u32 sCGS3_Tiles[] = INCGFX_U32("graphics/cg/S3.png", ".8bpp.lz");
static const u16 sCGS3_Pal[] = INCGFX_U16("graphics/cg/S3.png", ".gbapal");
static const u32 sCGS4_Tiles[] = INCGFX_U32("graphics/cg/S4.png", ".8bpp.lz");
static const u16 sCGS4_Pal[] = INCGFX_U16("graphics/cg/S4.png", ".gbapal");
static const u32 sCGB1_Tiles[] = INCGFX_U32("graphics/cg/B1.png", ".8bpp.lz");
static const u16 sCGB1_Pal[] = INCGFX_U16("graphics/cg/B1.png", ".gbapal");
static const u32 sCGB2_Tiles[] = INCGFX_U32("graphics/cg/B2.png", ".8bpp.lz");
static const u16 sCGB2_Pal[] = INCGFX_U16("graphics/cg/B2.png", ".gbapal");
static const u32 sCGB3_Tiles[] = INCGFX_U32("graphics/cg/B3.png", ".8bpp.lz");
static const u16 sCGB3_Pal[] = INCGFX_U16("graphics/cg/B3.png", ".gbapal");
static const u32 sCGB4_Tiles[] = INCGFX_U32("graphics/cg/B4.png", ".8bpp.lz");
static const u16 sCGB4_Pal[] = INCGFX_U16("graphics/cg/B4.png", ".gbapal");
static const u32 sCGB5_Tiles[] = INCGFX_U32("graphics/cg/B5.png", ".8bpp.lz");
static const u16 sCGB5_Pal[] = INCGFX_U16("graphics/cg/B5.png", ".gbapal");
static const u32 sCGB6_Tiles[] = INCGFX_U32("graphics/cg/B6.png", ".8bpp.lz");
static const u16 sCGB6_Pal[] = INCGFX_U16("graphics/cg/B6.png", ".gbapal");
static const u32 sCGC1_Tiles[] = INCGFX_U32("graphics/cg/C1.png", ".8bpp.lz");
static const u16 sCGC1_Pal[] = INCGFX_U16("graphics/cg/C1.png", ".gbapal");
static const u32 sCGC2_Tiles[] = INCGFX_U32("graphics/cg/C2.png", ".8bpp.lz");
static const u16 sCGC2_Pal[] = INCGFX_U16("graphics/cg/C2.png", ".gbapal");
static const u32 sCGC3_Tiles[] = INCGFX_U32("graphics/cg/C3.png", ".8bpp.lz");
static const u16 sCGC3_Pal[] = INCGFX_U16("graphics/cg/C3.png", ".gbapal");
static const u32 sCGD1_Tiles[] = INCGFX_U32("graphics/cg/D1.png", ".8bpp.lz");
static const u16 sCGD1_Pal[] = INCGFX_U16("graphics/cg/D1.png", ".gbapal");
static const u32 sCGD2_Tiles[] = INCGFX_U32("graphics/cg/D2.png", ".8bpp.lz");
static const u16 sCGD2_Pal[] = INCGFX_U16("graphics/cg/D2.png", ".gbapal");
static const u32 sCGD3_Tiles[] = INCGFX_U32("graphics/cg/D3.png", ".8bpp.lz");
static const u16 sCGD3_Pal[] = INCGFX_U16("graphics/cg/D3.png", ".gbapal");
static const u32 sCGD4_Tiles[] = INCGFX_U32("graphics/cg/D4.png", ".8bpp.lz");
static const u16 sCGD4_Pal[] = INCGFX_U16("graphics/cg/D4.png", ".gbapal");
static const u32 sCGD5_Tiles[] = INCGFX_U32("graphics/cg/D5.png", ".8bpp.lz");
static const u16 sCGD5_Pal[] = INCGFX_U16("graphics/cg/D5.png", ".gbapal");
static const u32 sCGE1_Tiles[] = INCGFX_U32("graphics/cg/E1.png", ".8bpp.lz");
static const u16 sCGE1_Pal[] = INCGFX_U16("graphics/cg/E1.png", ".gbapal");
static const u32 sCGE2_Tiles[] = INCGFX_U32("graphics/cg/E2.png", ".8bpp.lz");
static const u16 sCGE2_Pal[] = INCGFX_U16("graphics/cg/E2.png", ".gbapal");
static const u32 sCGF1_Tiles[] = INCGFX_U32("graphics/cg/F1.png", ".8bpp.lz");
static const u16 sCGF1_Pal[] = INCGFX_U16("graphics/cg/F1.png", ".gbapal");
static const u32 sCGG1_Tiles[] = INCGFX_U32("graphics/cg/G1.png", ".8bpp.lz");
static const u16 sCGG1_Pal[] = INCGFX_U16("graphics/cg/G1.png", ".gbapal");
static const u32 sCGG2_Tiles[] = INCGFX_U32("graphics/cg/G2.png", ".8bpp.lz");
static const u16 sCGG2_Pal[] = INCGFX_U16("graphics/cg/G2.png", ".gbapal");
static const u32 sCGG3_Tiles[] = INCGFX_U32("graphics/cg/G3.png", ".8bpp.lz");
static const u16 sCGG3_Pal[] = INCGFX_U16("graphics/cg/G3.png", ".gbapal");
static const u32 sCGH1_Tiles[] = INCGFX_U32("graphics/cg/H1.png", ".8bpp.lz");
static const u16 sCGH1_Pal[] = INCGFX_U16("graphics/cg/H1.png", ".gbapal");
static const u32 sCGJ1_Tiles[] = INCGFX_U32("graphics/cg/J1.png", ".8bpp.lz");
static const u16 sCGJ1_Pal[] = INCGFX_U16("graphics/cg/J1.png", ".gbapal");
static const u32 sCGK1_Tiles[] = INCGFX_U32("graphics/cg/K1.png", ".8bpp.lz");
static const u16 sCGK1_Pal[] = INCGFX_U16("graphics/cg/K1.png", ".gbapal");
static const u32 sCGK2_Tiles[] = INCGFX_U32("graphics/cg/K2.png", ".8bpp.lz");
static const u16 sCGK2_Pal[] = INCGFX_U16("graphics/cg/K2.png", ".gbapal");
static const u32 sCGK3_Tiles[] = INCGFX_U32("graphics/cg/K3.png", ".8bpp.lz");
static const u16 sCGK3_Pal[] = INCGFX_U16("graphics/cg/K3.png", ".gbapal");
static const u32 sCGZ_Tiles[] = INCGFX_U32("graphics/cg/Z.png", ".8bpp.lz");
static const u16 sCGZ_Pal[] = INCGFX_U16("graphics/cg/Z.png", ".gbapal");
static const u32 sCGI1_Tiles[] = INCGFX_U32("graphics/cg/I1.png", ".8bpp.lz");
static const u16 sCGI1_Pal[] = INCGFX_U16("graphics/cg/I1.png", ".gbapal");
static const u32 sCGI2_Tiles[] = INCGFX_U32("graphics/cg/I2.png", ".8bpp.lz");
static const u16 sCGI2_Pal[] = INCGFX_U16("graphics/cg/I2.png", ".gbapal");
static const u32 sCGI3_Tiles[] = INCGFX_U32("graphics/cg/I3.png", ".8bpp.lz");
static const u16 sCGI3_Pal[] = INCGFX_U16("graphics/cg/I3.png", ".gbapal");
static const u32 sCGI4_Tiles[] = INCGFX_U32("graphics/cg/I4.png", ".8bpp.lz");
static const u16 sCGI4_Pal[] = INCGFX_U16("graphics/cg/I4.png", ".gbapal");
static const u32 sCGI5_Tiles[] = INCGFX_U32("graphics/cg/I5.png", ".8bpp.lz");
static const u16 sCGI5_Pal[] = INCGFX_U16("graphics/cg/I5.png", ".gbapal");
static const u32 sCGL1_Tiles[] = INCGFX_U32("graphics/cg/L1.png", ".8bpp.lz");
static const u16 sCGL1_Pal[] = INCGFX_U16("graphics/cg/L1.png", ".gbapal");
static const u32 sCGL2_Tiles[] = INCGFX_U32("graphics/cg/L2.png", ".8bpp.lz");
static const u16 sCGL2_Pal[] = INCGFX_U16("graphics/cg/L2.png", ".gbapal");

struct CGEntry
{
    const u32 *tiles;
    const u16 *pal;
};

static const struct CGEntry sCGTable[] =
{
    [0]  = {sCG1_Tiles, sCG1_Pal},
    [1]  = {sCG2_Tiles, sCG2_Pal},
    [2]  = {sCG3_Tiles, sCG3_Pal},
    [3]  = {sCG4_Tiles, sCG4_Pal},
    [4]  = {sCGS1_Tiles, sCGS1_Pal},
    [5]  = {sCGS2_Tiles, sCGS2_Pal},
    [6]  = {sCGS3_Tiles, sCGS3_Pal},
    [7]  = {sCGS4_Tiles, sCGS4_Pal},
    [8]  = {sCGA1_Tiles, sCGA1_Pal},
    [9]  = {sCGA2_Tiles, sCGA2_Pal},
    [10] = {sCGB1_Tiles, sCGB1_Pal},
    [11] = {sCGB2_Tiles, sCGB2_Pal},
    [12] = {sCGB3_Tiles, sCGB3_Pal},
    [13] = {sCGB4_Tiles, sCGB4_Pal},
    [14] = {sCGB5_Tiles, sCGB5_Pal},
    [15] = {sCGB6_Tiles, sCGB6_Pal},
    [16] = {sCGC1_Tiles, sCGC1_Pal},
    [17] = {sCGC2_Tiles, sCGC2_Pal},
    [18] = {sCGC3_Tiles, sCGC3_Pal},
    [19] = {sCGD1_Tiles, sCGD1_Pal},
    [20] = {sCGD2_Tiles, sCGD2_Pal},
    [21] = {sCGD3_Tiles, sCGD3_Pal},
    [22] = {sCGD4_Tiles, sCGD4_Pal},
    [23] = {sCGD5_Tiles, sCGD5_Pal},
    [24] = {sCGE1_Tiles, sCGE1_Pal},
    [25] = {sCGE2_Tiles, sCGE2_Pal},
    [26] = {sCGF1_Tiles, sCGF1_Pal},
    [27] = {sCGG1_Tiles, sCGG1_Pal},
    [28] = {sCGG2_Tiles, sCGG2_Pal},
    [29] = {sCGG3_Tiles, sCGG3_Pal},
    [30] = {sCGH1_Tiles, sCGH1_Pal},
    [31] = {sCGJ1_Tiles, sCGJ1_Pal},
    [34] = {sCGK1_Tiles, sCGK1_Pal},
    [35] = {sCGK2_Tiles, sCGK2_Pal},
    [36] = {sCGK3_Tiles, sCGK3_Pal},
    [37] = {sCGZ_Tiles, sCGZ_Pal},
    [38] = {sCGI1_Tiles, sCGI1_Pal},
    [39] = {sCGI2_Tiles, sCGI2_Pal},
    [40] = {sCGI3_Tiles, sCGI3_Pal},
    [41] = {sCGI4_Tiles, sCGI4_Pal},
    [42] = {sCGI5_Tiles, sCGI5_Pal},
    [43] = {sCGL1_Tiles, sCGL1_Pal},
    [44] = {sCGL2_Tiles, sCGL2_Pal},
};

static const u8 *const sCGMessage[] =
{
    // [0] = COMPOUND_STRING("?:如果时间能永远\n停留在这个时刻就好了。\p洛汐:是啊。"),
    [0] = COMPOUND_STRING("???: If only time could\nfreeze at this moment forever.\pLuo Xi: Yeah."),
    // [1] = COMPOUND_STRING("洛汐:你知道启明星吗？\n就是在太阳升起前，\l最后那颗最亮的星星。\p?:当然知道啊。"),
    [1] = COMPOUND_STRING("Luo Xi: Do you know the Morning Star?\nThe last and brightest star\lbefore the sun rises.\p?: Of course I do."),
    // [2] = COMPOUND_STRING("洛汐:那……在未来的某一天，\n如果我遇到危机，\l你会像启明星一样，\l将我从黑暗中拯救出来吗？”\p?:嗯，当然会啦。\n你也要当我的启明星公主，\l如果我哪天不小心踏入了黑暗，\l你也要来拯救我哦。"),
    [2] = COMPOUND_STRING("Luo Xi: Then... someday in the future,\nif I'm ever in danger,\lwill you be like the Morning Star\land save me from the darkness?\p???: Yeah, of course I will.\nAnd you'll be my Morning Star Princess too--\lif I ever slip into the darkness,\lyou have to come save me too."),
    // [3] = COMPOUND_STRING("洛汐:那说好了，不许反悔。\p?:嗯，当然。"),
    [3] = COMPOUND_STRING("Luo Xi: It's a promise--no taking it back.\p?: Yeah, of course."),
    // [4] = COMPOUND_STRING("洛汐:这是哪儿？\n我的名字……\l什么都想不起来……"),
    [4] = COMPOUND_STRING("Luo Xi: Where am I?\nMy name...\lI can't remember anything..."),
    // [5] = COMPOUND_STRING("洛汐:前面是什么地方……"),
    [5] = COMPOUND_STRING("Luo Xi: What is that place up ahead..."),
    // [6] = COMPOUND_STRING("凯伊:我是来跟你谈\n洛汐的事情的……"),
    [6] = COMPOUND_STRING("Kai Yi: I came here to talk to you\nabout Luo Xi..."),
    // [7] = COMPOUND_STRING("琰星:明明就是个废物……"),
    [7] = COMPOUND_STRING("Yan Xing: You're nothing but a loser..."),
    // [8] = COMPOUND_STRING("凯伊:!!!!!!!!!!!!"),
    [8] = COMPOUND_STRING("Kai Yi: !!!!!!!!!!!!"),
    // [9] = COMPOUND_STRING("………………………………"),
    [9] = COMPOUND_STRING("............"),
    // [10] = COMPOUND_STRING("琰星:(他拿出来他的手机，\n打开了一个视频放在了凯伊眼前。)"),
    [10] = COMPOUND_STRING("Yan Xing: (He pulls out his phone,\nopens a video, and holds it in front of Kai Yi.)"),
    // [11] = COMPOUND_STRING("凯伊:你这个混蛋！\n你竟然敢对洛汐做这种事！\l你把洛汐当成什么了！\l我一定要让你付出代价！"),
    [11] = COMPOUND_STRING("Kai Yi: You bastard!\nHow dare you do that to Luo Xi!\lWhat do you even take her for?!\lI'll make you pay for this!"),
    // [12] = COMPOUND_STRING("琰星:喂……你出够气了吧……\n你知道吗？如果你泄露出去……\l倒霉的可是洛汐啊，\l你不怕我手里的东西泄露出去吗？"),
    [12] = COMPOUND_STRING("Yan Xing: Hey... vented enough yet...?\nYou know, if you leak this...\lLuo Xi's the one who'll suffer.\lAren't you afraid what I have will get out?"),
    // [13] = COMPOUND_STRING("琰星:(站起身来，\n从凯伊的口袋里拿出手机)\l哈哈哈哈！！\l而且，你做的这些事情\l可是小偷才会做的啊！\l你居然偷我的手机，还查看我的隐私。\l我知道你喜欢洛汐，\l但是！不管你怎么揍我，\l我都不会和洛汐分手的！\l不管你再怎么喜欢洛汐，\l用暴力手段是无法获得真爱的呀！\p凯伊:(刚刚偷偷把手机\n放我口袋里的吗？\l事到如今，玩这种把戏……)\p洛汐……你还是早点\n和这个人渣分手比较好！\p洛汐:你才是人渣吧？\p围观群众:小偷啊。\n围观群众:暴力狂滚出去，丢人！"),
    [13] = COMPOUND_STRING("Yan Xing: (Gets up and pulls his phone\nout of Kai Yi's pocket)\lHahaha!!\lBesides, what you did\lis something only a thief would do!\lYou actually stole my phone and pried into my privacy.\lI know you like Luo Xi,\lbut no matter how much you beat me,\lI'm never breaking up with her!\lNo matter how much you love Luo Xi,\lyou can't win true love with violence!\pKai Yi: (He slipped his phone into my pocket\njust now?\lEven now, pulling a trick like this...)\pLuo Xi... you really should\nbreak up with this scumbag right away!\pLuo Xi: Aren't you the scumbag here?\pBystander: What a thief.\nBystander: Get out of here, violent creep! Disgraceful!"),
    // [14] = COMPOUND_STRING("凯伊:洛汐！和他在一起\n你没有发现不对劲吗？\l你应该有感觉的吧？\p洛汐:不对劲的是你吧？\n(洛汐眼角凝聚着泪珠)"),
    [14] = COMPOUND_STRING("Kai Yi: Luo Xi! Being with him,\nhaven't you noticed something's wrong?\lYou must have felt it, right?\pLuo Xi: The one acting wrong is you, isn't it?\n(Tears gather at the corners of Luo Xi's eyes.)"),
    // [15] = COMPOUND_STRING("凯伊:可恶……………………\n怎么会这样……\l(凯伊跪倒在地上，泪流满面)"),
    [15] = COMPOUND_STRING("Kai Yi: Damn it........\nHow could this happen...\l(Kai Yi drops to his knees, tears streaming down his face.)"),
    // [16] = COMPOUND_STRING("洛汐:呜呜呜呜……\n不要打了，疼……"),
    [16] = COMPOUND_STRING("Luo Xi: (Sob)...\nStop hitting me, it hurts..."),
    // [17] = COMPOUND_STRING("洛汐:凯伊……我该怎么办……\n我好害怕……"),
    [17] = COMPOUND_STRING("Luo Xi: Kai Yi... what should I do...\nI'm so scared..."),
    // [18] = COMPOUND_STRING("(洛汐悲伤的啜咽声在屋内环绕)"),
    [18] = COMPOUND_STRING("(Luo Xi's sorrowful sobbing echoes throughout the room.)"),
    // [19] = COMPOUND_STRING("洛曼:\n反正你也成为祭品要死了……\l(她一边说出这样的话，\l一边对洛汐下了很重的手)"),
    [19] = COMPOUND_STRING("Luo Man:\nYou're going to die as a sacrifice anyway...\l(As she says those words,\lshe strikes Luo Xi brutally.)"),
    // [20] = COMPOUND_STRING("(洛汐倒在地上奄奄一息，\n在拳打脚踢中直到断气……)"),
    [20] = COMPOUND_STRING("(Luo Xi lies on the floor barely breathing,\nbeaten and kicked until her last breath...)"),
    // [21] = COMPOUND_STRING("(随着回忆仿佛回到了那天一般，\n陷入在暴力中已经感觉不到任何痛觉，\l只是临死的那一刻，\l还在幻想着凯伊会来拯救自己。)"),
    [21] = COMPOUND_STRING("(As the memory drags her back to that day,\nnumbed by the violence until she can no longer feel pain,\leven at the moment of death,\lshe still dreamed that Kai Yi would come save her.)"),
    // [22] = COMPOUND_STRING("(最后一刻在幻觉中，\n看到了凯伊到身影，\l拉着自己的手。"),
    [22] = COMPOUND_STRING("(In her final moment, through a hallucination,\nshe saw Kai Yi's silhouette\ltaking her by the hand.)"),
    // [23] = COMPOUND_STRING("(飞奔着逃离了这个地方……)"),
    [23] = COMPOUND_STRING("(Running desperately away from that place...)"),
    // [24] = COMPOUND_STRING("洛汐:这个背影……"),
    [24] = COMPOUND_STRING("Luo Xi: That figure from behind..."),
    // [25] = COMPOUND_STRING("洛曼:由你来代替我的话……\n我就不用去死了……"),
    [25] = COMPOUND_STRING("Luo Man: If you take my place...\nthen I won't have to die..."),
    // [26] = COMPOUND_STRING("信件:晚上可以到我家附近吗？\n我有点事情想跟你说……\l我经常被我妈殴打，\l我不敢让别人看到身上的伤，\p一直以来都藏的很好，\n但是我感觉已经要忍受到极限了，\l如果我是你的启明星公主，\l你可以来拯救我吗？"),
    [26] = COMPOUND_STRING("Letter: Could you come near my house tonight?\nThere's something I want to tell you...\lMy mom beats me all the time,\land I'm afraid to let anyone see the bruises.\pI've always hidden them well,\nbut I feel like I'm reaching my limit.\lIf I'm your Morning Star Princess,\lcould you come save me?"),
    // [27] = COMPOUND_STRING("晓暄:凯伊……\n我一直……很喜欢你。\l你愿意……和我交往吗？"),
    [27] = COMPOUND_STRING("Xiao Xuan: Kai Yi...\nI've always... really liked you.\lWill you... go out with me?"),
    // [28] = COMPOUND_STRING("凯伊:晓暄，谢谢你……\n能被你这样认可。\l但是，对不起……我的心意，\l早已全部交给了洛汐……"),
    [28] = COMPOUND_STRING("Kai Yi: Xiao Xuan, thank you...\nfor thinking so highly of me.\lBut I'm sorry... my heart\lalready belongs entirely to Luo Xi..."),
    // [29] = COMPOUND_STRING("洛汐:晓暄也喜欢凯伊么……"),
    [29] = COMPOUND_STRING("Luo Xi: Xiao Xuan liked Kai Yi too..."),
    // [30] = COMPOUND_STRING("洛曼:犯错的孩子……\n需要好好纠正过来才行……"),
    [30] = COMPOUND_STRING("Luo Man: A child who makes mistakes...\nneeds to be properly corrected..."),
    // [31] = COMPOUND_STRING("洛汐:这是琰星和……\n他居然背着我……"),
    [31] = COMPOUND_STRING("Luo Xi: That's Yan Xing and...\nHe actually went behind my back..."),
    // [32] = COMPOUND_STRING("琰星:怎么样？心动了没有？\n我今天约好她晚上来我家玩了，\l她一定会来的，你也过来吧，\l我可以让你玩几回哦，\l只要你对我的事情保密的话……"),
    [32] = COMPOUND_STRING("Yan Xing: Well? Tempted yet?\nI invited her over to my place tonight,\land she's definitely coming. Come over too--\lI'll let you have your fun with her,\las long as you keep quiet about my business..."),
    // [33] = COMPOUND_STRING("琰星:(哎呀，你刚刚仅仅是\n想象了一下就一定那个了吧？\l如果她不愿意的话，来硬的也……"),
    [33] = COMPOUND_STRING("Yan Xing: (Oh come on, just picturing it\nalready got you worked up, didn't it?\lAnd if she refuses, we can always force her...)"),
    // [34] = COMPOUND_STRING("洛汐:嗯，是我，\n所有的事情我都知道了。\l不要哭，笑起来，\l一定很痛吧。"),
    [34] = COMPOUND_STRING("Luo Xi: Yes, it's me.\nI know everything now.\lDon't cry--smile for me.\lIt must have hurt so much."),
    // [35] = COMPOUND_STRING("洛汐:谢谢你还记得\n启明星公主的约定，\l当初要不是晓暄的阻挠，\l或许我们会很要好，\l甚至我们会……\l总之会有无限的可能吧。\l十年了，被困在这个地方，\l你一定很累了吧，\l我们的约定，还有我承诺的那部分，\l我也要将你从黑暗中拯救出来，\l让我们完成十年前未完成的祭祀，\l然后走向往生……\l希望在来生，\l我们可以拥有一个完美的结局……"),
    [35] = COMPOUND_STRING("Luo Xi: Thank you for still remembering\nthe Morning Star Princess promise.\lIf Xiao Xuan hadn't interfered back then,\lmaybe we would have grown close,\lor even...\lThere would have been endless possibilities.\lTen years trapped in this place--\lyou must be exhausted.\lFor our promise, and my side of the vow,\lI will save you from the darkness too.\lLet's finish the ritual left undone ten years ago,\land move on to the afterlife...\lI hope in our next life,\lwe can have a perfect ending..."),
    // [36] = COMPOUND_STRING("()"),
    [36] = COMPOUND_STRING("()"),
    // [37] = COMPOUND_STRING("某个早晨，\n偷偷跑出去玩的少女\l在森林里邂逅了少年，\l那是自小就被称为\l恶魔怪物的少年，\l自幼父母双亡，\l独自一人在森林里生活。\l那天，他们玩耍的很开心，\l直到黄昏才回家。\l之后，少女经常跑出来找少年玩。"),
    [37] = COMPOUND_STRING("One morning,\na girl who snuck out to play\lmet a boy in the forest--\la boy called a demon monster\lsince childhood.\lOrphaned young,\lhe lived alone in the woods.\lThat day they played happily\luntil dusk before going home.\lAfter that, the girl often snuck out to visit him."),
    // [38] = COMPOUND_STRING("但是，有一天，\n这件事被国王知道了，\l他下令逮捕了少年，但在少女要挟下，\l国王放男孩回去了。"),
    [38] = COMPOUND_STRING("However, one day,\nthe King found out about this.\lHe ordered the boy arrested, but under the girl's threat,\lthe King let the boy go."),
    // [39] = COMPOUND_STRING("之后国王秘密逮捕少年\n准备流放到世外之岛。\l这件事被少女知道了，\l连夜从城堡逃出，\l躲到流放之船上。"),
    [39] = COMPOUND_STRING("Later, the King secretly arrested the boy\nto exile him to a remote island.\lLearning of this, the girl\lfled the castle in the dead of night\land stowed away on the exile ship."),
    // [40] = COMPOUND_STRING("一个是阿尔法王国国王的傀儡少女，\n一个是从出生就不被允许存在的怪物。\l两个孩子最后的那一段旅程:\l丑陋不堪地挣扎求生，\l疼痛逐步侵染的慢性死亡，\l在绝境中任然挣扎着想要紧握在一起的双手，\l一起浅唱的那首仅存的记忆中的童谣，\l最后遗留的是2人相偎的臂怀。"),
    [40] = COMPOUND_STRING("One was the puppet girl of the King of Alpha,\nthe other a monster forbidden to exist since birth.\lTheir final journey together:\la desperate, ugly struggle to survive,\la slow death as pain crept through them,\lhands still straining to clasp each other in despair,\lsoftly humming the only nursery rhyme left in memory,\lleaving behind only two children curled in each other's arms."),
    // [41] = COMPOUND_STRING("他们死后，\nGHOST席卷了整个阿尔法大陆。"),
    [41] = COMPOUND_STRING("After their deaths,\nGHOST swept across the entire Alpha continent."),
    // [42] = COMPOUND_STRING("仪式失败再次导致了\n大范围的灾厄事件……"),
    [42] = COMPOUND_STRING("The failed ritual once again triggered\na widespread catastrophe..."),
    // [43] = COMPOUND_STRING("洛汐:在这里…不好吧？\n万一有人…\p琰星:怕什么？\n就是这里…才够刺激…"),
    [43] = COMPOUND_STRING("Luo Xi: Here...? Isn't this bad?\nWhat if someone sees...\pYan Xing: What are you afraid of?\nDoing it right here... makes it thrilling..."),
    // [44] = COMPOUND_STRING("洛汐:……嗯哼…\p琰星:对，就这样…宝贝，叫出来…\n啊……啊啊……\l洛汐，你真棒……\l比我想象中的还要厉害……\l叫我的名字…\l让我听听…你有多动情…"),
    [44] = COMPOUND_STRING("Luo Xi: ...Mmh...\pYanxing: Yes, just like that... babe, let it out...\nAh... aah...\lLuo Xi, you're amazing...\lEven better than I imagined...\lSay my name...\lLet me hear... how into it you are..."),
};

static const u8 sCGAnimList[][60] =
{
    [0] = {
        PLAY_CG, 0,
        PLAY_MESSAGE, 0,
        WAIT_BUTTON, 0,
        PLAY_CG, 1,
        PLAY_MESSAGE, 1,
        WAIT_BUTTON, 0,
        PLAY_CG, 2,
        PLAY_MESSAGE, 2,
        WAIT_BUTTON, 0,
        PLAY_CG, 3,
        PLAY_MESSAGE, 3,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [1] = {
        PLAY_CG, 8,
        PLAY_MESSAGE, 4,
        WAIT_BUTTON, 0,
        PLAY_CG, 9,
        PLAY_MESSAGE, 5,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [2] = {
        PLAY_CG, 4,
        PLAY_MESSAGE, 6,
        WAIT_BUTTON, 0,
        PLAY_CG, 5,
        PLAY_MESSAGE, 7,
        WAIT_BUTTON, 0,
        PLAY_CG, 6,
        PLAY_MESSAGE, 8,
        WAIT_BUTTON, 0,
        PLAY_CG, 7,
        PLAY_MESSAGE, 9,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [3] = {
        PLAY_CG, 10,
        PLAY_MESSAGE, 10,
        WAIT_BUTTON, 0,
        PLAY_MESSAGE, 32,
        WAIT_BUTTON, 0,
        PLAY_MESSAGE, 33,
        WAIT_BUTTON, 0,
        PLAY_CG, 11,
        PLAY_MESSAGE, 11,
        WAIT_BUTTON, 0,
        PLAY_CG, 12,
        PLAY_MESSAGE, 12,
        WAIT_BUTTON, 0,
        PLAY_CG, 13,
        PLAY_MESSAGE, 13,
        WAIT_BUTTON, 0,
        PLAY_CG, 14,
        PLAY_MESSAGE, 14,
        WAIT_BUTTON, 0,
        PLAY_CG, 15,
        PLAY_MESSAGE, 15,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [4] = {
        PLAY_CG, 16,
        PLAY_MESSAGE, 16,
        WAIT_BUTTON, 0,
        PLAY_CG, 18,
        PLAY_MESSAGE, 18,
        WAIT_BUTTON, 0,
        PLAY_CG, 17,
        PLAY_MESSAGE, 17,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [5] = {
        PLAY_CG, 19,
        PLAY_MESSAGE, 19,
        WAIT_BUTTON, 0,
        PLAY_CG, 20,
        PLAY_MESSAGE, 20,
        WAIT_BUTTON, 0,
        PLAY_CG, 21,
        PLAY_MESSAGE, 21,
        WAIT_BUTTON, 0,
        PLAY_CG, 22,
        PLAY_MESSAGE, 22,
        WAIT_BUTTON, 0,
        PLAY_CG, 23,
        PLAY_MESSAGE, 23,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [6] = {
        PLAY_CG, 24,
        PLAY_MESSAGE, 24,
        WAIT_BUTTON, 0,
        PLAY_CG, 25,
        PLAY_MESSAGE, 25,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [7] = {
        PLAY_CG, 26,
        PLAY_MESSAGE, 26,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [8] = {
        PLAY_CG, 27,
        PLAY_MESSAGE, 27,
        WAIT_BUTTON, 0,
        PLAY_CG, 28,
        PLAY_MESSAGE, 28,
        WAIT_BUTTON, 0,
        PLAY_CG, 29,
        PLAY_MESSAGE, 29,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [9] = {
        PLAY_CG, 30,
        PLAY_MESSAGE, 30,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [10] = {
        PLAY_CG, 31,
        PLAY_MESSAGE, 31,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [11] = {
        PLAY_CG, 34,
        PLAY_MESSAGE, 34,
        WAIT_BUTTON, 0,
        PLAY_CG, 35,
        PLAY_MESSAGE, 35,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [12] = {
        PLAY_CG, 37,
        WAIT_BUTTON, 0,
        PAUSE_TIME, 0,
    },
    [13] = {
        PLAY_CG, 38,
        PLAY_MESSAGE, 37,
        WAIT_BUTTON, 0,
        PLAY_CG, 39,
        PLAY_MESSAGE, 38,
        WAIT_BUTTON, 0,
        PLAY_CG, 40,
        PLAY_MESSAGE, 39,
        WAIT_BUTTON, 0,
        PLAY_CG, 41,
        PLAY_MESSAGE, 40,
        WAIT_BUTTON, 0,
        PLAY_CG, 42,
        PLAY_MESSAGE, 41,
        WAIT_BUTTON, 0,
        PLAY_END
    },
    [14] = {
        PLAY_CG, 42,
        PLAY_MESSAGE, 42,
        WAIT_BUTTON, 0,
        PLAY_CG, 37,
        WAIT_BUTTON, 0,
        PAUSE_TIME, 0,
    },
    [15] = {
        PLAY_CG, 43,
        PLAY_MESSAGE, 43,
        WAIT_BUTTON, 0,
        PLAY_CG, 44,
        PLAY_MESSAGE, 44,
        WAIT_BUTTON, 0,
        PLAY_END
    },
};

static void Task_ReadCMD(u8 taskId);

static void VblankCB_ShowCG(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void CB2_ShowCGWait(void)
{
    RunTasks();
    DoScheduledBgTilemapCopiesToVram();
    UpdatePaletteFade();
}

static void CB2_ShowCG(void)
{
    u8 cgindex;
    u8 taskID;

    SetVBlankCallback(NULL);

    SetGpuReg(REG_OFFSET_DISPCNT, 0);
    SetGpuReg(REG_OFFSET_BG3CNT, 0);
    SetGpuReg(REG_OFFSET_BG2CNT, 0);
    SetGpuReg(REG_OFFSET_BG1CNT, 0);
    SetGpuReg(REG_OFFSET_BG0CNT, 0);

    ChangeBgX(0, 0, BG_COORD_SET);
    ChangeBgY(0, 0, BG_COORD_SET);
    ChangeBgX(1, 0, BG_COORD_SET);
    ChangeBgY(1, 0, BG_COORD_SET);
    ChangeBgX(2, 0, BG_COORD_SET);
    ChangeBgY(2, 0, BG_COORD_SET);
    ChangeBgX(3, 0, BG_COORD_SET);
    ChangeBgY(3, 0, BG_COORD_SET);

    DmaFill16(3, 0, VRAM, VRAM_SIZE);
    DmaFill32(3, 0, OAM, OAM_SIZE);
    DmaFill16(3, 0, PLTT, PLTT_SIZE);

    cgindex = sCGAnimList[gSpecialVar_0x8004][1];

    DecompressDataWithHeaderVram(sDefaultCG_TileMap, (void *)(BG_SCREEN_ADDR(29)));
    DecompressDataWithHeaderVram(sCGTable[cgindex].tiles, (void *)(BG_CHAR_ADDR(0)));

    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sCGBgTemplates, ARRAY_COUNT(sCGBgTemplates));

    ScanlineEffect_Stop();
    ResetTasks();
    ResetSpriteData();
    ResetPaletteFade();
    FreeAllSpritePalettes();
    ResetAllPicSprites();

    InitWindows(sCGWindowTemplates);
    DeactivateAllTextPrinters();

    LoadPalette(sCGTable[cgindex].pal, BG_PLTT_ID(0), 15 * 32);
    LoadPalette(GetOverworldTextboxPalettePtr(), BG_PLTT_ID(15), PLTT_SIZE_4BPP);
    BeginNormalPaletteFade(PALETTES_ALL, 0, 0x10, 0, 0);

    EnableInterrupts(DISPSTAT_VBLANK);
    SetVBlankCallback(VblankCB_ShowCG);
    SetMainCallback2(CB2_ShowCGWait);
    taskID = CreateTask(Task_ReadCMD, 0);
    gTasks[taskID].data[0] = 2;

    SetGpuReg(REG_OFFSET_WININ, WININ_WIN0_BG_ALL | WININ_WIN0_OBJ | WININ_WIN0_CLR);
    SetGpuReg(REG_OFFSET_WINOUT, WINOUT_WIN01_BG_ALL | WINOUT_WIN01_OBJ);
    SetGpuReg(REG_OFFSET_WIN0H, WIN_RANGE(10, 230));
    SetGpuReg(REG_OFFSET_WIN0V, WIN_RANGE(115, 155));
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP | DISPCNT_WIN0_ON);
    SetGpuReg(REG_OFFSET_BLDCNT, BLDCNT_TGT1_BG1 | BLDCNT_TGT1_BG2 | BLDCNT_TGT1_BG3 | BLDCNT_EFFECT_DARKEN);
    SetGpuReg(REG_OFFSET_BLDY, 7);

    ShowBg(0);
    ShowBg(2);
}

static void Task_ChangeCG(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        DecompressDataWithHeaderVram(sDefaultCG_TileMap, (void *)(BG_SCREEN_ADDR(29)));
        DecompressDataWithHeaderVram(sCGTable[gTasks[taskId].data[1]].tiles, (void *)(BG_CHAR_ADDR(0)));
        LoadPalette(sCGTable[gTasks[taskId].data[1]].pal, BG_PLTT_ID(0), 15 * 32);
        BeginNormalPaletteFade(PALETTES_ALL, 0, 0x10, 0, 0);
        gTasks[taskId].func = Task_ReadCMD;
    }
}

static void Task_PlayMessage(u8 taskId)
{
    if (RunTextPrintersAndIsPrinter0Active())
        return;

    if (JOY_NEW(A_BUTTON | B_BUTTON))
    {
        SetGpuReg(REG_OFFSET_BLDCNT, BLDCNT_TGT1_BG1 | BLDCNT_TGT1_BG2 | BLDCNT_TGT1_BG3 | BLDCNT_EFFECT_NONE);
        HideBg(0);
        FillWindowPixelBuffer(0, PIXEL_FILL(0));
        PutWindowTilemap(0);
        CopyWindowToVram(0, COPYWIN_FULL);
        gTasks[taskId].func = Task_ReadCMD;
    }
}

static void Task_WaitFadeAndButton(u8 taskId)
{
    if (JOY_NEW(A_BUTTON | B_BUTTON))
    {
        gTasks[taskId].func = Task_ReadCMD;
    }
}

static const u8 sCGText_Color[] = {0, 1, 2};

static void Task_ReadCMD(u8 taskId)
{
    u8 animID;
    u8 animParam;

    if (gPaletteFade.active)
        return;

    animID = sCGAnimList[gSpecialVar_0x8004][gTasks[taskId].data[0]++];
    animParam = sCGAnimList[gSpecialVar_0x8004][gTasks[taskId].data[0]++];

    if (animID == PLAY_END)
    {
        DestroyTask(taskId);
        SetMainCallback2(CB2_ReturnToFieldContinueScriptPlayMapMusic);
    }
    else
    {
        if (animID == PLAY_CG)
        {
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 0x10, 0);
            gTasks[taskId].data[1] = animParam;
            gTasks[taskId].func = Task_ChangeCG;
        }
        else if (animID == PAUSE_TIME)
        {
            gTasks[taskId].func = TaskDummy;
        }
        else if (animID == WAIT_BUTTON)
        {
            gTasks[taskId].func = Task_WaitFadeAndButton;
        }
        else
        {
            FillWindowPixelBuffer(0, PIXEL_FILL(0));
            AddTextPrinterParameterized4(0, FONT_NORMAL, 0, 0, 0, 0, sCGText_Color, GetPlayerTextSpeedDelay(), sCGMessage[animParam]);
            PutWindowTilemap(0);
            CopyWindowToVram(0, COPYWIN_FULL);
            ScheduleBgCopyTilemapToVram(0);
            SetGpuReg(REG_OFFSET_BLDCNT, BLDCNT_TGT1_BG1 | BLDCNT_TGT1_BG2 | BLDCNT_TGT1_BG3 | BLDCNT_EFFECT_DARKEN);
            ShowBg(0);
            gTasks[taskId].func = Task_PlayMessage;
        }
    }
}

void ShowCG(void)
{
    SetMainCallback2(CB2_ShowCG);
}
