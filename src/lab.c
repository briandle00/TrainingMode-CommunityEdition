#include "lab.h"
#include "recovery.c"

#include <stddef.h>

// Static Variables
static DIDraw didraws[6];
static SDIDraw sdidraws[6];
static GOBJ *infodisp_gobj_hmn;
static GOBJ *infodisp_gobj_cpu;
static RecData rec_data;
static Savestate_v1 *rec_state;
// The personal save state (D-Left's) is the recording's first frame until D-Right saves another: it is saved
// from it on every recording load, so it gets the recording's held items too (a save state holds no items)
static bool stc_personal_is_rec = false;
static _HSD_ImageDesc snap_image = {0};
static _HSD_ImageDesc resized_image = {
    .format = 4,
    .height = RESIZE_HEIGHT,
    .width = RESIZE_WIDTH,
};
static u8 snap_status;
static u8 export_status;
static Arch_LabData *stc_lab_data;
static char *tm_filename = "TMREC_%02d%02d%04d_%02d%02d%02d";
static char stc_save_name[32] = "TM Input Recording";
static u8 stc_hmn_controller;             // making this static so importing recording doesnt overwrite
static u8 stc_cpu_controller;             // making this static so importing recording doesnt overwrite
static u8 stc_null_controller;            // making this static so importing recording doesnt overwrite
// a controller has pressed on a moment's Ready card and stc_hmn_controller is
// its port, for the moment and its restarts (Trials_Claim, trial_claim.inc)
static int stc_hmn_claimed = false;
static int stc_claim_rest[4];              // the ports seen at rest on the card (a stick claims only after)

static int stc_overlays_running[4] = { -1, -1, -1, -1 };

// Aitch: not really a better way to do this that I can think of.
// Feel free to change if you find a way to implement playback takeover without a global.
static int stc_playback_cancelled_hmn = false;
static int stc_playback_cancelled_cpu = false;

static int stc_recording_target_frame = -1;

// Computed on random slot counter action start.
static int stc_rndm_counter_slot = -1;

static u8 stc_tdi_val_num;                // number of custom tdi values set
static CustomTDI stc_tdi_vals[TDI_HITNUM]; // contains the custom tdi values
static u8 stc_custom_osd_state_num = 0;
static int stc_custom_osd_states[OPTCUSTOMOSD_MAX_ADDED]; // contains the custom osd action states

// Static Export Variables
static u32 stc_transfer_buf_size;
static u8 *stc_transfer_buf;
static MemcardSave memcard_save;
static int save_pre_tick;
static char *slots_names[] = {"A", "B"};

// timer variables
static int lockout_timer = 0;
static const int LOCKOUT_DURATION = 30;

// Aitch: It is unfortunately very difficult to detect if a powershield occurred this frame.
// The method I chose is to shield when a projectile is close by, force a powershield for n frames,
// then perform a counter action after that window.
// This timer counts down those n frames.
static int stc_powershield_timer = -1;

static float cpu_locked_percent = 0;
static float hmn_locked_percent = 0;

// We need to know if an lcancel was hit for the overlays.
// There is no flag in the game that stores the lcancel state,
// so we calculate it on the first frame of landing and store it here. 
static bool did_player_miss_lcancel[2] = {false, false};

// Menu Callbacks

RecInputData *Lab_GetAlteringRecording(void) {
    int ply = LabOptions_SlotManagement[OPTSLOT_PLAYER].val;
    int slot = LabOptions_SlotManagement[OPTSLOT_SRC].val;
    RecInputData **rec_list = ply == PLAYER_HMN ? rec_data.hmn_inputs : rec_data.cpu_inputs;
    return rec_list[slot];
}

RecInputs *Lab_GetAlteringInputs(void) {
    RecInputData *rec = Lab_GetAlteringRecording();
    int frame_idx = LabOptions_AlterInputs[OPTINPUT_FRAME].val - 1;
    return &rec->inputs[frame_idx];
}

void Lab_ChangeAlterInputsFrame(GOBJ *menu_gobj, int value) {
    RecInputData *rec = Lab_GetAlteringRecording();
    int frame = LabOptions_AlterInputs[OPTINPUT_FRAME].val;
    if (rec->num < frame)
        rec->num = frame;

    RecInputs *inputs = Lab_GetAlteringInputs();
    LabOptions_AlterInputs[OPTINPUT_LSTICK_X].val = inputs->stickX;
    LabOptions_AlterInputs[OPTINPUT_LSTICK_Y].val = inputs->stickY;
    LabOptions_AlterInputs[OPTINPUT_CSTICK_X].val = inputs->substickX;
    LabOptions_AlterInputs[OPTINPUT_CSTICK_Y].val = inputs->substickY;
    LabOptions_AlterInputs[OPTINPUT_TRIGGER].val  = inputs->trigger;
    LabOptions_AlterInputs[OPTINPUT_A].val        = inputs->btn_a;
    LabOptions_AlterInputs[OPTINPUT_B].val        = inputs->btn_b;
    LabOptions_AlterInputs[OPTINPUT_X].val        = inputs->btn_x;
    LabOptions_AlterInputs[OPTINPUT_Y].val        = inputs->btn_y;
    LabOptions_AlterInputs[OPTINPUT_L].val        = inputs->btn_L;
    LabOptions_AlterInputs[OPTINPUT_R].val        = inputs->btn_R;
    LabOptions_AlterInputs[OPTINPUT_Z].val        = inputs->btn_Z;
}

void Lab_ChangeInputs(GOBJ *menu_gobj, int value) {
    RecInputs *inputs = Lab_GetAlteringInputs();
    inputs->stickX    = LabOptions_AlterInputs[OPTINPUT_LSTICK_X].val;
    inputs->stickY    = LabOptions_AlterInputs[OPTINPUT_LSTICK_Y].val;
    inputs->substickX = LabOptions_AlterInputs[OPTINPUT_CSTICK_X].val;
    inputs->substickY = LabOptions_AlterInputs[OPTINPUT_CSTICK_Y].val;
    inputs->trigger   = LabOptions_AlterInputs[OPTINPUT_TRIGGER].val;
    inputs->btn_a     = LabOptions_AlterInputs[OPTINPUT_A].val;
    inputs->btn_b     = LabOptions_AlterInputs[OPTINPUT_B].val;
    inputs->btn_x     = LabOptions_AlterInputs[OPTINPUT_X].val;
    inputs->btn_y     = LabOptions_AlterInputs[OPTINPUT_Y].val;
    inputs->btn_L     = LabOptions_AlterInputs[OPTINPUT_L].val;
    inputs->btn_R     = LabOptions_AlterInputs[OPTINPUT_R].val;
    inputs->btn_Z     = LabOptions_AlterInputs[OPTINPUT_Z].val;
}

void Lab_ChangeAdvCounterHitNumber(GOBJ *menu_gobj, int value) {
    // copy current hit number to all options 
    for (int i = 0; i < ADV_COUNTER_COUNT; ++i)
        LabOptions_AdvCounter[i][OPTCTR_HITNUM].val = value;
    LabMenu_AdvCounter.options = LabOptions_AdvCounter[value - 1];
}

void Lab_ChangeAdvCounterLogic(GOBJ *menu_gobj, int value) {
    int disable = value != CTRLOGIC_CUSTOM;
    EventOption *options = LabMenu_AdvCounter.options;
    for (int i = OPTCTR_CTRGRND; i < OPTCTR_COUNT; ++i)
        options[i].disable = disable;
}

int ActionLog_CurrentPage(void) {
    // the menu always points to the current page,
    // so we can do some pointer arithmetic to find the idx.
    EventOption *page = LabMenu_ActionLog.options;
    EventOption *base = LabOptions_ActionLog[0];
    return (page - base) / countof(LabOptions_ActionLog_Default);
}

bool ActionLog_IsShowing(void) {
    // only show if a state has been selected
    bool draw_action_log = false;
    for (int i = 0; i < ACTION_LOG_MAX; ++i) 
        draw_action_log |= LabOptions_ActionLog[i][OPTACTIONLOG_STATE].val != 0;
    return draw_action_log;
}

void Lab_ChangeActionNumber(GOBJ *menu_gobj, int value) {
    for (int i = 0; i < ACTION_LOG_MAX; ++i)
        LabOptions_ActionLog[i][OPTACTIONLOG_NUMBER].val = LabOptions_ActionLog[i][OPTACTIONLOG_NUMBER].val_prev;
    LabMenu_ActionLog.options = LabOptions_ActionLog[value - 1];
}

void Lab_RemoveActionLogState(GOBJ *menu_gobj) {
    int action_idx = ActionLog_CurrentPage();
    action_log_state_name_buffers[action_idx][0] = 0;
    EventOption *opt = &LabOptions_ActionLog[action_idx][OPTACTIONLOG_STATE];
    opt->val = 0;
    opt->value_string = 0;
    opt->name = LabOptions_ActionLog_Default[OPTACTIONLOG_STATE].name;
    opt->OnSelect = LabOptions_ActionLog_Default[OPTACTIONLOG_STATE].OnSelect;
}

void Lab_SetActionLogState(GOBJ *menu_gobj) {
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;

    int action_idx = ActionLog_CurrentPage();

    char *buffer = action_log_state_name_buffers[action_idx];
    GetCurrentStateName(hmn, buffer);

    EventOption *opt = &LabOptions_ActionLog[action_idx][OPTACTIONLOG_STATE];
    opt->val = hmn_data->state_id;
    opt->value_string = buffer;
    opt->name = "Remove State";
    opt->OnSelect = Lab_RemoveActionLogState;
}

void Lab_AddCustomOSD(GOBJ *menu_gobj) {
    int row = OPTCUSTOMOSD_FIRST_CUSTOM + stc_custom_osd_state_num;
    if (row == OPTCUSTOMOSD_MAX_COUNT) {
        SFX_PlayCommon(3);
        return;
    }

    char state_buf[64];
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;
    stc_custom_osd_states[stc_custom_osd_state_num++] = hmn_data->state_id;
    GetCurrentStateName(hmn, state_buf);

    char *row_text = HSD_MemAlloc(128);
    sprintf(row_text, "Remove OSD: %s", state_buf);

    LabOptions_CustomOSDs[row]= (EventOption) {
        .kind = OPTKIND_FUNC,
        .name = row_text,
        .desc = {"Remove this Custom OSD."},
        .OnSelect = Lab_RemoveCustomOSD,
    };
}

void Lab_RemoveCustomOSD(GOBJ *menu_gobj) {
    int remove_idx = LabMenu_CustomOSDs.cursor;
    int osd_idx = remove_idx - OPTCUSTOMOSD_FIRST_CUSTOM;
    HSD_Free(LabOptions_CustomOSDs[remove_idx].name);
    int move_count = OPTCUSTOMOSD_MAX_COUNT - remove_idx - 1;
    memmove(&LabOptions_CustomOSDs[remove_idx], &LabOptions_CustomOSDs[remove_idx+1], move_count * sizeof(EventOption));
    memmove(&stc_custom_osd_states[osd_idx], &stc_custom_osd_states[osd_idx+1], move_count * sizeof(*stc_custom_osd_states));
    LabOptions_CustomOSDs[OPTCUSTOMOSD_MAX_COUNT-1] = (EventOption) { .name = 0, .disable = true };
    stc_custom_osd_state_num--;
    if (LabMenu_CustomOSDs.cursor - OPTCUSTOMOSD_FIRST_CUSTOM >= stc_custom_osd_state_num)
        LabMenu_CustomOSDs.cursor = OPTCUSTOMOSD_FIRST_CUSTOM + stc_custom_osd_state_num - 1;

    SFX_PlayCommon(0);
}

void Lab_CustomOSDsThink(void) {
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;

    for (int i = 0; i < stc_custom_osd_state_num; ++i) {
        int state_id = stc_custom_osd_states[i];

        if (hmn_data->state_id == state_id) {
            char state_buf[128];
            GetCurrentStateName(hmn, state_buf);

            event_vars->Message_Display(
                15, hmn_data->ply, 0, 
                "%s:\n%i Frames", state_buf, hmn_data->TM.state_frame
            );

            break;
        }
    }
}

void Lab_ChangeStadiumTransformation(GOBJ *menu_gobj, int value) {
    // Transformation decision making is entirely located in one HUGE function (PokemonStadium_TransformationDecide),
    // so instead of just having a simple "SetTransformation(Fire)" function call,
    // we need to directly set the timers and overwrite the randomness call to set the transformation.
    // Incredibly hacky, but no better way I can think of.

    if (value == 0) return; // TODO

    GOBJ *gobj = Stage_GetMapGObj(2);

    u8 *tform_data = gobj->userdata;
    *(u32*)(tform_data + 0xD8) = -1; // set transformation timer

    s32 *timers = *TRANSFORMATION_TIMER_PTR;
    timers[2] = 0x1000001; // max transformation length
    timers[3] = 0x1000000; // default transformation length
    timers[4] = 0;         // screen flash length

    // We overwrite the HSD_Randi call in Event_Init before PokemonStadium_TransformationDecide is run
    // to prevent dolphin from jitting before we run the modified asm. It's overwritten to instead read
    // from the global address modified here.
    int transformation_id = value - 1;
    *TRANSFORMATION_ID_PTR = transformation_id;
}

void Lab_ChangeInputDisplay(GOBJ *menu_gobj, int value) {
    stc_memcard->TM_LabCPUInputDisplay = value;
}

void Lab_ChangeDPadOption(GOBJ *menu_gobj, int value) {
    u8 u = LabOptions_Controls[OPTCTRL_DPAD_UP].val;
    u8 d = LabOptions_Controls[OPTCTRL_DPAD_DOWN].val;
    u8 l = LabOptions_Controls[OPTCTRL_DPAD_LEFT].val;
    u8 r = LabOptions_Controls[OPTCTRL_DPAD_RIGHT].val;
    stc_memcard->TM_LabDPadUD = u | (d << 4);
    stc_memcard->TM_LabDPadLR = l | (r << 4);
}

void Lab_ChangeOverlays(GOBJ *menu_gobj, int value) {
    Memcard *memcard = stc_memcard;

    memset(&memcard->TM_LabSavedOverlays_HMN, 0, sizeof(memcard->TM_LabSavedOverlays_HMN));
    memset(&memcard->TM_LabSavedOverlays_CPU, 0, sizeof(memcard->TM_LabSavedOverlays_CPU));

    int overlay_save_count = sizeof(memcard->TM_LabSavedOverlays_HMN) / sizeof(OverlaySave);
    int overlay_save_idx_hmn = 0;
    int overlay_save_idx_cpu = 0;
    for (u8 group = 0; group < OVERLAY_COUNT; ++group) {
        u8 overlay_hmn = LabOptions_OverlaysHMN[group].val;
        u8 overlay_cpu = LabOptions_OverlaysCPU[group].val;

        if (overlay_hmn != 0 && overlay_save_idx_hmn < overlay_save_count) {
            memcard->TM_LabSavedOverlays_HMN[overlay_save_idx_hmn] = (OverlaySave) { group, overlay_hmn };
            overlay_save_idx_hmn += 1;
        }

        if (overlay_cpu != 0 && overlay_save_idx_cpu < overlay_save_count) {
            memcard->TM_LabSavedOverlays_CPU[overlay_save_idx_cpu] = (OverlaySave) { group, overlay_cpu };
            overlay_save_idx_cpu += 1;
        }
    }
}

void Lab_ChangeOSDs(GOBJ *menu_gobj, int value) {
    u32 enabled_osds = 0;
    for (int i = 0; i < LabMenu_OSDs.option_num; i++)
        enabled_osds |= (u32)LabOptions_OSDs[i].val << LabOSD_ID[i];
    stc_memcard->TM_OSDEnabled = enabled_osds;

    stc_memcard_state->memcard_changed = true;
    Memcard_SaveIfChanged();
}

void Lab_ChangePlayerPercent(GOBJ *menu_gobj, int value)
{
    GOBJ *fighter = Fighter_GetGObj(0);
    FighterData *fighter_data = fighter->userdata;

    fighter_data->dmg.percent = value;
    if (LabOptions_General[OPTGEN_HMNPCNTLOCK].val)
        hmn_locked_percent = fighter_data->dmg.percent;

    Fighter_SetHUDDamage(0, value);
}
void Lab_ChangePlayerLockPercent(GOBJ *menu_gobj, int value)
{
    GOBJ *fighter = Fighter_GetGObj(0);
    FighterData *fighter_data = fighter->userdata;

    if (value)
        hmn_locked_percent = fighter_data->dmg.percent;
}

// CHARACTER RNG CHANGE CALLBACKS --------------------------------------------------------

void Lab_ChangeCharacterRng_Turnip(GOBJ *menu_gobj, int value) {
    event_vars->rng->peach_item = value;
}
void Lab_ChangeCharacterRng_PeachFSmash(GOBJ *menu_gobj, int value) {
    event_vars->rng->peach_fsmash = value;
}

void Lab_ChangeCharacterRng_Misfire(GOBJ *menu_gobj, int value) {
    event_vars->rng->luigi_misfire = value;
}

void Lab_ChangeCharacterRng_Hammer(GOBJ *menu_gobj, int value) {
    event_vars->rng->gnw_hammer = value;
}

void Lab_ChangeCharacterRng_NanaThrow(GOBJ *menu_gobj, int value) {
    event_vars->rng->nana_throw = value;
}

// --------------------------------------------------------

void Lab_StartMoveCPU(GOBJ *menu_gobj) {
    LabOptions_CPU[OPTCPU_SET_POS] = LabOptions_CPU_FinishMoveCPU;

    GOBJ *hmn = Fighter_GetGObj(0);
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *cpu_data = cpu->userdata;
    FighterData *hmn_data = hmn->userdata;

    cpu_data->cpu.ai = 15;
    hmn_data->pad_index = stc_null_controller;
}

void Lab_FinishMoveCPU(GOBJ *menu_gobj) {
    LabOptions_CPU[OPTCPU_SET_POS] = LabOptions_CPU_MoveCPU;

    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;

    hmn_data->pad_index = stc_hmn_controller;
}

void Lab_FreezeCPU(GOBJ *menu_gobj) {
    GOBJ *cpu = Fighter_GetGObj(1);
    FrameSpeedChange(cpu, 0.f);
}

void Lab_ChangeFrameAdvanceButton(GOBJ *menu_gobj, int value) {
    stc_memcard->TM_LabFrameAdvanceButton &= 0xF0;
    stc_memcard->TM_LabFrameAdvanceButton |= (u8)value;
}

void Lab_ChangeFrameDecrementButton(GOBJ *menu_gobj, int value) {
    stc_memcard->TM_LabFrameAdvanceButton &= 0x0F;
    stc_memcard->TM_LabFrameAdvanceButton |= (u8)value << 4;
}

void Lab_ChangeCPUPercent(GOBJ *menu_gobj, int value)
{
    GOBJ *fighter = Fighter_GetGObj(1);
    FighterData *fighter_data = fighter->userdata;

    fighter_data->dmg.percent = value;
    Fighter_SetHUDDamage(1, value);

    if (LabOptions_CPU[OPTCPU_LOCKPCNT].val)
        cpu_locked_percent = fighter_data->dmg.percent;
}
void Lab_ChangeCPULockPercent(GOBJ *menu_gobj, int value)
{
        
    GOBJ *fighter = Fighter_GetGObj(1);
    FighterData *fighter_data = fighter->userdata;

    if (value)
        cpu_locked_percent = fighter_data->dmg.percent;
}
void Lab_ChangeTech(GOBJ *menu_gobj, int value)
{
    LabOptions_Tech[OPTTECH_TECHINPLACECHANCE].disable = value == 0 ? 0 : 1;
    LabOptions_Tech[OPTTECH_TECHAWAYCHANCE].disable = value == 0 ? 0 : 1;
    LabOptions_Tech[OPTTECH_TECHTOWARDCHANCE].disable = value == 0 ? 0 : 1;
    LabOptions_Tech[OPTTECH_MISSTECHCHANCE].disable = value == 0 ? 0 : 1;
}
void Lab_ChangeGetup(GOBJ *menu_gobj, int value)
{
    LabOptions_Tech[OPTTECH_GETUPSTANDCHANCE].disable = value == 0 ? 0 : 1;
    LabOptions_Tech[OPTTECH_GETUPAWAYCHANCE].disable = value == 0 ? 0 : 1;
    LabOptions_Tech[OPTTECH_GETUPTOWARDCHANCE].disable = value == 0 ? 0 : 1;
    LabOptions_Tech[OPTTECH_GETUPATTACKCHANCE].disable = value == 0 ? 0 : 1;
}

static int MenuLookup_TechOption[4] = {
    OPTTECH_TECHINPLACECHANCE,
    OPTTECH_TECHAWAYCHANCE,
    OPTTECH_TECHTOWARDCHANCE,
    OPTTECH_MISSTECHCHANCE,
};

static int MenuLookup_GetupOption[4] = {
    OPTTECH_GETUPSTANDCHANCE,
    OPTTECH_GETUPAWAYCHANCE,
    OPTTECH_GETUPTOWARDCHANCE,
    OPTTECH_GETUPATTACKCHANCE,
};

static void ReboundTechChances(EventOption tech_menu[4], int menu_lookup[], int slot_idx_changed) {
    s16 *chances[4];
    int enabled_slots = 0;

    for (int i = 0; i < 4; i++) {
        int tech_menu_idx = menu_lookup[i];
        chances[enabled_slots] = &tech_menu[tech_menu_idx].val;
        enabled_slots++;
    }

    ReboundChances(chances, 4, slot_idx_changed);
}

void Lab_ChangeTechInPlaceChance (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_TechOption, 0); }
void Lab_ChangeTechAwayChance    (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_TechOption, 1); }
void Lab_ChangeTechTowardChance  (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_TechOption, 2); }
void Lab_ChangeMissTechChance    (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_TechOption, 3); }

void Lab_ChangeStandChance       (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_GetupOption, 0); }
void Lab_ChangeRollAwayChance    (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_GetupOption, 1); }
void Lab_ChangeRollTowardChance  (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_GetupOption, 2); }
void Lab_ChangeGetupAttackChance (GOBJ *menu_gobj, int _new_val) { ReboundTechChances(LabOptions_Tech, MenuLookup_GetupOption, 3); }

static int EnabledSlotChances(EventOption slot_menu[REC_SLOTS], s16 *chances[REC_SLOTS]) {
    int enabled_slots = 0;
    for (int i = 0; i < REC_SLOTS; i++) {
        int slot_menu_idx = OPTSLOTCHANCE_1 + i;

        if (!slot_menu[slot_menu_idx].disable) {
            chances[enabled_slots] = &slot_menu[slot_menu_idx].val;
            enabled_slots++;
        }
    }

    return enabled_slots;
}

static void ReboundSlotChances(EventOption slot_menu[REC_SLOTS], int slot_idx_changed) {
    s16 *chances[REC_SLOTS];
    int chance_count = EnabledSlotChances(slot_menu, chances);
    ReboundChances(chances, chance_count, slot_idx_changed);
}

void Lab_ChangeSlot1ChanceHMN (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesHMN, 0); }
void Lab_ChangeSlot2ChanceHMN (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesHMN, 1); }
void Lab_ChangeSlot3ChanceHMN (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesHMN, 2); }
void Lab_ChangeSlot4ChanceHMN (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesHMN, 3); }
void Lab_ChangeSlot5ChanceHMN (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesHMN, 4); }
void Lab_ChangeSlot6ChanceHMN (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesHMN, 5); }

void Lab_ChangeSlot1ChanceCPU (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesCPU, 0); }
void Lab_ChangeSlot2ChanceCPU (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesCPU, 1); }
void Lab_ChangeSlot3ChanceCPU (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesCPU, 2); }
void Lab_ChangeSlot4ChanceCPU (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesCPU, 3); }
void Lab_ChangeSlot5ChanceCPU (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesCPU, 4); }
void Lab_ChangeSlot6ChanceCPU (GOBJ *menu_gobj, int _new_val) { ReboundSlotChances(LabOptions_SlotChancesCPU, 5); }

void Lab_ChangeCPUIntang(GOBJ *menu_gobj, int value)
{
    GOBJ *fighter = Fighter_GetGObj(1);
    FighterData *fighter_data = fighter->userdata;

    if (value == 0)
        Fighter_ColAnim_Remove(fighter_data, INTANG_COLANIM);
    else
        Fighter_ColAnim_Apply(fighter_data, INTANG_COLANIM, 0);
}

void Lab_ChangeModelDisplay(GOBJ *menu_gobj, int value)
{
    bool hide_chars = !LabValues_CharacterModelDisplay[value];

    // loop through all fighters
    GOBJ *this_fighter = (*stc_gobj_lookup)[MATCHPLINK_FIGHTER];
    while (this_fighter != 0)
    {
        // get data
        FighterData *thisFighterData = this_fighter->userdata;

        // toggle
        thisFighterData->show_model = !hide_chars;

        // get next fighter
        this_fighter = this_fighter->next;
    }

    bool hide_stage = !LabValues_StageModelDisplay[value];
    stc_matchcam->hide_stage = hide_stage;
    stc_matchcam->hide_stage2 = hide_stage;
    stc_matchcam->hide_background = hide_stage;

    bool hide_misc = hide_stage || hide_chars;

    stc_matchcam->hide_effects = hide_misc;
}
void Lab_ChangeHitDisplay(GOBJ *menu_gobj, int value)
{
    // loop through all fighters
    GOBJ *this_fighter = (*stc_gobj_lookup)[MATCHPLINK_FIGHTER];
    while (this_fighter != 0)
    {
        // get data
        FighterData *thisFighterData = this_fighter->userdata;

        // toggle
        thisFighterData->show_hit = value;

        // get next fighter
        this_fighter = this_fighter->next;
    }
}
void Lab_ChangeEnvCollDisplay(GOBJ *menu_gobj, int value)
{
    stc_matchcam->show_coll = value;
}
void Lab_ChangeItemGrabDisplay(GOBJ *menu_gobj, int value)
{
    GOBJ *hmn = Fighter_GetGObj(0);
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *cpu_data = cpu->userdata;
    FighterData *hmn_data = hmn->userdata;
    cpu_data->show_item_pickup = value;
    hmn_data->show_item_pickup = value;
}
void Lab_ChangeCamMode(GOBJ *menu_gobj, int value)
{
    // normal cam
    if (value == 0)
    {
        Match_SetNormalCamera();
    }
    // zoom cam
    else if (value == 1)
    {
        Match_SetFreeCamera(0, 3);
        stc_matchcam->freecam_fov.X = 140;
        stc_matchcam->freecam_rotate.Y = 10;
    }
    // fixed
    else if (value == 2)
    {
        Match_SetFixedCamera();
    }
    // advanced or static
    else if (value == 3 || value == 4)
    {
        Match_SetDevelopCamera();
    }
    Match_CorrectCamera();
}

static void Lab_ChangeInfoPreset(EventOption options[], int preset_id)
{
    int *preset = LabValues_InfoPresetStates[preset_id];

    for (int i = 0; i < OPTINF_ROW_COUNT; ++i)
        options[OPTINF_ROW1 + i].val = preset[i];
}

// Frames left before the combo trainer returns to the saved position.
// 0 means nothing is pending.
static int combo_reset_timer = 0;
// Set once the CPU has taken a hit, so an untouched CPU never triggers a reset.
static int combo_was_hit = 0;
// Which percent profile is currently loaded. -1 means none, so the next hit
// stamps one on.
static int combo_profile_applied = -1;

// Cleared setups in a row, and how the current attempt is going.
static int combo_streak = 0;
static int combo_attempt_hits = 0;
static int combo_attempt_killed = 0;
// Frames the CPU has been free of hitstun and hitlag. Backstop so a CPU that
// never settles - drifting offstage, stuck in a recovery - still resets.
static int combo_idle_frames = 0;

// Overall goal record for the session. Deliberately not touched by any of the
// resets below - the streak requirement is about repeating one setup, this is
// just how often the goal is met across everything. Leaving training mode
// reloads the event and zeroes them.
static int combo_goal_attempts = 0;
static int combo_goal_cleared = 0;

// Longest we will wait for the CPU to look "done" before resetting anyway.
#define COMBO_SETTLE_LIMIT 120

void Lab_ChangeComboReset(GOBJ *menu_gobj, int value)
{
    combo_reset_timer = 0;
    combo_was_hit = 0;
    combo_idle_frames = 0;
    combo_streak = 0;
    combo_attempt_hits = 0;
    combo_attempt_killed = 0;
    combo_profile_applied = -1;
}

int CPUAction_CheckASID(GOBJ *cpu, int asid_kind);

// What the CPU should do out of hitstun, per fighter kind. High nibble is the
// grounded move, low nibble the aerial one. Lifted from the Combo Training asm
// event, which chose a move that actually suits each character rather than
// applying one global action to everyone.
static const u8 Lab_ComboAttackList[] = {
    0x00, 0x70, 0x04, 0x66, // mario, fox, falcon, dk
    0x02, 0x66, 0x00, 0x00, // kirby, bowser, link, sheik
    0x30, 0x00, 0x03, 0x03, // ness, peach, popo, nana
    0x04, 0x66, 0x00, 0x73, // pikachu, samus, yoshi, jigglypuff
    0x30, 0x00, 0x01, 0x52, // mewtwo, luigi, marth, zelda
    0x00, 0x00, 0x70, 0x00, // young link, dr mario, falco, pichu
    0x66, 0x04, 0x00, 0x00, // game and watch, ganondorf, roy, -
};

// Indices into LabValues_CounterGround / LabValues_CounterAir, keyed by the
// move ids used in the table above:
// 0 jab/nair, 1 forward, 2 back, 3 down, 4 up, 5 down smash, 6 up B, 7 down B
static const u8 Lab_ComboAttackGround[8] = {20, 21, 21, 23, 22, 10, 4, 7};
static const u8 Lab_ComboAttackAir[8] = {10, 11, 13, 12, 14, 12, 5, 8};

#define COUNTER_GROUND_SPOTDODGE 1
#define COUNTER_AIR_AIRDODGE 1
#define COUNTER_AIR_JUMPNEUTRAL 4

// Writes the chosen escape into the real CPU counter options. Everything stays
// editable in CPU Options afterwards - this is a starting point, not a mode.
void Lab_ChangeComboEscape(GOBJ *menu_gobj, int value)
{
    if (value == COMBOESC_CUSTOM)
        return;

    if (value == COMBOESC_AIRDODGE)
    {
        LabOptions_CPU[OPTCPU_CTRAIR].val = COUNTER_AIR_AIRDODGE;
        LabOptions_CPU[OPTCPU_CTRGRND].val = COUNTER_GROUND_SPOTDODGE;
        return;
    }

    if (value == COMBOESC_DOUBLEJUMP)
    {
        LabOptions_CPU[OPTCPU_CTRAIR].val = COUNTER_AIR_JUMPNEUTRAL;
        LabOptions_CPU[OPTCPU_CTRGRND].val = COUNTER_GROUND_SPOTDODGE;
        return;
    }

    // Attack - pick something that suits the CPU's character
    GOBJ *cpu = Fighter_GetGObj(1);
    if (cpu == 0)
        return;

    FighterData *cpu_data = cpu->userdata;
    int kind = cpu_data->kind;
    if (kind < 0 || kind >= (int)countof(Lab_ComboAttackList))
        return;

    u8 packed = Lab_ComboAttackList[kind];
    LabOptions_CPU[OPTCPU_CTRGRND].val = Lab_ComboAttackGround[packed >> 4];
    LabOptions_CPU[OPTCPU_CTRAIR].val = Lab_ComboAttackAir[packed & 0xF];
}

// Two complete snapshots of the CPU and tech option values, swapped by the
// CPU's percent. This lets a low-percent setup (say combo DI, no SDI) hand off
// to a kill-percent one (survival DI, SDI out) without touching the menu.
#define COMBO_PROFILE_LOW 0
#define COMBO_PROFILE_HIGH 1

static s16 combo_profile_cpu[2][OPTCPU_COUNT];
static s16 combo_profile_tech[2][OPTTECH_COUNT];
static u8 combo_profile_saved[2] = {0, 0};

// Options that must not be snapshotted or restored. The percent row is rewritten
// every frame from the CPU's actual damage, and the position row is a menu
// action rather than a setting, so carrying either between profiles just fights
// whatever else owns them.
static int Lab_ComboProfileSkips(int opt)
{
    return opt == OPTCPU_PCNT || opt == OPTCPU_SET_POS;
}

static void Lab_ComboSaveProfile(int idx)
{
    for (int i = 0; i < OPTCPU_COUNT; ++i)
    {
        if (Lab_ComboProfileSkips(i))
            continue;
        combo_profile_cpu[idx][i] = LabOptions_CPU[i].val;
    }
    for (int i = 0; i < OPTTECH_COUNT; ++i)
        combo_profile_tech[idx][i] = LabOptions_Tech[i].val;

    combo_profile_saved[idx] = 1;

    // re-saving should take effect at the next crossing
    combo_profile_applied = -1;
}

static void Lab_ComboApplyProfile(int idx)
{
    if (!combo_profile_saved[idx])
        return;

    for (int i = 0; i < OPTCPU_COUNT; ++i)
    {
        if (Lab_ComboProfileSkips(i))
            continue;
        LabOptions_CPU[i].val = combo_profile_cpu[idx][i];
    }
    for (int i = 0; i < OPTTECH_COUNT; ++i)
        LabOptions_Tech[i].val = combo_profile_tech[idx][i];

    combo_profile_applied = idx;
}

void Lab_ComboSaveLow(GOBJ *menu_gobj)
{
    Lab_ComboSaveProfile(COMBO_PROFILE_LOW);
}

void Lab_ComboSaveHigh(GOBJ *menu_gobj)
{
    Lab_ComboSaveProfile(COMBO_PROFILE_HIGH);
}

// Picks the profile for the CPU's current percent. Applied when the CPU is hit
// rather than every frame, so menu edits aren't fought over.
static void Lab_ComboProfileOnHit(FighterData *cpu_data)
{
    int threshold = LabOptions_Combo[OPTCOMBO_PCNTSWITCH].val;
    if (threshold <= 0)
    {
        combo_profile_applied = -1;
        return;
    }
    if (!combo_profile_saved[COMBO_PROFILE_LOW] || !combo_profile_saved[COMBO_PROFILE_HIGH])
        return;

    int want = (cpu_data->dmg.percent >= (float)threshold)
             ? COMBO_PROFILE_HIGH : COMBO_PROFILE_LOW;

    // Only stamp the options on a crossing. Doing it every hit meant any change
    // made in the menu was wiped by the next one.
    if (want == combo_profile_applied)
        return;

    Lab_ComboApplyProfile(want);
}







// Returns true once the CPU has settled out of a combo and is free to act.
// --- randomized setups ------------------------------------------------------

// DK's Giant Punch charge lives in the first character specific variable and
// counts windups, 0 to 10.
#define DK_PUNCH_CHARGE_MAX 10
#define DK_PUNCH_CHARGE_VAR ft_var1

// How far out to look for somewhere to stand, and how many attempts to make
// before giving up and leaving the fighters where they are.
#define COMBO_PLACE_RANGE 90.0f
#define COMBO_PLACE_TRIES 24
#define COMBO_PLACE_TOP 60.0f
#define COMBO_PLACE_DROP 160.0f

// A platform is ground meaningfully above the main stage floor.

static float Lab_RandomRangeF(float low, float high)
{
    return low + (high - low) * HSD_Randf();
}

// Is this collision line a platform?
//
// Melee already knows: every line carries an is_drop flag, set on exactly the
// surfaces you can drop through, which is what makes a platform a platform.
// Ask the collision data rather than guessing from height.
//
// Height was the obvious heuristic and it was wrong twice over. Measuring
// against a single ray at x=0 picked up Battlefield's top platform as "the
// floor", so everything read as stage. Even with the floor found correctly it
// still misclassifies Fountain of Dreams, whose platforms descend to within a
// few units of the stage, and anything sitting under Yoshi's Story.
static int Lab_LineIsPlatform(int line_index)
{
    CollDataStage *coll = stc_colldata ? *stc_colldata : 0;

    if (coll == 0 || coll->lines == 0)
        return 0;
    if (line_index < 0 || line_index >= coll->line_num)
        return 0;

    return coll->lines[line_index].is_drop;
}

// Finds somewhere to stand matching the requested zone. Returns 0 if nothing
// suitable turned up, in which case the caller leaves the fighters alone.
static int Lab_ComboFindSpot(int zone, Vec3 *out_pos, int *out_line)
{
    for (int i = 0; i < COMBO_PLACE_TRIES; ++i)
    {
        float x = Lab_RandomRangeF(-COMBO_PLACE_RANGE, COMBO_PLACE_RANGE);

        Vec3 coll_pos;
        int line_index;
        int line_kind;
        Vec3 line_unk;

        if (GrColl_RaycastGround(&coll_pos, &line_index, &line_kind, &line_unk,
                                 -1, -1, -1, 0, x, COMBO_PLACE_TOP, x,
                                 -COMBO_PLACE_DROP, 0) != 1)
            continue;

        int is_platform = Lab_LineIsPlatform(line_index);

        if (zone == RNDPOS_STAGE && is_platform)
            continue;
        if (zone == RNDPOS_PLATFORM && !is_platform)
            continue;

        *out_pos = coll_pos;
        *out_line = line_index;
        return 1;
    }

    return 0;
}

// Drops a fighter onto a found spot, facing the given direction.
static void Lab_ComboPlaceFighter(GOBJ *fighter, Vec3 *pos, int line_index, float facing)
{
    FighterData *data = fighter->userdata;

    data->phys.pos = *pos;
    data->coll_data.ground_index = line_index;
    data->facing_direction = facing;
    data->phys.air_state = 0;

    Fighter_KillAllVelocity(fighter);
    Fighter_EnterWait(fighter);

    data->coll_data.topN_Curr = data->phys.pos;
    Coll_ECBCurrToPrev(&data->coll_data);
    data->cb.Coll(fighter);
}

static void Lab_ComboRandomizeDKPunch(FighterData *hmn_data)
{
    if (hmn_data->kind != FTKIND_DK)
        return;
    if (LabOptions_ComboDK[OPTDK_RANDOMIZE].val == 0)
        return;

    int low = LabOptions_ComboDK[OPTDK_MIN].val;
    int high = LabOptions_ComboDK[OPTDK_MAX].val;
    if (low > high)
    {
        int swap = low;
        low = high;
        high = swap;
    }

    int charge;
    if (LabOptions_ComboDK[OPTDK_MODE].val == 1)
        charge = HSD_Randi(2) ? DK_PUNCH_CHARGE_MAX : 0; // none or full only
    else
        charge = low + HSD_Randi((high - low) + 1);
    hmn_data->fighter_var.DK_PUNCH_CHARGE_VAR = charge;

    if (LabOptions_ComboDK[OPTDK_OSD].val)
    {
        if (charge >= DK_PUNCH_CHARGE_MAX)
            event_vars->Message_Display(OSD_Miscellaneous, hmn_data->ply,
                                        MSGCOLOR_GREEN, "Punch: Full");
        else if (charge == 0)
            event_vars->Message_Display(OSD_Miscellaneous, hmn_data->ply,
                                        MSGCOLOR_WHITE, "Punch: None");
        else
            event_vars->Message_Display(OSD_Miscellaneous, hmn_data->ply,
                                        MSGCOLOR_YELLOW, "Punch: %d/%d",
                                        charge, DK_PUNCH_CHARGE_MAX);
    }
}

// Builds a fresh setup: where both fighters stand, which way the player faces,
// what percent the CPU is on, and any character specific state. Each piece is
// independent, so any combination of the options works.
static void Lab_ComboRandomizeSetup(GOBJ *hmn, FighterData *hmn_data,
                                    GOBJ *cpu, FighterData *cpu_data)
{
    int zone = LabOptions_Combo[OPTCOMBO_RNDPOS].val;

    float facing = hmn_data->facing_direction;
    if (LabOptions_Combo[OPTCOMBO_RNDFACING].val)
        facing = HSD_Randi(2) ? 1.f : -1.f;

    if (zone != RNDPOS_OFF)
    {
        Vec3 spot;
        int line_index;

        if (Lab_ComboFindSpot(zone, &spot, &line_index))
        {
            Lab_ComboPlaceFighter(hmn, &spot, line_index, facing);

            // CPU goes just in front, the same as pressing DPad down
            Vec3 cpu_spot = spot;
            cpu_spot.X += facing * 10.0f;

            Vec3 cpu_ground;
            int cpu_line;
            Vec3 line_unk;
            int line_kind;

            if (GrColl_RaycastGround(&cpu_ground, &cpu_line, &line_kind, &line_unk,
                                     -1, -1, -1, 0, cpu_spot.X, spot.Y + 5.f,
                                     cpu_spot.X, spot.Y - 20.f, 0) == 1)
                Lab_ComboPlaceFighter(cpu, &cpu_ground, cpu_line, -facing);
            else
                Lab_ComboPlaceFighter(cpu, &cpu_spot, line_index, -facing);
        }
    }
    else if (LabOptions_Combo[OPTCOMBO_RNDFACING].val)
    {
        // Turning around has to bring the CPU round with it, otherwise a flipped
        // facing just leaves it standing behind you.
        float gap = cpu_data->phys.pos.X - hmn_data->phys.pos.X;
        if (gap < 0.f)
            gap = -gap;
        if (gap < 1.f)
            gap = 10.f;

        hmn_data->facing_direction = facing;

        Vec3 spot = cpu_data->phys.pos;
        spot.X = hmn_data->phys.pos.X + facing * gap;

        Vec3 ground;
        int line_index;
        int line_kind;
        Vec3 line_unk;

        if (GrColl_RaycastGround(&ground, &line_index, &line_kind, &line_unk,
                                 -1, -1, -1, 0, spot.X, spot.Y + 5.f,
                                 spot.X, spot.Y - 20.f, 0) == 1)
            Lab_ComboPlaceFighter(cpu, &ground, line_index, -facing);
        else
            cpu_data->facing_direction = -facing;
    }

    if (LabOptions_Combo[OPTCOMBO_RNDPCNT].val)
    {
        int low = LabOptions_Combo[OPTCOMBO_PCNTMIN].val;
        int high = LabOptions_Combo[OPTCOMBO_PCNTMAX].val;
        if (low > high)
        {
            int swap = low;
            low = high;
            high = swap;
        }

        int percent = low + HSD_Randi((high - low) + 1);
        cpu_data->dmg.percent = percent;
        Fighter_SetHUDDamage(cpu_data->ply, percent);
    }

    Lab_ComboRandomizeDKPunch(hmn_data);
}

// Did the last attempt clear its goal?
static int Lab_ComboGoalMet(void)
{
    switch (LabOptions_Combo[OPTCOMBO_GOAL].val)
    {
    case COMBOGOAL_HITS:
        return combo_attempt_hits >= LabOptions_Combo[OPTCOMBO_GOALHITS].val;
    case COMBOGOAL_KILL:
        return combo_attempt_killed;
    default:
        return 1; // no goal set, so every attempt counts as cleared
    }
}

// Whether anything about the setup is randomized at all.
static int Lab_ComboRandomizes(void)
{
    return LabOptions_Combo[OPTCOMBO_RNDPOS].val != RNDPOS_OFF ||
           LabOptions_Combo[OPTCOMBO_RNDFACING].val ||
           LabOptions_Combo[OPTCOMBO_RNDPCNT].val ||
           LabOptions_ComboDK[OPTDK_RANDOMIZE].val;
}

// The countdown starts as soon as the CPU can act again. Waiting for its state
// machine to unwind all the way back to idle - counter action, then recovery,
// then settle - stacks tens of frames on top of the delay and hands back far
// too long to pick a dropped combo up. Reset Delay should mean what it says:
// frames after the CPU is free to act.
static int Lab_ComboHasEnded(GOBJ *cpu, FighterData *cpu_data, LabData *eventData)
{
    if (cpu_data->flags.hitstun || cpu_data->flags.hitlag)
        return 0;

    return CPUAction_CheckASID(cpu, ASID_ACTIONABLE);
}

// Counts down once the combo is over and restores the saved position.
static void Lab_ComboResetThink(GOBJ *hmn, FighterData *hmn_data, GOBJ *cpu,
                                FighterData *cpu_data, LabData *eventData)
{
    if (LabOptions_Combo[OPTCOMBO_RESET].val == 0)
    {
        combo_reset_timer = 0;
        combo_was_hit = 0;
        return;
    }

    if (eventData->cpu_hitnum > 0)
        combo_was_hit = 1;

    // track the best the attempt managed, since cpu_hitnum is cleared when the
    // CPU's state machine resets
    if (eventData->cpu_hitnum > combo_attempt_hits)
        combo_attempt_hits = eventData->cpu_hitnum;
    if (cpu_data->flags.dead)
        combo_attempt_killed = 1;

    if (!combo_was_hit)
    {
        combo_idle_frames = 0;
        return;
    }

    // being hit restarts everything
    if (cpu_data->flags.hitstun || cpu_data->flags.hitlag)
    {
        combo_idle_frames = 0;
        combo_reset_timer = 0;
        return;
    }

    combo_idle_frames++;

    // Once the CPU is knocked offstage it is not going to come back and look
    // tidy, and waiting for it to finish recovering is the long stall. Treat
    // going offstage, or simply taking too long to settle, as combo over.
    int offstage = eventData->cpu_state == CPUSTATE_RECOVER;
    int stalled = combo_idle_frames > COMBO_SETTLE_LIMIT;

    if (!offstage && !stalled && !Lab_ComboHasEnded(cpu, cpu_data, eventData))
    {
        // still mid escape - hold off
        combo_reset_timer = 0;
        return;
    }

    if (combo_reset_timer == 0)
    {
        combo_reset_timer = LabOptions_Combo[OPTCOMBO_DELAY].val;

        // a delay of zero means reset immediately
        if (combo_reset_timer == 0)
            combo_reset_timer = 1;
    }

    combo_reset_timer--;
    if (combo_reset_timer > 0)
        return;

    event_vars->Savestate_Load_v1(event_vars->savestate, 0);

    // Score the attempt that just ended. Only attempts where you actually
    // started something count, so sitting idle does not dilute the rate.
    if (LabOptions_Combo[OPTCOMBO_GOAL].val != COMBOGOAL_OFF && combo_was_hit)
    {
        int met = Lab_ComboGoalMet();

        combo_goal_attempts++;
        if (met)
            combo_goal_cleared++;

        if (LabOptions_Combo[OPTCOMBO_SUCCESSOSD].val)
        {
            event_vars->Message_Display(
                OSD_Miscellaneous, hmn_data->ply,
                met ? MSGCOLOR_GREEN : MSGCOLOR_WHITE, "Success: %d/%d (%d%%)",
                combo_goal_cleared, combo_goal_attempts,
                (combo_goal_cleared * 100) / combo_goal_attempts);
        }
    }

    if (Lab_ComboRandomizes())
    {
        // A setup repeats until it has been cleared enough times in a row, so
        // a missed attempt means another go at the same one.
        if (Lab_ComboGoalMet())
            combo_streak++;
        else
            combo_streak = 0;

        if (combo_streak >= LabOptions_Combo[OPTCOMBO_GOALSTREAK].val)
        {
            combo_streak = 0;
            Lab_ComboRandomizeSetup(hmn, hmn_data, cpu, cpu_data);

            // resets from here on return to the new setup
            event_vars->Savestate_Save_v1(event_vars->savestate, Savestate_Silent);
            stc_personal_is_rec = false;
        }
    }

    combo_attempt_hits = 0;
    combo_attempt_killed = 0;
    combo_was_hit = 0;
    combo_idle_frames = 0;
}

void Lab_ChangeInfoPresetHMN(GOBJ *menu_gobj, int preset_id)
{
    Lab_ChangeInfoPreset(LabOptions_InfoDisplayHMN, preset_id);
}

void Lab_ChangeInfoPresetCPU(GOBJ *menu_gobj, int preset_id)
{
    Lab_ChangeInfoPreset(LabOptions_InfoDisplayCPU, preset_id);
}

void Lab_ChangeHUD(GOBJ *menu_gobj, int show_hud)
{
    bool *hide_hud_ptr = (bool *)(R13 + -0x4948);
    *hide_hud_ptr = !show_hud;
    event_vars->watermark->hidden = !show_hud;
}

void Lab_Exit(GOBJ *menu)
{
    // reset rng
    memset(event_vars->rng, 0, sizeof(*event_vars->rng));

    // end game
    stc_match->state = 3;

    // cleanup
    Match_EndVS();
}

// the info display's draw: nothing while the Ready card is up
static void InfoDisplay_GX(GOBJ *gobj, int pass)
{
    if (Trials_CardUp())
        return;
    GXLink_Common(gobj, pass);
}

// Event Functions
GOBJ *InfoDisplay_Init(int ply)
{
    // Create Info Display GOBJ
    GOBJ *idGOBJ = GObj_Create(0, 0, 0);
    InfoDisplayData *idData = calloc(sizeof(InfoDisplayData));
    GObj_AddUserData(idGOBJ, 4, HSD_Free, idData);
    // Load jobj
    evMenu *menuAssets = event_vars->menu_assets;
    JOBJ *menu = JOBJ_LoadJoint(menuAssets->popup);
    idData->menuModel = menu;
    // Add to gobj
    GObj_AddObject(idGOBJ, 3, menu);
    // Add gxlink
    GObj_AddGXLink(idGOBJ, InfoDisplay_GX, GXLINK_INFDISP, GXPRI_INFDISP);
    // Save pointers to corners
    JOBJ *corners[4];
    JOBJ_GetChild(menu, corners, 2, 3, 4, 5, -1);
    idData->botLeftEdge = corners[0];
    idData->botRightEdge = corners[1];

    menu->trans.X = INFDISP_X;
    menu->trans.Y = INFDISP_Y;
    corners[0]->trans.X = 0;
    corners[1]->trans.X = INFDISP_WIDTH;
    corners[2]->trans.X = 0;
    corners[3]->trans.X = INFDISP_WIDTH;
    corners[0]->trans.Y = 0;
    corners[1]->trans.Y = 0;
    corners[2]->trans.Y = 0;
    corners[3]->trans.Y = 0;

    //JOBJ_SetFlags(menu, JOBJ_HIDDEN);
    menu->dobj->next->mobj->mat->alpha = 0.6;

    // Create text object
    int canvas_index = Text_CreateCanvas(2, idGOBJ, 14, 15, 0, GXLINK_INFDISPTEXT, GXPRI_INFDISPTEXT, 19);
    Text *text = Text_CreateText(2, canvas_index);
    text->kerning = 1;
    text->use_aspect = 1;
    text->aspect.X = 545;

    // Create subtexts for each row
    for (int i = 0; i < 8; i++)
    {
        Text_AddSubtext(text, 0, (INFDISPTEXT_YOFFSET * i), " ");
    }
    idData->text = text;

    // adjust size based on the console / settings
    //if ((OSGetConsoleType() == OS_CONSOLE_DEVHW3) || (stc_HSD_VI->is_prog == 1)) // 480p / dolphin uses medium by default
    //    LabOptions_InfoDisplay[OPT_SCALE].val = 1;
    //else // 480i on wii uses large (shitty composite!)
    //    LabOptions_InfoDisplay[OPT_SCALE].val = 2;

    GXColor shield_color = (*stc_shieldcolors)[ply];
    shield_color.a = 255;
    GXColor *border_color = &menu->dobj->mobj->mat->diffuse;
    *border_color = shield_color;

    return idGOBJ;
}

// Returns length of string, including null terminator.
static int GetCurrentStateName(GOBJ *ft, char *buf) {
    FighterData *ft_data = ft->userdata;
    
    // normal state names
    // This needs to be a manual lookup table because some common states use the same animation (KneeBend & Landing),
    // causing them to both return the name of the common animation ("Landing").
    if (0 <= ft_data->state_id && ft_data->state_id < (int)countof(action_state_name_lookup)) {
        const char *name = action_state_name_lookup[ft_data->state_id];
        int len = strlen(name) + 1;
        memcpy(buf, name, len);
        return len;
    }

    if (ft_data->action_id == -1) {
        memcpy(buf, "Unknown", 8);
        return 8;
    }
    
    FtAction *action = Fighter_GetFtAction(ft_data, ft_data->action_id);
    // extract state name from symbol
    char *symbol = action->anim_symbol;

    // extract from the opponent ft actions if there is no symbol in the ft action
    // (e.g. getting Yoshi's Neutral-B, Mewtwo's Side-B, Bowser's Side-B, etc.)
    if (symbol == NULL) {
        // loop through all humans
        for (int i = 0; i < 6; i++) {
            if (i == ft_data->ply) { continue; }

            GOBJ *other_ft = Fighter_GetGObj(i);
            if (other_ft == 0) { continue; }

            FighterData *other_ft_data = other_ft->userdata;
            action = Fighter_GetFtAction(other_ft_data, ft_data->action_id);
            symbol = action->anim_symbol;
            if (symbol != NULL) { break; }
        }
    }

    if (symbol == NULL) {
        memcpy(buf, "Unknown", 8);
        return 8;
    }

    int start = 0;
    int len = 0;
    for (int i = 0; i < 50; i++) {
        if (strncmp(symbol + i, "N_", 2) == 0) {
            start = i + 2;
            break;
        }
    }
    for (int i = start + 1; i < 50; i++) {
        if (symbol[i] == '_') {
            len = i - start;
            break;
        }
    }

    if (start == 0 || len == 0) return 0;
    memcpy(buf, symbol + start, len);
    buf[len] = '\0';

    return len + 1;
}

void InfoDisplay_Update(GOBJ *menu_gobj, EventOption menu[], GOBJ *fighter, GOBJ *below)
{
    InfoDisplayData *idData = menu_gobj->userdata;
    Text *text = idData->text;
    if (Pause_CheckStatus(1) != 2)
    {
        // get the last row enabled
        int rowsEnabled = 8;
        while (rowsEnabled > 0)
        {
            if (menu[rowsEnabled - 1 + OPTINF_ROW1].val != 0)
                break;
            rowsEnabled--;
        }

        // scale window Y based on rows enabled
        JOBJ *leftCorner = idData->botLeftEdge;
        JOBJ *rightCorner = idData->botRightEdge;
        float yPos = (rowsEnabled * INFDISP_BOTYOFFSET) + INFDISP_BOTY;
        leftCorner->trans.Y = yPos;
        rightCorner->trans.Y = yPos;
        JOBJ_SetMtxDirtySub(idData->menuModel);

        // if a row is enabled, display
        if (rowsEnabled != 0)
        {
            // show model and text
            JOBJ_ClearFlags(idData->menuModel, JOBJ_HIDDEN);
            idData->text->hidden = 0;

            // update info display strings
            FighterData *fighter_data = fighter->userdata;

            for (int i = 0; i < 8; i++)
            {
                int value = menu[i + OPTINF_ROW1].val;

                // hide text if set to 0 or fighter DNE
                if (menu[i + OPTINF_ROW1].val == 0) {
                    Text_SetText(text, i, "");
                    continue;
                }

                // display info
                switch (value)
                {
                case (INFDISP_POS):
                {
                    Text_SetText(text, i, "Pos: (%+.3f , %+.3f)", fighter_data->phys.pos.X, fighter_data->phys.pos.Y);
                    break;
                }
                case (INFDISP_STATE):
                {
                    char buf[64];
                    GetCurrentStateName(fighter, buf);
                    Text_SetText(text, i, "State: %s", buf);
                    break;
                }
                case (INFDISP_FRAME):
                {
                    Figatree *animStruct = fighter_data->figatree_curr;
                    int frameCurr = 0;
                    int frameTotal = 0;

                    // if exists
                    if (animStruct != 0)
                    {
                        // determine how many frames shield stun is
                        float animFrameTotal = animStruct->frame_num;
                        float animFrameCurr = fighter_data->state.frame;
                        float animSpeed = fighter_data->state.rate;
                        frameTotal = (animFrameTotal / animSpeed);
                        frameCurr = (animFrameCurr / animSpeed);
                    }

                    Text_SetText(text, i, "State Frame: %d/%d", frameCurr, frameTotal);
                    break;
                }
                case (INFDISP_SELFVEL):
                {
                    Text_SetText(text, i, "SelfVel: (%+.3f , %+.3f)", fighter_data->phys.self_vel.X, fighter_data->phys.self_vel.Y);
                    break;
                }
                case (INFDISP_KBVEL):
                {
                    Text_SetText(text, i, "KBVel: (%+.3f , %+.3f)", fighter_data->phys.kb_vel.X, fighter_data->phys.kb_vel.Y);
                    break;
                }
                case (INFDISP_TOTALVEL):
                {
                    Text_SetText(text, i, "TotalVel: (%+.3f , %+.3f)", fighter_data->phys.self_vel.X + fighter_data->phys.kb_vel.X, fighter_data->phys.self_vel.Y + fighter_data->phys.kb_vel.Y);
                    break;
                }
                case (INFDISP_ENGLSTICK):
                {
                    Text_SetText(text, i, "LStick:      (%+.4f , %+.4f)", fighter_data->input.lstick.X, fighter_data->input.lstick.Y);
                    break;
                }
                case (INFDISP_SYSLSTICK):
                {
                    HSD_Pad *pad = PadGetMaster(fighter_data->pad_index);
                    Text_SetText(text, i, "LStick Sys: (%+.4f , %+.4f)", pad->fstickX, pad->fstickY);
                    break;
                }
                case (INFDISP_ENGCSTICK):
                {
                    Text_SetText(text, i, "CStick:     (%+.4f , %+.4f)", fighter_data->input.cstick.X, fighter_data->input.cstick.Y);
                    break;
                }
                case (INFDISP_SYSCSTICK):
                {
                    HSD_Pad *pad = PadGetMaster(fighter_data->pad_index);
                    Text_SetText(text, i, "CStick Sys: (%+.4f , %+.4f)", pad->fsubstickX, pad->fsubstickY);
                    break;
                }
                case (INFDISP_ENGTRIGGER):
                {
                    Text_SetText(text, i, "Trigger:     (%+.3f)", fighter_data->input.trigger);
                    break;
                }
                case (INFDISP_SYSTRIGGER):
                {
                    HSD_Pad *pad = PadGetMaster(fighter_data->pad_index);
                    Text_SetText(text, i, "Trigger Sys: (%+.3f , %+.3f)", pad->ftriggerLeft, pad->ftriggerRight);
                    break;
                }
                case (INFDISP_LEDGECOOLDOWN):
                {
                    Text_SetText(text, i, "Ledgegrab Timer: %d", fighter_data->ledge_cooldown);
                    break;
                }
                case (INFDISP_INTANGREMAIN):
                {
                    int intang = fighter_data->hurt.intang_frames.respawn;
                    if (fighter_data->hurt.intang_frames.ledge > fighter_data->hurt.intang_frames.respawn)
                        intang = fighter_data->hurt.intang_frames.ledge;

                    Text_SetText(text, i, "Intangibility Timer: %d", intang);
                    break;
                }
                case (INFDISP_HITSTOP):
                {
                    Text_SetText(text, i, "Hitlag: %.0f", fighter_data->dmg.hitlag_frames);
                    break;
                }
                case (INFDISP_HITSTUN):
                {
                    // get hitstun
                    float hitstun = 0;
                    if (fighter_data->flags.hitstun == 1)
                        memcpy(&hitstun, &fighter_data->state_var.state_var1, sizeof(float));

                    Text_SetText(text, i, "Hitstun: %.0f", hitstun);
                    break;
                }
                case (INFDISP_SHIELDHEALTH):
                {
                    Text_SetText(text, i, "Shield Health: %.3f", fighter_data->shield.health);
                    break;
                }
                case (INFDISP_SHIELDSTUN):
                {
                    int stunTotal = 0;
                    int stunLeft = 0;

                    // check if taking shield stun
                    if (fighter_data->state_id == ASID_GUARDSETOFF)
                    {
                        // determine how many frames shield stun is
                        float frameTotal = JOBJ_GetJointAnimFrameTotal(fighter->hsd_object);
                        float frameCurr = fighter_data->state.frame;
                        float animSpeed = fighter_data->state.rate;
                        stunTotal = (frameTotal / animSpeed);
                        stunLeft = stunTotal - (frameCurr / animSpeed);
                        // 0 index
                        stunTotal++;
                        stunLeft++;
                    }

                    Text_SetText(text, i, "Shield Stun: %d/%d", stunLeft, stunTotal);
                    break;
                }
                case (INFDISP_GRIP):
                {
                    float grip = 0;
                    if (fighter_data->grab.victim != 0)
                    {
                        GOBJ *victim = fighter_data->grab.victim;
                        FighterData *victim_data = victim->userdata;
                        grip = victim_data->grab.grab_timer;
                    }

                    Text_SetText(text, i, "Grip Strength: %.0f", grip);
                    break;
                }
                case (INFDISP_ECBLOCK):
                {
                    Text_SetText(text, i, "ECB Lock: %d", fighter_data->coll_data.u.ecb_bot_lock_frames);
                    break;
                }
                case (INFDISP_ECBBOT):
                {
                    Text_SetText(text, i, "ECB Bottom: %.3f", fighter_data->coll_data.ecbCurr_bot.Y);
                    break;
                }
                case (INFDISP_JUMPS):
                {
                    Text_SetText(text, i, "Jumps: %d/%d", fighter_data->jump.jumps_used, fighter_data->attr.max_jumps);
                    break;
                }
                case (INFDISP_WALLJUMPS):
                {
                    Text_SetText(text, i, "Walljumps: %d", fighter_data->jump.walljumps_used);
                    break;
                }
                case (INFDISP_CANWALLJUMP):
                {
                    // no boolean specifier in c
                    const char *str;
                    if (CanWalljump(fighter))
                        str = "Can Walljump: true";
                    else
                        str = "Can Walljump: false";
                    Text_SetText(text, i, str);
                    break;
                }
                case (INFDISP_JAB):
                {
                    Text_SetText(text, i, "Jab Counter: IDK");
                    break;
                }
                case (INFDISP_LINE):
                {
                    CollData *colldata = &fighter_data->coll_data;
                    int ground = -1;
                    int ceil = -1;
                    int left = -1;
                    int right = -1;

                    if ((colldata->envFlags & ECB_GROUND) != 0)
                        ground = colldata->ground_index;
                    if ((colldata->envFlags & ECB_CEIL) != 0)
                        ceil = colldata->ceil_index;
                    if ((colldata->envFlags & ECB_WALLLEFT) != 0)
                        left = colldata->leftwall_index;
                    if ((colldata->envFlags & ECB_WALLRIGHT) != 0)
                        right = colldata->rightwall_index;

                    Text_SetText(text, i, "Lines: G:%d, C:%d, L:%d, R:%d,", ground, ceil, left, right);
                    break;
                }
                case (INFDISP_BLASTLR):
                {
                    Stage *stage = stc_stage;
                    Text_SetText(text, i, "Blastzone L/R: (%+.3f,%+.3f)", stage->blastzoneLeft, stage->blastzoneRight);
                    break;
                }
                case (INFDISP_BLASTUD):
                {
                    Stage *stage = stc_stage;
                    Text_SetText(text, i, "Blastzone U/D: (%.2f,%.2f)", stage->blastzoneTop, stage->blastzoneBottom);
                    break;
                }
                }
            }

            if (below != NULL) {
                InfoDisplayData *belowData = below->userdata;
                float y_above = belowData->menuModel->trans.Y + belowData->botLeftEdge->trans.Y*belowData->menuModel->scale.X;
                float new_y = y_above + INFDISP_BOTYOFFSET*3;
                idData->menuModel->trans.Y = new_y;
            }

            float scale = LabValues_InfoSizes[menu[OPTINF_SIZE].val];
            idData->menuModel->scale.Y = scale * INFDISP_SCALE;
            idData->menuModel->scale.X = scale * INFDISP_SCALE;
            idData->text->viewport_scale.X = scale * INFDISPTEXT_SCALE;
            idData->text->viewport_scale.Y = scale * INFDISPTEXT_SCALE;
            idData->text->trans.X =  idData->menuModel->trans.X + scale * INFDISPTEXT_X;
            idData->text->trans.Y = -idData->menuModel->trans.Y + scale * INFDISPTEXT_Y;

            JOBJ_SetMtxDirtySub(idData->menuModel);
        }
        else
        {
            // hide model and text
            JOBJ_SetFlags(idData->menuModel, JOBJ_HIDDEN);
            idData->text->hidden = 1;
        }
    }
    else
    {
        // hide model and text
        JOBJ_SetFlags(idData->menuModel, JOBJ_HIDDEN);
        idData->text->hidden = 1;
    }
}
int Fighter_GetOpponentDir(FighterData *from, FighterData *to)
{
    return (from->phys.pos.X <= to->phys.pos.X) ? 1 : -1;
}

static int IsHitlagVictim(GOBJ *character) {
    FighterData *data = character->userdata;
    int state = data->state_id;
    return data->flags.hitlag && (InHitstunAnim(state) || state == ASID_GUARDSETOFF);
}

static int InShieldStun(int state) {
    return state == ASID_GUARDSETOFF;
} 

static int in_tumble_anim(int state) {
    return state == ASID_DAMAGEFALL || (ASID_DAMAGEFLYHI <= state && state <= ASID_DAMAGEFLYROLL);
}

static int CheckIASA(FighterData *data) {
    // The spotdodge state is weird - its subaction list contains an IASA event which sets the IASA bit,
    // but the initial state entry function does not clear the flag.
    // This causes it to not function - the player can't cancel it,
    // but it causes us to think they can if it is performed after a state that clears the iasa bit (e.g. landing with an aerial).
    if (data->state_id == ASID_ESCAPE)
        return false;

    // For some reason, the iasa flag isn't reset when the state changes, only when a new action that has iasa starts.
    // So we need to do some bs tracking to figure out if the character is in iasa.
    return data->TM.iasa_frames && data->TM.iasa_frames <= data->TM.state_frame;
}

static int CheckOverlay(GOBJ *character, OverlayGroup overlay)
{
    FighterData *data = character->userdata;
    int state = data->state_id;
    int in_air = data->phys.air_state;
    int kind = data->kind;

    switch (overlay)
    {
        case (OVERLAY_ACTIONABLE):
        {
            if (InHitstunAnim(state) && HitstunEnded(character))
                return true;

            if (state == ASID_LANDING && data->state.frame >= data->attr.normal_landing_lag)
                return true;

            if (CheckIASA(data)) return true;

            if (state == ASID_CLIFFWAIT && data->TM.state_frame > 1) return true;

            if (ASID_WAIT <= state && state <= ASID_WALKFAST) return true;
            if (ASID_GUARD <= state && state <= ASID_GUARDREFLECT) return true;
            if (ASID_JUMPF <= state && state <= ASID_FALLAERIALB) return true;

            return state == ASID_TURN
                || state == ASID_PASS
                || state == ASID_CATCHWAIT
                || state == ASID_SQUATWAIT
                || state == ASID_OTTOTTOWAIT;
        }

        case (OVERLAY_HITSTUN):
            return InHitstunAnim(state) && !HitstunEnded(character);

        case (OVERLAY_LEDGE_ACTIONABLE):
            return state == ASID_CLIFFWAIT && data->TM.state_frame > 1;

        case (OVERLAY_MISSED_LCANCEL):
        {
            if (state < ASID_LANDINGAIRN || ASID_LANDINGAIRLW < state)
                return false;

            if (data->TM.state_frame == 0) {
                did_player_miss_lcancel[data->ply] = data->input.timer_trigger_any_ignore_hitlag >= 7;
            }
            return did_player_miss_lcancel[data->ply];
        }

        case (OVERLAY_CAN_FASTFALL):
        {
            if (!in_air)
                return false;

            if (InHitstunAnim(state) && !HitstunEnded(character))
                return false;

            if ((state < ASID_JUMPF || state > ASID_DAMAGEFALL)
                    && (state < ASID_DAMAGEHI1 || state > ASID_DAMAGEFLYROLL)
                    && (state < ASID_ATTACKAIRN || state > ASID_ATTACKAIRLW)
                    && state != ASID_PASS)
                return false;

            // peach, yoshi, ness, mewtwo cannot fastfall in dj animation for whatever reason.
            if ((kind == FTKIND_PEACH || kind == FTKIND_YOSHI || kind == FTKIND_NESS || kind == FTKIND_MEWTWO)
                    && (state == ASID_JUMPAERIALF || state == ASID_JUMPAERIALB))
                return false;

            if (data->flags.is_fastfall) 
                return false;

            // We can only fastfall on second frame with negative velocity.
            // This check prunes the first frame.
            if (data->phys.pos_delta.Y >= 0.0)
                return false;

            return data->phys.self_vel.Y < 0.0f;
        }

        case (OVERLAY_INVINCIBLE):
        {
            return data->hurt.kind_script != 0 || data->hurt.kind_game != 0;
        }

        case (OVERLAY_AUTOCANCEL):
        {
            if (state < ASID_ATTACKAIRN || ASID_ATTACKAIRLW < state)
                return false;

            return data->ftcmd_var.flag0 == 0;
        }

        case (OVERLAY_CROUCH):
            return state >= ASID_SQUAT && state <= ASID_SQUATRV;

        case (OVERLAY_WAIT):
            return CheckIASA(data)
                || state == ASID_WAIT
                || state == ASID_CATCHWAIT
                || state == ASID_SQUATWAIT;

        case (OVERLAY_WALK):
            return state == ASID_WALKSLOW
                || state == ASID_WALKMIDDLE
                || state == ASID_WALKFAST;

        case (OVERLAY_DASH): return state == ASID_DASH;
        case (OVERLAY_RUN): return state == ASID_RUN;

        case (OVERLAY_JUMPS_USED):
            return data->jump.jumps_used > 1;

        case (OVERLAY_FULLHOP):
        {
            if (state != ASID_JUMPF && state != ASID_JUMPB)
                return false;

            return data->state_var.state_var1 == 0;
        }

        case (OVERLAY_SHORTHOP):
        {
            if (state != ASID_JUMPF && state != ASID_JUMPB)
                return false;

            return data->state_var.state_var1 == 1;
        }

        case (OVERLAY_IASA):
            return CheckIASA(data);

        case (OVERLAY_SHIELD_STUN):
            return InShieldStun(state);
        default:
            assert("unhandled overlay");
    }

    char * err = HSD_MemAlloc(64);
    sprintf(err, "unhandled overlay idx %i", overlay);
    assert(err);
    return false;
}

// returns true if the cpu should counter in this asid state
int CPUAction_CheckASID(GOBJ *cpu, int asid_kind)
{
    FighterData *cpu_data = cpu->userdata;
    int cpu_state = cpu_data->state_id;
    int in_air = cpu_data->phys.air_state;

    switch (asid_kind)
    {
        // check custom ASID groups
        case (ASID_ANY): return true;
        case (ASID_DAMAGEAIR):
            return in_air
                && (InHitstunAnim(cpu_state) || cpu_state == ASID_DAMAGEFALL)
                && HitstunEnded(cpu);

        case (ASID_ACTIONABLE):
        {
            if (in_air)
                goto ACTIONABLEAIR;
            else
                goto ACTIONABLEGROUND;
        }

        case (ASID_ACTIONABLEAIR):
        ACTIONABLEAIR:
        {
            if (!in_air)
                return false;

            if (InHitstunAnim(cpu_state) && HitstunEnded(cpu))
                return true;

            return cpu_state == ASID_JUMPF 
                || cpu_state == ASID_JUMPB
                || cpu_state == ASID_JUMPAERIALF
                || cpu_state == ASID_JUMPAERIALB
                || cpu_state == ASID_FALL
                || cpu_state == ASID_FALLAERIALF
                || cpu_state == ASID_FALLAERIALB
                || cpu_state == ASID_DAMAGEFALL;
        }

        case (ASID_ACTIONABLEGROUND):
        ACTIONABLEGROUND:
        {
            if (in_air)
                return false;

            if (InHitstunAnim(cpu_state) && HitstunEnded(cpu))
                return true;

            if (cpu_state == ASID_LANDING && cpu_data->state.frame >= cpu_data->attr.normal_landing_lag)
                return true;

            return cpu_state == ASID_WAIT
                || cpu_state == ASID_WALKSLOW
                || cpu_state == ASID_WALKMIDDLE
                || cpu_state == ASID_WALKFAST
                || cpu_state == ASID_RUN
                || cpu_state == ASID_SQUATWAIT
                || cpu_state == ASID_OTTOTTOWAIT
                || cpu_state == ASID_GUARD
                || cpu_state == ASID_GUARDREFLECT;
        }

        case (ASID_ACTIONABLESHIELD):
        {
            return cpu_state == ASID_GUARD
                || cpu_state == ASID_GUARDREFLECT;
        }

        // check normal action states
        default: return cpu_state == asid_kind;
    }
}

int IsThrown(GOBJ *fighter) {
    FighterData *data = fighter->userdata;

    int state = data->state_id;

    GOBJ *attacker = data->grab.attacker;
    if (attacker) {
        FighterData *attacker_data = attacker->userdata;
        int attacker_kind = attacker_data->kind;

        // hardcode DK cargo throw
        if (attacker_kind == FTKIND_DK && (state == ASID_THROWNF || state == ASID_THROWNFF)) return 0;
    }

    return (ASID_THROWNF <= state && state <= ASID_THROWNLW)
        || (ASID_THROWNFF <= state && state <= ASID_THROWNFLW)
        || state == ASID_CAPTURECAPTAIN
        || state == ASID_THROWNKOOPAF
        || state == ASID_THROWNKOOPAB
        || state == ASID_THROWNKOOPAAIRF
        || state == ASID_THROWNKOOPAAIRB;
}

int CPU_IsGrabbed(GOBJ *cpu, GOBJ *hmn)
{
    FighterData *cpu_data = cpu->userdata;
    FighterData *hmn_data = hmn->userdata;

    int cpu_state = cpu_data->state_id;
    int hmn_kind = hmn_data->kind;

    return (ASID_CAPTUREPULLEDHI <= cpu_state && cpu_state <= ASID_CAPTURECUT)
        || cpu_state == ASID_CAPTUREWAITKOOPA
        || cpu_state == ASID_CAPTUREWAITKOOPAAIR
        || cpu_state == ASID_CAPTUREWAITKIRBY
        || cpu_state == ASID_DAMAGEICE
        || cpu_state == ASID_CAPTUREMASTERHAND
        || cpu_state == ASID_YOSHIEGG
        || cpu_state == ASID_CAPTUREKIRBYYOSHI
        || cpu_state == ASID_KIRBYYOSHIEGG
        || cpu_state == ASID_CAPTURELEADEAD
        || cpu_state == ASID_CAPTURELIKELIKE
        || cpu_state == ASID_CAPTUREWAITCRAZYHAND
        // hardcode DK cargo throw
        || (ASID_SHOULDEREDWAIT <= cpu_state && cpu_state <= ASID_SHOULDEREDTURN)
        || (hmn_kind == 3 && (cpu_state == ASID_THROWNF || cpu_state == ASID_THROWNFF));

    return 0;
}

int Lab_CPUPerformAction(GOBJ *cpu, int action_id, GOBJ *hmn)
{
    LabData *eventData = event_vars->event_gobj->userdata;

    // pre-set flag in case of early return.
    eventData->cpu_countering_no_interrupt = false;

    FighterData *cpu_data = cpu->userdata;
    FighterData *hmn_data = hmn->userdata;

    // get CPU action
    int action_done = 0;
    CPUAction *action_list = Lab_CPUActions[action_id];

    // clear inputs
    Fighter_ZeroCPUInputs(cpu_data);
    if (action_list == 0) return true;

    if (action_list[0].random) {
        if (stc_rndm_counter_slot == -1) {
            // get action list for counter type
            u8 *actions;
            int action_count;
        
            if (eventData->cpu_hitkind == HITKIND_SHIELD) {
                actions = CPUCounterActionsShieldRandom;
                action_count = countof(CPUCounterActionsShieldRandom);
            } else if (eventData->cpu_groundstate == 0) {
                actions = CPUCounterActionsGroundRandom;
                action_count = countof(CPUCounterActionsGroundRandom);
            } else {
                actions = CPUCounterActionsAirRandom;
                action_count = countof(CPUCounterActionsAirRandom);
            }
            
            // choose random normal counter action in action list 
            for (;;) {
                action_id = actions[HSD_Randi(action_count)];
                if (CPUACT_NORMAL_START <= action_id && action_id < CPUACT_NORMAL_END)
                    break;
            }

            stc_rndm_counter_slot = action_id;
        }
        
        action_id = stc_rndm_counter_slot;
        action_list = Lab_CPUActions[action_id];
    }

    if (action_list[0].randomAdv) {
        if (stc_rndm_counter_slot == -1) {
            int hittype_menu_idx;
            u8 *actions;
            if (eventData->cpu_hitkind == HITKIND_SHIELD) {
                actions = CPUCounterActionsShield;
                hittype_menu_idx = OPTCTR_CTRSHIELD;
            } else if (eventData->cpu_groundstate == 0) {
                actions = CPUCounterActionsGround;
                hittype_menu_idx = OPTCTR_CTRGRND;
            } else {
                actions = CPUCounterActionsAir;
                hittype_menu_idx = OPTCTR_CTRAIR;
            };
            
            // gather custom counter actions
            u8 custom_action_ids[ADV_COUNTER_COUNT];
            int custom_action_ids_count = 0;
            for (int i = 0; i < ADV_COUNTER_COUNT; ++i) {
                EventOption *custom_action_menu = LabOptions_AdvCounter[i];
                
                if (custom_action_menu[OPTCTR_LOGIC].val != CTRLOGIC_CUSTOM)
                    continue;

                u8 custom_id = actions[custom_action_menu[hittype_menu_idx].val];
                custom_action_ids[custom_action_ids_count++] = custom_id;
            }
            
            if (custom_action_ids_count == 0)
                return true;
    
            action_id = custom_action_ids[HSD_Randi(custom_action_ids_count)];
            stc_rndm_counter_slot = action_id;
        }

        action_id = stc_rndm_counter_slot;
        action_list = Lab_CPUActions[action_id];
    }
    
    int recSlot = action_list[0].recSlot;
    if (recSlot != 0) {
        eventData->cpu_countering_no_interrupt = true;

        int frame = eventData->counter_slot_frame;
        if (frame == 0 && !CPUAction_CheckASID(cpu, ASID_ACTIONABLE)) return false; // wait until actionable

        int rec_idx;
        if (recSlot == RECSLOT_RANDOM) {
            if (stc_rndm_counter_slot == -1)
                stc_rndm_counter_slot = Record_GetRandomSlot(rec_data.cpu_inputs, LabOptions_SlotChancesCPU);
            rec_idx = stc_rndm_counter_slot;
        } else {
            rec_idx = recSlot-1;
        }
        RecInputData *data = rec_data.cpu_inputs[rec_idx];

        if (data->start_frame < 0 || frame >= data->num) {
            stc_rndm_counter_slot = -1;
            eventData->counter_slot_frame = 0;
            return true;
        }

        // cpu inputs have a different range than normal inputs, so we need to convert them.
        // This will be slightly lossy, but there's not much we can do.
        RecInputs *inputs = &data->inputs[frame];
        cpu_data->cpu.lstickX = (s8)((float)inputs->stickX * 1.5875f);
        cpu_data->cpu.lstickY = (s8)((float)inputs->stickY * 1.5875f);
        cpu_data->cpu.cstickX = (s8)((float)inputs->substickX * 1.5875f);
        cpu_data->cpu.cstickY = (s8)((float)inputs->substickY * 1.5875f);
        cpu_data->cpu.ltrigger = (u8)((float)inputs->trigger / 140.f * 255.f);
        cpu_data->cpu.held = Record_RearrangeButtons(inputs);

        // If countering from shield, stub in a f1 shield input for convenience.
        // This allows you to record from a non-shielding position / without stubbing in 1f of shield yourself.
        if (eventData->cpu_hitkind == HITKIND_SHIELD && frame == 0)
            cpu_data->cpu.held |= PAD_TRIGGER_R;

        eventData->counter_slot_frame = frame + 1;
        return false;
    }

    s16 cpu_frame = cpu_data->state.frame;
    if (cpu_frame == -1)
        cpu_frame = 0;

    // perform command
    // loop through all inputs
    for (int action_i = 0; ; action_i++)
    {
        CPUAction *action_input = &action_list[action_i];
        if (action_input->state == 0xFFFF)
            break;

        if (!CPUAction_CheckASID(cpu, action_input->state))
            continue;

        if (action_input->custom_check && !action_input->custom_check(cpu))
            continue;

        // check if im on the right frame
        if (cpu_frame < action_input->frameLow)
            continue;

        // stick direction
        int dir = 1;
        switch (action_input->stickDir) {
        case STCKDIR_NONE:
            break;
        case STCKDIR_TOWARD:
            dir = Fighter_GetOpponentDir(cpu_data, hmn_data);
            break;
        case STCKDIR_AWAY:
            dir = -Fighter_GetOpponentDir(cpu_data, hmn_data);
            break;
        case STCKDIR_FRONT:
            dir = cpu_data->facing_direction;
            break;
        case STCKDIR_BACK:
            dir = -cpu_data->facing_direction;
            break;
        case STICKDIR_RDM:
            dir = HSD_Randi(2) ? -1 : 1;
            break;
        default:
            assert("Invalid stick dir");
        }

        // perform this action
        cpu_data->cpu.held = action_input->input;
        cpu_data->cpu.lstickX = dir * action_input->stickX;
        cpu_data->cpu.lstickY = action_input->stickY;
        cpu_data->cpu.cstickX = dir * action_input->cstickX;
        cpu_data->cpu.cstickY = action_input->cstickY;

        // check if this was the last action
        if (action_input->isLast == 1)
            action_done = 1;

        break;
    }
    
    if (action_done)
        stc_rndm_counter_slot = -1;

    return action_done;
}

void CPUResetVars(void) {
    LabData *eventData = event_vars->event_gobj->userdata;

    // reset CPU think variables
    eventData->cpu_state = CPUSTATE_START;
    eventData->cpu_hitshield = 0;
    eventData->cpu_hitnum = 0;
    eventData->cpu_countertimer = 0;
    eventData->cpu_lasthit = -1;
    eventData->cpu_lastshieldstun = -1;
    eventData->cpu_hitkind = -1;
    eventData->cpu_isactionable = 0;
    eventData->cpu_sdinum = 0;
    eventData->cpu_miss_tech_wait_timer = 0;

    eventData->counter_slot_frame = 0;
    stc_rndm_counter_slot = -1;
    stc_powershield_timer = -1;
}

// Each SDI input shifts the victim roughly 6 units, so how far the CPU can
// actually reach scales with how many inputs it is set to make.
#define SDI_UNITS_PER_INPUT 6.0f

// How close to the edge slideoff DI actually works from. ASDI only shifts you a
// few units, so this is "stood on the lip", roughly where a tech roll leaves you
// - not anywhere on the platform.
#define SLIDEOFF_EDGE_RANGE 10.0f

// Is there ground within `reach` below (x, y)? Optionally reports the drop
// distance so two candidates can be compared.
static int Lab_GroundBelow(float x, float y, float reach, float *out_drop)
{
    Vec3 coll_pos;
    int line_index;
    int line_kind;
    Vec3 line_unk;

    int hit = GrColl_RaycastGround(&coll_pos, &line_index, &line_kind, &line_unk,
                                   -1, -1, -1, 0, x, y + 2.0f, x, y - reach, 0);
    if (hit != 1)
        return 0;

    if (out_drop != 0)
        *out_drop = y - coll_pos.Y;

    return 1;
}

// SDI toward the near edge of the platform the CPU is standing on, so it slides
// off. Returns 0 when not on a platform, since sliding off the main stage floor
// is not a thing.
// Which way is the nearer edge of the ground the fighter is stood on, and how
// far off is it? Works on the stage as well as platforms - slideoff DI is a
// stage edge technique too.
static int Lab_GroundEdge(FighterData *data, int *out_dir, float *out_dist)
{
    // Raycast for the ground rather than reading the fighter's own
    // ground_index. By the time a hit is processed the knockback has often
    // already lifted the CPU, which clears that index and made this fail
    // exactly when slideoff was being attempted.
    Vec3 coll_pos;
    int line;
    int line_kind;
    Vec3 line_unk;

    float x = data->phys.pos.X;
    float y = data->phys.pos.Y;

    if (GrColl_RaycastGround(&coll_pos, &line, &line_kind, &line_unk,
                             -1, -1, -1, 0, x, y + 4.f, x, y - 12.f, 0) != 1)
        return 0;

    Vec3 left;
    Vec3 right;
    GrColl_GetGroundLineEndLeft(line, &left);
    GrColl_GetGroundLineEndRight(line, &right);

    float to_left = x - left.X;
    float to_right = right.X - x;

    if (to_right < to_left)
    {
        *out_dir = 1;
        *out_dist = to_right;
    }
    else
    {
        *out_dir = -1;
        *out_dist = to_left;
    }

    return 1;
}

static void Lab_UpdateOptionAvailability(void);

// Menu hook. Greying is recomputed every frame anyway, but the menu draws
// before Event_Update runs, so without this a row only changes appearance
// after the cursor moves and forces a redraw.
void Lab_RefreshAvailability(GOBJ *menu_gobj, int value)
{
    Lab_UpdateOptionAvailability();
}

// Shared by the preset row and every move toggle under it. OnChange is not told
// which option moved, so the preset's own value is tracked here: if it differs
// from what was last applied the preset itself changed, otherwise a move was
// ticked by hand and the preset no longer describes the set.
static int survival_preset_applied = SDIPRESET_CUSTOM;

void Lab_ApplySurvivalPreset(GOBJ *menu_gobj, int value)
{
    int preset = LabOptions_SurvivalDI[OPTSDI_PRESET].val;

    if (preset == survival_preset_applied)
    {
        LabOptions_SurvivalDI[OPTSDI_PRESET].val = SDIPRESET_CUSTOM;
        survival_preset_applied = SDIPRESET_CUSTOM;
        return;
    }

    if (preset != SDIPRESET_CUSTOM)
    {
        // DK's kill moves: fair, up b and a charged neutral b.
        static const int dk_kill[] = {OPTSDI_FAIR, OPTSDI_UPB, OPTSDI_NEUTRALB};

        int on = (preset == SDIPRESET_ALL) ? 1 : 0;
        for (int i = OPTSDI_FIRSTMOVE; i < OPTSDI_COUNT; ++i)
            LabOptions_SurvivalDI[i].val = on;

        if (preset == SDIPRESET_DKKILL)
        {
            for (int i = 0; i < (int)countof(dk_kill); ++i)
                LabOptions_SurvivalDI[dk_kill[i]].val = 1;
        }
    }

    survival_preset_applied = preset;
}

// Melee only exposes a move's damage, knockback growth and base knockback while
// its hitbox is live, so there is nothing to read from cold. Instead every move
// is recorded the first time its hitboxes come out, whether or not it connects,
// and the menu picks from what has been seen.
typedef struct KnockdownMove
{
    float dmg;
    s16 kbg;
    s16 bkb;
    s16 set_kb;
    s16 angle;
    u8 seen;
} KnockdownMove;

static KnockdownMove knockdown_moves[KDMOVE_COUNT];

// Specials are character specific action states, so they cannot be identified
// by state id the way the normal attacks can. Remember which special the player
// most recently started from the direction held when B was pressed.
static int last_special_move = KDMOVE_NEUTRALB;

// Which entry does this action state belong to? -1 for anything that is not one
// of the moves on the list.
static int Lab_KnockdownSlotForState(int state)
{
    switch (state)
    {
    case ASID_ATTACK11:
    case ASID_ATTACK12:
    case ASID_ATTACK100START:  return KDMOVE_JAB;
    case ASID_ATTACKDASH:      return KDMOVE_DASH;
    case ASID_ATTACKS3S:
    case ASID_ATTACKS3HI:
    case ASID_ATTACKS3LW:      return KDMOVE_FTILT;
    case ASID_ATTACKHI3:       return KDMOVE_UTILT;
    case ASID_ATTACKLW3:       return KDMOVE_DTILT;
    case ASID_ATTACKS4S:
    case ASID_ATTACKS4HI:
    case ASID_ATTACKS4LW:      return KDMOVE_FSMASH;
    case ASID_ATTACKHI4:       return KDMOVE_USMASH;
    case ASID_ATTACKLW4:       return KDMOVE_DSMASH;
    case ASID_ATTACKAIRN:      return KDMOVE_NAIR;
    case ASID_ATTACKAIRF:      return KDMOVE_FAIR;
    case ASID_ATTACKAIRB:      return KDMOVE_BAIR;
    case ASID_ATTACKAIRHI:     return KDMOVE_UAIR;
    case ASID_ATTACKAIRLW:     return KDMOVE_DAIR;
    }

    // character specific states are the specials
    if (state >= 0x155)
        return last_special_move;

    return -1;
}

// Forget every move that has been seen, so turning Show Move Data on reprints
// everything rather than staying silent for moves already used this session.
void Lab_ResetMoveData(GOBJ *menu_gobj, int value)
{
    for (int i = 0; i < KDMOVE_COUNT; ++i)
        knockdown_moves[i].seen = 0;
}

// Watch the player's hitboxes and record whatever move they belong to.
static void Lab_RecordKnockdownMoves(FighterData *hmn_data)
{
    HSD_Pad *pad = PadGetMaster(hmn_data->pad_index);
    if (pad->down & HSD_BUTTON_B)
    {
        float sx = pad->fstickX;
        float sy = pad->fstickY;
        float ax = sx < 0.f ? -sx : sx;

        if (sy > 0.5f)        last_special_move = KDMOVE_UPB;
        else if (sy < -0.5f)  last_special_move = KDMOVE_DOWNB;
        else if (ax > 0.5f)   last_special_move = KDMOVE_SIDEB;
        else                  last_special_move = KDMOVE_NEUTRALB;
    }

    int slot = Lab_KnockdownSlotForState(hmn_data->state_id);
    if (slot < 0)
        return;

    for (int i = 0; i < (int)countof(hmn_data->hitbox); ++i)
    {
        ftHit *h = &hmn_data->hitbox[i];
        if (!h->active)
            continue;

        knockdown_moves[slot].dmg = h->dmg_f;
        knockdown_moves[slot].kbg = h->kb_growth;
        knockdown_moves[slot].bkb = h->kb;
        knockdown_moves[slot].set_kb = h->wdsk;
        knockdown_moves[slot].angle = h->angle;

        // Print each move once, the first time its hitbox comes out, so the
        // real values can be read off rather than taken from a frame data site.
        // Damage is scaled by 10 and printed as two ints - Message_Display is
        // only used with integer formats elsewhere.
        if (!knockdown_moves[slot].seen &&
            LabOptions_Combo[OPTCOMBO_MOVEDATA].val)
        {
            int dmg10 = (int)(h->dmg_f * 10.0f);
            event_vars->Message_Display(
                OSD_Miscellaneous, hmn_data->ply, MSGCOLOR_YELLOW,
                "%s  d%d.%d a%d g%d b%d w%d", LabValues_KnockdownMove[slot],
                dmg10 / 10, dmg10 % 10, h->angle, h->kb_growth, h->kb,
                h->wdsk);
        }

        knockdown_moves[slot].seen = 1;
        return;
    }
}

// Melee takes a slice off a move's damage for each recent use of it, weighted
// by how recent. Stale Level is how many of those recent slots the move is
// assumed to occupy, so level 3 is the damage after using it three times in a
// row - which is what you want when asking "when does this start knocking down
// in a real combo" rather than off a fresh hit.
static float Lab_StaleMultiplier(int level)
{
    static const float weights[9] = {
        0.09f, 0.08f, 0.07f, 0.06f, 0.05f, 0.04f, 0.03f, 0.02f, 0.01f
    };

    if (level > 9)
        level = 9;

    float mult = 1.0f;
    for (int i = 0; i < level; ++i)
        mult -= weights[i];

    if (mult < 0.01f)
        mult = 0.01f;

    return mult;
}

// Melee's knockback formula. Percent is the victim's damage before the hit.
static float Lab_Knockback(int percent, float dmg, int kbg, int bkb, float weight)
{
    float p = (float)percent + dmg;
    float d = dmg;

    float kb = ((((p / 10.0f) + ((p * d) / 20.0f))
                 * (200.0f / (weight + 100.0f)) * 1.4f) + 18.0f)
               * ((float)kbg / 100.0f) + (float)bkb;

    return kb;
}

// Percent at which a move first knocks the CPU down. Knockback of 80 is where
// the victim is taken off their feet into tumble. Returns -1 when the move
// never gets there, which is what set knockback moves do.
static int Lab_KnockdownPercent(FighterData *cpu_data, KnockdownMove *move, float dmg)
{
    if (move->set_kb != 0)
        return -1; // set knockback ignores percent entirely

    float weight = cpu_data->attr.weight;

    for (int p = 0; p <= 999; ++p)
    {
        if (Lab_Knockback(p, dmg, move->kbg, move->bkb, weight) >= 80.0f)
            return p;
    }

    return -1;
}

void Lab_ComboSetKnockdownPercent(GOBJ *menu_gobj)
{
    GOBJ *cpu = Fighter_GetGObj(1);
    if (cpu == 0)
        return;

    FighterData *cpu_data = cpu->userdata;

    int slot = LabOptions_Combo[OPTCOMBO_KNOCKDOWNMOVE].val;
    KnockdownMove *move = &knockdown_moves[slot];

    if (!move->seen)
    {
        event_vars->Message_Display(OSD_Miscellaneous, 0, MSGCOLOR_RED,
                                    "%s not used yet", LabValues_KnockdownMove[slot]);
        return;
    }

    int stale = LabOptions_Combo[OPTCOMBO_KNOCKDOWNSTALE].val;
    float dmg = move->dmg * Lab_StaleMultiplier(stale);
    if (dmg < 0.1f)
        dmg = 0.1f;

    int percent = Lab_KnockdownPercent(cpu_data, move, dmg);

    if (percent < 0)
    {
        event_vars->Message_Display(OSD_Miscellaneous, 0, MSGCOLOR_RED,
                                    "%s never knocks down", LabValues_KnockdownMove[slot]);
        return;
    }

    LabOptions_Combo[OPTCOMBO_PCNTSWITCH].val = percent;

    // Report the inputs alongside the answer. The formula and the knockback 80
    // threshold are both taken on trust, so if a number looks wrong this shows
    // whether the move data was captured correctly or the maths is off.
    event_vars->Message_Display(OSD_Miscellaneous, 0, MSGCOLOR_GREEN,
                                "%s d%d g%d b%d w%d\nknocks down %d%%",
                                LabValues_KnockdownMove[slot],
                                move->dmg, move->kbg, move->bkb,
                                (int)cpu_data->attr.weight, percent);
}

// Frames after a roll during which slideoff still counts as following it. By
// the time a hit lands the roll is two states back - roll, then wait, then the
// damage state - so checking the previous state alone never matched.
#define SLIDEOFF_ROLL_WINDOW 45
static int slideoff_roll_window = 0;

// Tech rolls and getup rolls. Slideoff is a follow up to one of these, since
// that is what leaves the CPU sat on the lip in the first place.
static int Lab_IsRollState(int state)
{
    return state == ASID_PASSIVESTANDF || state == ASID_PASSIVESTANDB ||
           state == ASID_DOWNFOWARDU || state == ASID_DOWNBACKU ||
           state == ASID_DOWNFOWARDD || state == ASID_DOWNBACKD;
}

// Slideoff DI. The C-stick down is handled by forcing ASDI, this part is the
// trajectory DI, and it has to be a real DI angle rather than a raw stick
// direction: DI shifts the knockback trajectory, so pushing flat sideways does
// not reliably buy horizontal travel. Take whichever perpendicular to the
// knockback carries the CPU toward the edge, which is the "DI away" that gives
// the horizontal momentum to slide off with.
//
// Gated on having just rolled, because that is when this comes up - straight
// out of a tech roll or a getup roll from a missed tech - and on actually being
// near the edge, since rolling inward does not set it up.
static int Lab_TDISlideOff(LabData *eventData, FighterData *cpu_data,
                           float kb_angle, float dir)
{
    int edge_dir = 0;
    float dist = -1.f;
    int on_ground = Lab_GroundEdge(cpu_data, &edge_dir, &dist);


    // A hit that sends the CPU into tumble is not one you slide off. There is no
    // knockdown to edge cancel - it is simply launched away - so the technique
    // does not apply and the else direction should handle it instead.
    int state = cpu_data->state_id;
    if (state == ASID_DAMAGEFALL ||
        (ASID_DAMAGEFLYHI <= state && state <= ASID_DAMAGEFLYROLL))
        return 0;

    if (slideoff_roll_window <= 0)
        return 0;

    if (!on_ground)
        return 0;

    if (dist > SLIDEOFF_EDGE_RANGE)
        return 0;

    float tdi_angle;
    if (kb_angle <= M_PI)
        tdi_angle = kb_angle - M_PI * 0.5 * dir;
    else
        tdi_angle = kb_angle + M_PI * 0.5 * dir;

    float tdi_x = cos(tdi_angle) * 127;
    float tdi_y = sin(tdi_angle) * 127;

    // flip to whichever perpendicular points at the edge
    if ((tdi_x > 0.f) != (edge_dir > 0))
    {
        tdi_x = -tdi_x;
        tdi_y = -tdi_y;
    }

    eventData->cpu_tdi_lstick_x = tdi_x;
    eventData->cpu_tdi_lstick_y = tdi_y;
    return 1;
}

// Aim the CPU at ground it could actually drop onto: straight down if there is
// something directly below, otherwise diagonally toward whichever side has the
// shorter drop. With nothing in range it returns 0 and the caller uses the
// Toward Ground Else direction.
//
// Range is 6 units per SDI input, which is roughly what one SDI shifts the
// victim, so it only fires when landing is genuinely reachable.
static int Lab_SDITowardGround(LabData *eventData, FighterData *cpu_data)
{
    if (cpu_data->phys.air_state == 0)
        return 0;

    int sdi_num = LabOptions_CPU[OPTCPU_SDINUM].val;
    if (sdi_num < 1)
        sdi_num = 1;

    // SDI only happens during hitlag, so the move itself caps how many inputs
    // are actually available no matter what the option asks for. A 4 frame
    // hitlag move cannot be SDIed 7 times, and treating it as if it could made
    // ground look reachable when it was not.
    int hitlag = (int)cpu_data->dmg.hitlag_frames;
    if (hitlag > 0 && hitlag < sdi_num)
        sdi_num = hitlag;

    float reach = SDI_UNITS_PER_INPUT * (float)sdi_num;

    float x = cpu_data->phys.pos.X;
    float y = cpu_data->phys.pos.Y;

    // straight down
    if (Lab_GroundBelow(x, y, reach, 0))
    {
        eventData->cpu_sdi_lstick_x = 0;
        eventData->cpu_sdi_lstick_y = -127;
        return 1;
    }

    // off to one side - a platform edge or the lip of the stage
    float drop_left = 0.f;
    float drop_right = 0.f;
    int has_left = Lab_GroundBelow(x - reach, y, reach, &drop_left);
    int has_right = Lab_GroundBelow(x + reach, y, reach, &drop_right);

    if (has_left || has_right)
    {
        int go_right = has_right && (!has_left || drop_right < drop_left);
        eventData->cpu_sdi_lstick_x = go_right ? 90 : -90;
        eventData->cpu_sdi_lstick_y = -90;
        return 1;
    }

    return 0;
}

static void Lab_ComboProfileOnHit(FighterData *cpu_data);

// Melee Lab edition, opponent prep -----------------------------------------
//
// The Air Chances' pick for the current hit (GetCounterInfo), made once a hit:
// CPUOnHit clears it. Wait (no action) leaves the CPU holding still in the
// air until it lands, instead of the recovery logic a CPU in the air with
// nothing to do gets otherwise (it jumped out of every low-percent throw).
static int stc_chance_picked = false;
static int stc_chance_action = CPUACT_NONE;
static int stc_chance_wait = false;

// weights -> the index picked in proportion, or -1 when they are all 0
static int Lab_PickWeighted(EventOption *opts, int n)
{
    int total = 0;
    for (int i = 0; i < n; i++)
        total += opts[i].val > 0 ? opts[i].val : 0;
    if (total <= 0)
        return -1;
    int roll = HSD_Randi(total);
    for (int i = 0; i < n; i++) {
        int w = opts[i].val > 0 ? opts[i].val : 0;
        if (roll < w)
            return i;
        roll -= w;
    }
    return n - 1;
}

static int Lab_AirChanceAction(void)
{
    if (!stc_chance_picked) {
        stc_chance_picked = true;
        int i = Lab_PickWeighted(LabOptions_AirChances, AIRCHANCE_COUNT);
        stc_chance_action = i < 0 ? CPUACT_NONE : AirChanceActions[i];
        stc_chance_wait = i == AIRCHANCE_WAIT;
    }
    return stc_chance_action;
}

// The chase count: from a throw's release, did you hit (or grab) the CPU
// again before it could act? A hit is its percent going up (the Lab's hit
// number goes back to 0 when the CPU lands, so it can't say). A pass is a hit
// or a grab while it is still out of action, or within LAB_CHASE_GRACE frames
// of its first free one; a miss is LAB_CHASE_GRACE free frames with no hit.
// A regrab and throw before it resolves is a pass; a restore or a death
// closes it uncounted. Each is an attempt on the row "Training Lab: Chase"
// (practice.c, Practice_Count), its run record v0 = frames from the release,
// v1 = the throw (its state), v2 = the CPU's state when it resolved.
#define LAB_CHASE_ROW "Training Lab: Chase"
#define LAB_REC_CHASE 16             // PRACTICE_REC_CHASE (practice.h)
#define LAB_CHASE_GRACE 3
static int stc_chase_open = false;
static int stc_chase_frames = 0;
static int stc_chase_free = 0;
static float stc_chase_percent = 0;   // the CPU's percent the follow-up has to raise
static int stc_chase_throw = 0;

static void Lab_ChaseClose(int counted, int caught, int cpu_state)
{
    if (!stc_chase_open)
        return;
    stc_chase_open = false;
    // (not in a Trial's Practice, nor in its play after a result: Trials_CountsChases)
    if (!counted || event_vars->Practice_Count == NULL || !Trials_CountsChases())
        return;
    event_vars->Practice_Detail(stc_chase_frames, stc_chase_throw, cpu_state);
    event_vars->Practice_Count(LAB_CHASE_ROW, LAB_REC_CHASE, caught);
}

static int Lab_HmnThrowing(FighterData *hmn_data)
{
    return ASID_THROWF <= hmn_data->state_id && hmn_data->state_id <= ASID_THROWLW;
}

void CPUOnHit(void) {
    LabData *eventData = event_vars->event_gobj->userdata;
    GOBJ *hmn = Fighter_GetGObj(0);
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *hmn_data = hmn->userdata;
    FighterData *cpu_data = cpu->userdata;

    DIDraw_Reset(cpu_data->ply);

    // a new hit: the Air Chances pick again
    stc_chance_picked = false;
    stc_chance_wait = false;

    eventData->cpu_isactionable = 0;
    eventData->cpu_countertimer = 0;
    eventData->cpu_hitnum++;

    // percent may have crossed the switch point since the last hit
    Lab_ComboProfileOnHit(cpu_data);

    
    // if set during TDI calc, SDI and ASDI will override and follow suit
    CustomTDI *custom_di = NULL;

    // decide TDI direction ------------------------------------
    
    float hit_angle; // knockback angle, ignoring direction.
    float dir; // x direction from cpu to attacker to DI based on.
    if (IsThrown(cpu))
    {
        FighterData *attacker_data = cpu_data->grab.attacker->userdata;

        float reverse_min_angle = 95.0f * M_1DEGREE;

        hit_angle = (float)attacker_data->throw_hitbox[0].angle * M_1DEGREE;

        if (attacker_data->state_id != ASID_THROWB) {
            if (hit_angle < reverse_min_angle) {
                // Most throws
                dir = -attacker_data->facing_direction;
            } else {
                // Is a "reverse" throw (e.x. marth dthrow)
                dir = attacker_data->facing_direction;
                hit_angle = M_PI - hit_angle;
            }
        } else {
            // Bthrow is special - we can't use attacker direction cuz it's different between throws,
            // e.x. peach doesn't turn around, but fox does. So we need to use cpu direction.
            // We assume that bthrows will always be a "reverse" throw.

            dir = cpu_data->facing_direction;
            if (hit_angle > reverse_min_angle)
                hit_angle = M_PI - hit_angle;
        }
    }
    else
    {
        hit_angle = Fighter_GetKnockbackAngle(cpu_data);
        dir = Fighter_GetOpponentDir(cpu_data, hmn_data);
    }

    float kb_angle; // actual knockback angle.
    if (dir < 0)
        kb_angle = hit_angle;
    else
        kb_angle = M_PI - hit_angle;

    // modulus angle
    float M_PI2 = M_PI*2;
    while (kb_angle < 0) kb_angle += M_PI2;
    while (kb_angle >= M_PI2) kb_angle -= M_PI2;

    // calc TDI vals
    int tdi_kind = LabOptions_CPU[OPTCPU_TDI].val;

    // Survival DI is per move: whatever the player is currently attacking with
    // is looked up in the checklist, and only the ticked moves get DI'd for
    // survival.
    //
    // This is deliberately the highest priority DI decision - it is resolved
    // first, and nothing below reads the menu setting again, so a ticked move
    // beats Slide Off, the percent profiles and everything else. CPUOnHit runs
    // on the frame of the hit, so state_id is still the attacking state.
    // Throws are not on the list and resolve to -1, leaving them alone.
    {
        int move = Lab_KnockdownSlotForState(hmn_data->state_id);
        if (move >= 0 && LabOptions_SurvivalDI[OPTSDI_FIRSTMOVE + move].val)
        {
            tdi_kind = CPUTDI_TOWARDCENTER;

            if (LabOptions_SurvivalDI[OPTSDI_SHOWUSED].val)
                event_vars->Message_Display(OSD_Miscellaneous, cpu_data->ply,
                                            MSGCOLOR_YELLOW, "Survival DI: %s",
                                            LabValues_KnockdownMove[move]);
        }
    }

    // Slide Off resolves before the switch. With no edge in range it hands over
    // to whichever DI the else option names.
    int slideoff = 0;
    if (tdi_kind == CPUTDI_SLIDEOFF)
    {
        if (Lab_TDISlideOff(eventData, cpu_data, kb_angle, dir))
        {
            tdi_kind = -1; // handled, fall through the switch
            slideoff = 1;
        }
        else
        {
            tdi_kind = LabOptions_CPU[OPTCPU_SLIDEOFFELSE].val;
        }
    }

    switch (tdi_kind)
    {
        case (CPUTDI_RANDOM):
        TDI_RANDOM:
        {
            switch (HSD_Randi(3)) {
                case 0: goto TDI_IN;
                case 1: goto TDI_OUT;
                case 2: goto TDI_NONE;
                default: goto TDI_IN; // just here to prevent warning
            }
        }

        case (CPUTDI_IN):
        TDI_IN:
        {
            float tdi_angle;
            if (kb_angle <= M_PI)
                tdi_angle = kb_angle - M_PI * 0.5 * dir;
            else
                tdi_angle = kb_angle + M_PI * 0.5 * dir;

            eventData->cpu_tdi_lstick_x = cos(tdi_angle) * 127;
            eventData->cpu_tdi_lstick_y = sin(tdi_angle) * 127;

            break;
        }

        case (CPUTDI_OUT):
        TDI_OUT:
        {
            float tdi_angle;
            if (kb_angle <= M_PI)
                tdi_angle = kb_angle + M_PI * 0.5 * dir;
            else
                tdi_angle = kb_angle - M_PI * 0.5 * dir;

            eventData->cpu_tdi_lstick_x = cos(tdi_angle) * 127;
            eventData->cpu_tdi_lstick_y = sin(tdi_angle) * 127;

            break;
        }
        case (CPUTDI_NATURAL):
        {
            struct DI { s8 x; s8 y; };
            static const struct DI di_options[] = {
                // upper half TDI angles
                {-127, 0},
                {127, 0},
                {-89, 89},
                {89, 89},
                {0, 127},
                
                // downwards TDI angles - only apply during combos to avoid floorhugging
                {89, -89},
                {-89, -89},
                {0, -127},
            };
            
            int di_num = eventData->cpu_hitnum > 1 ? 8 : 5;
            struct DI di = di_options[HSD_Randi(di_num)];
            
            eventData->cpu_tdi_lstick_x = di.x;
            eventData->cpu_tdi_lstick_y = di.y;
            break;
        }
        case (CPUTDI_CUSTOM):
        {
            int hit_idx = eventData->cpu_hitnum - 1;

            // ensure we have a DI input for this hitnum
            if (hit_idx < stc_tdi_val_num)
            {
                custom_di = &stc_tdi_vals[hit_idx];
                int dir_factor = CustomTDI_DirectionFactor(cpu, hmn, custom_di);
                eventData->cpu_tdi_lstick_x = (int)(custom_di->lstickX * 127.f) * dir_factor;
                eventData->cpu_tdi_lstick_y = (int)(custom_di->lstickY * 127.f);
                break;
            } else {
                goto TDI_RANDOM;
            }
        }
        case (CPUTDI_RANDOM_CUSTOM):
        {
            custom_di = &stc_tdi_vals[HSD_Randi(stc_tdi_val_num)];
            int dir_factor = CustomTDI_DirectionFactor(cpu, hmn, custom_di);
            eventData->cpu_tdi_lstick_x = (int)(custom_di->lstickX * 127.f) * dir_factor;
            eventData->cpu_tdi_lstick_y = (int)(custom_di->lstickY * 127.f);
            break;
        }
        case (CPUTDI_SLIGHTRANDOM):
        {
            // a small nudge up or down, without committing to a side
            int mag = 36 + HSD_Randi(31);
            eventData->cpu_tdi_lstick_x = 0;
            eventData->cpu_tdi_lstick_y = HSD_Randi(2) ? mag : -mag;
            break;
        }

        case (CPUTDI_SLIGHTTOWARD):
        {
            // drifts in towards the opponent, landing in front of or behind them
            int mag = 86 + HSD_Randi(20);
            eventData->cpu_tdi_lstick_x = mag * Fighter_GetOpponentDir(cpu_data, hmn_data);
            eventData->cpu_tdi_lstick_y = 0;
            break;
        }

        case (CPUTDI_DOWNAWAY):
        {
            eventData->cpu_tdi_lstick_x = -89 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            eventData->cpu_tdi_lstick_y = -89;
            break;
        }

        case (CPUTDI_TOWARDCENTER):
        {
            // DI the perpendicular that carries the CPU back toward the middle
            // of the stage rather than out toward a blast zone.
            float toward_middle = (cpu_data->phys.pos.X > 0.f) ? -1.f : 1.f;

            float tdi_angle;
            if (kb_angle <= M_PI)
                tdi_angle = kb_angle - M_PI * 0.5 * dir;
            else
                tdi_angle = kb_angle + M_PI * 0.5 * dir;

            float tdi_x = cos(tdi_angle) * 127;
            float tdi_y = sin(tdi_angle) * 127;

            // flip to whichever perpendicular points inward
            if ((tdi_x > 0.f) != (toward_middle > 0.f))
            {
                tdi_x = -tdi_x;
                tdi_y = -tdi_y;
            }

            eventData->cpu_tdi_lstick_x = tdi_x;
            eventData->cpu_tdi_lstick_y = tdi_y;
            break;
        }

        case (CPUTDI_CHANCES):
        {
            // the stick toward or away from the opponent (dir is the way
            // to them), up, down or none: as Melee Lab reads a player's DI
            switch (Lab_PickWeighted(LabOptions_DIChances, DICHANCE_COUNT)) {
                case DICHANCE_TOWARD:
                    eventData->cpu_tdi_lstick_x = 127 * (dir < 0 ? -1 : 1);
                    eventData->cpu_tdi_lstick_y = 0;
                    break;
                case DICHANCE_AWAY:
                    eventData->cpu_tdi_lstick_x = 127 * (dir < 0 ? 1 : -1);
                    eventData->cpu_tdi_lstick_y = 0;
                    break;
                case DICHANCE_UP:
                    eventData->cpu_tdi_lstick_x = 0;
                    eventData->cpu_tdi_lstick_y = 127;
                    break;
                case DICHANCE_DOWN:
                    eventData->cpu_tdi_lstick_x = 0;
                    eventData->cpu_tdi_lstick_y = -127;
                    break;
                default:
                    goto TDI_NONE;
            }
            break;
        }

        case (CPUTDI_NONE):
        TDI_NONE:
        {
            eventData->cpu_tdi_lstick_x = 0;
            eventData->cpu_tdi_lstick_y = 0;
            break;
        }
    }
    
    // decide ASDI direction ----------------------------------------
    
    // slideoff DI is an ASDI technique - the C-stick down is what does the work,
    // so it overrides whatever the ASDI option says
    if (slideoff)
    {
        eventData->cpu_asdi_cstick_x = 0;
        eventData->cpu_asdi_cstick_y = -127;
        goto ASDI_DONE;
    }

    // only apply ASDI setting when not using custom TDI.
    if (custom_di) goto ASDI_AUTO;

    int asdi_kind = LabOptions_CPU[OPTCPU_ASDI].val;
    switch (asdi_kind)
    {
        case (ASDI_AUTO):
        ASDI_AUTO:
        {
            // follow TDI
            eventData->cpu_asdi_cstick_x = 0;
            eventData->cpu_asdi_cstick_y = 0;
            break;
        }
        case (ASDI_AWAY):
        {
            eventData->cpu_asdi_cstick_x = -127 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            eventData->cpu_asdi_cstick_y = 0;
            break;
        }
        case (ASDI_TOWARD):
        {
            eventData->cpu_asdi_cstick_x = 127 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            eventData->cpu_asdi_cstick_y = 0;
            break;
        }
        case (ASDI_LEFT):
        {
            eventData->cpu_asdi_cstick_x = -127;
            eventData->cpu_asdi_cstick_y = 0;
            break;
        }
        case (ASDI_RIGHT):
        {
            eventData->cpu_asdi_cstick_x = 127;
            eventData->cpu_asdi_cstick_y = 0;
            break;
        }
        case (ASDI_UP):
        {
            eventData->cpu_asdi_cstick_x = 0;
            eventData->cpu_asdi_cstick_y = 127;
            break;
        }
        case (ASDI_DOWN):
        {
            eventData->cpu_asdi_cstick_x = 0;
            eventData->cpu_asdi_cstick_y = -127;
            break;
        }
    }
    ASDI_DONE:;

    // decide SDI direction ------------------------------------
    
    if (custom_di) goto SDI_AUTO;

    int sdi_kind = LabOptions_CPU[OPTCPU_SDIDIR].val;

    // Toward Ground resolves before the switch. If it found somewhere to drop
    // onto it has already set the inputs, otherwise it hands over to whichever
    // direction the else option names.
    if (sdi_kind == SDIDIR_TOWARDGROUND)
    {
        if (Lab_SDITowardGround(eventData, cpu_data))
            sdi_kind = -1; // handled, fall through the switch
        else
            sdi_kind = LabOptions_CPU[OPTCPU_SDIGROUNDELSE].val;
    }

    switch (sdi_kind) {
        case (SDIDIR_AUTO):
        SDI_AUTO:
        {
            eventData->cpu_sdi_lstick_x = eventData->cpu_tdi_lstick_x;
            eventData->cpu_sdi_lstick_y = eventData->cpu_tdi_lstick_y;
            break;
        }
        case (SDIDIR_RANDOM):
        {
            // when grounded, only left right
            if (cpu_data->phys.air_state == 0)
            {
                eventData->cpu_sdi_lstick_x = HSD_Randi(2) ? -127 : 127;
                eventData->cpu_sdi_lstick_y = 0;
            }
            // when airborne, any direction
            else
            {
                float angle = HSD_Randf() * (2.f * M_PI);
                eventData->cpu_sdi_lstick_x = cos(angle) * 127.f;
                eventData->cpu_sdi_lstick_y = sin(angle) * 127.f;
            }
            break;
        }
        case (SDIDIR_AWAY):
        {
            eventData->cpu_sdi_lstick_x = -127 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            eventData->cpu_sdi_lstick_y = 0;
            break;
        }
        case (SDIDIR_TOWARD):
        {
            eventData->cpu_sdi_lstick_x = 127 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            eventData->cpu_sdi_lstick_y = 0;
            break;
        }
        case (SDIDIR_LEFT):
        {
            eventData->cpu_sdi_lstick_x = -127;
            eventData->cpu_sdi_lstick_y = 0;
            break;
        }
        case (SDIDIR_RIGHT):
        {
            eventData->cpu_sdi_lstick_x = 127;
            eventData->cpu_sdi_lstick_y = 0;
            break;
        }
        case (SDIDIR_UP):
        {
            eventData->cpu_sdi_lstick_x = 0;
            eventData->cpu_sdi_lstick_y = 127;
            break;
        }
        case (SDIDIR_DOWN):
        {
            eventData->cpu_sdi_lstick_x = 0;
            eventData->cpu_sdi_lstick_y = -127;
            break;
        }

    }
}

void CPUThink(GOBJ *event, GOBJ *hmn, GOBJ *cpu)
{
    // get gobjs data
    LabData *eventData = event->userdata;
    FighterData *hmn_data = hmn->userdata;
    FighterData *cpu_data = cpu->userdata;
    GOBJ **gobj_lookup = (*stc_gobj_lookup);
    int cpu_state = cpu_data->state_id;
    eventData->cpu_countering = false;

    // noact
    cpu_data->cpu.ai = 15;

    // Check for grab release
    int last_state = cpu_data->TM.state_prev[0];
    bool exited_capture_cut = last_state == ASID_CAPTURECUT && cpu_state != ASID_CAPTURECUT;
    bool exited_capture_jump = last_state == ASID_CAPTUREJUMP && cpu_state != ASID_CAPTUREJUMP;
    if((exited_capture_cut || exited_capture_jump) && cpu_data->TM.state_frame == 1)
    {
        eventData->cpu_hitnum++;
        eventData->cpu_state = CPUSTATE_COUNTER;
        goto CPULOGIC_COUNTER;
    }

    // if first throw frame, run hit logic
    int is_thrown = IsThrown(cpu);
    if (is_thrown && !eventData->cpu_isthrown) {
        // a regrab and throw before the last one resolved: caught
        Lab_ChaseClose(true, true, cpu_state);
        CPUOnHit();
        stc_chase_open = true;
        stc_chase_frames = 0;
        stc_chase_free = 0;
        stc_chase_percent = cpu_data->dmg.percent;
        stc_chase_throw = hmn_data->state_id;
    }
    eventData->cpu_isthrown = is_thrown;
    if (stc_chase_open && !is_thrown) {
        stc_chase_frames++;
        if (cpu_data->flags.dead) {
            Lab_ChaseClose(false, false, cpu_state);
        } else if (cpu_data->dmg.percent > stc_chase_percent || CPU_IsGrabbed(cpu, hmn)) {
            // the throw's own damage, and its hits (Fox's and Falco's
            // lasers), land while you are still throwing: not a follow-up
            if (Lab_HmnThrowing(hmn_data) && !CPU_IsGrabbed(cpu, hmn))
                stc_chase_percent = cpu_data->dmg.percent;
            else
                Lab_ChaseClose(true, true, cpu_state);
        } else if (CPUAction_CheckASID(cpu, ASID_ACTIONABLE)) {
            if (++stc_chase_free >= LAB_CHASE_GRACE)
                Lab_ChaseClose(true, false, cpu_state);
        }
    }

    // ALWAYS CHECK FOR X AND OVERRIDE STATE

    // Simulate tech lockouts
    if (ASID_PASSIVE <= cpu_state && cpu_state <= ASID_PASSIVESTANDB && cpu_data->TM.state_frame == 1) {
        int lockout;
        int lockout_type = LabOptions_Tech[OPTTECH_LOCKOUT].val;

        if (lockout_type == TECHLOCKOUT_EARLIEST) {
            // If we have passed the lockout window (cpu_tech_lockout <= 0),
            // We can say the CPU could have teched right after the lockout ended.
            lockout = 40 + eventData->cpu_tech_lockout;
            if (lockout < 20) lockout = 20;
            if (lockout > 40) lockout = 40;
        } else {
            lockout = 40;
        }

        eventData->cpu_tech_lockout = lockout;
    }

    // check if damaged
    if (cpu_data->flags.hitstun == 1)
    {
        eventData->cpu_hitkind = HITKIND_DAMAGE;
        // go to SDI state
        eventData->cpu_state = CPUSTATE_SDI;
        Fighter_ZeroCPUInputs(cpu_data);
    }
    // check if being held in a grab
    if (CPU_IsGrabbed(cpu, hmn) == 1)
    {
        eventData->cpu_state = CPUSTATE_GRABBED;
    }
    // check if being thrown
    if (is_thrown == 1)
    {
        eventData->cpu_state = CPUSTATE_TDI;
    }
    // check for shield hit
    if (cpu_state == ASID_GUARDSETOFF || (cpu_data->kind == FTKIND_YOSHI && cpu_state == 344))
    {
        // check if new shield hit
        if (eventData->cpu_lastshieldstun != cpu_data->atk_instance)
        {
            eventData->cpu_lastshieldstun = cpu_data->atk_instance;
            CPUOnHit();
        }

        // Keep holding shield during hitstop/hitlag. Prevents nana from dropping shield.
        Fighter_ZeroCPUInputs(cpu_data);
        cpu_data->cpu.held |= PAD_TRIGGER_R;
        cpu_data->input.held |= PAD_TRIGGER_R;
        cpu_data->input.trigger = 1.0f;
        cpu_data->cpu.ai = 15; // Ensure AI doesn't override this input

        eventData->cpu_hitkind = HITKIND_SHIELD;
        eventData->cpu_state = CPUSTATE_COUNTER;
    }
    // check for missed tech
    if ((cpu_state == ASID_DOWNBOUNDD) || (cpu_state == ASID_DOWNBOUNDU) || (cpu_state == ASID_DOWNWAITU) || (cpu_state == ASID_DOWNWAITD) || (cpu_state == ASID_PASSIVE) || (cpu_state == ASID_PASSIVESTANDB) || (cpu_state == ASID_PASSIVESTANDF))
        eventData->cpu_state = CPUSTATE_GETUP;
    // check for cliffgrab
    if (cpu_state == ASID_CLIFFWAIT)
        eventData->cpu_state = CPUSTATE_RECOVER;
    // check if dead
    if (cpu_data->flags.dead)
        goto CPUSTATE_ENTERSTART;

    // run CPU state logic
    switch (eventData->cpu_state)
    {
    // Initial State, hasn't been hit yet
    case (CPUSTATE_START):
    CPULOGIC_START:
    {
        // the Air Chances' Wait: hold still until landing, over the stage
        if (stc_chance_wait && cpu_data->phys.air_state == 1)
        {
            if (ledge_positions[0].X == 0.0f)
                GetLedgePositions(ledge_positions);
            float x = cpu_data->phys.pos.X;
            if (ledge_positions[0].X <= x && x <= ledge_positions[1].X)
            {
                Fighter_ZeroCPUInputs(cpu_data);
                break;
            }
        }
        if (cpu_data->phys.air_state == 0)
            stc_chance_wait = false;

        // if in the air somehow, enter recovery
        if (cpu_data->phys.air_state == 1)
        {
            eventData->cpu_state = CPUSTATE_RECOVER;
            goto CPULOGIC_RECOVER;
        }

    CPULOGIC_START_NO_RECOVERY:
        // clear held inputs
        Fighter_ZeroCPUInputs(cpu_data);

        // perform default behavior
        int behavior = LabOptions_CPU[OPTCPU_BEHAVE].val;
        switch (behavior)
        {
        case (CPUBEHAVE_STAND):
        {
            break;
        }
        case (CPUBEHAVE_SHIELD):
        {
            // hold R
            cpu_data->cpu.held |= PAD_TRIGGER_R;
            cpu_data->input.held |= PAD_TRIGGER_R;
            cpu_data->input.trigger = 1.0f;
            cpu_data->cpu.ai = 15; // Ensure AI doesn't override this input

            // input shield angle if appropriate
            u16 shield_ang = LabOptions_CPU[OPTCPU_SHIELDDIR].val;
            // if you do not check action state before inputting a shield angle, it can cause slight
            // bugs with OOS options, like trying to input shield angle while doing a grounded up-b OOS.
            if (shield_ang != CPUSHIELDANG_NONE && (CPUAction_CheckASID(cpu, ASID_ACTIONABLEGROUND) || CPUAction_CheckASID(cpu, ASID_GUARD))) {
                s8 stickX = 0;
                s8 stickY = 0;
                if (shield_ang == CPUSHIELDANG_TOWARD || shield_ang == CPUSHIELDANG_AWAY) {
                    int dir = (int)Fighter_GetOpponentDir(cpu_data, hmn_data);
                    stickX = 127 * (dir * (shield_ang == CPUSHIELDANG_AWAY ? -1 : 1));
                } else {
                    stickY = 127 * (shield_ang == CPUSHIELDANG_DOWN ? -1 : 1);
                }
                // overwrite the last-frame stick inputs, so 
                // rolls/jumps/spotdodges arent triggered by the shield tilt input.
                cpu_data->input.lstick.X = stickX;
                cpu_data->input.lstick.Y = stickY;
                cpu_data->cpu.lstickX = stickX;
                cpu_data->cpu.lstickY = stickY;
            }
            break;
        }

        case (CPUBEHAVE_CROUCH):
        {
            // hold down
            cpu_data->cpu.lstickY = -127;
            break;
        }

        case (CPUBEHAVE_JUMP):
        {
            // run jump command
            Lab_CPUPerformAction(cpu, CPUACT_SHORTHOP, hmn);
            break;
        }

        case (CPUBEHAVE_POWERSHIELD):
        {
            Vec3 shield_pos = cpu_data->coll_data.topN_Curr;
            shield_pos.X += cpu_data->coll_data.ecbCurr_top.X;
            shield_pos.Y += cpu_data->coll_data.ecbCurr_left.Y;
            float shield_size = cpu_data->attr.initial_shield_size;

            bool shield = false;
            for (GOBJ *item = (*stc_gobj_lookup)[MATCHPLINK_ITEM]; item; item = item->next) {
                ItemData *item_data = item->userdata;
                for (u32 i = 0; i < countof(item_data->hitbox); ++i) {
                    itHit *hit = &item_data->hitbox[i];
                    if (!hit->active) continue;
                    Vec3 pos = item_data->pos;
                    pos.X += item_data->self_vel.X;
                    pos.Y += item_data->self_vel.Y;
                    pos.Z += item_data->self_vel.Z;
                    pos.X += hit->offset.X;
                    pos.Y += hit->offset.Y;
                    pos.Z += hit->offset.Z;

                    Vec3 to_shield = { pos.X - shield_pos.X, pos.Y - shield_pos.Y, pos.Z - shield_pos.Z };
                    to_shield.X *= to_shield.X;
                    to_shield.Y *= to_shield.Y;
                    to_shield.Z *= to_shield.Z;
                    float dist_to_shield_sq = to_shield.X + to_shield.Y + to_shield.Z;
                    float min_dist_to_shield_sq = shield_size + hit->size;
                    min_dist_to_shield_sq *= min_dist_to_shield_sq;

                    shield |= dist_to_shield_sq <= min_dist_to_shield_sq;
                }
            }

            if (shield)
                stc_powershield_timer = 1;

            if (stc_powershield_timer > 0) {
                stc_powershield_timer--;
                if (!eventData->cpu_countering) {
                    cpu_data->cpu.held |= PAD_TRIGGER_R;
                    cpu_data->flags.reflect_enable = 1;
                    cpu_data->reflect_bubble.size_mult = cpu_data->shield_bubble.size_mult;
                }
            } else if (stc_powershield_timer == 0) {
                stc_powershield_timer = -1;
                eventData->cpu_hitnum++;
                eventData->cpu_state = CPUSTATE_COUNTER;
                eventData->cpu_hitkind = HITKIND_SHIELD;
                goto CPULOGIC_COUNTER;
            }

            break;
        }
        }

        break;
    }

    case (CPUSTATE_GRABBED):
    {
        // if no longer being grabbed, exit
        if (CPU_IsGrabbed(cpu, hmn) == 0)
        {
            eventData->cpu_state = CPUSTATE_RECOVER;
            goto CPULOGIC_RECOVER;
        }

        int mash = LabOptions_CPU[OPTCPU_MASH].val;
        if (mash == CPUMASH_NONE) {
            Fighter_ZeroCPUInputs(cpu_data);
        }
        else if ((mash == CPUMASH_MED && HSD_Randi(100) <= CPUMASHRNG_MED)
                || (mash == CPUMASH_HIGH && HSD_Randi(100) <= CPUMASHRNG_HIGH)
                || mash == CPUMASH_PERFECT)
        {
            // remove last frame inputs
            cpu_data->input.held = 0;
            cpu_data->input.lstick.X = 0;
            cpu_data->input.lstick.Y = 0;

            // input
            cpu_data->cpu.held = PAD_BUTTON_A;
            cpu_data->cpu.lstickX = 127;
        }

        if (LabOptions_CPU[OPTCPU_GRABRELEASE].val == CPUGRABRELEASE_AIRBORN)
        {
            cpu_data->cpu.held |= HSD_BUTTON_X;
        }

        break;
    }

    case (CPUSTATE_SDI):
    CPULOGIC_SDI:
    {
        // update move instance
        if (eventData->cpu_lasthit != cpu_data->dmg.atk_instance_hurtby) {
            eventData->cpu_lasthit = cpu_data->dmg.atk_instance_hurtby;

            if (cpu_data->flags.hitlag && !eventData->cpu_isthrown)
                CPUOnHit();
        }

        // if no more hitlag, enter tech state
        if (cpu_data->flags.hitlag == 0)
        {
            eventData->cpu_sdinum = 0; // Done SDIing, reset
            eventData->cpu_state = CPUSTATE_TECH;
            goto CPULOGIC_TECH;
        }

        // if hit during a techable animation, enter tech lockout.
        if (in_tumble_anim(cpu_data->TM.state_prev[0])) {
            int trap_type = LabOptions_Tech[OPTTECH_TRAP].val;
            if (trap_type == TECHTRAP_EARLIEST)
                eventData->cpu_tech_lockout = 20;
            else if (trap_type == TECHTRAP_LATEST)
                eventData->cpu_tech_lockout = 40;
        }

        // if final frame of hitlag, enter TDI state
        if (cpu_data->dmg.hitlag_frames == 1)
        {
            eventData->cpu_sdinum = 0; // Done SDIing, reset
            eventData->cpu_state = CPUSTATE_TDI;
            goto CPULOGIC_TDI;
        }

        // perform SDI behavior
        // This will start SDI f2 half of the time. Is there a better method?
        if ((event_vars->game_timer & 1) && eventData->cpu_sdinum < LabOptions_CPU[OPTCPU_SDINUM].val) {
            eventData->cpu_sdinum++;
            cpu_data->cpu.lstickX = eventData->cpu_sdi_lstick_x;
            cpu_data->cpu.lstickY = eventData->cpu_sdi_lstick_y;
        } else {
            cpu_data->cpu.lstickX = 0;
            cpu_data->cpu.lstickY = 0;
        }
        
        // setting cpu_data->input.lstick here prevents SDI from coming out. No idea why.

        break;
    }

    case (CPUSTATE_TDI):
    CPULOGIC_TDI:
    {
        // if no more hitlag and not being thrown, enter tech state. this might never be hit, just being safe
        if ((cpu_data->flags.hitlag == 0) && (is_thrown == 0))
        {
            eventData->cpu_state = CPUSTATE_TECH;
            goto CPULOGIC_TECH;
        }

        // if in shield, no need to TDI
        if ((cpu_data->state_id >= ASID_GUARDON) && (cpu_data->state_id <= ASID_GUARDREFLECT))
            break;

        if (cpu_data->dmg.hitlag_frames > 1)
            goto CPULOGIC_SDI;

        cpu_data->cpu.lstickX = eventData->cpu_tdi_lstick_x;
        cpu_data->cpu.lstickY = eventData->cpu_tdi_lstick_y;
        cpu_data->cpu.cstickX = eventData->cpu_asdi_cstick_x;
        cpu_data->cpu.cstickY = eventData->cpu_asdi_cstick_y;

        // NOT setting cpu_data->input.lstick here causes SDI to come out. No idea why.
        cpu_data->input.lstick.X = (float)cpu_data->cpu.lstickX / 127.f;
        cpu_data->input.lstick.Y = (float)cpu_data->cpu.lstickY / 127.f;
        cpu_data->input.cstick.X = (float)cpu_data->cpu.cstickX / 127.f;
        cpu_data->input.cstick.Y = (float)cpu_data->cpu.cstickY / 127.f;

        // spoof slow tilt input to prevent SDI
        cpu_data->input.timer_lstick_tilt_x = 5;
        cpu_data->input.timer_lstick_tilt_y = 5;

        break;
    }

    case (CPUSTATE_NONE):
    CPULOGIC_NONE:
    {
        int state = cpu_data->state_id;
        if ((ASID_DAMAGEFLYHI <= state && state <= ASID_DAMAGEFLYROLL) || state == ASID_DAMAGEFALL)
            goto CPULOGIC_FORCE_TECH;
        else
            goto CPUSTATE_ENTERSTART;
    }

    case (CPUSTATE_TECH):
    CPULOGIC_TECH:
    {
        // if no more hitstun, go to counter
        if (cpu_data->flags.hitstun == 0)
        {
            // also reset stick timer (messes with airdodge wiggle)
            cpu_data->input.lstick.X = 0;
            cpu_data->input.timer_lstick_tilt_x = 254;
            eventData->cpu_state = CPUSTATE_COUNTER;
            goto CPULOGIC_COUNTER;
        }

        CPULOGIC_FORCE_TECH:

        // Nick: idk the purpose of these lines of code, but I'm keeping them
        // since the original logic by UP had them.
        cpu_data->input.since_rapid_lr = -1;
        cpu_data->input.timer_lstick_smash_x = -1;

        // disallow techs if we're in lockout
        if (eventData->cpu_tech_lockout > 0) {
            cpu_data->input.timer_LR = -1;
            cpu_data->cpu.lstickX = 0;
            break;
        }

        // perform tech behavior
        int tech = LabOptions_Tech[OPTTECH_TECH].val;
        if (tech == CPUTECH_RANDOM) {
            float roll = HSD_Randf() * 100.0f;
            float tip_chance = LabOptions_Tech[OPTTECH_TECHINPLACECHANCE].val;
            float away_chance = LabOptions_Tech[OPTTECH_TECHAWAYCHANCE].val;
            float toward_chance = LabOptions_Tech[OPTTECH_TECHTOWARDCHANCE].val;

            if (roll < tip_chance)
                tech = CPUTECH_NEUTRAL;
            else if (roll < tip_chance + away_chance)
                tech = CPUTECH_AWAY;
            else if (roll < tip_chance + away_chance + toward_chance)
                tech = CPUTECH_TOWARDS;
            else
                tech = CPUTECH_NONE;
        }

        s8 stick_x = 0;
        s8 since_press = 0;
        switch (tech) {
        case (CPUTECH_NEUTRAL):
            break;
        case (CPUTECH_AWAY):
            stick_x = 40 * -Fighter_GetOpponentDir(cpu_data, hmn_data);
            break;
        case (CPUTECH_TOWARDS):
            stick_x = 40 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            break;
        case (CPUTECH_NONE):
            since_press = -1;
            break;
        }

        // input tech
        cpu_data->input.timer_LR = since_press;
        cpu_data->cpu.lstickX = stick_x;
        break;
    }

    case (CPUSTATE_GETUP):
    {
        // if cpu is not in a down state, enter COUNTER
        if (cpu_data->state_id < ASID_DOWNBOUNDU || cpu_data->state_id > ASID_DOWNSPOTD)
        {
            eventData->cpu_state = CPUSTATE_COUNTER;
            goto CPULOGIC_COUNTER;
            break;
        }
        // if cpu is in non-wait down state, do nothing
        else if (cpu_data->state_id != ASID_DOWNWAITD && cpu_data->state_id != ASID_DOWNWAITU)
        {
            break;
        }

        // check to wait in miss tech
        if (eventData->cpu_miss_tech_wait_timer) {
            eventData->cpu_miss_tech_wait_timer--;
            break;
        } else {
            int wait_chance = LabOptions_Tech[OPTTECH_GETUPWAITCHANCE].val;
            if (HSD_Randi(100) < wait_chance) {
                eventData->cpu_miss_tech_wait_timer = 15;
                break;
            }
        }

        int getup = LabOptions_Tech[OPTTECH_GETUP].val;
        if (getup == CPUGETUP_RANDOM) {
            float roll = HSD_Randf() * 100.0f;
            float stand_chance = LabOptions_Tech[OPTTECH_GETUPSTANDCHANCE].val;
            float away_chance = LabOptions_Tech[OPTTECH_GETUPAWAYCHANCE].val;
            float toward_chance = LabOptions_Tech[OPTTECH_GETUPTOWARDCHANCE].val;

            if (roll < stand_chance)
                getup = CPUGETUP_STAND;
            else if (roll < stand_chance + away_chance)
                getup = CPUGETUP_AWAY;
            else if (roll < stand_chance + away_chance + toward_chance)
                getup = CPUGETUP_TOWARD;
            else
                getup = CPUGETUP_ATTACK;
        }

        // Execute the getup action
        switch (getup) {
        case CPUGETUP_STAND:
            cpu_data->cpu.lstickY = 127;
            break;
        case CPUGETUP_TOWARD:
            cpu_data->cpu.lstickX = 127 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            break;
        case CPUGETUP_AWAY:
            cpu_data->cpu.lstickX = -127 * Fighter_GetOpponentDir(cpu_data, hmn_data);
            break;
        case CPUGETUP_ATTACK:
            cpu_data->cpu.held = PAD_BUTTON_A;
            break;
        }

        break;
    }

    case (CPUSTATE_COUNTER):
    CPULOGIC_COUNTER:
    {
        int actionable_this_frame = CPUAction_CheckASID(cpu, ASID_ACTIONABLE);

        // check if the CPU has been actionable yet
        if (eventData->cpu_isactionable == 0)
        {
            if (!actionable_this_frame) break;

            eventData->cpu_isactionable = 1;                       // set actionable flag to begin running code
            eventData->cpu_groundstate = cpu_data->phys.air_state; // remember initial ground state
        }

        // If started in the air, didnt finish action, but now grounded, perform ground action.
        // We don't do this for the ground->air transition because some grounded counter actions
        // put the CPU in the air. E.x. wavedash, aerial.
        if (
            eventData->cpu_countering_no_interrupt == 0
            && eventData->cpu_groundstate == 1
            && cpu_data->phys.air_state == 0
        ) {
            eventData->cpu_groundstate = 0;
        }
        
        if (
            eventData->cpu_hitkind != HITKIND_DAMAGE
            && eventData->cpu_hitkind != HITKIND_SHIELD 

            // Additional check for countering on grab release
            && last_state != ASID_CAPTURECUT 
            && last_state != ASID_CAPTUREJUMP
        ) {
            // wasnt hit, fell or something idk. enter start again
            goto CPUSTATE_ENTERSTART;
        }

        CounterInfo info = GetCounterInfo();
        if (info.disable)
            // We want to continue CPU behaviour when using counter delay,
            // so we skip the recovery entry in the case that the CPU is waiting in the air.
            goto CPULOGIC_START_NO_RECOVERY;

        // run counter logic
        if (info.action_id == 0) {
            eventData->cpu_state = CPUSTATE_NONE;
            goto CPULOGIC_NONE;
        } else {
            eventData->cpu_countering = true;
            if (Lab_CPUPerformAction(cpu, info.action_id, hmn)) {
                CPUAction *action = Lab_CPUActions[info.action_id];
                if (action->noActAfter) {
                    eventData->cpu_state = CPUSTATE_NONE;
                    goto CPULOGIC_NONE;
                } else {
                    eventData->cpu_state = CPUSTATE_RECOVER;
                }
            }
        }

        break;
    }

    case (CPUSTATE_RECOVER):
    CPULOGIC_RECOVER:
    {
        // if onstage, go back to start
        if (cpu_data->phys.air_state == 0)
        {

        CPUSTATE_ENTERSTART:
            // clear inputs

            // go to start
            CPUResetVars();
            goto CPULOGIC_START;
        }
        
        u32 opt_flags = RecoveryMenuOptFlags(cpu);
        Recovery_Think(cpu, opt_flags);

        break;
    }
    }

    // We need to reset the counter whenever the CPU is inactionable.
    // Otherwise, if the cpu is actionable in the air before landing,
    // then the countertimer value will increment even during tech options.
    if (CPUAction_CheckASID(cpu, ASID_ACTIONABLE) || eventData->cpu_countering) {
        eventData->cpu_countertimer++;
    } else {
        eventData->cpu_countertimer = 0;
    }

    // update cpu_hitshield
    if (eventData->cpu_hitshield == 0)
    {
        GOBJ *fighter = gobj_lookup[MATCHPLINK_FIGHTER];
        while (fighter != 0)
        {
            FighterData *fighter_data = fighter->userdata;

            // check if in guard off
            if (fighter_data->state_id == ASID_GUARDSETOFF)
            {
                eventData->cpu_hitshield = 1;
                break;
            }

            fighter = fighter->next;
        }
    }
}
int Update_CheckPause()
{
    HSD_Update *update = stc_hsd_update;
    int isChange = 0;

    // (a moment's Ready card: the first controller to press is the player)
    Trials_Claim();

    // get their pad (stc_hmn_controller is the human's controller port
    // already: Fighter_GetControllerPort takes a player slot)
    int controller = stc_hmn_controller;
    HSD_Pad *pad = PadGetMaster(controller);

    // (every frame, paused or not: before this frame is drawn)
    Trials_SideArrows();
    Trials_WatchMenu();

    // if event menu not showing, develop mode + pause input, toggle frame advance
    if ((Pause_CheckStatus(1) != 2) && (*stc_dblevel >= 3) && (pad->down & HSD_BUTTON_START))
    {
        LabOptions_General[OPTGEN_FRAME].val ^= 1;
        isChange = 1;
    }

    // menu paused
    else if (LabOptions_General[OPTGEN_FRAME].val == 1)
    {
        // check if unpaused
        if (update->pause_kind != PAUSEKIND_SYS)
        {
            // pause
            isChange = 1;
        }
    }

    // menu unpaused
    else
    {
        int trials = Trials_PauseCheck(update->pause_kind == PAUSEKIND_SYS, pad);
        if (trials >= 0)
            isChange = trials;
        else if (LabOptions_Record[OPTREC_STARTPAUSED].val && Record_GetCurrFrame() == 0)
        {
            HSD_Pad *pad = PadGetMaster(stc_hmn_controller);
            
            int input = false;
            int buttons = PAD_TRIGGER_Z | PAD_TRIGGER_L | PAD_TRIGGER_R
                | PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_Y;  
            input |= (pad->held & buttons) != 0; 
            input |= fabs(pad->fstickX) >= STICK_DEADZONE; 
            input |= fabs(pad->fstickY) >= STICK_DEADZONE; 
            input |= fabs(pad->fsubstickX) >= STICK_DEADZONE; 
            input |= fabs(pad->fsubstickY) >= STICK_DEADZONE; 
            input |= pad->triggerLeft >= ANALOG_TRIGGER_THRESHOLD;
            input |= pad->triggerRight >= ANALOG_TRIGGER_THRESHOLD;
            
            if (update->pause_kind == PAUSEKIND_SYS) {
                isChange = input;
            } else {
                isChange = !input;
            }
        } else if (update->pause_kind == PAUSEKIND_SYS) {
            isChange = 1;
        }
    }

    return isChange;
}
int Update_CheckAdvance()
{
    HSD_Update *update = stc_hsd_update;
    int isAdvance = 0;

    int controller = Fighter_GetControllerPort(0);

    // get their pad
    HSD_Pad *pad = PadGetMaster(controller);
    HSD_Pad *engine_pad = PadGetEngine(controller);

    // get their advance input
    int advance_btn = LabValues_FrameAdvButtonMask[LabOptions_Controls[OPTCTRL_FRAME_ADVANCE].val];
    int decrement_btn = LabValues_FrameDecButtonMask[LabOptions_Controls[OPTCTRL_FRAME_DECREMENT].val];
    
    if (stc_recording_target_frame >= 0)
        return 1;

    if (Pause_CheckStatus(1) == 2)
        return 0;

    static int timer = 0;
    static int timer_dec = 0;

    if (LabOptions_General[OPTGEN_FRAME].val) {
        if (pad->held & advance_btn)
        {
            timer++;
    
            // advance if first press or holding more than 10 frames
            if (timer == 1 || timer > 30)
            {
                isAdvance = 1;
    
                // remove button input
                pad->down &= ~advance_btn;
                pad->held &= ~advance_btn;
                engine_pad->down &= ~advance_btn;
                engine_pad->held &= ~advance_btn;
    
                // if using L, remove analog press too
                if (advance_btn == HSD_TRIGGER_L)
                {
                    pad->triggerLeft = 0;
                    pad->ftriggerLeft = 0;
                    engine_pad->triggerLeft = 0;
                    engine_pad->ftriggerLeft = 0;
                }
                else if (advance_btn == HSD_TRIGGER_R)
                {
                    pad->triggerRight = 0;
                    pad->ftriggerRight = 0;
                    engine_pad->triggerRight = 0;
                    engine_pad->ftriggerRight = 0;
                }
            }
        } else {
            timer = 0;
            update->advance = 0;
        }

        if (pad->held & decrement_btn)
        {
            timer_dec++;

            int curr_frame = Record_GetCurrFrame();
            if (rec_state->is_exist == 1 && (timer_dec == 1 || timer_dec > 30)) {
                Record_Restart(rec_state, Savestate_Silent);
                if (curr_frame > 0) {
                    stc_recording_target_frame = curr_frame - 1;
                    event_vars->flags |= EventVarsFlag_ForceGameLoop;
                    return 1;
                }
            }
        }
        else {
            timer_dec = 0;
        }
    }
    else
    {
        update->advance = 0;
        timer = 0;
        timer_dec = 0;
    }

    return isAdvance;
}
void DIDraw_Init(void)
{
    // Create DIDraw GOBJ
    GOBJ *didraw_gobj = GObj_Create(0, 0, 0);
    // Add gxlink
    GObj_AddGXLink(didraw_gobj, DIDraw_GX, 6, 0);
    // init didraw pointers
    for (int i = 0; i < 6; i++)
    {
        // for each subchar
        for (int j = 0; j < 2; j++)
        {
            didraws[i].num[j] = 0;
            didraws[i].vertices[j] = 0;

            sdidraws[i].num[j] = 0;
            sdidraws[i].cap[j] = 0;
            sdidraws[i].vertices[j] = 0;
        }
    }
}
void DIDraw_Update(void)
{
    static ECBSize ecb_size_def = {
        .topY = 9,
        .botY = 2.5,
        .left = {-3.3, 5.7},
        .right = {3.3, 5.7},
    };
    
    // if enabled and pause menu isnt shown, update di draw
    if ((LabOptions_General[OPTGEN_DI].val == 1)) //  && (Pause_CheckStatus(1) != 2)
    {
        for (int i = 0; i < 4; ++i) {
            GOBJ *fighter = Fighter_GetGObj(i);
            if (fighter == 0) continue;

            FighterData *fighter_data = fighter->userdata;
            int ply = fighter_data->ply;
            
            // SDI DISPLAY ---------------------------------------------------
            
            SDIDraw *sdidraw = &sdidraws[ply];

            if (IsHitlagVictim(fighter))
            { 
                int hitlag_left = fighter_data->dmg.hitlag_frames;
                int hitlag_passed = sdidraw->num[ply];
                int total_hitlag = hitlag_left + hitlag_passed;

                // realloc if undersized.
                if (total_hitlag > sdidraw->cap[ply]) {
                    Vec2 *vertices = calloc(sizeof(Vec2) * total_hitlag);
                    if (sdidraw->vertices[ply]) {
                        memcpy(vertices, sdidraw->vertices[ply], sdidraw->num[ply] * sizeof(Vec2));
                        HSD_Free(sdidraw->vertices[ply]);
                    }
                    sdidraw->vertices[ply] = vertices;
                    sdidraw->cap[ply] = total_hitlag;
                }
                
                sdidraw->vertices[ply][hitlag_passed] = (Vec2) {
                    .X = fighter_data->phys.pos.X,
                    .Y = fighter_data->phys.pos.Y,
                };
                
                // only actually draw if there was SDI
                if (
                    hitlag_passed == 0
                    || sdidraw->vertices[ply][hitlag_passed].X != sdidraw->vertices[ply][hitlag_passed-1].X
                    || sdidraw->vertices[ply][hitlag_passed].Y != sdidraw->vertices[ply][hitlag_passed-1].Y
                ) {
                    sdidraw->num[ply]++;
                }
            }
            else if (fighter_data->flags.hitstun == 0)
            {
                // don't show after histun ends
                sdidraw->num[ply] = 0;
            }
            
            // DI DISPLAY ---------------------------------------------------
            
            DIDraw *didraw = &didraws[ply];

            // if in hitlag and hitstun simulate and update trajectory
            if (fighter_data->flags.hitstun == 1)
            {
                // free old
                if (didraw->vertices[ply] != 0)
                {
                    HSD_Free(didraw->vertices[ply]);
                    didraw->num[ply] = 0;
                    didraw->vertices[ply] = 0;
                }

                // get player's inputs
                float lstickX;
                float lstickY;
                float cstickX;
                float cstickY;
                // for HMN players
                if (Fighter_GetSlotType(fighter_data->ply) == 0)
                {
                    HSD_Pad *pad;
                    if (Pause_CheckStatus(0) == 1) // if frame advance enabled, use master inputs
                        pad = PadGetMaster(fighter_data->pad_index);
                    else
                        pad = PadGetEngine(fighter_data->pad_index);
                    lstickX = pad->fstickX;
                    lstickY = pad->fstickY;
                    cstickX = pad->fsubstickX;
                    cstickY = pad->fsubstickY;
                }
                // for CPUs
                else
                {
                    lstickX = fighter_data->input.lstick.X;
                    lstickY = fighter_data->input.lstick.Y;
                    cstickX = fighter_data->input.cstick.X;
                    cstickY = fighter_data->input.cstick.Y;
                }

                // get kb vector
                Vec3 kb = fighter_data->phys.kb_vel;
                float kb_angle = atan2(kb.Y, kb.X);
                // init ASDI vector
                Vec3 asdi = {0, 0, 0};
                Vec3 asdi_orig = {0, 0, 0};
                // get fighter constants
                ftCommonData *ft_common = *stc_ftcommon;

                if (fighter_data->flags.hitlag) {
                    // Calculate ASDI
                    float asdi_mag = squaref(ft_common->asdi_mag);
                    float asdi_units = ft_common->asdi_units;
                    // CStick has priority, check if mag > 0.7
                    if (squaref(cstickX) + squaref(cstickY) >= asdi_mag)
                    {
                        asdi.X = cstickX * asdi_units;
                        asdi.Y = cstickY * asdi_units;
                    }
                    // now check if lstick mag > 0.7
                    else if (squaref(lstickX) + squaref(lstickY) >= asdi_mag)
                    {
                        asdi.X = lstickX * asdi_units;
                        asdi.Y = lstickY * asdi_units;
                    }
                    // Remember original ASDI
                    asdi_orig = asdi;

                    // Calculate TDI
                    if ((lstickX != 0) || (lstickY != 0)) // exclude input vector 0,0
                    {
                        // kb vector must exceed 0.00001
                        float kb_mult = (kb.Y * kb.Y) + (kb.X * kb.X);
                        if (kb_mult >= 0.00001)
                        {

                            // get values
                            float tdi_input = squaref((-1 * kb.X * lstickY) + (lstickX * kb.Y)) / kb_mult;
                            float max_angle = ft_common->tdi_maxAngle * M_1DEGREE;
                            float kb_mag = sqrtf(kb_mult);

                            // check to negate
                            Vec3 inputs = {lstickX, lstickY, 0};
                            Vec3 result;
                            VECCrossProduct(&kb, &inputs, &result);
                            if (result.Z < 0)
                                tdi_input *= -1;

                            // apply TDI
                            kb_angle = (max_angle * tdi_input) + kb_angle;

                            // New X KB
                            kb.X = cos(kb_angle) * kb_mag;
                            // New Y KB
                            kb.Y = sin(kb_angle) * kb_mag;
                        }
                    }
                }

                //simulation variables
                int air_state = fighter_data->phys.air_state;
                float y_vel = fighter_data->phys.self_vel.Y;
                Vec3 pos = fighter_data->phys.pos;
                float decay = ft_common->kb_frameDecay;
                float hitstun_frames;
                memcpy(&hitstun_frames, &fighter_data->state_var.state_var1, sizeof(float));
                int vertices_num = 0;    // used to track how many vertices will be needed
                int override_frames = 0; // used as an alternate countdown
                DIDrawCalculate *DICollData = calloc(sizeof(DIDrawCalculate) * hitstun_frames);
                CollData ecb;
                ECBSize ecb_size;

                // init ecb struct
                Coll_InitECB(&ecb);
                if (fighter_data->phys.air_state == 0) // copy ecb struct if grounded
                {
                    memcpy(&ecb.envFlags, &fighter_data->coll_data.envFlags, 0x28);
                }

                // simulate each frame of knockback
                for (int i = 0; i < hitstun_frames; i++)
                {

                    // update bone positions.  If loop count < noECBUpdate-remaining hitlag fraes, use current ECB bottom Y offset
                    if (vertices_num < (fighter_data->coll_data.u.ecb_bot_lock_frames - fighter_data->dmg.hitlag_frames))
                    {

                        ecb_size.topY = fighter_data->coll_data.ecbCurr_top.Y;
                        ecb_size.botY = fighter_data->coll_data.ecbCurr_bot.Y;
                        ecb_size.left = fighter_data->coll_data.ecbCurr_left;
                        ecb_size.right = fighter_data->coll_data.ecbCurr_right;

                        // if grounded, ECB bottom is 0
                        if (air_state == 0)
                        {
                            ecb_size.botY = 0;
                        }
                    }
                    else
                    {
                        // use default ecb size
                        memcpy(&ecb_size, &ecb_size_def, sizeof(ECBSize));
                    }
                    // update ecb topN position
                    ecb.topN_Curr = pos;
                    ecb.topN_CurrCorrect = pos;

                    // apply ASDI
                    pos.X += asdi.X;
                    if (air_state != 0) // only apply Y asdi in the air
                    {
                        pos.Y += asdi.Y;
                    }
                    asdi.X = 0; // zero out ASDI
                    asdi.Y = 0; // zero out ASDI

                    // update y_vel
                    y_vel -= fighter_data->attr.gravity;
                    float terminal_velocity = fighter_data->attr.terminal_velocity * -1;
                    if (y_vel < terminal_velocity)
                        y_vel = terminal_velocity;
                    // decay KB vector
                    float angle = atan2(kb.Y, kb.X);
                    kb.X = kb.X - (cos(angle) * decay);
                    kb.Y = kb.Y - (sin(angle) * decay);

                    // add knockback
                    VECAdd(&pos, &kb, &pos);
                    // apply y_vel
                    pos.Y += y_vel;

                    // ecb prev = ecb curr
                    ecb.topN_Prev = ecb.topN_Curr;
                    // ecb curr = new position
                    ecb.topN_Curr = pos;

                    // only run X collision checks because theyre expensive
                    if (vertices_num >= DI_MaxColl)
                    {
                        DICollData[i].envFlags = 0; // spoof as not touching
                        pos = ecb.topN_Curr;        // position = projected
                    }

                    // update collision
                    else
                    {
                        // ground coll
                        if (air_state == 0)
                        {
                            int result = ECB_CollGround_PassLedge(&ecb, &ecb_size);
                            if (result == 0)
                            {
                                air_state = 1;
                            }
                        }
                        // air coll
                        else
                        {
                            ECB_CollAir(&ecb, &ecb_size);
                        }

                        // get corrected position
                        pos = ecb.topN_Curr;

                        // increment collision ID
                        ecb.coll_test += 1;

                        // perform stage collision code
                        if ((ecb.envFlags & ECB_GROUND) != 0)
                        {
                            // check if air->ground just occurred
                            if (air_state == 1)
                            {
                                // set grounded
                                air_state = 0;

                                // check if over max horizontal velocity
                                if (kb.X > ft_common->kb_maxVelX)
                                    kb.X = ft_common->kb_maxVelX;
                                if (kb.X < -ft_common->kb_maxVelX)
                                    kb.X = -ft_common->kb_maxVelX;

                                // adjust KB direction from slope
                                kb.X *= ecb.ground_slope.Y;
                                kb.Y *= ecb.ground_slope.X;

                                // zero out y_vel
                                y_vel = 0;

                                // zero out Y KB
                                kb.Y = 0;
                            }
                        }
                        else if ((ecb.envFlags & ECB_CEIL) != 0)
                        {
                            // only run this code when in the air
                            if (air_state == 1)
                            {
                                // combine KB and Gravity
                                Vec3 kb_temp = kb;
                                Vec3 vel_temp = {0, y_vel, 0};
                                VECAdd(&vel_temp, &kb_temp, &vel_temp);

                                // apply slope
                                VECMultAndAdd(&vel_temp, &ecb.ceil_slope);

                                // decay kb
                                kb.X = vel_temp.X * ft_common->kb_bounceDecay;
                                kb.Y = vel_temp.Y * ft_common->kb_bounceDecay;
                            }
                        }
                        else if ((ecb.envFlags & (ECB_WALLLEFT | ECB_WALLRIGHT)) != 0)
                        {
                            // only run this code when in the air
                            if (air_state == 1)
                            {

                                // get slope
                                Vec3 *slope;
                                if ((ecb.envFlags & ECB_WALLLEFT) != 0)
                                {
                                    slope = &ecb.leftwall_slope;
                                }
                                else
                                {
                                    slope = &ecb.rightwall_slope;
                                }

                                // combine KB and Gravity
                                Vec3 kb_temp = kb;
                                Vec3 vel_temp = {0, y_vel, 0};
                                VECAdd(&vel_temp, &kb_temp, &vel_temp);

                                // apply slope
                                VECMultAndAdd(&vel_temp, slope);

                                // decay kb
                                kb.X = vel_temp.X * ft_common->kb_bounceDecay;
                                kb.Y = vel_temp.Y * ft_common->kb_bounceDecay;

                                // zero y_vel
                                y_vel = 0;
                            }
                        }

                        // check for slide off
                        if (((ecb.envFlags & ECB_GROUND) == 0) && ((ecb.envFlags_prev & ECB_GROUND) != 0)) // not touching ground this frame, was touching last frame
                        {
                            if (override_frames == 0)
                                override_frames = 5; // terminate in 5 frames
                        }
                    }

                    // save this position
                    DICollData[i].pos.X = pos.X;
                    DICollData[i].pos.Y = pos.Y;
                    DICollData[i].kb_Y = kb.Y;
                    DICollData[i].ECBLeftY = ecb_size.left.Y;
                    DICollData[i].ECBTopY = ecb_size.topY;

                    // inc vertices count
                    vertices_num++;

                    // if override frames are set, decrement and exit
                    if (override_frames > 0)
                    {
                        override_frames--;
                        if (override_frames == 0)
                            break;
                    }
                }

                // alloc draw struct
                didraw->num[ply] = vertices_num + 2; // +2 for ASDI vertices
                // alloc vertices
                didraw->vertices[ply] = calloc(sizeof(Vec2) * (vertices_num + 2));

                // save ASDI first
                didraw->vertices[ply][0].X = fighter_data->coll_data.topN_Curr.X;
                didraw->vertices[ply][0].Y = fighter_data->coll_data.topN_Curr.Y + fighter_data->coll_data.ecbCurr_left.Y;
                didraw->vertices[ply][1].X = fighter_data->coll_data.topN_Curr.X + asdi_orig.X;
                didraw->vertices[ply][1].Y = fighter_data->coll_data.topN_Curr.Y + fighter_data->coll_data.ecbCurr_left.Y + asdi_orig.Y;

                // save this info to the draw struct
                for (int i = 0; i < vertices_num; i++)
                {
                    didraw->vertices[ply][i + 2].X = DICollData[i].pos.X;
                    didraw->vertices[ply][i + 2].Y = DICollData[i].pos.Y + ((DICollData[i].ECBLeftY + DICollData[i].ECBTopY) / 2);
                }

                // free the collision info
                HSD_Free(DICollData);
            }
            // if not in hitstun, zero out didraw
            else if (fighter_data->flags.hitstun == 0)
            {
                if (didraw->vertices[ply] != 0)
                {
                    HSD_Free(didraw->vertices[ply]);
                    didraw->num[ply] = 0;
                    didraw->vertices[ply] = 0;
                }
            }
        }
    }

    // is off, remove all di draw
    else
    {
        for (int i = 0; i < 6; i++)
            DIDraw_Reset(i);
    }
}

void DIDraw_Reset(int ply)
{
    DIDraw *didraw = &didraws[ply];
    SDIDraw *sdidraw = &sdidraws[ply];

    // all subchars
    for (int i = 0; i < 2; i++)
    {
        if (didraw->vertices[i] != 0)
        {
            HSD_Free(didraw->vertices[i]);
            didraw->num[i] = 0;
            didraw->vertices[i] = 0;
        }

        sdidraw->num[i] = 0;
    }
}

void DIDraw_GX(void)
{
    // if toggle enabled
    if (LabOptions_General[OPTGEN_DI].val == 1)
    {
        // draw each
        for (int i = 0; i < 6; i++)
        {
            // for each subchar
            for (int j = 0; j < 2; j++)
            {
                // SDI DISPLAY -------------------------------------------
                
                SDIDraw *sdidraw = &sdidraws[i];

                // if it exists
                if (sdidraw->num[j] > 1) {
                    int vertex_num = sdidraw->num[j];
                    Vec2 *vertices = sdidraw->vertices[j];

                    GFX_Params params = { .shape = GX_LINESTRIP, .size = 31 };
                    event_vars->GFX_Start(vertex_num + vertex_num - 2, params);

                    // draw each
                    for (int k = 1;;)
                    {
                        GXColor yellow = { 0xff, 0xff, 0x00, 0xff };
                        GXColor orange = { 0xff, 0xa5, 0x00, 0xff };

                        // alternate yellow/orange so it's easier to see individual inputs
                        GFX_AddVtx(vertices[k-1].X, vertices[k-1].Y, 0, yellow);
                        GFX_AddVtx(vertices[k].X, vertices[k].Y, 0, yellow);
                        if (++k >= vertex_num) break;

                        GFX_AddVtx(vertices[k-1].X, vertices[k-1].Y, 0, orange);
                        GFX_AddVtx(vertices[k].X, vertices[k].Y, 0, orange);
                        if (++k >= vertex_num) break;
                    }
                }

                // DI DISPLAY --------------------------------------------
                
                DIDraw *didraw = &didraws[i];
                
                // if it exists
                if (didraw->num[j] != 0)
                {
                    int vertex_num = didraw->num[j];
                    Vec2 *vertices = didraw->vertices[j];

                    GFX_Params params = { .shape = GX_LINESTRIP, .size = 31 };
                    event_vars->GFX_Start(vertex_num, params);

                    // draw each
                    for (int k = 0; k < vertex_num; k++)
                        GFX_AddVtx(vertices[k].X, vertices[k].Y, 0, (GXColor) { 0x00, 0x8a, 0xff, 0xff });
                }
            }
        }
    }
}

int CustomTDI_DirectionFactor(GOBJ *cpu, GOBJ *hmn, CustomTDI *di) {
    FighterData *hmn_data = hmn->userdata;
    FighterData *cpu_data = cpu->userdata;

    float diff = cpu_data->phys.pos.X - hmn_data->phys.pos.X;
    int cur_direction;
    if (diff > 3.f) {
        cur_direction = 1;
    } else if (diff < -3.f) {
        cur_direction = 0;
    } else {
        cur_direction = hmn_data->facing_direction > 0.f;
    }

    int di_direction = (di->reversing && di->direction != cur_direction) ? -1 : 1;
    return di_direction;
}

void Lab_SelectCustomTDI(GOBJ *menu_gobj)
{
    MenuData *menu_data = menu_gobj->userdata;
    evMenu *menuAssets = event_vars->menu_assets;

    // create bg gobj
    GOBJ *tdi_gobj = GObj_Create(0, 0, 0);
    TDIData *userdata = calloc(sizeof(TDIData));
    GObj_AddUserData(tdi_gobj, 4, HSD_Free, userdata);

    // load menu joint
    JOBJ *tdi_joint = JOBJ_LoadJoint(menuAssets->menu);
    GObj_AddObject(tdi_gobj, 3, tdi_joint);                                     // add to gobj
    GObj_AddGXLink(tdi_gobj, GXLink_Common, GXLINK_MENUMODEL, GXPRI_MENUMODEL); // add gx link
    menu_data->custom_gobj_think = CustomTDI_Update;                            // set callback

    // load current stick joints
    JOBJ *stick_joint = JOBJ_LoadJoint(stc_lab_data->stick);
    stick_joint->scale = (Vec3) {2, 2, 1};
    stick_joint->trans = (Vec3) {-6, -6, 0};
    userdata->stick_curr[0] = stick_joint;
    JOBJ_AddChild(tdi_gobj->hsd_object, stick_joint);
    // current c stick
    stick_joint = JOBJ_LoadJoint(stc_lab_data->cstick);
    stick_joint->scale = (Vec3) {2, 2, 1};
    stick_joint->trans = (Vec3) {6, -6, 0};
    userdata->stick_curr[1] = stick_joint;
    JOBJ_AddChild(tdi_gobj->hsd_object, stick_joint);

    // create stick curr text
    Text *text_curr = Text_CreateText(2, menu_data->canvas_menu);
    userdata->text_curr = text_curr;
    text_curr->kerning = 1;
    // scale canvas
    text_curr->viewport_scale.X = MENU_CANVASSCALE;
    text_curr->viewport_scale.Y = MENU_CANVASSCALE;
    // create hit num
    Text_AddSubtext(text_curr, -50, 185, " ");
    // create lstick coords
    for (int i = 0; i < 2; i++)
    {
        Text_AddSubtext(text_curr, -400, (80 + i * 40), " ");
    }
    // create cstick coords
    for (int i = 0; i < 2; i++)
    {
        Text_AddSubtext(text_curr, 250, (80 + i * 40), " ");
    }

    // create prev sticks
    for (int i = 0; i < TDI_DISPNUM; i++)
    {
        // left stick
        JOBJ *prevstick_joint = JOBJ_LoadJoint(stc_lab_data->stick);
        prevstick_joint->rot.X = 0.4;
        prevstick_joint->trans.X = -22 + (i * (55 / TDI_DISPNUM));
        prevstick_joint->trans.Y = 10;
        JOBJ_SetFlags(prevstick_joint, JOBJ_HIDDEN);
        userdata->stick_prev[i][0] = prevstick_joint;
        JOBJ_AddChild(tdi_gobj->hsd_object, prevstick_joint);

        // cstick
        prevstick_joint = JOBJ_LoadJoint(stc_lab_data->cstick);
        prevstick_joint->rot.X = 0.4;
        prevstick_joint->trans.X = -18 + (i * (55 / TDI_DISPNUM));
        prevstick_joint->trans.Y = 8;
        JOBJ_SetFlags(prevstick_joint, JOBJ_HIDDEN);
        userdata->stick_prev[i][1] = prevstick_joint;
        JOBJ_AddChild(tdi_gobj->hsd_object, prevstick_joint);

        // create text
        Text_AddSubtext(text_curr, (-460 + (i * ((55 * 19.6) / TDI_DISPNUM))), -100, " ");
    }

    // create description text
    Text_AddSubtext(text_curr, -460, 240, "Input TDI angles for the CPU to use.");
    Text_AddSubtext(text_curr, -460, 285, "A = Save Input  X = Delete Input  B = Return");
    Text_AddSubtext(text_curr, -460, 320, "Z = Reversible");

    // set pointers to custom gobj
    menu_data->custom_gobj = tdi_gobj;
    menu_data->custom_gobj_destroy = CustomTDI_Destroy;
}
int CustomTDI_Update(GOBJ *gobj)
{
    // get data
    TDIData *tdi_data = gobj->userdata;
    MenuData *menu_data = event_vars->menu_gobj->userdata;

    // get pausing players inputs
    HSD_Pad *pad = PadGetMaster(menu_data->controller_index);
    int inputs = pad->down;

    // if press A, save stick
    if ((inputs & HSD_BUTTON_A) && stc_tdi_val_num < TDI_HITNUM) {
        GOBJ *hmn = Fighter_GetGObj(0);
        GOBJ *cpu = Fighter_GetGObj(1);
        FighterData *hmn_data = hmn->userdata;
        FighterData *cpu_data = cpu->userdata;
        int direction = cpu_data->phys.pos.X < hmn_data->phys.pos.X ? 0 : 1;

        stc_tdi_vals[stc_tdi_val_num++] = (CustomTDI) {
            .lstickX = pad->fstickX,
            .lstickY = pad->fstickY,
            .cstickX = pad->fsubstickX,
            .cstickY = pad->fsubstickY,
            .reversing = false,
            .direction = direction,
        };
        SFX_PlayCommon(1);
    }

    if ((inputs & HSD_TRIGGER_Z) != 0 && stc_tdi_val_num > 0) {
        stc_tdi_vals[stc_tdi_val_num-1].reversing ^= 1;
        SFX_PlayCommon(1);
    }

    // if press X, go back a hit
    if ((inputs & HSD_BUTTON_X) && stc_tdi_val_num > 0) {
        stc_tdi_val_num--;
        SFX_PlayCommon(0);
    }

    // if press B, exit
    if (inputs & HSD_BUTTON_B)
    {
        CustomTDI_Destroy(gobj);
        return 1;
    }

    // update curr lstick
    JOBJ *stick_curr = tdi_data->stick_curr[0];
    stick_curr->rot.Y = pad->fstickX * 0.75;
    stick_curr->rot.X = pad->fstickY * 0.75 * -1;
    // update curr cstick
    stick_curr = tdi_data->stick_curr[1];
    stick_curr->rot.Y = pad->fsubstickX * 0.75;
    stick_curr->rot.X = pad->fsubstickY * 0.75 * -1;

    // Update curr stick coordinates
    Text *text_curr = tdi_data->text_curr;
    Text_SetText(text_curr, 0, "TDI: %d", stc_tdi_val_num + 1);
    Text_SetText(text_curr, 1, "X: %+.4f", pad->fstickX);
    Text_SetText(text_curr, 2, "Y: %+.4f", pad->fstickY);
    Text_SetText(text_curr, 3, "X: %+.4f", pad->fsubstickX);
    Text_SetText(text_curr, 4, "Y: %+.4f", pad->fsubstickY);

    // display previous sticks
    for (int i = 0; i < TDI_DISPNUM; i++)
    {
        JOBJ *lstick_prev = tdi_data->stick_prev[i][0];
        JOBJ *cstick_prev = tdi_data->stick_prev[i][1];
        int this_hit = i;
        if (stc_tdi_val_num > TDI_DISPNUM)
            this_hit = (stc_tdi_val_num - TDI_DISPNUM + i);

        // show stick
        if (i < stc_tdi_val_num)
        {
            // remove hidden flag
            JOBJ_ClearFlags(lstick_prev, JOBJ_HIDDEN);
            JOBJ_ClearFlags(cstick_prev, JOBJ_HIDDEN);

            // update rotation
            CustomTDI di = stc_tdi_vals[this_hit];
            lstick_prev->rot.Y = di.lstickX * 0.75;
            lstick_prev->rot.X = di.lstickY * -0.75;
            cstick_prev->rot.Y = di.cstickX * 0.75;
            cstick_prev->rot.X = di.cstickY * -0.75;

            // update text
            const char *str = di.reversing ? "TDI %d R" : "TDI %d";
            Text_SetText(text_curr, i + 5, str, this_hit + 1);
        }
        // hide stick
        else
        {
            // set hidden flag
            JOBJ_SetFlags(lstick_prev, JOBJ_HIDDEN);
            JOBJ_SetFlags(cstick_prev, JOBJ_HIDDEN);

            Text_SetText(text_curr, i + 5, " ");
        }
    }

    // update jobj
    JOBJ_SetMtxDirtySub(gobj->hsd_object);
    
    return 1;
}
void CustomTDI_Destroy(GOBJ *gobj)
{
    // get data
    TDIData *tdi_data = gobj->userdata;
    MenuData *menu_data = event_vars->menu_gobj->userdata;

    // set TDI to custom
    if (stc_tdi_val_num > 0) {
        int prev = LabOptions_CPU[OPTCPU_TDI].val;
        if (prev != CPUTDI_CUSTOM && prev != CPUTDI_RANDOM_CUSTOM)
            LabOptions_CPU[OPTCPU_TDI].val = CPUTDI_CUSTOM;
    }

    // free text
    Text_Destroy(tdi_data->text_curr);

    // destroy
    GObj_Destroy(gobj);

    // show menu
    menu_data->custom_gobj = 0;
    menu_data->custom_gobj_think = 0;
    menu_data->custom_gobj_destroy = 0;

    // play sfx
    SFX_PlayCommon(0);
}

static DOBJ *JOBJ_GetDObjChild(JOBJ *joint, int dobj_index)
{

    int count = 0;
    DOBJ *dobj = joint->dobj;

    while (count < dobj_index)
    {
        if (dobj->next == 0)
            assert("dobj not found!");

        else
            dobj = dobj->next;

        count++;
    }

    return dobj;
}

void Inputs_Think(GOBJ *gobj)
{
    Controller *controllers = gobj->userdata;
    bool show[4] = {false};

    if (Pause_CheckStatus(1) != 2 && !Trials_CardUp()) {
        switch (LabOptions_General[OPTGEN_INPUT].val) {
        case INPUTDISPLAY_OFF:
            break;
        case INPUTDISPLAY_HMN:
            show[0] = true;
            break;
        case INPUTDISPLAY_CPU:
            show[1] = true;
            break;
        case INPUTDISPLAY_HMN_AND_CPU:
            show[0] = true;
            show[1] = true;
            break;
        }
    }

    // update controllers
    for (int i = 0; i < 4; i++)
    {
        Controller *controller = &controllers[i];
        JOBJ *controller_jobj = controller->jobj;

        if (controller_jobj == NULL) continue;
        if (!show[i]) {
            // Aitch: I would LOVE to set the hidden flag instead of abusing the Z axis.
            // But for some reason it doesn't work! Lmk if you have a better idea.

            controller_jobj->trans.Z = -99999.0;
            //JOBJ_SetFlags(controller_jobj, JOBJ_HIDDEN);

            JOBJ_SetMtxDirtySub(controller_jobj);
            continue;
        }

        controller_jobj->trans.Z = 0.0;

        // get port and controller data
        GOBJ *fighter = Fighter_GetGObj(i);
        FighterData *ft_data = fighter->userdata;
        HSD_Pad *pad = PadGetEngine(ft_data->pad_index);

        float stickX, stickY, substickX, substickY, triggerR, triggerL;
        int held;

        if (Fighter_GetSlotType(ft_data->ply) == 0) {
            // show controller inputs
            stickX = pad->fstickX;
            stickY = pad->fstickY;
            substickX = pad->fsubstickX;
            substickY = pad->fsubstickY;
            triggerR = pad->ftriggerRight;
            triggerL = pad->ftriggerLeft;
            held = pad->held;
        } else {
            // show CPU inputs
            stickX = (float)ft_data->cpu.lstickX / 127.f;
            stickY = (float)ft_data->cpu.lstickY / 127.f;
            substickX = (float)ft_data->cpu.cstickX / 127.f;
            substickY = (float)ft_data->cpu.cstickY / 127.f;
            triggerR = (float)pad->ftriggerRight / 255.f;
            triggerL = (float)pad->ftriggerLeft / 255.f;
            held = ft_data->cpu.held;
        }

        // move lstick
        JOBJ *lstick_joint;
        JOBJ_GetChild(controller_jobj, &lstick_joint, 10, -1);
        lstick_joint->trans.X = stickX * 2.3;
        lstick_joint->trans.Y = stickY * 2.3;

        // move lstick
        JOBJ *rstick_joint;
        JOBJ_GetChild(controller_jobj, &rstick_joint, 8, -1);
        rstick_joint->trans.X = substickX * 2.3;
        rstick_joint->trans.Y = substickY * 2.3;

        // move ltrigger
        JOBJ *ltrig_joint;
        JOBJ_GetChild(controller_jobj, &ltrig_joint, button_lookup[BTN_L].jobj, -1);
        ltrig_joint->trans.X = triggerL * 0.5 + controller->ltrig_origin.X;
        ltrig_joint->trans.Z = triggerL * 1.5 + controller->ltrig_origin.Y;

        // move rtrigger
        JOBJ *rtrig_joint;
        JOBJ_GetChild(controller_jobj, &rtrig_joint, button_lookup[BTN_R].jobj, -1);
        rtrig_joint->trans.X = triggerR * -0.5 + controller->rtrig_origin.X;
        rtrig_joint->trans.Z = triggerR *  1.5 + controller->rtrig_origin.Y;

        // update button colors
        for (int i = 0; i < BTN_NUM; i++)
        {
            // Get buttons jobj and dobj from the lookup table
            JOBJ *button_jobj;
            JOBJ_GetChild(controller_jobj, &button_jobj, button_lookup[i].jobj, -1);
            DOBJ *button_dobj = JOBJ_GetDObjChild(button_jobj, button_lookup[i].dobj);

            // check if button is pressed
            if (held & button_bits[i])
            {
                // make white i guess for now
                GXColor color_pressed = INPUT_COLOR_PRESSED;
                button_dobj->mobj->mat->diffuse = color_pressed;
            }
            // not pressed, make the default color
            else
            {
                GXColor *color_released = &button_colors[i];
                button_dobj->mobj->mat->diffuse = *color_released;
            }
        }

        JOBJ_SetMtxDirtySub(controller_jobj);
    }
}

// the input display's draw: nothing while the Ready card is up. Inputs_Think
// moves a hidden controller far back on Z, which a paused frame still drew in
// front of the card (the Ready screen is the Lab's pause)
static void Inputs_GX(GOBJ *gobj, int pass)
{
    if (Trials_CardUp())
        return;
    GXLink_Common(gobj, pass);
}

void Inputs_Init()
{
    // Create Input Display GOBJ
    GOBJ *input_gobj = GObj_Create(0, 0, 0);
    Controller *controllers = calloc(sizeof(Controller) * 4);
    GObj_AddUserData(input_gobj, 4, HSD_Free, controllers);
    GObj_AddProc(input_gobj, Inputs_Think, 4);

    // alloc a dummy root jobj
    JOBJDesc *root_desc = calloc(sizeof(JOBJDesc));
    root_desc->flags = JOBJ_ROOT_XLU | JOBJ_ROOT_TEXEDGE;
    root_desc->scale.X = 1;
    root_desc->scale.Y = 1;
    root_desc->scale.Z = 1;
    JOBJ *root = JOBJ_LoadJoint(root_desc);

    static Vec2 stc_pos[4] = {
        {13, 20},
        {23, 20},
        {13, 10},
        {23, 10},
    };

    int controller_count = 0;
    for (int i = 0; i < 4; i++)
    {
        int slot = Fighter_GetSlotType(i);
        if (slot != 0 && slot != 1)
            continue;

        Vec2 pos = stc_pos[controller_count++];

        Controller *controller = &controllers[i];

        // create jobj
        JOBJ *controller_jobj = JOBJ_LoadJoint(stc_lab_data->controller);
        controller->jobj = controller_jobj;
        controller_jobj->trans.X = pos.X;
        controller_jobj->trans.Y = pos.Y;
        JOBJ_AddChild(root, controller_jobj);

        // save trigger origins
        JOBJ *ltrig_jobj, *rtrig_jobj;
        JOBJ_GetChild(controller_jobj, &ltrig_jobj, button_lookup[BTN_L].jobj, -1);
        JOBJ_GetChild(controller_jobj, &rtrig_jobj, button_lookup[BTN_R].jobj, -1);
        controller->ltrig_origin.X = ltrig_jobj->trans.X;
        controller->ltrig_origin.Y = ltrig_jobj->trans.Z;
        controller->rtrig_origin.X = rtrig_jobj->trans.X;
        controller->rtrig_origin.Y = rtrig_jobj->trans.Z;
    }

    GObj_AddObject(input_gobj, 3, root);                              // add to gobj
    GObj_AddGXLink(input_gobj, Inputs_GX, INPUT_GXLINK, INPUT_GXPRI); // add gx link
}

void Record_CopySlot(GOBJ *menu_gobj) {
    int player = LabOptions_SlotManagement[OPTSLOT_PLAYER].val;
    int copy_slot = LabOptions_SlotManagement[OPTSLOT_SRC].val;
    int target_slot = LabOptions_SlotManagement[OPTSLOT_DST].val;
    if (copy_slot == target_slot) return;

    RecInputData **data;
    EventOption *chances;
    if (player == PLAYER_HMN) {
        data = rec_data.hmn_inputs;
        chances = LabOptions_SlotChancesHMN;
    } else {
        data = rec_data.cpu_inputs;
        chances = LabOptions_SlotChancesCPU;
    }

    chances[target_slot].disable = chances[copy_slot].disable;
    chances[target_slot].val = chances[copy_slot].val;
    memcpy(data[target_slot], data[copy_slot], sizeof(RecInputData));

    s16 *values[REC_SLOTS];
    int value_count = EnabledSlotChances(chances, values);
    DistributeChances(values, value_count);
}

void Record_DeleteSlot(GOBJ *menu_gobj) {
    int player = LabOptions_SlotManagement[OPTSLOT_PLAYER].val;
    int delete_slot = LabOptions_SlotManagement[OPTSLOT_SRC].val;

    RecInputData **data;
    EventOption *chances;
    if (player == PLAYER_HMN) {
        data = rec_data.hmn_inputs;
        chances = LabOptions_SlotChancesHMN;
    } else {
        data = rec_data.cpu_inputs;
        chances = LabOptions_SlotChancesCPU;
    }
    chances[delete_slot].disable = 1;
    ReboundSlotChances(chances, delete_slot);
    data[delete_slot]->start_frame = -1;
    data[delete_slot]->num = 0;
}

void InitInputSlot(RecInputData **data) {
    *data = calloc(sizeof(RecInputData));
    (*data)->start_frame = -1;
    (*data)->num = 0;
}

// Recording Functions
GOBJ *Record_Init()
{
    // Create GOBJ
    GOBJ *rec_gobj = GObj_Create(0, 7, 0);
    // Add per frame process
    GObj_AddProc(rec_gobj, Record_Think, 3);
    // the recorded seed at the frame's start (Record_Seed)
    GObj_AddProc(rec_gobj, Record_Seed, 0);

    evMenu *menuAssets = event_vars->menu_assets;
    JOBJ *playback = JOBJ_LoadJoint(menuAssets->playback);

    // save seek jobj
    JOBJ *seek;
    JOBJ_GetChild(playback, &seek, REC_SEEKJOINT, -1);
    rec_data.seek_jobj = seek;

    rec_data.restore_timer = 0;

    // save left and right seek bounds
    JOBJ *seek_bound[2];
    JOBJ_GetChild(playback, seek_bound, REC_LEFTBOUNDJOINT, REC_RIGHTBOUNDJOINT, -1);
    Vec3 seek_bound_pos;
    JOBJ_GetWorldPosition(seek_bound[0], 0, &seek_bound_pos);
    rec_data.seek_left = seek_bound_pos.X;
    JOBJ_GetWorldPosition(seek_bound[1], 0, &seek_bound_pos);
    rec_data.seek_right = seek_bound_pos.X;

    // Add to gobj
    GObj_AddObject(rec_gobj, 3, playback);
    // Add gxlink
    GObj_AddGXLink(rec_gobj, Record_GX, REC_GXLINK, GXPRI_RECJOINT);

    // Create text
    int canvas_index = Text_CreateCanvas(2, rec_gobj, 14, 15, 0, REC_GXLINK, GXPRI_RECTEXT, 19);
    Text *text = Text_CreateText(2, canvas_index);
    text->align = 1;
    text->kerning = 1;
    text->viewport_scale.X = REC_TEXTSCALE;
    text->viewport_scale.Y = REC_TEXTSCALE;

    // Get text positions
    JOBJ *text_joint[2];
    JOBJ_GetChild(playback, text_joint, REC_LEFTTEXTJOINT, REC_RIGHTTEXTJOINT, -1);
    Vec3 text_left, text_right;
    JOBJ_GetWorldPosition(text_joint[0], 0, &text_left);
    JOBJ_GetWorldPosition(text_joint[1], 0, &text_right);

    // Create subtexts for each side
    Text_AddSubtext(text, (text_left.X * 25), -(text_left.Y * 25), " ");
    Text_AddSubtext(text, (text_right.X * 25), -(text_right.Y) * 25, " ");
    rec_data.text = text;

    // alloc rec_state
    rec_state = calloc(sizeof(Savestate_v1));
    // set as not exist
    rec_state->is_exist = 0;

    // disable menu options
    for (u32 i = 0; i < countof(LabOptions_Record); i++)
    {
        if (i != OPTREC_SAVE_LOAD)
            LabOptions_Record[i].disable = 1;
    }

    // allocate input arrays
    for (int i = 0; i < REC_SLOTS; i++)
    {
        InitInputSlot(&rec_data.hmn_inputs[i]);
        InitInputSlot(&rec_data.cpu_inputs[i]);
    }
    InitInputSlot(&rec_data.hmn_rerecord_inputs);
    InitInputSlot(&rec_data.cpu_rerecord_inputs);

    // init memcard stuff
    Memcard_InitWorkArea();
    Memcard_InitSnapshotList(HSD_MemAlloc(2112), HSD_MemAlloc(256064));

    // Create snapshot cam
    snap_image.img_ptr = 0;
    GOBJ *snap_gobj = GObj_Create(18, 18, 0);
    GOBJ_InitCamera(snap_gobj, Snap_CObjThink, 4);
    GX_AllocImageData(&snap_image, EXP_SCREENSHOT_WIDTH, EXP_SCREENSHOT_HEIGHT, 4, 2006);
    export_status = EXSTAT_NONE;

    /*
    // init dev text
    int height = 18;
    int width = 28;
    int x = -50;
    int y = 410;
    DevText *dev_text = DevelopText_CreateDataTable(x, y, 0, width, height, HSD_MemAlloc(height * width * 2));
    stc_devtext = dev_text;
    DevelopText_Activate(0, dev_text);
    dev_text->cursorBlink = 0;
    GXColor color = {21, 20, 59, 135};
    DevelopText_StoreBGColor(dev_text, &color);
    DevelopText_StoreTextScale(dev_text, 7.5, 10);
    */
    return rec_gobj;
}
void Record_GX(GOBJ *gobj, int pass)
{
    bool hidden = *(u8*)(R13 + -0x4948);
    hidden |= LabOptions_Record[OPTREC_CPUMODE].val == 0 && LabOptions_Record[OPTREC_HMNMODE].val == 0;
    hidden |= Trials_CardUp();
    rec_data.text->hidden = hidden;
    if (hidden)
        return;

    // update UI position
    // the reason im doing this here is because i want it to update in the menu
    if (pass == 0)
    {
        JOBJ *seek = rec_data.seek_jobj;
        Text *text = rec_data.text;

        // get curr frame (the current position in the recording)
        int curr_frame = Record_GetCurrFrame();
        int end_frame = Record_GetEndFrame();

        int cpu_mode = LabOptions_Record[OPTREC_CPUMODE].val;
        int hmn_mode = LabOptions_Record[OPTREC_HMNMODE].val;
        
        // hide seek bar during recording
        if (cpu_mode == RECMODE_CPU_RECORD || hmn_mode == RECMODE_HMN_RECORD)
        {
            JOBJ_SetFlags(seek, JOBJ_HIDDEN);

            // correct record frame
            if (curr_frame >= REC_LENGTH)
                curr_frame = REC_LENGTH;

            // update seek bar frames
            Text_SetText(text, 0, "%d", curr_frame + 1);
            Text_SetText(text, 1, " ");

            // update color
            GXColor text_color;
            if (curr_frame == REC_LENGTH)
            {
                text_color.r = 255;
                text_color.g = 57;
                text_color.b = 62;
            }
            else if (((float)curr_frame / (float)REC_LENGTH) >= 0.75)
            {
                text_color.r = 255;
                text_color.g = 124;
                text_color.b = 36;
            }
            else
            {
                text_color.r = 255;
                text_color.g = 255;
                text_color.b = 255;
            }
            Text_SetColor(text, 0, &text_color);
        }
        // during playback
        else
        {
            JOBJ_ClearFlags(seek, JOBJ_HIDDEN);

            // if playing back with no recording, adjust both numbers
            int local_frame_seek = curr_frame + 1;
            if (curr_frame >= end_frame)
            {
                local_frame_seek = curr_frame + 1;
                end_frame = curr_frame + 1;
            }

            // update seek bar position
            float range = rec_data.seek_right - rec_data.seek_left;
            float curr_pos;
            curr_pos = (float)local_frame_seek / (float)end_frame;
            seek->trans.X = rec_data.seek_left + (curr_pos * range);
            JOBJ_ClearFlagsAll(seek, JOBJ_HIDDEN);
            JOBJ_SetMtxDirtySub(seek);

            // update seek bar frames
            Text_SetText(text, 0, "%d", local_frame_seek);
            Text_SetText(text, 1, "%d", end_frame);

            // if random playback, hide frame count and bar
            if ((LabOptions_Record[OPTREC_CPUSLOT].val == 0) || (LabOptions_Record[OPTREC_HMNSLOT].val == 0))
            {
                Text_SetText(text, 1, "?");          // hide count
                JOBJ_SetFlagsAll(seek, JOBJ_HIDDEN); // hide bar
            }

            // update color
            GXColor text_color;
            text_color.r = 255;
            text_color.g = 255;
            text_color.b = 255;
            Text_SetColor(text, 0, &text_color);
        }
    }

    GXLink_Common(gobj, pass);
}

// The game's random seed as the recording's game had it at each frame
// (MLSEEDS on the card), put back twice a played-back frame:
// - at its start, where Slippi records it (a proc at priority 0 of a p_link 7
//   object, as its SendFrameStart; this one runs after Event_IncTimer, so it
//   sees the frame Record_Think will), and where Slippi Online sets it in the
//   original game: the stage's, items' and effects' draws before the fighters
//   come out as recorded;
// - at the first fighter's input point (ASM Recorded Seed.asm at
//   Fighter_Spaghetti_8006AD10), as the game had it there: the frame-start
//   seed moved on by the draws the game made before it (the file's draw count
//   of the frame), so draws the Lab makes of its own before the fighters (a
//   restart's slot and mirror rolls, a part of the stage it removed) never
//   reach the fighters' rolls.
// Every random roll of the frame then comes out as it did whenever the frame
// draws the same before it - on playback always, after a takeover whenever
// the same draws come first in its frame. Past the recording the game's own
// stream goes on.
static const u32 *stc_seed_rows = NULL;
static const u8 *stc_seed_draws = NULL;
static int stc_seed_n = 0;          // recording frames with a seed, from 1
static u32 stc_seed_step = 0;       // not 0: frame k's seed is rows[0] + (k - 1) * step
static int stc_seed_shift = 0;      // frames the recording's state was re-saved on by (Record_RemakeState)
static int stc_seed_frame = 0;      // the frame the fighters' input point puts back (Record_Think)
static int stc_seed_due = false;    // ...not put back yet this frame

// the recording frame now, from 1 (0 or less, or past the seeds: none)
static int Lab_SeedFrame(void)
{
    // (the CPU's recording re-timed to your hits plays its frames later or
    // earlier: the seed is the one of the frame it plays, as its rolls are
    // the ones still the recording's)
    int f = event_vars->game_timer - rec_state->frame + stc_seed_shift - Trials_CPUShift();
    return f >= 1 && f <= stc_seed_n ? f : 0;
}

static u32 Lab_SeedOf(int f)
{
    return stc_seed_step ? stc_seed_rows[0] + (u32)(f - 1) * stc_seed_step
                         : stc_seed_rows[f - 1];
}

void Record_Seed(GOBJ *rec_gobj)
{
    if (rec_state->is_exist != 1 || stc_seed_n <= 0)
        return;
    int f = Lab_SeedFrame();
    if (f)
        **stc_rng_seed = Lab_SeedOf(f);
}

static void Lab_SeedHook(GOBJ *fighter)
{
    if (!stc_seed_due)
        return;
    stc_seed_due = false;
    int f = stc_seed_frame;
    if (f < 1 || f > stc_seed_n || stc_seed_draws == NULL || stc_seed_draws[f - 1] == 255)
        return;
    u32 s = Lab_SeedOf(f);
    for (int k = stc_seed_draws[f - 1]; k > 0; k--)
        s = s * 214013 + 2531011;
    **stc_rng_seed = s;
}

// the seeds the card has for a Trial, or none
static void Lab_SeedsFor(const char *trial)
{
    stc_seed_rows = NULL;
    stc_seed_draws = NULL;
    stc_seed_step = 0;
    stc_seed_shift = 0;
    stc_seed_due = false;
    stc_seed_n = event_vars->Practice_Seeds == NULL || trial == NULL
        ? 0 : event_vars->Practice_Seeds(trial, &stc_seed_rows, &stc_seed_step, &stc_seed_draws);
    event_vars->rng->seed_hook = stc_seed_n > 0 && stc_seed_draws != NULL ? Lab_SeedHook : NULL;
}

// The controllers' own stick bytes as the recording's game had them (MLRAW on
// the card). A recording keeps the processed stick (the byte the game's
// normalized axis makes: at most 80 away from the center), but the game's
// controller fixes read the controller's own byte: UCF's 1.0 cardinals make a
// stick past 79 exactly 1.0 (so a raw -104 drifted at the full 0.9 where the
// recording's -79 gave 0.88875), its dashback and shield drop read the frames
// before. Slippi's playback restores the two separately (RestoreGameFrame.asm);
// here the raw bytes go to the pad and the raw pad as each recording frame is
// played, on the fighter's own recording (slot 1, the real game's) while it
// still holds the processed bytes they go with - a re-recorded, edited or
// other slot's frame keeps the processed byte as before.
static const s8 *stc_raw_rows = NULL;
static int stc_raw_n = 0;           // recording frames with raw bytes, from 1

static void Lab_RawFor(const char *trial)
{
    stc_raw_rows = NULL;
    stc_raw_n = event_vars->Practice_Raw == NULL || trial == NULL
        ? 0 : event_vars->Practice_Raw(trial, &stc_raw_rows);
}

static s8 Lab_RawNeg(s8 v)
{
    return v == -128 ? 127 : -v;
}

static void Lab_RawPut(GOBJ *fighter, int ply, RecInputData *input_data, RecInputs *inputs, int play_frame,
                       bool mirror)
{
    if (stc_raw_n <= 0 || ply < 0 || ply > 1)
        return;
    if (input_data != (ply == 0 ? rec_data.hmn_inputs[0] : rec_data.cpu_inputs[0]))
        return;
    int f = play_frame + stc_seed_shift;
    if (f < 1 || f > stc_raw_n)
        return;
    const s8 *r = stc_raw_rows + ((f - 1) * 2 + ply) * 8;
    // the recording's processed bytes, as written or turned by Mirrored Playback
    int turned;
    if (inputs->stickX == r[4] && inputs->substickX == r[6])
        turned = 0;
    else if (inputs->stickX == -r[4] && inputs->substickX == -r[6])
        turned = 1;
    else
        return;
    if (inputs->stickY != r[5] || inputs->substickY != r[7])
        return;
    bool neg = turned != (mirror ? 1 : 0);
    FighterData *fighter_data = fighter->userdata;
    HSD_Pad *pad = PadGetEngine(fighter_data->pad_index);
    PADStatus *stat = PadGetRaw(fighter_data->pad_index);
    pad->stickX = stat->stickX = neg ? Lab_RawNeg(r[0]) : r[0];
    pad->stickY = stat->stickY = r[1];
    pad->substickX = stat->substickX = neg ? Lab_RawNeg(r[2]) : r[2];
    pad->substickY = stat->substickY = r[3];
}

// The items the fighters hold on a Trial's first frame (MLHELD on the card):
// the save state has no items, so each load of the recording's state makes
// them again and puts them in the same hands, the way the move that made them
// does (Peach's pull, Link's and Young Link's down-B: the item is made, held
// on the fighter's item part and handed over with the fighter's own pickup
// call). Neither touches the fighter's action state or its frame. Then the
// item gets the replay's values: its life timer and a turnip's face (with the
// face's damage and model). The load removed the fighter's items before.
// Making a turnip draws its face from the random stream: the seed is put
// back as it was, so a load with items leaves the stream as one without.
static const PracticeHeldItem *stc_held_items = NULL;
static int stc_held_n = 0;

#define HELD_BOBOMB 6
#define HELD_SATURN 7
#define HELD_SWORD 12
#define HELD_LINK_BOMB 58
#define HELD_YLINK_BOMB 59
#define HELD_TURNIP 99
#define HELD_PULL 352               // Peach's down-B, ground and air (352, 353)

typedef GOBJ *(*HeldMaker)(GOBJ *fighter, Vec3 *pos, int part, int kind, float facing);
#define HELD_PEACH_MAKE ((HeldMaker)0x802BD4AC)   // Peach's pull: makes her item and holds it
#define HELD_BOMB_MAKE ((HeldMaker)0x8029DD58)    // Link's down-B: makes his bomb and holds it
#define HELD_PEACH_ON_HIT 0x8011B704              // Peach's callback while her pull's item is out
#define HELD_ITEM_MODEL ((void (*)(GOBJ *, int, float))0x80273670)

static void Lab_HeldFor(const char *trial)
{
    stc_held_items = NULL;
    stc_held_n = event_vars->Practice_Held == NULL || trial == NULL
        ? 0 : event_vars->Practice_Held(trial, &stc_held_items);
}

// A shot in the air on a Trial's first frame (PRACTICE_HELD_FLYING): made the
// way the move that fires it makes it - with the owner's attack set to the
// one the shot carries (the move that fired it and its instance, which the
// item takes at its making, and its damage's staling with them: the owner's
// stale moves are the state's) - then given the replay's values: where it is,
// its velocity, its life timer, and for a laser its angle, speed and length
// as that many frames of flight leave them. Its hitboxes are then put where
// it is, so its first frame's hit sweeps from there, as the game's does.
#define FLY_FOX_LASER 54
#define FLY_FALCO_LASER 55
#define FLY_NEEDLE 79
typedef void (*FlyLaserMaker)(GOBJ *fighter, Vec3 *pos, int msid, int kind, float angle, float speed);
#define FLY_LASER_MAKE ((FlyLaserMaker)0x8029C504)           // it_8029C504: Fox's and Falco's shot
#define FLY_LASER_ANIM ((int (*)(GOBJ *))0x8029C6F4)          // the laser's frame: its velocity, facing, turn and length
typedef GOBJ *(*FlyNeedleMaker)(GOBJ *fighter, Vec3 *pos, int kind, float facing);
#define FLY_NEEDLE_MAKE ((FlyNeedleMaker)0x802AFD8C)         // Sheik's needle, made
#define FLY_NEEDLE_THROW ((void (*)(GOBJ *, GOBJ *, int))0x802AFEA8)  // ...and thrown (0)
#define FLY_HIT_PLACE ((void (*)(GOBJ *))0x8027137C)          // an item's hitboxes put where it is

static GOBJ *Lab_FlyFind(GOBJ *ft, int kind, GOBJ **made, int n_made)
{
    // the item of this kind the fighter owns that none before made
    for (GOBJ *g = (*stc_gobj_lookup)[MATCHPLINK_ITEM]; g; g = g->next) {
        ItemData *id = g->userdata;
        if (id == NULL || id->kind != kind || id->fighter_gobj != ft)
            continue;
        int seen = 0;
        for (int k = 0; k < n_made; k++)
            seen |= made[k] == g;
        if (!seen)
            return g;
    }
    return NULL;
}

static GOBJ *Lab_FlyGive(const PracticeHeldItem *h, GOBJ *ft, GOBJ **made, int n_made)
{
    FighterData *fd = ft->userdata;
    int mirror = event_vars->loaded_mirrored;
    Vec3 pos = { mirror ? -h->x : h->x, h->y, 0 };
    float vx = mirror ? -h->vx : h->vx, vy = h->vy;
    float facing = mirror ? -h->facing : h->facing;
    // the owner's attack as the move that fired it had it, while it is made
    int atk = fd->atk_kind;
    u16 inst = *(u16 *)((u8 *)fd + 0x206C);
    fd->atk_kind = h->attack;
    *(u16 *)((u8 *)fd + 0x206C) = h->instance;
    GOBJ *item = NULL;
    switch (h->kind) {
    case FLY_FOX_LASER:
    case FLY_FALCO_LASER: {
        float angle = atan2(vy, vx);
        while (angle < 0)
            angle += M_PI * 2;
        float speed = sqrtf(vx * vx + vy * vy);
        FLY_LASER_MAKE(ft, &pos, h->state, h->kind, angle, speed);
        item = Lab_FlyFind(ft, h->kind, made, n_made);
        if (item == NULL)
            break;
        ItemData *id = item->userdata;
        float *attr = *(float **)((u8 *)id->itData + 4);   // lifetime, length
        float *lv = (float *)((u8 *)id + 0xDD4);           // length, angle, speed, last position
        // frames flown: each one adds |speed| / 11.25 to its length, up to the
        // full length; the last is the laser's own frame below
        int flown = (int)(attr[0] - h->timer + 0.5f);
        float len = 0;
        for (int k = 1; k < flown; k++) {
            len += fabs(speed) / 11.25f;
            if (len > attr[1])
                len = attr[1];
        }
        lv[0] = len;
        id->lifetime = h->timer + 1;
        FLY_LASER_ANIM(item);
        id->pos = pos;
        lv[3] = pos.X;
        lv[4] = pos.Y;
        lv[5] = 0;
        break;
    }
    case FLY_NEEDLE: {
        item = FLY_NEEDLE_MAKE(ft, &pos, h->kind, facing);
        if (item == NULL)
            break;
        FLY_NEEDLE_THROW(item, ft, 0);
        ItemData *id = item->userdata;
        id->pos = pos;
        id->self_vel.X = vx;
        id->self_vel.Y = vy;
        id->self_vel.Z = 0;
        id->lifetime = h->timer;
        // where it was the frame before, and the needle turned along its flight
        float *last = (float *)((u8 *)id + 0xDE4);
        last[0] = pos.X - vx;
        last[1] = pos.Y - vy;
        last[2] = 0;
        JOBJ *child = ((JOBJ *)item->hsd_object)->child;
        if (child != NULL) {
            child->rot.X = -id->facing_direction * atan2(vy, vx);
            JOBJ_SetMtxDirtySub(child);
        }
        break;
    }
    }
    fd->atk_kind = atk;
    *(u16 *)((u8 *)fd + 0x206C) = inst;
    if (item == NULL)
        return NULL;
    JOBJ *jobj = item->hsd_object;
    jobj->trans = ((ItemData *)item->userdata)->pos;
    JOBJ_SetMtxDirtySub(jobj);
    FLY_HIT_PLACE(item);
    return item;
}

static void Lab_HeldGive(void)
{
    // (making them never moves the game's random stream: a turnip draws its
    // face, put back below; every load leaves the stream as it was)
    u32 seed = **stc_rng_seed;
    GOBJ *made[PRACTICE_HELD_ITEMS];
    int n_made = 0;
    for (int i = 0; i < stc_held_n; i++) {
        const PracticeHeldItem *h = &stc_held_items[i];
        GOBJ *ft = h->sub == 0 ? Fighter_GetGObj(h->ply) : NULL;
        if (ft == NULL)
            continue;
        if (h->flags & PRACTICE_HELD_FLYING) {
            GOBJ *shot = Lab_FlyGive(h, ft, made, n_made);
            if (shot != NULL && n_made < PRACTICE_HELD_ITEMS)
                made[n_made++] = shot;
            continue;
        }
        FighterData *fd = ft->userdata;
        if (fd->item_held != NULL || fd->x1978 != NULL)
            continue;
        // the fighter's item part (ftData's +8 table, +0x10), where the moves hold theirs
        u8 part = *((u8 *)*(void **)((u8 *)fd->ftData + 8) + 0x10);
        Vec3 pos = { event_vars->loaded_mirrored ? -h->x : h->x, h->y, 0 };
        GOBJ *item = NULL;
        switch (h->kind) {
        case HELD_TURNIP:
        case HELD_BOBOMB:
        case HELD_SATURN:
        case HELD_SWORD: {
            item = HELD_PEACH_MAKE(ft, &pos, part, h->kind, fd->facing_direction);
            if (item == NULL)
                break;
            fd->item_held = item;
            int pulling = fd->kind == FTKIND_PEACH
                && (fd->state_id == HELD_PULL || fd->state_id == HELD_PULL + 1);
            if (pulling) {
                // still in the pull that made it: as the pull leaves it
                fd->fighter_var.ft_var8 = (int)item;              // veg_gobj
                *(u32 *)((u8 *)fd + 0x21DC) = HELD_PEACH_ON_HIT;  // take damage
                *(u32 *)((u8 *)fd + 0x21E4) = HELD_PEACH_ON_HIT;  // death 2
            }
            Item_Catch(ft, !pulling);
            break;
        }
        case HELD_LINK_BOMB:
        case HELD_YLINK_BOMB:
            item = HELD_BOMB_MAKE(ft, &pos, part, h->kind, fd->facing_direction);
            if (item == NULL)
                break;
            fd->item_held = item;
            Item_Catch(ft, 1);
            break;
        }
        if (item == NULL)
            continue;
        ItemData *id = item->userdata;
        if (h->timer > 0)
            id->lifetime = h->timer;
        if (h->kind == HELD_TURNIP && h->face < 8) {
            // the face, its damage (the turnip's table: +8, 8 bytes a face,
            // damage at +4) and its model
            u8 *attr = *(u8 **)((u8 *)id->itData + 4);
            *(s32 *)((u8 *)id + 0xDD8) = h->face;
            *(s32 *)((u8 *)id + 0xDDC) = *(s32 *)(attr + 8 + 8 * h->face + 4);
            HELD_ITEM_MODEL(item, 0, (float)h->face);
        }
    }
    **stc_rng_seed = seed;
}

void Record_Think(GOBJ *rec_gobj)
{
    if (rec_state->is_exist != 1) return;

    // (before the fighters read this frame's input: Record_Think's proc runs
    // ahead of theirs)
    stc_seed_frame = stc_seed_n > 0 ? Lab_SeedFrame() : 0;
    stc_seed_due = stc_seed_frame > 0;

    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *cpu_data = cpu->userdata;

    int hmn_slot = Record_GetSlot(0);
    int cpu_slot = Record_GetSlot(1);

    RecInputData *hmn_inputs = rec_data.hmn_inputs[hmn_slot];
    RecInputData *cpu_inputs = rec_data.cpu_inputs[cpu_slot];
    int hmn_mode = LabOptions_Record[OPTREC_HMNMODE].val;
    int cpu_mode = LabOptions_Record[OPTREC_CPUMODE].val;
    
    // get longest recording
    int input_num = 0;
    if (hmn_mode == RECMODE_HMN_PLAYBACK && hmn_inputs->num > input_num) input_num = hmn_inputs->num;
    if (cpu_mode == RECMODE_CPU_PLAYBACK && cpu_inputs->num > input_num) input_num = cpu_inputs->num;

    // update inputs ---------------------------------------

    int adjusted_hmn_mode = hmn_mode;
    if (adjusted_hmn_mode > 0) // adjust hmn_mode to match cpu_mode
        adjusted_hmn_mode++;
    Record_Update(0, hmn_inputs, rec_data.hmn_rerecord_inputs, adjusted_hmn_mode);
    Record_Update(1, cpu_inputs, rec_data.cpu_rerecord_inputs, cpu_mode);

    // loop inputs check ------------------------------

    int loop_mode = LabOptions_Record[OPTREC_LOOP].val;
    int modes_allow_loop = !Record_HMN_IsRecording()
        && !Record_CPU_IsRecording()
        && cpu_mode != RECMODE_CPU_CONTROL;
    int has_inputs = input_num != 0;
    int past_last_input = Record_GetCurrFrame() >= input_num;
    if (loop_mode & modes_allow_loop & has_inputs & past_last_input)
    {
        event_vars->game_timer = rec_state->frame;

        // reroll
        if (LabOptions_Record[OPTREC_HMNSLOT].val == 0)
            rec_data.hmn_rndm_slot = Record_GetRandomSlot(rec_data.hmn_inputs, LabOptions_SlotChancesHMN);
        if (LabOptions_Record[OPTREC_CPUSLOT].val == 0)
            rec_data.cpu_rndm_slot = Record_GetRandomSlot(rec_data.cpu_inputs, LabOptions_SlotChancesCPU);
    }

    // autorestore check -----------------------------------

    if (modes_allow_loop) {
        int autorestore_mode = LabOptions_Record[OPTREC_AUTORESTORE].val;
        int restore = false;
        LabData *event_data = event_vars->event_gobj->userdata;
        switch (autorestore_mode)
        {
            case (AUTORESTORE_NONE):
                break;
            case (AUTORESTORE_PLAYBACK_END):
            {
                restore = past_last_input & has_inputs;
                break;
            }
            case (AUTORESTORE_COUNTER):
            {
                int state = cpu_data->state_id;
                restore = event_data->cpu_countering
                    || (ASID_DEADDOWN <= state && state <= ASID_DEADUPFALLHITCAMERAICE)
                    // Aitch: temporary hack to reset before we add Counter Action (Ledge) options.
                    || state == ASID_CLIFFWAIT;
                break;
            }
        }

        // start restore timer on restore, and increment it if it has already started
        if (restore || rec_data.restore_timer > 0)
            rec_data.restore_timer++;

        if (rec_data.restore_timer >= AUTORESTORE_DELAY)
            Record_LoadSavestate(rec_state);
    }

    int curr_frame = Record_GetCurrFrame();
    if (curr_frame >= stc_recording_target_frame) {
        event_vars->flags &= ~EventVarsFlag_ForceGameLoop;
        stc_recording_target_frame = -1;
    }
}

int Record_RearrangeButtons(RecInputs *inputs) {
    int held = 0;
    held |= inputs->btn_a << 8;
    held |= inputs->btn_b << 9;
    held |= inputs->btn_x << 10;
    held |= inputs->btn_y << 11;
    held |= inputs->btn_L << 6;
    held |= inputs->btn_R << 5;
    held |= inputs->btn_Z << 4;
    held |= inputs->btn_dpadup << 3;
    return held;
}

void Record_SetInputs(GOBJ *fighter, RecInputs *inputs, bool mirror) {
    FighterData *fighter_data = fighter->userdata;
    HSD_Pad *pad = PadGetEngine(fighter_data->pad_index);

    // read inputs
    pad->held = Record_RearrangeButtons(inputs);

    // stick signed bytes
    pad->stickX = inputs->stickX * (mirror ? -1 : 1);
    pad->stickY = inputs->stickY;
    pad->substickX = inputs->substickX * (mirror ? -1 : 1);
    pad->substickY = inputs->substickY;

    // stick floats
    pad->fstickX = ((float)inputs->stickX / 80) * (mirror ? -1 : 1);
    pad->fstickY = ((float)inputs->stickY / 80);
    pad->fsubstickX = ((float)inputs->substickX / 80) * (mirror ? -1 : 1);
    pad->fsubstickY = ((float)inputs->substickY / 80);

    // trigger byte
    pad->triggerRight = inputs->trigger;
    pad->triggerLeft = 0;

    // trigger float
    pad->ftriggerRight = ((float)inputs->trigger / 140);
    pad->ftriggerLeft = 0;
    
    // Aitch: Set the raw pad inputs as well.
    // Some UCF corrections (e.g. SDI) are based on the raw pad data.
    // Since we overwrite the pad inputs, we also need to overwrite the raw inputs.
    // Otherwise, the UCF corrections will not be triggered.
    // It would be nice to simply overwrite the raw inputs with recording inputs,
    // and let the game copy it over to the pads we wrote above and internal UCF pads,
    // but alas TM has too much cruft for this to be feasible.
    PADStatus *stat = PadGetRaw(fighter_data->pad_index);
    stat->button = pad->held;
    stat->stickX = pad->stickX;
    stat->stickY = pad->stickY;
    stat->substickX = pad->substickX;
    stat->substickY = pad->substickY;
    stat->triggerRight = pad->triggerRight;
    stat->triggerLeft = 0;
    stat->analogA = 0;
    stat->analogB = 0;
}

static void Record_ClampPad(s8 *store_x, s8 *store_y, s8 prev_raw_x, s8 prev_raw_y) {
    if (-6 <= prev_raw_y && prev_raw_y <= 6) {
        if (prev_raw_x <= -80) {
            *store_x = -80;
            *store_y = 0;
        }
        if (prev_raw_x >= 80) {
            *store_x = 80;
            *store_y = 0;
        }
    }
    else if (-6 <= prev_raw_x && prev_raw_x <= 6) {
        if (prev_raw_y <= -80) {
            *store_x = 0;
            *store_y = -80;
        }
        if (prev_raw_y >= 80) {
            *store_x = 0;
            *store_y = 80;
        }
    }
}

// assumes rec_mode_cpu
static int Trials_LeadHolds(void);

void Record_Update(int ply, RecInputData *input_data, RecInputData *rerecord_input_data, int rec_mode)
{
    GOBJ *fighter = Fighter_GetGObj(ply);
    FighterData *fighter_data = fighter->userdata;

    // get curr frame (the time since saving positions)
    int curr_frame = (event_vars->game_timer - rec_state->frame);

    // get the frame the recording starts on. i actually hate this code and need to change how this works
    int rec_start;
    if (input_data->start_frame == -1) // case 1: recording didnt start, use current frame
    {
        rec_start = curr_frame - 1;
    }
    else // case 2: recording has started, use the frame saved
    {
        rec_start = input_data->start_frame - rec_state->frame;
    }

    // Get HSD Pad
    HSD_Pad *pad = PadGetEngine(fighter_data->pad_index);

    // ensure we haven't taken over playback or set the cpu to counter
    bool cancelled = (ply == 0 && stc_playback_cancelled_hmn)
        || (ply == 1 && stc_playback_cancelled_cpu);
        
    // if the current frame before the recording ends
    if ((curr_frame) < (rec_start + REC_LENGTH))
    {
        switch (rec_mode)
        {
        case (RECMODE_CPU_OFF):
        case (RECMODE_CPU_CONTROL):
            break;
        case (RECMODE_CPU_RECORD):
        RECMODE_RECORD:
        {
            // recording has started BUT the player has jumped back behind it, move the start frame back
            if ((input_data->start_frame == -1) || (curr_frame < rec_start))
            {
                input_data->start_frame = (event_vars->game_timer - 1);
                rec_start = curr_frame - 1;
            }

            // store inputs
            int held = pad->held;
            RecInputs *inputs = &input_data->inputs[curr_frame - 1];
            inputs->btn_a = !!((held)&HSD_BUTTON_A);
            inputs->btn_b = !!((held)&HSD_BUTTON_B);
            inputs->btn_x = !!((held)&HSD_BUTTON_X);
            inputs->btn_y = !!((held)&HSD_BUTTON_Y);
            inputs->btn_L = !!((held)&HSD_TRIGGER_L);
            inputs->btn_R = !!((held)&HSD_TRIGGER_R);
            inputs->btn_Z = !!((held)&HSD_TRIGGER_Z);
            inputs->btn_dpadup = !!((held)&HSD_BUTTON_DPAD_UP);

            inputs->stickX = pad->stickX;
            inputs->stickY = pad->stickY;
            inputs->substickX = pad->substickX;
            inputs->substickY = pad->substickY;

            /*
                Aitch: The ucf 1.0 cardinal fix is not applied during playback, even when we set the raw pads.
                The fix injects inside of Fighter_Spaghetti_8006AD10.
                It checks the fighter's raw pad and if it's near the cardinal, then it places the fighter's stick value on the cardinal.
                It doesn't adjust the raw pads, or the engine pads, or the master pads. It reads the raw pad and set the stick vals in FighterData.
                Since we use the engine pad in recordings to save and load inputs, the ucf code doesn't read our written inputs and we don't read their written inputs.

                So we need to adjust the recorded inputs either during recording or during playback,
                but adjusting during playback doesn't work because we don't have access to the raw pads that we need to run the fix.
                So we do it here before storing the inputs.

                I'm not sure exactly why this doesn't work when we write the raw pad during playback like the other UCF codes,
                but I've been trying to fix this issue for 6 hours and I don't have the strength to question it.
            */
            PadLibData *p = stc_padlibdata;
            u8 index = (p->qread + p->qnum - 1) % p->qnum;
            PADStatus *prev_raw_pad = &p->queue[index].stat[fighter_data->pad_index];
            Record_ClampPad(&inputs->stickX, &inputs->stickY, prev_raw_pad->stickX, prev_raw_pad->stickY);
            Record_ClampPad(&inputs->substickX, &inputs->substickY, prev_raw_pad->substickX, prev_raw_pad->substickY);

            // trigger - find the one pressed down more
            u8 trigger = pad->triggerLeft;
            if (pad->triggerRight > trigger)
                trigger = pad->triggerRight;
            inputs->trigger = trigger;

            // update input_num
            input_data->num = (curr_frame - rec_start);

            break;
        }
        case (RECMODE_CPU_PLAYBACK):
        RECMODE_PLAYBACK:
        {
            if (cancelled)
                return;
            // the CPU's recording re-timed to your hits in a Trial (Trials_CPUShift)
            int play_frame = curr_frame - (ply == 1 ? Trials_CPUShift() : 0);
            // I: the frame a load runs before Ready holds the game has no
            // input of its own (play_frame 0): the controller at rest there
            // was a fresh press on the next frame (a shield held with the
            // stick down became a spot dodge) and a lead-in that went another
            // way. A Trial's lead-in holds the recording's first input there.
            if (play_frame == 0 && rec_start <= 0 && input_data->num > 0 && Trials_LeadHolds())
                play_frame = 1;
            // ensure we have an input for this frame
            if (play_frame < 1 || play_frame < rec_start || (play_frame - rec_start) > (input_data->num))
                return;

            RecInputs *inputs = &input_data->inputs[play_frame - 1];
            Record_SetInputs(fighter, inputs, event_vars->loaded_mirrored);
            Lab_RawPut(fighter, ply, input_data, inputs, play_frame, event_vars->loaded_mirrored);
            break;
        }
        case (RECMODE_CPU_RERECORD):
            // use rerecord inputs instead
            rerecord_input_data->inputs[curr_frame - 1] = input_data->inputs[curr_frame - 1];
            input_data = rerecord_input_data;
            
            if (cancelled)
                goto RECMODE_RECORD;
            else
                goto RECMODE_PLAYBACK;
        }
    }
}

bool Record_HMN_IsRecording(void)
{
    int mode = LabOptions_Record[OPTREC_HMNMODE].val;
    return mode == RECMODE_HMN_RECORD || mode == RECMODE_HMN_RERECORD;
}
bool Record_CPU_IsRecording(void)
{
    int mode = LabOptions_Record[OPTREC_CPUMODE].val;
    return mode == RECMODE_CPU_RECORD || mode == RECMODE_CPU_RERECORD;
}
bool Record_HMN_IsPlayback(void)
{
    return LabOptions_Record[OPTREC_HMNMODE].val == RECMODE_HMN_PLAYBACK;
}
bool Record_CPU_IsPlayback(void)
{
    return LabOptions_Record[OPTREC_CPUMODE].val == RECMODE_CPU_PLAYBACK;
}
bool Record_HMN_IsRandomSlot(void)
{
    return LabOptions_Record[OPTREC_HMNSLOT].val == 0;
}
bool Record_CPU_IsRandomSlot(void)
{
    return LabOptions_Record[OPTREC_CPUSLOT].val == 0;
}

void Record_InitState(GOBJ *menu_gobj)
{
    stc_playback_cancelled_hmn = false;
    stc_playback_cancelled_cpu = false;
    if (event_vars->Savestate_Save_v1(rec_state, 0))
        Record_OnSuccessfulSave(1);
}

// returns time_diff
int Record_RemakeState(void)
{
    stc_playback_cancelled_hmn = false;
    stc_playback_cancelled_cpu = false;
    int prev_frame = rec_state->frame;
    if (event_vars->Savestate_Save_v1(rec_state, 0))
        Record_OnSuccessfulSave(0);
    int new_frame = rec_state->frame;
    int time_diff = new_frame - prev_frame;
    // (the recorded seeds stay on the recording's frames, as its inputs do)
    stc_seed_shift += time_diff;
    // (the items held on the first frame are not this state's)
    stc_held_n = 0;
    
    // If we re-save during mirroring, then we NEED to show the new savestate as unmirrored.
    // That's just how savestates work. So to use old, unmirrored inputs, we need to reverse them in place.
    if (event_vars->loaded_mirrored) {
        // need to disable mirroring, as the new savestate is inherently unmirrored.
        event_vars->loaded_mirrored = false;
        
        LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].val = OPTMIRROR_OFF;
        LabOptions_Record[OPTREC_HMNMODE].disable = 0;
        LabOptions_Record[OPTREC_CPUMODE].disable = 0;
        
        for (int ply = 0; ply < 2; ++ply) {
            for (int slot = 0; slot < REC_SLOTS; ++slot) {
                RecInputData *input_data;
                if (ply == 0)
                    input_data = rec_data.hmn_inputs[slot];
                else
                    input_data = rec_data.cpu_inputs[slot];

                int input_num = input_data->num;
                for (int input = 0; input <= input_num; ++input) {
                    RecInputs *inputs = &input_data->inputs[input];
                    inputs->stickX *= -1;
                    inputs->substickX *= -1;
                }
            }
        }
    }
    
    return time_diff;
}

void Record_ResaveState(GOBJ *menu_gobj)
{
    int time_diff = Record_RemakeState();
    
    // change start frame
    for (int ply = 0; ply < 2; ++ply) {
        for (int slot = 0; slot < REC_SLOTS; ++slot) {
            RecInputData *input_data;
            if (ply == 0)
                input_data = rec_data.hmn_inputs[slot];
            else
                input_data = rec_data.cpu_inputs[slot];

            if (input_data->start_frame != -1)
                input_data->start_frame += time_diff;
        }
    }
}

void Record_PruneState(GOBJ *menu_gobj)
{
    int time_diff = Record_RemakeState();
    
    // change start frame
    for (int ply = 0; ply < 2; ++ply) {
        for (int slot = 0; slot < REC_SLOTS; ++slot) {
            RecInputData *input_data;
            if (ply == 0)
                input_data = rec_data.hmn_inputs[slot];
            else
                input_data = rec_data.cpu_inputs[slot];

            if (input_data->start_frame != -1) {
                if (input_data->num > time_diff) {
                    input_data->num -= time_diff;
                    memmove(
                        &input_data->inputs[0],
                        &input_data->inputs[time_diff],
                        input_data->num * sizeof(RecInputs)
                    );
                    input_data->start_frame += time_diff;
                } else {
                    input_data->num = 0;
                }
            }
        }
    }
}
void Record_DeleteState(GOBJ *menu_gobj)
{
    rec_state->is_exist = 0;

    stc_playback_cancelled_hmn = false;
    stc_playback_cancelled_cpu = false;
    for (u32 i = 0; i < countof(LabOptions_Record); i++)
    {
        if (i == OPTREC_SAVE_LOAD) {
            LabOptions_Record[i] = Record_Save;
            LabOptions_Record[i].disable = 0;
        } else {
            LabOptions_Record[i].val = (i == OPTREC_HMNSLOT || i == OPTREC_CPUSLOT) ? 1 : 0;
            LabOptions_Record[i].disable = 1;
        }
    }

    for (int i = 0; i < REC_SLOTS; ++i) {
        LabOptions_SlotChancesHMN[i].val = 0;
        LabOptions_SlotChancesCPU[i].val = 0;
        LabOptions_SlotChancesHMN[i].disable = 1;
        LabOptions_SlotChancesCPU[i].disable = 1;

        rec_data.hmn_inputs[i]->start_frame = -1;
        rec_data.hmn_inputs[i]->num = 0;
        rec_data.cpu_inputs[i]->start_frame = -1;
        rec_data.cpu_inputs[i]->num = 0;
    }

    LabMenu_Record.scroll = 0;
    LabMenu_Record.cursor = 0;
}
void Record_RestoreState(GOBJ *menu_gobj)
{
    Record_LoadSavestate(rec_state);
}
void Record_ChangeHMNSlot(GOBJ *menu_gobj, int value)
{
    // upon changing to random
    if (value == 0)
    {
        if (Record_HMN_IsRecording())
            LabOptions_Record[OPTREC_HMNSLOT].val = 1;
        else
            rec_data.hmn_rndm_slot = Record_GetRandomSlot(rec_data.hmn_inputs, LabOptions_SlotChancesHMN);
    }
    
    // copy back rerecorded slot
    if (LabOptions_Record[OPTREC_HMNMODE].val == RECMODE_HMN_RERECORD)
    {
        int prev_slot = LabOptions_Record[OPTREC_HMNSLOT].val_prev;
        if (prev_slot != 0)
            memcpy(rec_data.hmn_inputs[prev_slot - 1], rec_data.hmn_rerecord_inputs, sizeof(RecInputData));

        memcpy(rec_data.hmn_rerecord_inputs, rec_data.hmn_inputs[Record_GetSlot(0)], sizeof(RecInputData));
    }

    // reload save
    Record_LoadSavestate(rec_state);
}
void Record_ChangeCPUSlot(GOBJ *menu_gobj, int value)
{
    // upon changing to random
    if (value == 0)
    {
        if (Record_CPU_IsRecording())
            LabOptions_Record[OPTREC_CPUSLOT].val = 1;
        else
            rec_data.cpu_rndm_slot = Record_GetRandomSlot(rec_data.cpu_inputs, LabOptions_SlotChancesCPU);
    }
    
    // copy back rerecorded slot
    if (LabOptions_Record[OPTREC_CPUMODE].val == RECMODE_CPU_RERECORD)
    {
        int prev_slot = LabOptions_Record[OPTREC_CPUSLOT].val_prev;
        if (prev_slot != 0)
            memcpy(rec_data.cpu_inputs[prev_slot - 1], rec_data.cpu_rerecord_inputs, sizeof(RecInputData));

        memcpy(rec_data.cpu_rerecord_inputs, rec_data.cpu_inputs[Record_GetSlot(1)], sizeof(RecInputData));
    }

    // reload save
    Record_LoadSavestate(rec_state);
}

void Record_ChangeMode_Common(void)
{
    bool hmn_recording = Record_HMN_IsRecording();
    bool cpu_recording = Record_CPU_IsRecording();

    // ensure not recording to random slot
    if (hmn_recording && Record_HMN_IsRandomSlot())
        LabOptions_Record[OPTREC_HMNSLOT].val = 1;
    if (cpu_recording && Record_CPU_IsRandomSlot())
        LabOptions_Record[OPTREC_CPUSLOT].val = 1;

    // disable some options if recording
    if (hmn_recording || cpu_recording) {
        LabOptions_Record[OPTREC_LOOP].val = 0;
        LabOptions_Record[OPTREC_LOOP].disable = 1;
        LabOptions_Record[OPTREC_AUTORESTORE].val = AUTORESTORE_NONE;
        LabOptions_Record[OPTREC_AUTORESTORE].disable = 1;
    } else {
        LabOptions_Record[OPTREC_LOOP].disable = 0;
        LabOptions_Record[OPTREC_AUTORESTORE].disable = 0;
    }

    // Mirrored Playback is only available in playback and not in recording
    bool can_mirror = (Record_CPU_IsPlayback() || Record_CPU_IsPlayback()) && !(hmn_recording || cpu_recording);
    LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].disable = !can_mirror;
}
void Record_ChangeHMNMode(GOBJ *menu_gobj, int value)
{
    // copy rerecorded slot
    if (LabOptions_Record[OPTREC_HMNMODE].val == RECMODE_HMN_RERECORD)
        memcpy(rec_data.hmn_rerecord_inputs, rec_data.hmn_inputs[Record_GetSlot(0)], sizeof(RecInputData));
    
    // copy back rerecorded slot
    if (LabOptions_Record[OPTREC_HMNMODE].val_prev == RECMODE_HMN_RERECORD)
        memcpy(rec_data.hmn_inputs[Record_GetSlot(0)], rec_data.hmn_rerecord_inputs, sizeof(RecInputData));
    
    if (value == RECMODE_HMN_PLAYBACK || value == RECMODE_HMN_RERECORD)
        Record_LoadSavestate(rec_state);
    Record_ChangeMode_Common();
}
void Record_ChangeCPUMode(GOBJ *menu_gobj, int value)
{
    // copy rerecorded slot
    if (LabOptions_Record[OPTREC_CPUMODE].val == RECMODE_CPU_RERECORD)
        memcpy(rec_data.cpu_rerecord_inputs, rec_data.cpu_inputs[Record_GetSlot(1)], sizeof(RecInputData));
    
    // copy back rerecorded slot
    if (LabOptions_Record[OPTREC_CPUMODE].val_prev == RECMODE_CPU_RERECORD)
        memcpy(rec_data.cpu_inputs[Record_GetSlot(1)], rec_data.cpu_rerecord_inputs, sizeof(RecInputData));
    
    if (value == RECMODE_CPU_PLAYBACK || value == RECMODE_CPU_RERECORD)
        Record_LoadSavestate(rec_state);
    Record_ChangeMode_Common();
}
void Record_ChangeMirroredPlayback(GOBJ *menu_gobj, int value)
{
    // Cannot change HMN/CPU Mode while mirrored playback is on.
    if (value != OPTMIRROR_OFF)
    {
        LabOptions_Record[OPTREC_HMNMODE].disable = 1;
        LabOptions_Record[OPTREC_CPUMODE].disable = 1;
    }
    else
    {
        LabOptions_Record[OPTREC_HMNMODE].disable = 0;
        LabOptions_Record[OPTREC_CPUMODE].disable = 0;
    }

    Record_LoadSavestate(rec_state);
}
int Record_GetRandomSlot(RecInputData **input_data, EventOption slot_menu[])
{
    s16 *chances[REC_SLOTS];
    int chance_count = EnabledSlotChances(slot_menu, chances);
    if (chance_count == 0) return 0;

    int slots[REC_SLOTS];
    int slot_num = 0;
    for (int i = 0; i < REC_SLOTS; ++i) {
        if (!slot_menu[i].disable)
            slots[slot_num++] = i;
    }

    int rand = HSD_Randi(100);

    for (int i = 0; i < chance_count; ++i) {
        int chance = (int)*chances[i];
        if (rand < chance)
            return slots[i];
        rand -= chance;
    }

    return 0;
}
int Record_GetSlot(int ply) {
    int slot;
    int random_slot;

    if (ply == 0) {
        slot = LabOptions_Record[OPTREC_HMNSLOT].val;
        random_slot = rec_data.hmn_rndm_slot;
    } else {
        slot = LabOptions_Record[OPTREC_CPUSLOT].val;
        random_slot = rec_data.cpu_rndm_slot;
    }

    if (slot == 0)
        slot = random_slot;
    else
        slot--;

    return slot;
}
int Record_PastLastInput(int ply)
{
    int slot = Record_GetSlot(ply);
    int curr_frame = Record_GetCurrFrame();
    RecInputData *inputs;
    if (ply == 0)
        inputs = rec_data.hmn_inputs[slot];
    else
        inputs = rec_data.cpu_inputs[slot];

    return curr_frame > inputs->num;
}
int Record_GetCurrFrame(void)
{
    return (event_vars->game_timer - 1) - rec_state->frame;
}
int Record_GetEndFrame(void)
{
    int hmn_slot = Record_GetSlot(0);
    int cpu_slot = Record_GetSlot(1);
    int curr_frame = Record_GetCurrFrame();

    RecInputData *hmn_inputs = rec_data.hmn_inputs[hmn_slot];
    RecInputData *cpu_inputs = rec_data.cpu_inputs[cpu_slot];

    // get what frame the longest recording ends on (savestate frame + recording start frame + recording time)
    int hmn_end_frame = 0;
    int cpu_end_frame = 0;
    if (hmn_inputs->start_frame != -1) // ensure a recording exists
        hmn_end_frame = (hmn_inputs->start_frame + hmn_inputs->num);
    if (cpu_inputs->start_frame != -1) // ensure a recording exists
        cpu_end_frame = (cpu_inputs->start_frame + cpu_inputs->num);

    // find the larger recording
    RecInputData *input_data = hmn_inputs;
    if (cpu_end_frame > hmn_end_frame)
        input_data = cpu_inputs;

    // get the frame the recording starts on. i actually hate this code and need to change how this works
    int rec_start;
    if (input_data->start_frame == -1) // case 1: recording didnt start, use current frame
        rec_start = curr_frame - 1;
    else // case 2: recording has started, use the frame saved
        rec_start = input_data->start_frame - rec_state->frame;

    // get end frame
    int end_frame = rec_start + input_data->num;

    return end_frame;
}
void Record_OnSuccessfulSave(int deleteRecordings)
{
    LabOptions_Record[OPTREC_SAVE_LOAD] = Record_Load;

    // enable other options
    for (u32 i = 0; i < countof(LabOptions_Record); i++)
    {
        if (i == OPTREC_MIRRORED_PLAYBACK ||
            (i == OPTREC_HMNMODE && LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].val == 1) ||
            (i == OPTREC_CPUMODE && LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].val == 1))
          continue;

        LabOptions_Record[i].disable = 0;
    }

    if (deleteRecordings) {
        // clear slots
        for (int i = 0; i < REC_SLOTS; i++)
        {
            // clear data
            memset(rec_data.hmn_inputs[i], 0, sizeof(RecInputData));
            memset(rec_data.cpu_inputs[i], 0, sizeof(RecInputData));

            // init frame this recording starts on
            rec_data.hmn_inputs[i]->start_frame = -1;
            rec_data.cpu_inputs[i]->start_frame = -1;
        }

        // init settings
        LabOptions_Record[OPTREC_HMNMODE].val = RECMODE_HMN_OFF;
        LabOptions_Record[OPTREC_HMNSLOT].val = 1; // set hmn to slot 1
        LabOptions_Record[OPTREC_CPUMODE].val = RECMODE_CPU_OFF;
        LabOptions_Record[OPTREC_CPUSLOT].val = 1; // set cpu to slot 1
        LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].val = OPTMIRROR_OFF;
        LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].disable = 1;
    }

    // also save to personal savestate
    event_vars->Savestate_Save_v1(event_vars->savestate, 0);
    stc_personal_is_rec = true;
    event_vars->savestate_saved_while_mirrored = event_vars->loaded_mirrored;

    // take screenshot
    snap_status = 1;
}
void Memcard_Wait()
{

    while (stc_memcard_work->is_done == 0)
    {
        blr2();
    }
}
void Record_MemcardLoad(int slot, int file_no)
{
    // search card for this save file
    u8 file_found = 0;
    char filename[32];
    int file_size;
    s32 memSize, sectorSize;
    if (CARDProbeEx(slot, &memSize, &sectorSize) == CARD_RESULT_READY)
    {
        // mount card
        stc_memcard_work->is_done = 0;
        if (CARDMountAsync(slot, stc_memcard_work->work_area, 0, Memcard_RemovedCallback) == CARD_RESULT_READY)
        {
            // check card
            Memcard_Wait();
            stc_memcard_work->is_done = 0;
            if (CARDCheckAsync(slot, Memcard_RemovedCallback) == CARD_RESULT_READY)
            {
                Memcard_Wait();

                CARDStat card_stat;
                if (CARDGetStatus(slot, file_no, &card_stat) == CARD_RESULT_READY)
                {
                    // check company code
                    if (strncmp(os_info->company, card_stat.company, sizeof(os_info->company)) == 0)
                    {
                        // check game name
                        if (strncmp(os_info->gameName, card_stat.gameName, sizeof(os_info->gameName)) == 0)
                        {
                            // check file name
                            if (strncmp("TMREC", card_stat.fileName, 5) == 0)
                            {
                                file_found = 1;
                                memcpy(filename, card_stat.fileName, sizeof(filename)); // copy filename to load after this
                                file_size = card_stat.length;
                            }
                        }
                    }
                }
            }

            CARDUnmount(slot);
            stc_memcard_work->is_done = 0;
        }
    }

    // if found, load it
    if (file_found == 1)
    {

        // setup load
        MemcardSave memcard_save;
        memcard_save.data = HSD_MemAlloc(file_size);
        memcard_save.x4 = 3;
        memcard_save.size = file_size;
        memcard_save.xc = -1;
        Memcard_ReqSaveLoad(slot, filename, &memcard_save, stc_memcard_info->file_name, 0, 0, 0);

        // wait to load
        int memcard_status = Memcard_CheckStatus();
        while (memcard_status == 11)
        {
            memcard_status = Memcard_CheckStatus();
        }

        // if file loaded successfully
        if (memcard_status == 0)
        {

            // enable other options
            for (u32 i = 1; i < countof(LabOptions_Record); i++)
            {
                LabOptions_Record[i].disable = 0;
            }

            // take screenshot
            snap_status = 1;

            // begin unpacking
            u8 *transfer_buf = memcard_save.data;
            ExportHeader *header = (ExportHeader *)transfer_buf;
            u8 *compressed_recording = transfer_buf + header->lookup.ofst_recording;
            ExportMenuSettings *menu_settings = (ExportMenuSettings *)(transfer_buf + header->lookup.ofst_menusettings);

            // decompress
            RecordingSave *loaded_recsave = calloc(sizeof(RecordingSave) * 1.06);
            lz77Decompress(compressed_recording, (u8 *)loaded_recsave);

            // copy buffer to savestate
            memcpy(rec_state, &loaded_recsave->savestate, sizeof(Savestate_v1));
            event_vars->savestate_saved_while_mirrored = false;
            event_vars->loaded_mirrored = false;

            // restore controller indices
            rec_state->ft_state[0].player_block.controller = stc_hmn_controller;
            rec_state->ft_state[1].player_block.controller = stc_cpu_controller;

            // load state
            Record_LoadSavestate(rec_state);

            // copy recordings
            for (int i = 0; i < REC_SLOTS; i++)
            {
                memcpy(rec_data.hmn_inputs[i], &loaded_recsave->hmn_inputs[i], sizeof(RecInputData));
                memcpy(rec_data.cpu_inputs[i], &loaded_recsave->cpu_inputs[i], sizeof(RecInputData));
            }

            HSD_Free(loaded_recsave);

            // copy recording settings
            LabOptions_Record[OPTREC_HMNMODE].val = menu_settings->hmn_mode;
            LabOptions_Record[OPTREC_HMNSLOT].val = menu_settings->hmn_slot;
            LabOptions_Record[OPTREC_CPUMODE].val = menu_settings->cpu_mode;
            LabOptions_Record[OPTREC_CPUSLOT].val = menu_settings->cpu_slot;
            LabOptions_Record[OPTREC_LOOP].val = menu_settings->loop_inputs;
            LabOptions_Record[OPTREC_AUTORESTORE].val = menu_settings->auto_restore;

            // save to personal savestate
            event_vars->Savestate_Save_v1(event_vars->savestate, 0);
            stc_personal_is_rec = true;
            event_vars->savestate_saved_while_mirrored = event_vars->loaded_mirrored;

            Trials_OnMemcardLoad(slot, file_no);
        }

        HSD_Free(memcard_save.data);
    }
}

void Record_RerollSlotRNG(void) {
    if (Record_HMN_IsPlayback() && Record_HMN_IsRandomSlot())
        rec_data.hmn_rndm_slot = Record_GetRandomSlot(rec_data.hmn_inputs, LabOptions_SlotChancesHMN);

    if (Record_CPU_IsPlayback() && Record_CPU_IsRandomSlot())
        rec_data.cpu_rndm_slot = Record_GetRandomSlot(rec_data.cpu_inputs, LabOptions_SlotChancesCPU);

    int plys[2] = {0, 1};
    int chances[2] = {
        LabOptions_SlotChancesHMN[OPTSLOTCHANCE_PERCENT].val,
        LabOptions_SlotChancesCPU[OPTSLOTCHANCE_PERCENT].val,
    };

    for (int i = 0; i < 2; ++i) {
        int chance = chances[i];
        if (!chance) continue;

        int ply = plys[i];
        GOBJ *fighter = Fighter_GetGObj(ply);
        FighterData *fighter_data = fighter->userdata;
        int percent = fighter_data->dmg.percent;
        
        int change = HSD_Randi(chance+1);
        percent += change;
        if (percent > 999) percent = 999;
        fighter_data->dmg.percent = percent;

        Fighter_SetHUDDamage(ply, percent);
    }
}

// A load from Record_Think (the playback's end, an auto restore) is ahead of
// the fighters' procs: they then play one frame from the state - the
// recording past its end, so no inputs, and the recording's count one on -
// before Ready holds the game, and a watch or attempt from there started a
// frame on from the state with every button let go (Peach's float ended).
// A first load, the card's, is made with the game held and plays none. So
// Ready's first held frame puts the state back as it was loaded, before any
// proc runs (Record_ReloadHeld, from Trials_PauseCheck).
static Savestate_v1 *stc_loaded_state = NULL;  // what Record_Restart last loaded, and how
static bool Lab_StateHasHeld(Savestate_v1 *savestate)
{
    return savestate == rec_state || (savestate == event_vars->savestate && stc_personal_is_rec);
}
static int stc_loaded_flags = 0;
static int stc_reload_due = false;
static float stc_loaded_pct[2];                // the fighters' percent as loaded (and rerolled)
static void Record_LoadedPercent(void)
{
    for (int i = 0; i < 2; i++)
        stc_loaded_pct[i] = ((FighterData *)Fighter_GetGObj(i)->userdata)->dmg.percent;
}

void Record_Restart(Savestate_v1 *savestate, int flags) {
    int mirror = LabOptions_Record[OPTREC_MIRRORED_PLAYBACK].val;
    if (mirror == OPTMIRROR_RANDOM)
        mirror = HSD_Randi(2);

    // if a non-major savestate is saved while mirrored, we need to unmirror again.
    if (savestate != rec_state)
        mirror = mirror != event_vars->savestate_saved_while_mirrored;
    event_vars->loaded_mirrored = mirror;

    event_vars->game_timer = rec_state->frame;
    rec_data.restore_timer = 0;

    action_log_cur = countof(action_log); // disable action log

    CPUResetVars();
    Lab_ChaseClose(false, false, 0);
    stc_chance_picked = false;
    stc_chance_wait = false;

    hitbox_trail_i = 0;
    memset(hitbox_trails, 0, sizeof(hitbox_trails));

    stc_playback_cancelled_hmn = false;
    stc_playback_cancelled_cpu = false;
    
    if (mirror) flags |= Savestate_Mirror;
    event_vars->Savestate_Load_v1(savestate, flags);
    // the items held on the recording's first frame (none on any other state)
    if (Lab_StateHasHeld(savestate))
        Lab_HeldGive();
    stc_loaded_state = savestate;
    stc_loaded_flags = flags;
    stc_reload_due = true;
    Record_LoadedPercent();
    Trials_OnRestore();
}

// the state Record_Restart loaded, again, as it loaded it (no frame played
// from it: see stc_loaded_state); the slot chances' percent
// (Record_RerollSlotRNG) stays, as it was put on top of the state - not as
// the played frame left it (a loaded state's damage still to be added, a
// frame's, is in the state again)
static void Record_ReloadHeld(void)
{
    if (!stc_reload_due || stc_loaded_state == NULL || stc_loaded_state->is_exist != 1)
        return;
    stc_reload_due = false;
    event_vars->Savestate_Load_v1(stc_loaded_state, stc_loaded_flags | Savestate_Silent);
    if (Lab_StateHasHeld(stc_loaded_state))
        Lab_HeldGive();
    for (int i = 0; i < 2; i++) {
        FighterData *fd = Fighter_GetGObj(i)->userdata;
        if (fd->dmg.percent != stc_loaded_pct[i]) {
            fd->dmg.percent = stc_loaded_pct[i];
            Fighter_SetHUDDamage(i, stc_loaded_pct[i]);
        }
    }
    event_vars->game_timer = rec_state->frame;
    rec_data.restore_timer = 0;
}

void Record_LoadSavestate(Savestate_v1 *savestate) {
    Record_Restart(savestate, 0);
    Record_RerollSlotRNG();
    Record_LoadedPercent();
}


// TRIALS ---------------------------------------------------------------------
// Melee Lab edition (see LabMenu_Trials). The state lives here rather than in
// LabData, whose layout is saved inside savestates.
//
// A trial set is every recording on the card named "ML ..." (Melee Lab names
// them, so it decides the order), sorted by name. Moving to a trial with the
// same fighters and stage loads it in place; any other goes back through the
// import screen, which imports it by itself (TRIAL_ONLOAD_* in lab_common.h).
// Either way the card's load saves the moment's start as the Lab's own state
// too, so D-pad Left (the player's Load State) is the moment's start until the
// player saves another with D-pad Right. The D-pad left and right are the
// Lab's, as the player set them in Controls: the other moments of a set are in
// the menu (Moments > Moment, left and right).

#define TRIAL_MAX 16
#define TRIAL_SET_MAX 64
#define TRIAL_CLEAR_WAIT 60      // frames between a clear and the repeat / next

typedef struct TrialEntry
{
    s8 file_no;
    u8 hmn;
    u8 cpu;
    u16 stage;
    char name[32];
} TrialEntry;

static int stc_trial_mode = TRIAL_OFF;
static u16 stc_trial_target[TRIAL_MAX]; // moves the demo landed, in order
static int stc_trial_target_n = -1;     // -1: no full demo loop seen yet
static u16 stc_trial_seq[TRIAL_MAX];    // moves landed since the last restore
static int stc_trial_seq_n = 0;
static int stc_trial_progress = 0;      // target moves landed in order so far
static int stc_trial_cleared = false;
static int stc_trial_clear_timer = 0;
static int stc_trial_learning = false;  // Try It's first loop plays the demo
static s16 stc_trial_lasthit = -1;
static int stc_trial_grabbed = false;
static int stc_trial_frames = 0;        // frames played since the last restore
static int stc_trial_killed = false;    // the demo's kill: the checklist ends there
// A demo loop cut short - Restart, a takeover of the demo's human - is not
// the demo: its moves never become the checklist, and the demo plays again.
static int stc_trial_cut = false;
// The human's action as the moment starts, for as long as it lasts (-2: not
// seen yet this loop, -1: over). A move already under way at the savestate
// was the real game's, not yours: what it lands is neither on the checklist
// nor ticks it, so doing nothing never clears a Trial (2026-10-20: the
// savestate a frame before a punish's dtilt landed it, and every idle
// attempt was a pass).
static int stc_trial_inherit = -2;

// The punish Melee Lab says this Trial is about (its practice request, version
// 4): a line on the panel, "WD OoS > grab", and the proving run as steps -
// "Shield", "Wavedash OoS", "Grab" - which are then the checklist, in place of
// the hits the demo lands: every one ticked off from the game as it's done,
// in order, whatever else happens in between. A step the game can't tell is
// shown "(watch the demo)" and never waited on. The step record is the
// file's (PracticePunishStep in practice.h); these are its numbers.
#define TRIAL_STEPS 8
#define TRIAL_CHECK_WATCH 0      // not told from the game
#define TRIAL_CHECK_HIT 1        // a hit or grab with the move `arg` lands
#define TRIAL_CHECK_SHIELD 2     // in shield
#define TRIAL_CHECK_JUMP 3       // jumpsquat starts
#define TRIAL_CHECK_WAVEDASH 4   // jumpsquat, airdodge, landing (execution.py's wavedash)
#define TRIAL_CHECK_WAVELAND 5   // an airdodge that lands, not a wavedash
#define TRIAL_CHECK_DASH 6       // a dash starts
#define TRIAL_CHECK_RUN 7        // a run starts
#define TRIAL_CHECK_LCANCEL 8    // an aerial lands L-cancelled
#define TRIAL_CHECK_FASTFALL 9   // a fastfall
#define TRIAL_CHECK_SHIELDDROP 10 // through a platform out of shield
#define TRIAL_CHECK_PLATDROP 11  // through a platform
#define TRIAL_CHECK_DOUBLEJUMP 12 // a double jump
#define TRIAL_CHECK_STATE 13     // the action state `arg` starts
#define TRIAL_STEP_OOS 0x01      // out of shield
#define TRIAL_STEP_JC 0x02       // a hit's move out of jumpsquat
#define TRIAL_STEP_BACK 0x04     // a dash back the other way
// Melee Lab's stats count the same things with the same numbers, Slippi's
// wherever Slippi has one (slippi_stats.py): a wavedash and a waveland as
// trial_landing.inc says; a new action when the state changes or its frame
// counter goes back down; a dash back is Slippi's dash dance, a dash, a turn
// for one frame and a dash (until 2026-09-30 any dash the other way within
// 30 frames); a double jump includes Kirby's and Jigglypuff's air jumps
// (their own states); a press within 7 frames before an aerial lands, an
// L-cancel (Slippi's flag, and lcancel.c's).
#include "trial_landing.inc"
#include "trial_takeover.inc"
#include "trial_lead.inc"
#include "trial_claim.inc"
#define TRIAL_LCANCEL 7
#define TRIAL_KIRBY_JUMPS_LAST 350      // JumpAerialF1 .. JumpAerialF5Met, from 341
#define TRIAL_PUFF_JUMPS_LAST 345       // JumpAerialF1 .. JumpAerialF5, from 341
typedef struct TrialStep
{
    u8 check;
    u8 flags;
    u16 arg;
    char label[20];
} TrialStep;             // PracticePunishStep, byte for byte
static const char *stc_trial_punish = NULL;     // the line; NULL: no punish for this Trial
static TrialStep stc_trial_steps[TRIAL_STEPS];
static int stc_trial_steps_n = 0;       // > 0: the checklist is these steps
static int stc_trial_step_pos = 0;      // Try It: the step to do next (its index)
static int stc_trial_demo_pos = 0;      // the demo: the step it has got to
static u16 stc_trial_hist[TRIAL_HIST];  // the human's last states, newest first
static u16 stc_trial_hist_frames[TRIAL_HIST]; // frames after the first spent in each
static float stc_trial_anim_frame = 0;  // the human's animation frame last frame
static float stc_trial_knee_y = 0;      // the height on the last jumpsquat frame
static int stc_trial_fastfall = false;  // fastfalling on the last frame

#define TRIAL_HUD_ROWS 6         // moves shown at once (the panel's height)
#define TRIAL_HUD_TEXT 40          // (a result as long as "MISS - took 100% (goal: under 99%)")
static GOBJ *stc_trial_hud = NULL;
// a row of the panel: its label (grey) over its info (black). One array of
// them, so what the panel says can be read back out of RAM in one place (the
// end-to-end tests do).
typedef struct TrialPanelRow
{
    char label[TRIAL_HUD_TEXT];
    char info[TRIAL_HUD_TEXT];
} TrialPanelRow;
static TrialPanelRow stc_trial_panel[TRIAL_HUD_ROWS + 2];
static const char *stc_trial_hud_labelp[TRIAL_HUD_ROWS + 2];
static const char *stc_trial_hud_infop[TRIAL_HUD_ROWS + 2];
static int stc_trial_hud_rows = 0;

static TrialEntry stc_trials[TRIAL_SET_MAX];
static int stc_trials_n = -1;           // -1: card not read yet
static int stc_trials_cur = -1;
static int stc_trial_slot = 0;          // the card and file loaded now
static int stc_trial_file = -1;

// Which CPU recording slot a Trial plays (practice file version 5). Slot 1
// is the real game, slots 2-6 Phillip's simulations of the moment. Without
// chances from zekku a Trial plays slot 1; with them, Try It's attempts after
// the demo play the Lab's Random CPU slot with its chances set to them, so
// every restore picks again. The demo is always slot 1: the human's
// recording is the real game's.
static u8 stc_trial_chance[REC_SLOTS];  // percent for slots 1-6, from the request
static int stc_trial_weighted = false;  // this Trial's attempts pick a slot by them
static int stc_trial_chances_set = false; // the Lab's CPU slot chances are ours

// What zekku says the Trial is (practice file version 6; PracticeTrialGoal in
// practice.h, byte for byte): the kind of moment, the goal, Phillip's line.
// A Trial without one is a version 5 Trial (its checklist is the demo's).
#define TRIAL_GOAL_DEMO 0
#define TRIAL_GOAL_FREE 1
#define TRIAL_GOAL_STEPS 2
#define TRIAL_GOAL_HITS 3
#define TRIAL_GOAL_KILL 4
#define TRIAL_GOAL_DI 5
#define TRIAL_GOAL_ESCAPE 6
#define TRIAL_GOAL_TIERED 0x01
#define TRIAL_GOAL_PUNISH 0x02
#define TRIAL_GOAL_LOST 0x08
#define TRIAL_VOID_TEXT "No result - the hit missed"
#define TRIAL_VOID_EXTRA "No result - extra hit"
typedef struct TrialGoal
{
    char trial[32];
    char kind[20];
    u8 goal;
    u8 n;
    u8 clears;
    u8 line_slot;
    s16 di;
    u8 di_tol;
    u8 flags;
    u16 cpu_hits[8];
    u16 hmn_hits[8];
    u16 end;
    u16 lead;           // frames of your own real game before you take over (0: none)
} TrialGoal;            // PracticeTrialGoal, 0x60
static TrialGoal stc_trial_goal;
static int stc_trial_has_goal = false;
static int stc_trial_goal_row = 0;      // its row in the request's table, from 1 (0: none)

// Try It, trials v2 (the owner's pick, 2026-10-20): the Trial opens frozen on
// the moment's first frame - Ready - and nothing moves until you do. Any stick
// or button starts the attempt; D-Down plays your real game once, D-Up
// Phillip's line once, then Ready again; D-Left/Right the other Trials. After
// every attempt (a clear, or the recording running out) it is Ready again.
// A version 5 Trial whose checklist is the demo's plays the demo once first,
// as Try It always did, then holds at Ready.
#define TRIAL_WATCH_NONE 0
#define TRIAL_WATCH_REAL 1
#define TRIAL_WATCH_PHILLIP 2
static int stc_trial_ready = false;     // frozen at the start, waiting for a move
static int stc_trial_watching = TRIAL_WATCH_NONE;
static int stc_trial_attempting = false; // this loop is an attempt of yours
static int stc_trial_cpu_slot_val = 1;  // CPU Record Slot during attempts (0: Random, by the chances)
static int stc_trial_takeover = -1;     // Playback Takeover as it was before a watch; -1 none kept
// L. Take over your game (a player's ask: UnclePunch's savestates let you
// take over a replay). While D-Down plays your real game, let go of the
// controller, then move: from that frame your side is yours, and the CPU
// plays on with the opponent's real inputs - a throw the replay already did
// meets their real DI. The D-Down press itself, or a stick or button held
// from the watch's first frame, takes nothing over: the controller has to be
// at rest first. From the takeover it is free play - nothing judged, said or
// counted - with D and H as in an attempt (the real game's hits the watch
// had count as had), and it ends as an attempt with nothing to judge does:
// Ready at its end frame, or Keep Going plays on.
static int stc_trial_taken = false;      // this loop is a watch of your game you took over
static int stc_trial_watch_rest = false; // the controller has been at rest since the watch began

// C. A result you can read: "GREAT! Stock taken" / "MISS - they got back", big
// in the middle for half a second with a sound, then Ready. Five Greats (or
// the clears zekku asks) clear a Trial: "Great 2 / 5" on the Ready card.
#define TRIAL_RESULT_NONE 0
#define TRIAL_RESULT_GREAT 1
#define TRIAL_RESULT_MISS 2
#define TRIAL_RESULT_WAIT 30            // frames the result stays up
#define TRIAL_CLEARS 5
static int stc_trial_result = TRIAL_RESULT_NONE;
static char stc_trial_result_text[TRIAL_HUD_TEXT];
static int stc_trial_result_timer = 0;
static u8 stc_trial_greats[TRIAL_SET_MAX]; // this sitting's Greats, a Trial

// B. One goal per kind of moment, judged on what happened (zekku's
// PracticeTrialGoal.goal): hits in one punish by Slippi's rule, the stock
// before they stand on the stage again, the DI on the first hit you take.
// Each is something doing nothing can't reach.
#define TRIAL_PUNISH_RESET 45           // Slippi's PUNISH_RESET_FRAMES: over at 46
static int stc_trial_hits = 0;          // hits landed this attempt, the move it starts in too
static int stc_trial_reset = 0;         // the punish's reset counter, as slippi-js's
static int stc_trial_own = false;       // a move of yours touched them (or you took the ledge)
static int stc_trial_di = 0;            // 0 no hit taken yet, 1 in its hitlag, 2 judged
static float stc_trial_di_x = 0, stc_trial_di_y = 0; // the stick on its last hitlag frame
static s16 stc_trial_hmn_lasthit = -1;

// G. A punish on you, judged on how it went for you (zekku's goal ESCAPE,
// the owner's rule of 2026-11-17: a Trial passes on what happened to you,
// never on one prescribed input). It starts `lead` frames before the
// opening hit with your own real game playing - you see it coming - and
// you take over on the hit's first hitlag frame, where DI, SDI and ASDI
// are all still yours. GREAT: a hit of yours lands; or the punish on you is
// over (you in control 46 frames, Slippi's rule) or its time is up with you
// alive and under `n` percent taken (zekku sends the real game's damage
// less a clear margin), or alive at all where the real game lost the stock
// (the LOST flag). MISS: the stock lost, or as much damage as the real game.
static float stc_trial_p0 = -1;         // your percent when you took over
static int stc_trial_hreset = 0;        // the punish on you's reset counter, as slippi-js's
static int stc_trial_hit_taken = false; // a hit has landed on you since you took over
static int stc_trial_handed = false;    // the lead-in is over: the controller is yours
static int stc_trial_lead_takeover = -1; // Playback Takeover as it was before a lead-in; -1 none kept
// I. A lead-in on every judged goal (zekku sends one for a punish of yours
// too): half a second of your real game before the moment, the controller
// yours on the moment's frame. What the lead-in plays is checked against the
// real game's hits, whatever CPU slot is playing (Phillip's runs are the
// real game up to the moment): a hit the real game did not have before the
// handover, or one of its hits up to the handover that did not come (3
// frames either side), and the attempt is not judged - a hands-off attempt
// whose setup went another way is never a pass.
static u8 stc_trial_lead_cpu_met = 0;   // the real game's hits up to the handover seen, a bit each
static u8 stc_trial_lead_hmn_met = 0;
static int stc_trial_lead_hit_t = -1;   // the lead-in's last hit on the CPU, its frame (-1 none)
static int stc_trial_judging = false;   // a judged goal has had its first frame after the handover
// M. Free play's lead-in (trial_lead.inc): a free-play row with the lead flag
// starts `lead` frames before the takeover, your real game playing both sides,
// a bar counting down to the hand-over, any move after the controller rested
// taking over sooner. Nothing is judged in it (no "No result"); D and H run
// from the hand-over, the hits the lead-in played had, as in a watch taken over.
static int stc_trial_lead_rest = false; // the controller has rested since the attempt started
// (read once a moment: its string stays in the build, for zekku's check)
static const char *volatile stc_trial_lead_mark = TRIAL_LEAD_MARK;

// D. A CPU that stops pretending: the CPU plays the opponent's real inputs
// until the attempt goes another way than the real game - a hit on either of
// them the real game didn't have (3 frames either side), or one it had that
// didn't come - and from then on it is the Lab's CPU (its counter actions
// after hitstun, Recording's CPU Counter path), not the real game's buttons
// pressed at nothing. zekku sends the real game's hit frames from the
// savestate (PracticeTrialGoal.cpu_hits/hmn_hits, the timeline flag).
#define TRIAL_GOAL_TIMELINE 0x04
#define TRIAL_HIT_SLACK 3
static int stc_trial_departed = false;
static u8 stc_trial_cpu_met = 0;        // the real game's hits on the CPU seen so far, a bit each
static u8 stc_trial_hmn_met = 0;        // ...and on the human
// A hit, for this, is what zekku's list of the real game's hits is: a rise
// in that player's percent (more than half a percent) from one frame to the
// next - here while being hit (in hitlag, a damage state, held or thrown),
// so the percents a savestate's load puts in are never one. A pummel or a
// throw puts no hitlag on the one held (IsHitlagVictim never saw it), so a
// grab's real hits never came and the CPU left the recording at its first
// pummel: let go, then nothing - doing nothing got out of a grab the real
// game was thrown out of.
static float stc_trial_hmn_pct = -1;    // the human's percent on the frame before; -1 none yet
static float stc_trial_cpu_pct = -1;    // ...and the CPU's
static int stc_trial_pct_t = -1;        // the recording's frame they are from
// H. The CPU's recording re-timed to your hits (an idea from Petey's -
// 0xburn's - Combo Coach for TM-CE: an opponent timing buffer). A hit of
// yours up to TRIAL_RETIME frames before or after one the real game had on
// them is that hit: from then on the CPU plays its recording that much
// earlier or later, so its DI, SDI, tech and everything after come on your
// hit, not on the real game's frame - a retried punish meets their real
// reactions to it. Further off than that, the attempt has gone its own way
// (D). The hits on you are compared on the CPU's shifted frame too.
#define TRIAL_RETIME 8
static int stc_trial_cpu_shift = 0;     // frames the CPU's recording plays late (+) or early (-)
#define TRIAL_HIT_RISE 0.5f
// J. After the Result (Trials > After the Result, or zekku's request: the
// onload bit TRIAL_ONLOAD_KEEPGOING). Reset starts the moment over half a
// second after a result, as it always did. Keep Going plays on from where
// it is: the result is judged, said and counted the same, and from the
// frame it is decided the CPU is the Lab's (D's path: its CPU Options, as
// installed random DI, random tech and getting back to the stage) and the
// controller yours if a lead-in still had it. Nothing more is judged until
// the moment starts over: D-Down, a death of either fighter (half a second
// after it, as after a result), the other Trials, Restart.
static int stc_trial_keep = false;      // playing on after this attempt's result
static int stc_trial_keep_dead = 0;     // frames since a fighter died while playing on (0: none)
// K. Attempts (Trials > Attempts, or zekku's request: TRIAL_ONLOAD_PRACTICE).
// Scored counts every attempt, as it always did. Practice judges and says
// each attempt the same and counts none of them - no attempt, Great, clear
// or run record; zekku is told only how many there were (Practice_Unscored).
// An attempt counts as the option was when it started: a change counts from
// the next one. The panel always says which it is.
static int stc_trial_scored = true;     // the attempt under way counts
static void Trials_HUDBuild(void);
static void Trials_Copy(char *dst, const char *src, int size);
static int Trials_Tier2(void);
static void Trials_Again(void);

int Trials_On(void) { return stc_trial_mode != TRIAL_OFF; }
// the Ready card is up: the Lab's HUD that would draw over it (Recording's
// playback bar and its arrow, the input display's controllers) stays hidden
int Trials_CardUp(void) { return stc_trial_mode == TRIAL_TRY && stc_trial_ready; }
// J: playing on after a result (D-Down is Reset, not the Lab's)
int Trials_Kept(void) { return stc_trial_mode == TRIAL_TRY && stc_trial_keep; }
static int stc_trial_ddown_taken = false;   // D-Down was Reset this frame (Trials_KeptThink)
// D-Down is Trials' on this frame: Event_Update leaves frame advance alone
// whether it runs before or after Trials_Think
// (the Ready card's D-Down is Watch your game: Trials_PauseCheck sets the flag
// when it starts the watch, and the card being up covers a frame on which this
// is asked before that check)
int Trials_TakesDDown(void)
{
    int taken = Trials_Kept() || stc_trial_ddown_taken || Trials_CardUp();
    stc_trial_ddown_taken = false;
    return taken;
}
static int Trials_KeepOn(void)
{
    return LabOptions_Trials[OPTTRIAL_AFTER].val == TRIAL_AFTER_KEEP;
}
// K: the next attempt counts
static int Trials_ScoredOn(void)
{
    return LabOptions_Trials[OPTTRIAL_ATTEMPTS].val == TRIAL_ATTEMPTS_SCORED;
}
// K: the Lab's chase count (a throw and what came after it, its own row)
// stays out of a Trial in Practice, and out of play after a result
int Trials_CountsChases(void)
{
    return stc_trial_mode != TRIAL_TRY || (Trials_ScoredOn() && !stc_trial_keep);
}
// K: an attempt in Practice, played: how many there were, nothing counted
static void Trials_Unscored(void)
{
    if (event_vars->Practice_Unscored != NULL)
        event_vars->Practice_Unscored();
}

// J: Keep Going from this frame on - the CPU the Lab's (as D's departure
// makes it), your side yours; the attempt's result stays as it was decided
static void Trials_KeepStart(void)
{
    if (stc_trial_keep || !Trials_KeepOn() || stc_trial_mode != TRIAL_TRY || !stc_trial_attempting)
        return;
    stc_trial_keep = true;
    stc_trial_keep_dead = 0;
    stc_trial_departed = true;
    stc_playback_cancelled_cpu = true;
    if (!stc_trial_handed) {
        // (a result in the lead-in, "No result - extra hit": the controller now)
        stc_trial_handed = true;
        stc_playback_cancelled_hmn = true;
    }
}

// The game's offscreen side arrows (if_2FD9.c: four HUD models from IfAll's
// Stc_rarwmdls, one per port, that point at a fighter past the screen's left
// or right edge). Their proc, HUD_OffscreenThink (0x802FDA78), is what puts
// an unused one away (Z 10000) each frame; until it has run once they sit at
// their model's origin, the middle of the HUD. Ready holds the game paused
// from the match's first frame, so it never has: all four were drawn as one
// white arrow in the middle of the card. The game's own pause hides them by
// the flag their draw (0x802FDA4C) checks (ifAll_802F3394 -> 0x802FD910);
// the Ready card does the same while it is up, every frame, since a new
// match's HUD clears the flag.
static int *stc_side_arrows_hidden = (int *)0x804D6D90;
void Trials_SideArrows(void)
{
    static int hid = false;
    if (Trials_CardUp()) {
        *stc_side_arrows_hidden = 1;
        hid = true;
    } else if (hid) {
        *stc_side_arrows_hidden = 0;
        hid = false;
    }
}

// Phillip's line: the human's recording slot 2 (his run of the moment) with
// the CPU slot zekku names for it
static int Trials_HasLine(void)
{
    int s = stc_trial_has_goal ? stc_trial_goal.line_slot : 0;
    return s >= 2 && s <= REC_SLOTS && rec_data.hmn_inputs[1]->num != 0
        && rec_data.cpu_inputs[s - 1]->num != 0;
}

// a watch of your game or Phillip's line: both recordings play, your
// controller takes nothing over, and then it's Ready again
static void Trials_WatchStart(int which)
{
    stc_trial_watching = which;
    stc_trial_ready = false;
    stc_trial_attempting = false;
    stc_trial_taken = false;
    stc_trial_watch_rest = false;       // L: (the press that started it is no takeover)
    stc_trial_lead_cpu_met = stc_trial_lead_hmn_met = 0;
    if (stc_trial_takeover < 0)
        stc_trial_takeover = LabOptions_Record[OPTREC_TAKEOVER].val;
    LabOptions_Record[OPTREC_TAKEOVER].val = TAKEOVER_NONE;
    LabOptions_Record[OPTREC_HMNMODE].val = RECMODE_HMN_PLAYBACK;
    LabOptions_Record[OPTREC_HMNSLOT].val = which == TRIAL_WATCH_PHILLIP ? 2 : 1;
    LabOptions_Record[OPTREC_CPUSLOT].val = which == TRIAL_WATCH_PHILLIP ? stc_trial_goal.line_slot : 1;
    Record_ChangeMode_Common();
}

// the watch over (or none): the attempts' recordings back
static void Trials_WatchEnd(void)
{
    if (stc_trial_takeover >= 0) {
        LabOptions_Record[OPTREC_TAKEOVER].val = stc_trial_takeover;
        stc_trial_takeover = -1;
    }
    // (L: a watch taken over still has its recordings to put back)
    if (stc_trial_watching == TRIAL_WATCH_NONE && !stc_trial_taken)
        return;
    stc_trial_watching = TRIAL_WATCH_NONE;
    stc_trial_taken = false;
    LabOptions_Record[OPTREC_HMNMODE].val = RECMODE_HMN_OFF;
    LabOptions_Record[OPTREC_HMNSLOT].val = 1;
    LabOptions_Record[OPTREC_CPUSLOT].val = stc_trial_cpu_slot_val;
    Record_ChangeMode_Common();
}

// The Lab's CPU slot chances back to its own: the filled slots shared evenly,
// as loading a recording gives them (17, 17, 17, 17, 16, 16 for six).
static void Trials_EvenChances(void)
{
    if (!stc_trial_chances_set)
        return;
    stc_trial_chances_set = false;
    s16 *chances[REC_SLOTS];
    int n = 0;
    for (int i = 0; i < REC_SLOTS; i++) {
        EventOption *o = &LabOptions_SlotChancesCPU[OPTSLOTCHANCE_1 + i];
        o->val = 0;
        o->disable = rec_data.cpu_inputs[i]->num == 0;
        if (!o->disable)
            chances[n++] = &o->val;
    }
    DistributeChances(chances, n);
}

// Try It's attempts from here on: CPU Slot Random, each filled slot as likely
// as zekku says (an empty slot's chance dropped, the rest scaled to 100, what
// rounding leaves to the likeliest). Record_RerollSlotRNG picks at every
// restore.
static void Trials_UseChances(void)
{
    // a tiered Trial's second tier: Phillip's options only, the real game out
    int skip_real = Trials_Tier2();
    int sum = 0;
    for (int i = skip_real ? 1 : 0; i < REC_SLOTS; i++)
        if (rec_data.cpu_inputs[i]->num != 0)
            sum += stc_trial_chance[i];
    if (sum <= 0)
        return;                 // nothing but slot 1 to play, which it does
    int left = 100, top = -1;
    for (int i = 0; i < REC_SLOTS; i++) {
        EventOption *o = &LabOptions_SlotChancesCPU[OPTSLOTCHANCE_1 + i];
        if (skip_real && i == 0 && rec_data.cpu_inputs[i]->num != 0) {
            // enabled at 0, never picked (disabled, the Lab would hand a filled
            // slot an even share again)
            o->val = 0;
            o->disable = 0;
            continue;
        }
        if (rec_data.cpu_inputs[i]->num == 0) {
            o->val = 0;
            o->disable = 1;
            continue;
        }
        // enabled even at 0: a filled slot the Lab finds disabled gets an even share
        o->disable = 0;
        o->val = stc_trial_chance[i] * 100 / sum;
        left -= o->val;
        if (top < 0 || stc_trial_chance[i] > stc_trial_chance[top])
            top = i;
    }
    LabOptions_SlotChancesCPU[OPTSLOTCHANCE_1 + top].val += left;
    LabOptions_Record[OPTREC_CPUSLOT].val = 0;  // Random
    stc_trial_cpu_slot_val = 0;
    stc_trial_chances_set = true;
}

// An attempt of yours, counted with the CPU slot it was against and the Trial
// it was (its run record's v2: the slot, 1-6, in the low byte; the Trial's row
// in the request's goal table, from 1, in the high byte; 0 for a Trial the
// request doesn't name)
static void Trials_Attempt(int passed)
{
    int row = stc_trial_has_goal && stc_trial_goal_row < 128 ? stc_trial_goal_row : 0;
    event_vars->Practice_Detail(stc_trial_progress, stc_trial_target_n,
                                (Record_GetSlot(1) + 1) | (row << 8));
    event_vars->Practice_Attempt(passed, stc_trial_progress, stc_trial_target_n);
}

static int Trials_Clears(void)
{
    return stc_trial_has_goal && stc_trial_goal.clears ? stc_trial_goal.clears : TRIAL_CLEARS;
}

static u8 *Trials_Greats(void)
{
    return &stc_trial_greats[stc_trials_cur >= 0 && stc_trials_cur < TRIAL_SET_MAX ? stc_trials_cur : 0];
}

// E. Phillip's options as the next tier: a tiered Trial (zekku's flag, with
// slot chances) is played against their real game (CPU slot 1) until it is
// cleared, then against Phillip's options (slots 2-6 by his odds, the real
// game left out), with Greats of its own
static u8 stc_trial_greats2[TRIAL_SET_MAX];
static int Trials_Tiered(void)
{
    return stc_trial_weighted && stc_trial_has_goal && (stc_trial_goal.flags & TRIAL_GOAL_TIERED);
}
static int Trials_Tier2(void)
{
    return Trials_Tiered() && *Trials_Greats() >= Trials_Clears();
}
static u8 *Trials_Greats2(void)
{
    return &stc_trial_greats2[stc_trials_cur >= 0 && stc_trials_cur < TRIAL_SET_MAX ? stc_trials_cur : 0];
}
// the attempts pick their CPU slot by zekku's chances: always, or a tiered
// Trial's second tier
static int Trials_Weighted(void)
{
    return stc_trial_weighted && (!Trials_Tiered() || Trials_Tier2());
}
// the Trial done: its (last) tier cleared
static int Trials_Done(void)
{
    return Trials_Tiered() ? *Trials_Greats2() >= Trials_Clears() : *Trials_Greats() >= Trials_Clears();
}

// the attempt is decided: counted, said big for half a second with a sound,
// then the moment starts over at Ready (Trials_Think)
static void Trials_Result(int great, const char *text)
{
    if (stc_trial_result != TRIAL_RESULT_NONE || !stc_trial_attempting)
        return;
    stc_trial_result = great ? TRIAL_RESULT_GREAT : TRIAL_RESULT_MISS;
    stc_trial_result_timer = 0;
    Trials_Copy(stc_trial_result_text, text, sizeof(stc_trial_result_text));
    if (great) {
        // (K: a Great in Practice is said, never counted toward the clear)
        if (stc_trial_scored) {
            stc_trial_cleared = true;
            u8 *g = Trials_Tier2() ? Trials_Greats2() : Trials_Greats();
            if (*g < 255)
                (*g)++;
        }
        SFX_PlayCommon(1);
    } else {
        SFX_PlayCommon(3);
    }
    if (stc_trial_scored)
        Trials_Attempt(great);
    else
        Trials_Unscored();
    // a result is never lost to Dolphin closing: written now, while it is up
    event_vars->Practice_Save();
    Trials_KeepStart();     // J: After the Result: Keep Going
    Trials_HUDBuild();
}

// G: an attempt that cannot be judged - its lead-in did not play out as the
// real game, the opening hit never landing on you: said, never counted (a
// hands-off attempt is never a pass because the setup went another way)
static void Trials_Void(const char *text)
{
    if (stc_trial_result != TRIAL_RESULT_NONE || !stc_trial_attempting)
        return;
    stc_trial_result = TRIAL_RESULT_MISS;
    stc_trial_result_timer = 0;
    Trials_Copy(stc_trial_result_text, text, sizeof(stc_trial_result_text));
    SFX_PlayCommon(3);
    Trials_KeepStart();     // J: After the Result: Keep Going
    Trials_HUDBuild();
}

// a Trial judged on a B goal (hits, the stock, the DI)
static int Trials_Judged(void)
{
    if (!stc_trial_has_goal)
        return false;
    int g = stc_trial_goal.goal;
    return g == TRIAL_GOAL_HITS || g == TRIAL_GOAL_KILL || g == TRIAL_GOAL_DI
        || g == TRIAL_GOAL_ESCAPE;
}

// M: a free-play moment with a lead-in (the lead flag)
static int Trials_FreeLead(void)
{
    return stc_trial_has_goal && stc_trial_goal.goal == TRIAL_GOAL_FREE
        && Lead_Frames(false, true, stc_trial_goal.flags, stc_trial_goal.lead) > 0;
}

// G: frames of your own real game before you take over (0: none)
static int Trials_Lead(void)
{
    // (I: every judged goal; zekku sends none for one it starts on the moment.
    // M: free play only with the lead flag)
    if (!stc_trial_has_goal)
        return 0;
    return Lead_Frames(Trials_Judged(), stc_trial_goal.goal == TRIAL_GOAL_FREE, stc_trial_goal.flags,
                       stc_trial_goal.lead);
}

// I: a Trial of yours with a lead-in (Record_Update: the load's frame plays
// the recording's first input)
static int Trials_LeadHolds(void)
{
    return stc_trial_mode == TRIAL_TRY && !stc_trial_learning && Trials_Lead() > 0;
}

// G: the punish on you is over, or its time is up, with you alive: how it went
static void Trials_EscapeVerdict(FighterData *hmn_data, int over)
{
    char say[TRIAL_HUD_TEXT];
    int taken = stc_trial_p0 < 0 ? 0 : (int)(hmn_data->dmg.percent - stc_trial_p0 + 0.5f);
    if (taken < 0)
        taken = 0;
    if (taken > 999)
        taken = 999;
    if (!stc_trial_hit_taken) {
        Trials_Void(TRIAL_VOID_TEXT);
    } else if (stc_trial_goal.flags & TRIAL_GOAL_LOST) {
        Trials_Result(true, over ? "GREAT! Got out alive" : "GREAT! Survived");
    } else if (taken < stc_trial_goal.n) {
        sprintf(say, "GREAT! Took only %d%%", taken);
        Trials_Result(true, say);
    } else {
        sprintf(say, "MISS - took %d%% (goal: under %d%%)", taken, stc_trial_goal.n);
        Trials_Result(false, say);
    }
}

// slippi-js's predicates (common.ts; zekku's conversions.py), on an action state
static int Trials_InControl(int s)
{
    return (0x0E <= s && s <= 0x18) || (0x27 <= s && s <= 0x29) || (0x2C < s && s <= 0x40)
        || s == 0xD4;
}
static int Trials_Stunned(int s)
{
    return (0x4B <= s && s <= 0x5B) || s == 0x26 || s == 0xB9 || s == 0xC1   // damaged
        || (0xDF <= s && s <= 0xE8)                                         // grabbed
        || (((0x10A <= s && s <= 0x130) || (0x147 <= s && s <= 0x152)) && s != 0x125);
}

// a B goal on this frame of an attempt: `hit` a hit of anything's landed on
// the CPU (the move the moment starts in too), `own` one of a move of yours
static void Trials_Judge(FighterData *hmn_data, GOBJ *hmn, FighterData *cpu_data, int hit, int own)
{
    int s = cpu_data->state_id;
    int dead = ASID_DEADDOWN <= s && s <= ASID_DEADUPFALLHITCAMERAICE;
    char say[TRIAL_HUD_TEXT];
    if (own)
        stc_trial_own = true;
    // the punish, by Slippi's rule: over once they've been in control 46 frames
    if (Trials_Stunned(s))
        stc_trial_reset = 0;
    else if (stc_trial_reset == 0 && Trials_InControl(s))
        stc_trial_reset = 1;
    else if (stc_trial_reset > 0)
        stc_trial_reset++;
    int over = stc_trial_reset > TRIAL_PUNISH_RESET;

    switch (stc_trial_goal.goal) {
    case TRIAL_GOAL_HITS:
        if (hit) {
            stc_trial_hits++;
            Trials_HUDBuild();
        }
        // the ledge is yours too: a ledge-hog takes a stock with no hit
        if (hmn_data->state_id == ASID_CLIFFCATCH || hmn_data->state_id == ASID_CLIFFWAIT)
            stc_trial_own = true;
        if (dead) {
            // better than more hits, when it was yours: a CPU that falls with
            // nothing of yours on it is no more a pass than in the stock goal
            Trials_Result(stc_trial_own, stc_trial_own ? "GREAT! Stock taken"
                                                       : "MISS - they fell on their own");
        } else if (stc_trial_hits >= stc_trial_goal.n) {
            sprintf(say, "GREAT! %d hits", stc_trial_hits);
            Trials_Result(true, say);
        } else if (over) {
            sprintf(say, "MISS - %d of %d hits", stc_trial_hits, stc_trial_goal.n);
            Trials_Result(false, say);
        }
        break;
    case TRIAL_GOAL_KILL: {
        // the ledge is yours too: a ledge-hog takes a stock with no hit
        int hs = hmn_data->state_id;
        if (hs == ASID_CLIFFCATCH || hs == ASID_CLIFFWAIT)
            stc_trial_own = true;
        if (dead) {
            Trials_Result(stc_trial_own, stc_trial_own ? "GREAT! Stock taken"
                                                       : "MISS - they fell on their own");
        } else if (stc_trial_goal.flags & TRIAL_GOAL_PUNISH) {
            if (over)
                Trials_Result(false, "MISS - they got out");
        } else if (cpu_data->phys.air_state == 0 && Trials_InControl(s)) {
            Trials_Result(false, "MISS - they got back");
        }
        break;
    }
    case TRIAL_GOAL_DI: {
        int victim = IsHitlagVictim(hmn);
        if (stc_trial_di == 0 && victim && hmn_data->dmg.atk_instance_hurtby != stc_trial_hmn_lasthit) {
            stc_trial_hmn_lasthit = hmn_data->dmg.atk_instance_hurtby;
            stc_trial_di = 1;
        }
        if (stc_trial_di == 1) {
            if (hmn_data->flags.hitlag) {
                stc_trial_di_x = hmn_data->input.lstick.X;
                stc_trial_di_y = hmn_data->input.lstick.Y;
            } else {
                // the hitlag is over: the stick on its last frame is the DI
                stc_trial_di = 2;
                float mag = sqrtf(stc_trial_di_x * stc_trial_di_x + stc_trial_di_y * stc_trial_di_y);
                int ok = false;
                if (mag >= 0.5f && stc_trial_goal.di >= 0) {
                    float a = atan2(stc_trial_di_y, stc_trial_di_x) * 180.f / M_PI;
                    float d = a - stc_trial_goal.di;
                    while (d > 180.f) d -= 360.f;
                    while (d < -180.f) d += 360.f;
                    ok = fabs(d) <= stc_trial_goal.di_tol;
                }
                Trials_Result(ok, ok ? "GREAT! DI'd away" : "MISS - DI was in");
            }
        }
        break;
    }
    case TRIAL_GOAL_ESCAPE: {
        // judged from the frame you take over: the lead-in is your real game's
        if (!stc_trial_handed)
            break;
        int hs = hmn_data->state_id;
        if (stc_trial_p0 < 0)
            stc_trial_p0 = hmn_data->dmg.percent;
        if (IsHitlagVictim(hmn) || Trials_Stunned(hs))
            stc_trial_hit_taken = true;
        // the opening hit lands on the takeover's frame in the real game: not
        // on you 3 frames on, the lead-in went another way (tm_replay's
        // savestate is not every bit of the game's state) - nothing to judge
        if (!stc_trial_hit_taken && Record_GetCurrFrame() > Trials_Lead() + TRIAL_HIT_SLACK) {
            Trials_Void(TRIAL_VOID_TEXT);
            break;
        }
        if (ASID_DEADDOWN <= hs && hs <= ASID_DEADUPFALLHITCAMERAICE) {
            Trials_Result(false, "MISS - lost the stock");
            break;
        }
        if (own) {
            Trials_Result(true, "GREAT! Hit back");
            break;
        }
        // the punish on you, by Slippi's rule: over once you've been in control 46 frames
        if (!stc_trial_hit_taken)
            break;
        if (Trials_Stunned(hs))
            stc_trial_hreset = 0;
        else if (stc_trial_hreset == 0 && Trials_InControl(hs))
            stc_trial_hreset = 1;
        else if (stc_trial_hreset > 0)
            stc_trial_hreset++;
        if (stc_trial_hreset > TRIAL_PUNISH_RESET)
            Trials_EscapeVerdict(hmn_data, true);
        break;
    }
    }
}

// an attempt's time is up with no result yet: a miss, said as what it got to
static void Trials_TimeUp(FighterData *hmn_data)
{
    char say[TRIAL_HUD_TEXT];
    // L: a watch taken over is judged on nothing: Ready again - or, Keep
    // Going, play on
    if (stc_trial_taken) {
        if (Trials_KeepOn()) {
            Trials_KeepStart();
            Trials_HUDBuild();
            return;
        }
        Trials_Again();
        return;
    }
    if (Trials_Judged()) {
        if (stc_trial_goal.goal == TRIAL_GOAL_ESCAPE) {
            // the real punish's end and a little after: alive, so how much it cost
            Trials_EscapeVerdict(hmn_data, false);
            return;
        }
        switch (stc_trial_goal.goal) {
        case TRIAL_GOAL_HITS:
            sprintf(say, "MISS - %d of %d hits", stc_trial_hits, stc_trial_goal.n);
            break;
        case TRIAL_GOAL_KILL:
            sprintf(say, stc_trial_goal.flags & TRIAL_GOAL_PUNISH ? "MISS - they got out"
                                                                 : "MISS - they lived");
            break;
        default:
            sprintf(say, stc_trial_di ? "MISS - DI was in" : "MISS - no hit to DI");
        }
        Trials_Result(false, say);
        return;
    }
    if (stc_trial_target_n > 0) {
        sprintf(say, stc_trial_steps_n > 0 ? "MISS - %d of %d steps" : "MISS - %d of %d hits",
                stc_trial_progress, stc_trial_target_n);
        Trials_Result(false, say);
        return;
    }
    // nothing to judge: Ready again - or, Keep Going, play on (M: a lead-in
    // played again from its start, Trials_Again)
    if (Trials_KeepOn() && stc_trial_attempting) {
        Trials_KeepStart();
        Trials_HUDBuild();
        return;
    }
    Trials_Again();
}

// one side's hits this frame against the real game's (`real`, frames from the
// savestate, 0xFFFF none): a hit now not near any of them, or one of them
// passed with no hit near it, is the attempt going its own way
static int Trials_Off(const u16 *real, u8 *met, int t, int hit, int slack)
{
    int off = false, matched = !hit;
    for (int i = 0; i < 8; i++) {
        if (real[i] == 0xFFFF)
            continue;
        int d = t - (int)real[i];
        if (hit && !(*met & (1 << i)) && d >= -TRIAL_HIT_SLACK && d <= TRIAL_HIT_SLACK) {
            *met |= 1 << i;
            matched = true;
        }
        if (!(*met & (1 << i)) && d > slack)
            off = true;
    }
    return off || !matched;
}

// H: how far the CPU's recording is played from the attempt's frame (Record_Update)
int Trials_CPUShift(void)
{
    if (stc_trial_mode != TRIAL_TRY || !stc_trial_attempting || stc_trial_departed
            || stc_trial_watching != TRIAL_WATCH_NONE)
        return 0;
    return stc_trial_cpu_shift;
}

// H: a hit of yours on the CPU near one of the real game's it has not had
// yet (more than 3 frames off, up to TRIAL_RETIME either way, the nearest):
// the recording re-timed to it. Returns the attempt's frame on the CPU's
// recording.
static int Trials_Retime(int t, int cpu_hit)
{
    int tc = t - stc_trial_cpu_shift;
    if (!cpu_hit)
        return tc;
    int best = -1, bd = TRIAL_RETIME + 1;
    for (int i = 0; i < 8; i++) {
        if (stc_trial_goal.cpu_hits[i] == 0xFFFF || (stc_trial_cpu_met & (1 << i)))
            continue;
        int d = tc - (int)stc_trial_goal.cpu_hits[i];
        int ad = d < 0 ? -d : d;
        if (ad < bd) {
            bd = ad;
            best = i;
        }
    }
    // (within 3 frames it is the real game's own timing, as D has always
    // taken it: no shift, so a replay of the real game stays the real game)
    if (best >= 0 && bd > TRIAL_HIT_SLACK) {
        stc_trial_cpu_shift += tc - (int)stc_trial_goal.cpu_hits[best];
        tc = stc_trial_goal.cpu_hits[best];
    }
    return tc;
}

// the attempt against the real game's timeline, every frame: once it departs,
// the CPU is the Lab's
static int Trials_BeingHit(GOBJ *g, FighterData *d)
{
    int s = d->state_id;
    return IsHitlagVictim(g) || Trials_Stunned(s) || (ASID_THROWNF <= s && s <= ASID_THROWNLWWOMEN);
}

// I: a hit this frame of the lead-in (or its opening's window) against the
// real game's: marks the one it is (3 frames either side); true when it is
// none of them
static int Trials_LeadHit(const u16 *real, u8 *met, int t, int hit)
{
    if (!hit)
        return false;
    for (int i = 0; i < 8; i++) {
        if (real[i] == 0xFFFF || (*met & (1 << i)))
            continue;
        int d = t - (int)real[i];
        if (d >= -TRIAL_HIT_SLACK && d <= TRIAL_HIT_SLACK) {
            *met |= 1 << i;
            return false;
        }
    }
    return true;
}

// I: one of the real game's hits up to the handover (the opening hit on its
// frame too) that has not come 3 frames after it
static int Trials_LeadMissed(const u16 *real, u8 met, int t, int lead)
{
    for (int i = 0; i < 8; i++)
        if (real[i] != 0xFFFF && (int)real[i] <= lead && !(met & (1 << i))
                && t - (int)real[i] > TRIAL_HIT_SLACK)
            return true;
    return false;
}

static void Trials_Departure(GOBJ *hmn, FighterData *hmn_data, GOBJ *cpu, FighterData *cpu_data)
{
    // (each frame's percents, whatever happens below: the next frame's rise is
    // from these; a rise counts only from the frame just before, so a
    // savestate's load - the percents jumping from the Lab's own match to the
    // moment's - is never a hit)
    int t = Record_GetCurrFrame();
    float hp = hmn_data->dmg.percent, cp = cpu_data->dmg.percent;
    int next = stc_trial_pct_t >= 0 && t == stc_trial_pct_t + 1;
    int hmn_hit = next && stc_trial_hmn_pct >= 0 && hp > stc_trial_hmn_pct + TRIAL_HIT_RISE
        && Trials_BeingHit(hmn, hmn_data);
    int cpu_hit = next && stc_trial_cpu_pct >= 0 && cp > stc_trial_cpu_pct + TRIAL_HIT_RISE
        && Trials_BeingHit(cpu, cpu_data);
    stc_trial_hmn_pct = hp;
    stc_trial_cpu_pct = cp;
    stc_trial_pct_t = t;
    if (!stc_trial_has_goal || !(stc_trial_goal.flags & TRIAL_GOAL_TIMELINE))
        return;
    // L: a watch of your game marks the real game's hits it plays (3 frames
    // either side), which are had if you take it over
    if (stc_trial_watching == TRIAL_WATCH_REAL) {
        Trials_LeadHit(stc_trial_goal.cpu_hits, &stc_trial_lead_cpu_met, t, cpu_hit);
        Trials_LeadHit(stc_trial_goal.hmn_hits, &stc_trial_lead_hmn_met, t, hmn_hit);
        return;
    }
    if (!stc_trial_attempting || stc_trial_watching != TRIAL_WATCH_NONE)
        return;
    // I: the lead-in, every slot - your real game until the handover, then
    // the window its opening hit may come in (L: none in a watch taken over,
    // which is judged on nothing)
    int lead = Trials_Lead();
    if (lead > 0 && t <= lead + TRIAL_HIT_SLACK + 1 && !stc_trial_taken && Trials_FreeLead()) {
        // M: free play's lead-in is never a result: its hits are only had
        Trials_LeadHit(stc_trial_goal.cpu_hits, &stc_trial_lead_cpu_met, t, cpu_hit);
        Trials_LeadHit(stc_trial_goal.hmn_hits, &stc_trial_lead_hmn_met, t, hmn_hit);
    } else if (lead > 0 && t <= lead + TRIAL_HIT_SLACK + 1 && !stc_trial_taken) {
        int extra = Trials_LeadHit(stc_trial_goal.cpu_hits, &stc_trial_lead_cpu_met, t, cpu_hit)
            | Trials_LeadHit(stc_trial_goal.hmn_hits, &stc_trial_lead_hmn_met, t, hmn_hit);
        if (extra && t < lead) {
            Trials_Void(TRIAL_VOID_EXTRA);
            return;
        }
        if (Trials_LeadMissed(stc_trial_goal.cpu_hits, stc_trial_lead_cpu_met, t, lead)
                || Trials_LeadMissed(stc_trial_goal.hmn_hits, stc_trial_lead_hmn_met, t, lead)) {
            Trials_Void(TRIAL_VOID_TEXT);
            return;
        }
    }
    // D and H against the real game's timeline: only after the handover (the
    // lead-in is the real game, played as it was), and only while the CPU
    // plays slot 1, the real game's recording - with one of Phillip's options
    // (slots 2-6) the CPU's hits are that run's, and the first difference
    // from the real game made it "depart" and become the Lab's CPU, cutting
    // the option short
    if (stc_trial_departed || !stc_trial_handed || Record_GetSlot(1) != 0) {
        if (!stc_trial_handed) {
            // (the hits the lead-in had are the real game's: met)
            stc_trial_cpu_met = stc_trial_lead_cpu_met;
            stc_trial_hmn_met = stc_trial_lead_hmn_met;
        }
        return;
    }
    // (a real hit on the CPU is missed only TRIAL_RETIME frames after it: a
    // hit of yours that late is still that one, re-timed)
    int tc = Trials_Retime(t, cpu_hit);
    int off = Trials_Off(stc_trial_goal.cpu_hits, &stc_trial_cpu_met, tc, cpu_hit, TRIAL_RETIME);
    off |= Trials_Off(stc_trial_goal.hmn_hits, &stc_trial_hmn_met, tc, hmn_hit, TRIAL_HIT_SLACK);
    if (off) {
        stc_trial_departed = true;
        stc_playback_cancelled_cpu = true;      // Record's path: the Lab's CPU from here
    }
}

// the frame the attempt is judged up to: zekku's, or the recording's end
static int Trials_EndFrame(void)
{
    if (stc_trial_has_goal && stc_trial_goal.end > 0)
        return stc_trial_goal.end;
    RecInputData *in = rec_data.cpu_inputs[Record_GetSlot(1)];
    return in->num > 0 ? in->num : 300;
}

void Trials_OnMemcardLoad(int slot, int file_no)
{
    stc_trial_slot = slot;
    stc_trial_file = file_no;
    stc_trials_cur = -1;
    for (int i = 0; i < stc_trials_n; i++)
        if (stc_trials[i].file_no == file_no)
            stc_trials_cur = i;
}

// One id per move a player would name: every angle of a tilt or smash is the
// same move, a special is its own state (they differ per character).
static int Trials_MoveClass(int state)
{
    if (ASID_ATTACK11 <= state && state <= ASID_ATTACK13) return ASID_ATTACK11;
    if (ASID_ATTACK100START <= state && state <= ASID_ATTACK100END) return ASID_ATTACK100START;
    if (ASID_ATTACKS3HI <= state && state <= ASID_ATTACKS3LW) return ASID_ATTACKS3S;
    if (ASID_ATTACKS4HI <= state && state <= ASID_ATTACKS4LW) return ASID_ATTACKS4S;
    // a grab is one move from the reach to the hold (a grab lands as it pulls in)
    if (state == ASID_CATCHDASH || state == ASID_CATCHPULL || state == ASID_CATCHDASHPULL
            || state == ASID_CATCHWAIT)
        return ASID_CATCH;
    if (state == ASID_CLIFFATTACKSLOW) return ASID_CLIFFATTACKQUICK;
    if (state == ASID_DOWNATTACKD) return ASID_DOWNATTACKU;
    return state;
}

static const char *Trials_MoveName(int move)
{
    switch (move)
    {
    case ASID_ATTACK11: return "jab";
    case ASID_ATTACK100START: return "rapid jab";
    case ASID_ATTACKDASH: return "dash attack";
    case ASID_ATTACKS3S: return "ftilt";
    case ASID_ATTACKHI3: return "utilt";
    case ASID_ATTACKLW3: return "dtilt";
    case ASID_ATTACKS4S: return "fsmash";
    case ASID_ATTACKHI4: return "usmash";
    case ASID_ATTACKLW4: return "dsmash";
    case ASID_ATTACKAIRN: return "nair";
    case ASID_ATTACKAIRF: return "fair";
    case ASID_ATTACKAIRB: return "bair";
    case ASID_ATTACKAIRHI: return "uair";
    case ASID_ATTACKAIRLW: return "dair";
    case ASID_CATCH: return "grab";
    case ASID_CATCHATTACK: return "pummel";
    case ASID_THROWF: return "fthrow";
    case ASID_THROWB: return "bthrow";
    case ASID_THROWHI: return "uthrow";
    case ASID_THROWLW: return "dthrow";
    case ASID_CLIFFATTACKQUICK: return "ledge attack";
    case ASID_DOWNATTACKU: return "getup attack";
    }
    return move >= 341 ? "special" : "hit";
}

// The checklist on screen, for as long as the trial is up: the moves to land
// in order, ticked off as they go in. A 2D fighter's trial list, near enough.
// (It used to be one OSD message, which faded a few seconds in and left
// nothing to follow - and with nothing on screen a one-move trial looked like
// it was passing by itself.)
// text into a buffer of `size`, cut to fit (the game has no snprintf)
static void Trials_Copy(char *dst, const char *src, int size)
{
    int k = 0;
    for (; k < size - 1 && src[k]; k++)
        dst[k] = src[k];
    dst[k] = 0;
}

// the goal in words, for the Ready screen and the panel ("" when there is none to say)
static void Trials_GoalText(char *out, int size)
{
    out[0] = 0;
    if (stc_trial_punish != NULL && stc_trial_punish[0]) {
        Trials_Copy(out, "Punish it - ", size);
        int k = strlen(out);
        Trials_Copy(out + k, stc_trial_punish, size - k);
        return;
    }
    if (!stc_trial_has_goal)
        return;
    switch (stc_trial_goal.goal) {
    case TRIAL_GOAL_HITS: sprintf(out, "Keep it going - %d hits", stc_trial_goal.n); break;
    case TRIAL_GOAL_KILL: sprintf(out, "Take the stock"); break;
    case TRIAL_GOAL_DI: sprintf(out, "DI it away"); break;
    case TRIAL_GOAL_ESCAPE:
        if (stc_trial_goal.flags & TRIAL_GOAL_LOST)
            sprintf(out, "Survive");
        else
            sprintf(out, "Take under %d%%", stc_trial_goal.n);
        break;
    }
}

// G: what Phillip did most, as a hint (never the goal): the DI zekku sends
static const char *Trials_DIWord(int di)
{
    if (di < 0)
        return NULL;
    static const char *dirs[8] = {"right", "up-right", "up", "up-left", "left", "down-left",
                                  "down", "down-right"};
    return dirs[((di + 22) % 360) / 45];
}

// K: a row of the panel saying whether attempts count - "Practice: not
// counted", or "Scored:" and the Greats of the clears it takes (E: once their
// real game is cleared, Phillip's options'). Returns 1.
static int Trials_ScoreRow(TrialPanelRow *r, int scored)
{
    int need = Trials_Clears();
    if (!scored) {
        sprintf(r->label, "Practice:");
        sprintf(r->info, "not counted");
        return 1;
    }
    sprintf(r->label, "Scored:");
    if (Trials_Tier2()) {
        int g2 = *Trials_Greats2();
        if (g2 >= need)
            sprintf(r->info, "Phillip's options cleared");
        else
            sprintf(r->info, "Phillip's options, Great %d / %d", g2 & 0xFF, need & 0xFF);
    } else {
        int g = *Trials_Greats();
        if (g >= need)
            sprintf(r->info, "Cleared - Great %d / %d", need & 0xFF, need & 0xFF);
        else
            sprintf(r->info, "Great %d / %d", g & 0xFF, need & 0xFF);
    }
    return 1;
}

// The Ready screen's lines, as rows of the panel (label, info), in
// stc_trial_panel - drawn as one card in the middle (Trials_HUD_GX) and read
// back out of RAM by the end-to-end tests. Returns how many.
static int Trials_ReadyRows(void)
{
    int n = 0;
    TrialPanelRow *r = stc_trial_panel;
    if (stc_trials_cur >= 0 && stc_trials_n > 0)
        sprintf(r[n].label, "Moment %d/%d", stc_trials_cur + 1, stc_trials_n);
    else
        sprintf(r[n].label, "Moment");
    Trials_Copy(r[n].info, stc_trial_has_goal ? stc_trial_goal.kind : "", TRIAL_HUD_TEXT);
    n++;
    char goal[64];
    Trials_GoalText(goal, sizeof(goal));
    if (goal[0]) {
        sprintf(r[n].label, "Goal:");
        Trials_Copy(r[n].info, goal, TRIAL_HUD_TEXT);
        n++;
    } else if (stc_trial_has_goal && stc_trial_goal.goal == TRIAL_GOAL_FREE) {
        sprintf(r[n].label, "Free play - no goal");
        r[n].info[0] = 0;
        n++;
    }
    // G: Phillip's DI as a hint, labeled as his (the goal is the outcome)
    if (stc_trial_has_goal && stc_trial_goal.goal == TRIAL_GOAL_ESCAPE
            && Trials_DIWord(stc_trial_goal.di) != NULL) {
        sprintf(r[n].label, "Phillip:");
        sprintf(r[n].info, "DI %s", Trials_DIWord(stc_trial_goal.di));
        n++;
    }
    // K: whether the next attempt counts, and the Greats so far when it does
    if (stc_trial_target_n > 0)
        n += Trials_ScoreRow(&r[n], Trials_ScoredOn());
    sprintf(r[n].label, "Move to start");
    r[n].info[0] = 0;
    n++;
    sprintf(r[n].label, "D-Down:");
    sprintf(r[n].info, "Watch your game");
    n++;
    if (Trials_HasLine()) {
        sprintf(r[n].label, "D-Up:");
        sprintf(r[n].info, "Watch Phillip");
        n++;
    }
    // (D-Left/Right are the Lab's Load / Save State; the other moments of a
    // set are in the menu: Start opens it)
    if (stc_trials_n > 1) {
        sprintf(r[n].label, "Start:");
        sprintf(r[n].info, "Other Moments");
        n++;
    }
    return n;
}

// K: an attempt's panel says whether it counts: Try It with something to judge
static int Trials_ScoreShown(void)
{
    return stc_trial_mode == TRIAL_TRY && !stc_trial_learning && stc_trial_target_n > 0
        && stc_trial_watching == TRIAL_WATCH_NONE;
}
// K: the attempt under way's (until its result), else the next one's
static int Trials_ScoredNow(void)
{
    return stc_trial_attempting && stc_trial_result == TRIAL_RESULT_NONE ? stc_trial_scored
                                                                         : Trials_ScoredOn();
}

// J: the rows saying what to press while playing on after a result (0: none)
// (L: and while Watch your game plays, how to take it over)
static int Trials_KeptRowsN(void)
{
    if (stc_trial_watching == TRIAL_WATCH_REAL && !stc_trial_ready)
        return 1;
    return !Trials_Kept() || stc_trial_ready ? 0 : 1;
}

static void Trials_HUDBuild(void)
{
    int n = 0;
    if (stc_trial_mode == TRIAL_TRY && stc_trial_ready) {
        n = Trials_ReadyRows();
        goto rows_done;
    }
    char *label = stc_trial_panel[n].label, *info = stc_trial_panel[n].info;
    if (stc_trials_cur >= 0 && stc_trials_n > 0)
        sprintf(label, "Moment %d/%d", stc_trials_cur + 1, stc_trials_n);
    else
        sprintf(label, "Moment");
    // L: a watch of your game taken over
    if (stc_trial_taken) {
        sprintf(info, "Free Play");
        n++;
        goto rows_done;
    }
    if (stc_trial_result != TRIAL_RESULT_NONE)
        Trials_Copy(info, stc_trial_result_text, TRIAL_HUD_TEXT);
    else if (stc_trial_watching == TRIAL_WATCH_REAL)
        sprintf(info, "Your Game");
    else if (stc_trial_watching == TRIAL_WATCH_PHILLIP)
        sprintf(info, "Phillip's Game");
    else if (stc_trial_cleared)
        sprintf(info, "CLEAR!");
    else if (stc_trial_learning || stc_trial_target_n < 0 || stc_trial_mode == TRIAL_DEMO)
        sprintf(info, "watch the demo");    // (Watch Demo judges nothing: never "0 of 2")
    else if (stc_trial_target_n == 0)
        sprintf(info, stc_trial_steps_n > 0 ? "watch the demo" : "no hits to copy");
    else
        sprintf(info, stc_trial_steps_n > 0 ? "%d of %d done" : "%d of %d landed",
                stc_trial_progress, stc_trial_target_n);
    // a B goal: where it stands, and the goal under it
    if (stc_trial_has_goal && stc_trial_watching == TRIAL_WATCH_NONE && stc_trial_mode == TRIAL_TRY
            && (Trials_Judged() || stc_trial_goal.goal == TRIAL_GOAL_FREE)) {
        if (stc_trial_result != TRIAL_RESULT_NONE)
            ;                                   // (the result, said above)
        else switch (stc_trial_goal.goal) {
        case TRIAL_GOAL_HITS: sprintf(info, "%d of %d hits", stc_trial_hits, stc_trial_goal.n); break;
        case TRIAL_GOAL_KILL: sprintf(info, "Take the stock"); break;
        case TRIAL_GOAL_DI: sprintf(info, "DI it away"); break;
        case TRIAL_GOAL_ESCAPE: sprintf(info, stc_trial_handed ? "Get out" : "Here it comes"); break;
        default: sprintf(info, "Free play"); break;
        }
        n++;
        char goal[64];
        Trials_GoalText(goal, sizeof(goal));
        if (goal[0]) {
            sprintf(stc_trial_panel[n].label, "Goal:");
            Trials_Copy(stc_trial_panel[n].info, goal, TRIAL_HUD_TEXT);
            n++;
        }
        if (Trials_ScoreShown())
            n += Trials_ScoreRow(&stc_trial_panel[n], Trials_ScoredNow());
        goto rows_done;
    }
    n++;

    // the punish Melee Lab sent it with, in a line
    if (stc_trial_punish != NULL && stc_trial_punish[0]) {
        sprintf(stc_trial_panel[n].label, "Punish");
        int k = 0;
        for (; k < TRIAL_HUD_TEXT - 1 && stc_trial_punish[k]; k++)
            stc_trial_panel[n].info[k] = stc_trial_punish[k];
        stc_trial_panel[n].info[k] = 0;
        n++;
    }
    // K: whether this attempt counts (one of the window's rows)
    if (Trials_ScoreShown())
        n += Trials_ScoreRow(&stc_trial_panel[n], Trials_ScoredNow());
    int top = n;
    int rows = TRIAL_HUD_ROWS - (top - 1);      // the punish's line takes one of them
    rows -= Trials_KeptRowsN();                 // (J: and what to press while playing on)
    int demo = stc_trial_learning || stc_trial_target_n < 0 || stc_trial_mode == TRIAL_DEMO
        || stc_trial_watching != TRIAL_WATCH_NONE;

    // Melee Lab's steps: each one, ticked as the demo does it or as you do
    if (stc_trial_steps_n > 0) {
        int at = demo ? stc_trial_demo_pos : stc_trial_step_pos;
        int first = 0;
        if (stc_trial_steps_n > rows) {
            first = at - rows / 2;
            if (first > stc_trial_steps_n - rows) first = stc_trial_steps_n - rows;
            if (first < 0) first = 0;
        }
        int next = at;
        while (next < stc_trial_steps_n && stc_trial_steps[next].check == TRIAL_CHECK_WATCH)
            next++;
        for (int i = first; i < stc_trial_steps_n && n < top + rows; i++, n++) {
            TrialStep *s = &stc_trial_steps[i];
            sprintf(stc_trial_panel[n].label, "%d. %s", i + 1, s->label);
            const char *say = " ";
            if (s->check == TRIAL_CHECK_WATCH)
                say = "(watch the demo)";
            else if (i < at)
                say = demo ? "in the demo" : "done";
            else if (i == next && !demo)
                say = "<- next";
            sprintf(stc_trial_panel[n].info, "%s", say);
        }
        goto rows_done;
    }

    // the moves: a window around the one to land next, so a long trial still fits
    int total = demo ? stc_trial_seq_n : stc_trial_target_n;
    const u16 *moves = demo ? stc_trial_seq : stc_trial_target;
    int first = 0;
    if (total > rows) {
        first = stc_trial_progress - rows / 2;
        if (first > total - rows) first = total - rows;
        if (first < 0) first = 0;
    }
    for (int i = first; i < total && n < top + rows; i++, n++) {
        sprintf(stc_trial_panel[n].label, "%d. %s", i + 1, Trials_MoveName(moves[i]));
        if (demo)
            sprintf(stc_trial_panel[n].info, "in the demo");
        else if (i < stc_trial_progress)
            sprintf(stc_trial_panel[n].info, "done");
        else if (i == stc_trial_progress)
            sprintf(stc_trial_panel[n].info, "<- next");
        else
            sprintf(stc_trial_panel[n].info, " ");
    }
    // nothing to list yet (L: a watch says nothing in its place: its rows are
    // Moment, Your Game and what takes it over)
    if (n == top && stc_trial_watching == TRIAL_WATCH_NONE) {
        sprintf(stc_trial_panel[n].label, "  ");
        sprintf(stc_trial_panel[n].info, stc_trial_target_n == 0 ? "free play: nothing counted" : "...");
        n++;
    }
rows_done:
    // J: playing on after the result: what to press, under it
    if (Trials_KeptRowsN() > 0 && n + Trials_KeptRowsN() <= TRIAL_HUD_ROWS + 2) {
        int watch = stc_trial_watching == TRIAL_WATCH_REAL;     // (L)
        sprintf(stc_trial_panel[n].label, watch ? "Any Input:" : "D-Down:");
        sprintf(stc_trial_panel[n].info, watch ? "Take Over" : "Reset");
        n++;
    }
    for (int i = 0; i < n; i++) {
        stc_trial_hud_labelp[i] = stc_trial_panel[i].label;
        stc_trial_hud_infop[i] = stc_trial_panel[i].info;
    }
    for (int i = n; i < TRIAL_HUD_ROWS + 2; i++)
        stc_trial_panel[i].label[0] = stc_trial_panel[i].info[0] = 0;   // rows not on the panel
    stc_trial_hud_rows = n;
}

// The Ready screen: one card in the middle of the screen, a line a row
// ("Moment 2/5 - Missed Edgeguard", "Goal: Take the stock", "Move to start",
// "D-Down: Watch your game"...), the first line larger.
#define TRIAL_CARD_LINE 3.4f
#define TRIAL_CARD_W 34.f
// The card's and the result's text are texts of their own on the HUD's
// canvas: the HUD's shared ones fit their text into a fixed width
// (use_aspect), which squeezed every line longer than a word or two.
#define TRIAL_CARD_TEXTS (TRIAL_HUD_ROWS + 3)
#define TRIAL_RESULT_TEXT (TRIAL_CARD_TEXTS - 1)
static Text *stc_trial_card[TRIAL_CARD_TEXTS];
static int stc_trial_card_used = 0;     // drawn this frame (the rest hidden)

static void Trials_CardText(int i, const char *s, Rect *at, float size)
{
    HUDCamData *hud = event_vars->hudcam_gobj->userdata;
    Text *t = stc_trial_card[i];
    if (t == NULL) {
        t = Text_CreateText(2, hud->canvas);
        t->kerning = 1;
        t->align = 1;
        t->use_aspect = 0;
        t->viewport_scale.X = 0.1f;
        t->viewport_scale.Y = 0.1f;
        Text_AddSubtext(t, 0, 0, "");       // its shadow
        Text_AddSubtext(t, 0, 0, "");
        stc_trial_card[i] = t;
    }
    GXColor black = { 0, 0, 0, 255 }, white = { 255, 255, 255, 255 };
    Text_SetColor(t, 0, &black);
    Text_SetColor(t, 1, &white);
    float x = at->x * 10.f + at->w * 5.f;
    float y = at->y * -10.f + at->h * -5.f - 25.f;
    Text_SetText(t, 0, s);
    Text_SetText(t, 1, s);
    Text_SetScale(t, 0, size, size);
    Text_SetScale(t, 1, size, size);
    Text_SetPosition(t, 0, x + 1.5f, y + 1.5f);
    Text_SetPosition(t, 1, x, y);
    t->hidden = hud->hide;
}

// the texts not drawn this frame hidden; `gone`: all of them freed
static void Trials_CardRest(int from, int gone)
{
    for (int i = from; i < TRIAL_CARD_TEXTS; i++) {
        if (stc_trial_card[i] == NULL)
            continue;
        if (gone) {
            Text_Destroy(stc_trial_card[i]);
            stc_trial_card[i] = NULL;
        } else {
            stc_trial_card[i]->hidden = true;
        }
    }
}

static void Trials_DrawCard(void)
{
    static char line[TRIAL_HUD_ROWS + 2][2 * TRIAL_HUD_TEXT + 4];
    int n = stc_trial_hud_rows;
    for (int i = 0; i < n; i++) {
        TrialPanelRow *r = &stc_trial_panel[i];
        Trials_Copy(line[i], r->label, sizeof(line[i]));
        if (r->info[0]) {
            int k = strlen(line[i]);
            // "Goal: ...", "D-Down: ..." after a colon; "Moment 2/5 - Punish" else
            Trials_Copy(line[i] + k, k > 0 && line[i][k - 1] == ':' ? " " : " - ",
                        sizeof(line[i]) - k);
            k = strlen(line[i]);
            Trials_Copy(line[i] + k, r->info, sizeof(line[i]) - k);
        }
    }
    float top = 11.f;
    float h = TRIAL_CARD_LINE * n + 2.f;
    Rect bg = { -TRIAL_CARD_W / 2, top - h, TRIAL_CARD_W, h };
    GXColor dark = { 0, 0, 0, 170 };
    event_vars->HUD_DrawRects(&bg, &dark, 1);
    for (int i = 0; i < n && i < TRIAL_RESULT_TEXT; i++) {
        Rect at = { -TRIAL_CARD_W / 2, top - 1.f - TRIAL_CARD_LINE * (i + 1), TRIAL_CARD_W,
                    TRIAL_CARD_LINE };
        Trials_CardText(i, line[i], &at, i == 0 ? 0.62f : 0.52f);
    }
    stc_trial_card_used = n < TRIAL_RESULT_TEXT ? n : TRIAL_RESULT_TEXT;
}

static void Trials_HUD_GX(GOBJ *gobj, int pass)
{
    if (pass != 2 || stc_trial_mode == TRIAL_OFF || stc_trial_hud_rows <= 0) {
        if (pass == 2)
            Trials_CardRest(0, false);
        return;
    }
    if (stc_trial_mode == TRIAL_TRY && stc_trial_ready) {
        Trials_DrawCard();
        Trials_CardRest(stc_trial_card_used, false);
        if (stc_trial_card[TRIAL_RESULT_TEXT] != NULL)
            stc_trial_card[TRIAL_RESULT_TEXT]->hidden = true;
        return;
    }
    Trials_CardRest(0, false);
    event_vars->HUD_DrawInfoPanel(stc_trial_hud_labelp, stc_trial_hud_infop,
                                  stc_trial_hud_rows);
    // M: free play's lead-in, a bar over the stage counting down to the hand-over
    if (stc_trial_mode == TRIAL_TRY && stc_trial_attempting && !stc_trial_handed && Trials_FreeLead()) {
        float left = Lead_BarLeft(Trials_Lead(), Record_GetCurrFrame());
        if (left > 0.f) {
            Rect bar[2] = { { -TRIAL_CARD_W / 2, 12.f, TRIAL_CARD_W, 0.8f },
                            { -TRIAL_CARD_W / 2, 12.f, TRIAL_CARD_W * left, 0.8f } };
            GXColor color[2] = { { 0, 0, 0, 150 }, { 235, 235, 235, 220 } };
            event_vars->HUD_DrawRects(bar, color, 2);
        }
    }
    // the result, big in the middle (J: playing on, for its half second only)
    if (stc_trial_result != TRIAL_RESULT_NONE
            && !(stc_trial_keep && stc_trial_result_timer >= TRIAL_RESULT_WAIT)) {
        // (clear of the panel on the right: x 17 on)
        Rect bg = { -19.f, 1.5f, 35.f, 7.f };
        GXColor dark = stc_trial_result == TRIAL_RESULT_GREAT
            ? (GXColor){ 10, 60, 20, 190 } : (GXColor){ 70, 10, 10, 190 };
        event_vars->HUD_DrawRects(&bg, &dark, 1);
        Rect at = { -19.f, 2.5f, 35.f, 5.f };
        Trials_CardText(TRIAL_RESULT_TEXT, stc_trial_result_text, &at, 0.72f);
    }
}

static void Trials_HUDShow(int on)
{
    if (on && stc_trial_hud == NULL) {
        stc_trial_hud = GObj_Create(0, 0, 0);
        GObj_AddGXLink(stc_trial_hud, Trials_HUD_GX, GXLINK_HUD, 80);
    } else if (!on && stc_trial_hud != NULL) {
        GObj_Destroy(stc_trial_hud);
        stc_trial_hud = NULL;
        stc_trial_hud_rows = 0;
        Trials_CardRest(0, true);
    }
}

// the export header of a file on the card (the same read as the import screen's)
static ExportHeader *Trials_ReadHeader(int slot, char *file_name, void *buffer)
{
    CARDFileInfo info;
    if (CARDOpen(slot, file_name, &info) != CARD_RESULT_READY)
        return NULL;
    if (CARDRead(&info, buffer, CARD_READ_SIZE, 0x1E00) != CARD_RESULT_READY) {
        CARDClose(&info);
        return NULL;
    }
    Memcard_Deobfuscate(buffer, CARD_READ_SIZE);
    CARDClose(&info);
    return buffer + 0x90;
}

static int Trials_NameCmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (u8)*a - (u8)*b;
}

// every "ML ..." recording on the card, sorted by name
static void Trials_Scan(void)
{
    stc_trials_n = 0;
    int slot = stc_trial_slot;
    s32 mem_size, sector_size;
    if (CARDProbeEx(slot, &mem_size, &sector_size) != CARD_RESULT_READY)
        return;
    stc_memcard_work->is_done = 0;
    if (CARDMountAsync(slot, stc_memcard_work->work_area, 0, Memcard_RemovedCallback) != CARD_RESULT_READY)
        return;
    Memcard_Wait();
    stc_memcard_work->is_done = 0;
    if (CARDCheckAsync(slot, Memcard_RemovedCallback) == CARD_RESULT_READY) {
        Memcard_Wait();
        void *buffer = calloc(CARD_READ_SIZE);
        for (int i = 0; i < CARD_MAX_FILE && stc_trials_n < TRIAL_SET_MAX; i++) {
            CARDStat stat;
            if (CARDGetStatus(slot, i, &stat) != CARD_RESULT_READY)
                continue;
            if (strncmp(os_info->company, (char *)stat.company, sizeof(os_info->company)) != 0
                    || strncmp(os_info->gameName, (char *)stat.gameName, sizeof(os_info->gameName)) != 0
                    || strncmp("TMREC", stat.fileName, 5) != 0)
                continue;
            ExportHeader *header = Trials_ReadHeader(slot, stat.fileName, buffer);
            if (header == NULL || strncmp(header->metadata.filename, "ML ", 3) != 0)
                continue;
            TrialEntry *t = &stc_trials[stc_trials_n++];
            t->file_no = i;
            t->hmn = header->metadata.hmn;
            t->cpu = header->metadata.cpu;
            t->stage = header->metadata.stage_external;
            memcpy(t->name, header->metadata.filename, sizeof(t->name));
            t->name[sizeof(t->name) - 1] = 0;
        }
        HSD_Free(buffer);
    }
    CARDUnmount(slot);
    stc_memcard_work->is_done = 0;

    // sort by name (insertion sort, a few dozen at most)
    for (int a = 1; a < stc_trials_n; a++) {
        TrialEntry t = stc_trials[a];
        int b = a - 1;
        while (b >= 0 && Trials_NameCmp(stc_trials[b].name, t.name) > 0) {
            stc_trials[b + 1] = stc_trials[b];
            b--;
        }
        stc_trials[b + 1] = t;
    }
    Trials_OnMemcardLoad(stc_trial_slot, stc_trial_file);
}

// set the recordings up for the current mode and start the moment
static void Trials_Begin(void)
{
    // the punish Melee Lab sent with this Trial, if it sent one
    const char *punish = NULL;
    const void *steps = NULL;
    int n = event_vars->Practice_Punish(stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : NULL,
                                        &punish, &steps);
    stc_trial_punish = n >= 0 ? punish : NULL;
    stc_trial_steps_n = n > TRIAL_STEPS ? TRIAL_STEPS : (n > 0 ? n : 0);
    if (stc_trial_steps_n > 0)
        memcpy(stc_trial_steps, steps, stc_trial_steps_n * sizeof(TrialStep));

    // the chance of each CPU slot zekku sent with this Trial, if it sent them:
    // Try It's attempts use them once the demo has played
    stc_trial_weighted = stc_trial_mode == TRIAL_TRY && event_vars->Practice_SlotChances(
        stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : NULL, stc_trial_chance);
    Trials_EvenChances();

    // what zekku says the Trial is (version 6), if it says
    // (its row in the request's table, from 1: what each attempt's run record
    // says it was, so a set's records tell their Trials apart)
    stc_trial_goal_row = event_vars->Practice_TrialGoal == NULL ? 0 : event_vars->Practice_TrialGoal(
        stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : NULL, &stc_trial_goal);
    stc_trial_has_goal = stc_trial_goal_row > 0;
    if (!stc_trial_has_goal)
        memset(&stc_trial_goal, 0, sizeof(stc_trial_goal));
    (void)stc_trial_lead_mark;          // M: (kept in the build)

    stc_trial_target_n = -1;
    // the checklist known before any demo: zekku's steps (a missed reversal's
    // punish) or a goal of version 6. Only a version 5 Trial learns it from
    // the demo's loop.
    if (stc_trial_steps_n > 0) {
        int need = 0;
        for (int i = 0; i < stc_trial_steps_n; i++)
            need += stc_trial_steps[i].check != TRIAL_CHECK_WATCH;
        stc_trial_target_n = need;
    } else if (stc_trial_has_goal && stc_trial_goal.goal != TRIAL_GOAL_DEMO) {
        stc_trial_target_n = Trials_Judged() ? 1 : 0;   // (one goal; free play none)
    }
    stc_trial_learning = stc_trial_mode == TRIAL_TRY && stc_trial_target_n < 0;
    Trials_WatchEnd();
    int hmn_playback = stc_trial_mode == TRIAL_DEMO || stc_trial_learning;
    LabOptions_Record[OPTREC_HMNMODE].val = hmn_playback ? RECMODE_HMN_PLAYBACK : RECMODE_HMN_OFF;
    LabOptions_Record[OPTREC_CPUMODE].val = RECMODE_CPU_PLAYBACK;
    LabOptions_Record[OPTREC_HMNSLOT].val = 1;
    LabOptions_Record[OPTREC_CPUSLOT].val = 1;
    stc_trial_cpu_slot_val = 1;
    stc_trial_attempting = false;
    // straight to Ready: the slot chances are the attempts' from the start
    stc_trial_ready = stc_trial_mode == TRIAL_TRY && !stc_trial_learning;
    if (stc_trial_ready && Trials_Weighted())
        Trials_UseChances();
    Record_ChangeMode_Common();
    // loop the moment: restore once the recording(s) playing run out
    LabOptions_Record[OPTREC_LOOP].val = 0;
    LabOptions_Record[OPTREC_AUTORESTORE].val = AUTORESTORE_PLAYBACK_END;
    // a new start: what played before (the last Trial, Watch Demo before Try
    // It) is no loop of this one's demo. Without this the restore below took
    // the frames already played for a demo that ran through - Try It skipped
    // its demo and took the moves of the loop before as its checklist.
    stc_trial_frames = 0;
    stc_trial_cut = false;
    Lab_SeedsFor(stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : NULL);
    Lab_HeldFor(stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : NULL);
    Lab_RawFor(stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : NULL);
    Record_LoadSavestate(rec_state);
    Trials_HUDShow(true);
    Trials_HUDBuild();
    // the practice results count attempts per trial, by the recording's name -
    // the name Melee Lab gave it, so it knows which moment it was
    event_vars->Practice_Row(stc_trials_cur >= 0 ? stc_trials[stc_trials_cur].name : "Trial");
}

static void Trials_Go(int delta)
{
    if (stc_trials_n < 0)
        Trials_Scan();
    if (stc_trials_n <= 0 || stc_trials_cur < 0) {
        event_vars->Message_Display(OSD_Miscellaneous, 0, MSGCOLOR_RED,
                                    "No zekku moments on the card");
        return;
    }
    int next = stc_trials_cur + delta;
    if (next < 0 || next >= stc_trials_n) {
        event_vars->Message_Display(OSD_Miscellaneous, 0, MSGCOLOR_WHITE,
                                    next < 0 ? "First moment" : "Last moment");
        return;
    }
    TrialEntry *cur = &stc_trials[stc_trials_cur];
    TrialEntry *t = &stc_trials[next];
    if (t->hmn == cur->hmn && t->cpu == cur->cpu && t->stage == cur->stage) {
        Record_MemcardLoad(stc_trial_slot, t->file_no);   // same fighters and stage: in place
        Trials_Begin();
        return;
    }
    // other fighters or stage: back through the import screen, which imports it
    *onload_fileno = t->file_no;
    *onload_slot = stc_trial_slot | TRIAL_ONLOAD_AUTOSTART
        | (stc_trial_mode << TRIAL_ONLOAD_MODE_SHIFT)
        | (LabOptions_Trials[OPTTRIAL_ONSUCCESS].val == TRIAL_SUCCESS_NEXT ? TRIAL_ONLOAD_GONEXT : 0)
        | (Trials_KeepOn() ? TRIAL_ONLOAD_KEEPGOING : 0)
        | (Trials_ScoredOn() ? 0 : TRIAL_ONLOAD_PRACTICE);
    Lab_Exit(0);
}

// the menu's Moment row moved left or right: that moment of the set (a row
// that didn't move it - the end of the set - is put back as it was by
// Lab_UpdateOptionAvailability)
void Trials_ChangeMoment(GOBJ *menu_gobj, int value)
{
    if (stc_trials_cur >= 0 && value - 1 != stc_trials_cur)
        Trials_Go(value - 1 - stc_trials_cur);
}

// G/I: your side plays its recording, nothing taking it over - the lead-in,
// and Ready before it. Set before the moment starts over and kept through
// Ready: the frame the savestate's load runs reads your fighter's controller,
// and your own one there (the stick at rest) instead of the recording's made
// the first frame of the lead-in a fresh stick press - a shield held with the
// stick down became a spot dodge, the real game's hit never came, and every
// attempt after the first was "No result - the hit missed"
static void Trials_LeadArm(void)
{
    if (stc_trial_lead_takeover < 0)
        stc_trial_lead_takeover = LabOptions_Record[OPTREC_TAKEOVER].val;
    LabOptions_Record[OPTREC_TAKEOVER].val = TAKEOVER_NONE;
    LabOptions_Record[OPTREC_HMNMODE].val = RECMODE_HMN_PLAYBACK;
    LabOptions_Record[OPTREC_HMNSLOT].val = 1;
    stc_playback_cancelled_hmn = false;
    Record_ChangeMode_Common();
}

// an attempt of yours from Ready: the Trial judges its end itself (the
// result stays up before the moment starts over), so no auto restore
static void Trials_AttemptStart(void)
{
    stc_trial_ready = false;
    stc_trial_attempting = true;
    stc_trial_scored = Trials_ScoredOn();       // K: as the option is now, to its end
    LabOptions_Record[OPTREC_AUTORESTORE].val = AUTORESTORE_NONE;
    // (a hit is a percent rise from the attempt's own frames: never from the
    // percents before the moment's savestate was first loaded)
    stc_trial_hmn_pct = stc_trial_cpu_pct = -1;
    stc_trial_pct_t = -1;
    stc_trial_cpu_shift = 0;
    stc_trial_lead_cpu_met = stc_trial_lead_hmn_met = 0;
    stc_trial_lead_hit_t = -1;
    stc_trial_judging = false;
    // G: a lead-in plays your own real game, nothing taking it over, until
    // the opening hit (Trials_Think hands the controller over)
    stc_trial_handed = false;
    stc_trial_lead_rest = false;        // M: (the move that started it is no takeover)
    if (Trials_Lead() > 0)
        Trials_LeadArm();
    Trials_HUDBuild();
}

// G: a lead-in's playback over (the attempt ended): the attempts' own back
static void Trials_LeadEnd(void)
{
    if (stc_trial_lead_takeover < 0)
        return;
    LabOptions_Record[OPTREC_TAKEOVER].val = stc_trial_lead_takeover;
    stc_trial_lead_takeover = -1;
    if (stc_trial_watching == TRIAL_WATCH_NONE) {
        LabOptions_Record[OPTREC_HMNMODE].val = RECMODE_HMN_OFF;
        LabOptions_Record[OPTREC_HMNSLOT].val = 1;
        Record_ChangeMode_Common();
    }
}

// a move: any stick, button or trigger (the D-pad and Start are not one)
static int Trials_PadMoved(HSD_Pad *pad)
{
    int buttons = PAD_TRIGGER_Z | PAD_TRIGGER_L | PAD_TRIGGER_R
        | PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_Y;
    return (pad->held & buttons) != 0
        || fabs(pad->fstickX) >= STICK_DEADZONE || fabs(pad->fstickY) >= STICK_DEADZONE
        || fabs(pad->fsubstickX) >= STICK_DEADZONE || fabs(pad->fsubstickY) >= STICK_DEADZONE
        || pad->triggerLeft >= ANALOG_TRIGGER_THRESHOLD
        || pad->triggerRight >= ANALOG_TRIGGER_THRESHOLD;
}

// L: every frame, paused or not (Update_CheckPause): with the menu up what
// is pressed is the menu's, so taking over Watch your game needs the
// controller at rest again after it (B closing the menu is no takeover)
void Trials_WatchMenu(void)
{
    if (Pause_CheckStatus(1) == 2)
        stc_trial_watch_rest = false;
}

// Ready, from the Lab's pause check (Update_CheckPause), which runs every
// frame paused or not: whether to change the pause (1) or not (0), or -1 when
// Trials has nothing to say. Ready holds the game paused on the moment's first
// frame, as Recording's Start Paused does; a move starts the attempt, D-Down
// and D-Up start a watch. D-Left/Right are the Lab's own here too (Load State
// and Save State, Savestates_Update): Load State at Ready loads the moment's
// start - or the state the player saved - and it is Ready there.
int Trials_PauseCheck(int paused, HSD_Pad *pad)
{
    if (stc_trial_mode != TRIAL_TRY || !stc_trial_ready || Pause_CheckStatus(1) == 2)
        return -1;
    // nobody has pressed yet (Trials_Claim): nothing starts, held as loaded
    if (!stc_hmn_claimed) {
        if (!paused) {
            Record_ReloadHeld();
            return 1;
        }
        stc_reload_due = false;
        return 0;
    }
    int input = Trials_PadMoved(pad);
    if (!paused) {
        // the moment has just started over: hold it, unless you're already
        // moving - from the state as loaded either way (Record_ReloadHeld)
        Record_ReloadHeld();
        if (input) {
            Trials_AttemptStart();
            return 0;
        }
        return 1;
    }
    stc_reload_due = false;                 // (held since the load: no frame played from it)
    if (pad->down & HSD_BUTTON_DPAD_DOWN) {
        stc_trial_ddown_taken = true;       // (not also the player's Frame Advance)
        Trials_WatchStart(TRIAL_WATCH_REAL);
        Trials_HUDBuild();
        return 1;
    }
    if ((pad->down & HSD_BUTTON_DPAD_UP) && Trials_HasLine()) {
        Trials_WatchStart(TRIAL_WATCH_PHILLIP);
        Trials_HUDBuild();
        return 1;
    }
    if (input) {
        Trials_AttemptStart();
        return 1;
    }
    return 0;
}

// a port the Lab answers on: any until a controller has claimed the moment,
// then only the player's (Load and Save State, D-Down's Reset while playing
// on; the pause menu's Start, event_vars->player_port)
int Lab_PortIsPlayers(int port)
{
    return !stc_hmn_claimed || port == stc_hmn_controller;
}

static u8 Lab_PortAfter(u8 now, u8 old_hmn, u8 old_cpu, u8 old_null)
{
    if (now == old_hmn) return stc_hmn_controller;
    if (now == old_cpu) return stc_cpu_controller;
    if (now == old_null) return stc_null_controller;
    return now;
}

// the player on `port` from this frame: the CPU and the spare (the port a
// recording plays your side through) on ports with no controller where there
// are such, the fighters' pads, their player blocks and the states a load
// puts back (the moment's and the player's own), and the pause menu's port
static void Lab_SetPlayerPort(int port)
{
    int plugged[4];
    for (int i = 0; i < 4; i++)
        plugged[i] = PadGetMaster(i)->error == 0;
    u8 old_hmn = stc_hmn_controller, old_cpu = stc_cpu_controller, old_null = stc_null_controller;
    stc_hmn_controller = port;
    stc_cpu_controller = Claim_FreePort(port, 0, plugged);
    stc_null_controller = Claim_FreePort(port, 1 << stc_cpu_controller, plugged);
    FighterData *hmn_data = Fighter_GetGObj(0)->userdata;
    FighterData *cpu_data = Fighter_GetGObj(1)->userdata;
    hmn_data->pad_index = Lab_PortAfter(hmn_data->pad_index, old_hmn, old_cpu, old_null);
    cpu_data->pad_index = Lab_PortAfter(cpu_data->pad_index, old_hmn, old_cpu, old_null);
    Fighter_GetPlayerblock(hmn_data->ply)->controller = stc_hmn_controller;
    Fighter_GetPlayerblock(cpu_data->ply)->controller = stc_cpu_controller;
    Savestate_v1 *states[2] = {rec_state, event_vars->savestate};
    for (int i = 0; i < 2; i++) {
        if (states[i] == NULL)
            continue;
        states[i]->ft_state[hmn_data->ply].player_block.controller = stc_hmn_controller;
        states[i]->ft_state[cpu_data->ply].player_block.controller = stc_cpu_controller;
    }
    event_vars->player_port = port + 1;
    stc_hmn_claimed = true;
    TMLOG("player: port %d (CPU %d, spare %d)\n", port + 1, stc_cpu_controller + 1, stc_null_controller + 1);
}

// Who plays the moment (trial_claim.inc), from the Lab's pause check every
// frame before it reads the player's pad: on the Ready card, until a
// controller has, the first to press is the player. With the pause menu up
// only Start counts (the press that opened it): what is pressed in the menu
// is the menu's.
void Trials_Claim(void)
{
    if (stc_hmn_claimed || !Trials_CardUp())
        return;
    int presses = HSD_BUTTON_A | HSD_BUTTON_B | HSD_BUTTON_X | HSD_BUTTON_Y | HSD_TRIGGER_Z
        | HSD_TRIGGER_L | HSD_TRIGGER_R | HSD_BUTTON_START | HSD_BUTTON_DPAD_UP
        | HSD_BUTTON_DPAD_DOWN | HSD_BUTTON_DPAD_LEFT | HSD_BUTTON_DPAD_RIGHT;
    int got = -1;
    if (Pause_CheckStatus(1) == 2) {
        for (int k = -1; k < 4 && got < 0; k++) {
            int p = k < 0 ? stc_hmn_controller : k;
            HSD_Pad *hp = PadGetMaster(p);
            if (hp->error == 0 && (hp->down & HSD_BUTTON_START))
                got = p;
        }
    } else {
        ClaimPad pads[4];
        for (int i = 0; i < 4; i++) {
            HSD_Pad *hp = PadGetMaster(i);
            pads[i] = (ClaimPad){
                .plugged = hp->error == 0,
                .pressed = (hp->down & presses) != 0,
                .now = {
                    .buttons = hp->held & (HSD_BUTTON_A | HSD_BUTTON_B | HSD_BUTTON_X | HSD_BUTTON_Y
                                           | HSD_TRIGGER_Z | HSD_TRIGGER_L | HSD_TRIGGER_R),
                    .sx = hp->fstickX, .sy = hp->fstickY, .cx = hp->fsubstickX, .cy = hp->fsubstickY,
                    .tl = hp->triggerLeft, .tr = hp->triggerRight,
                },
            };
        }
        got = Claim_Step(stc_claim_rest, pads, stc_hmn_controller);
    }
    if (got >= 0)
        Lab_SetPlayerPort(got);
}

// L: a frame of Watch your game - the controller at rest, then a move, and
// your side is yours from this frame (Record's takeover path, as G's
// handover); the CPU carries on with the opponent's real inputs
static void Trials_WatchTakeover(void)
{
    // (the menu up: its presses are the menu's, Trials_WatchMenu)
    if (Pause_CheckStatus(1) == 2)
        return;
    HSD_Pad *hp = PadGetMaster(stc_hmn_controller);
    // at rest and a move with a gap between (trial_takeover.inc's numbers)
    TakeoverPad pad = {
        .buttons = hp->held & (HSD_BUTTON_A | HSD_BUTTON_B | HSD_BUTTON_X | HSD_BUTTON_Y
                               | HSD_TRIGGER_Z | HSD_TRIGGER_L | HSD_TRIGGER_R),
        .sx = hp->fstickX, .sy = hp->fstickY, .cx = hp->fsubstickX, .cy = hp->fsubstickY,
        .tl = hp->triggerLeft, .tr = hp->triggerRight,
    };
    // (Frame Advance on: its advance and back buttons step the watch - to
    // the frame you want to take over on - and are no move)
    if (LabOptions_General[OPTGEN_FRAME].val) {
        int step = LabValues_FrameAdvButtonMask[LabOptions_Controls[OPTCTRL_FRAME_ADVANCE].val]
            | LabValues_FrameDecButtonMask[LabOptions_Controls[OPTCTRL_FRAME_DECREMENT].val];
        pad.buttons &= ~step;
        if (step & HSD_TRIGGER_L)
            pad.tl = 0;
        if (step & HSD_TRIGGER_R)
            pad.tr = 0;
    }
    if (!Takeover_Step(&stc_trial_watch_rest, &pad)
            || Record_GetCurrFrame() >= Trials_EndFrame())
        return;
    stc_trial_watching = TRIAL_WATCH_NONE;
    stc_trial_taken = true;
    stc_trial_attempting = true;
    stc_trial_handed = true;
    stc_playback_cancelled_hmn = true;
    // runs to its end frame as an attempt does, not to the recordings' end
    LabOptions_Record[OPTREC_AUTORESTORE].val = AUTORESTORE_NONE;
    // D and H from here: the real game's hits the watch played are had, the
    // CPU's recording on the real game's frames until a hit of yours moves it
    stc_trial_cpu_met = stc_trial_lead_cpu_met;
    stc_trial_hmn_met = stc_trial_lead_hmn_met;
    stc_trial_cpu_shift = 0;
    stc_trial_departed = false;
    Trials_HUDBuild();
}

// M: a frame of free play's lead-in - the controller at rest since the
// attempt started, then a move, and it is yours from this frame (as the
// hand-over: Trials_Think). The pad as Trials_WatchTakeover reads it
static int Trials_LeadTakeover(void)
{
    if (!Trials_FreeLead() || Pause_CheckStatus(1) == 2)
        return false;
    HSD_Pad *hp = PadGetMaster(stc_hmn_controller);
    TakeoverPad pad = {
        .buttons = hp->held & (HSD_BUTTON_A | HSD_BUTTON_B | HSD_BUTTON_X | HSD_BUTTON_Y
                               | HSD_TRIGGER_Z | HSD_TRIGGER_L | HSD_TRIGGER_R),
        .sx = hp->fstickX, .sy = hp->fstickY, .cx = hp->fsubstickX, .cy = hp->fsubstickY,
        .tl = hp->triggerLeft, .tr = hp->triggerRight,
    };
    if (LabOptions_General[OPTGEN_FRAME].val) {
        int step = LabValues_FrameAdvButtonMask[LabOptions_Controls[OPTCTRL_FRAME_ADVANCE].val]
            | LabValues_FrameDecButtonMask[LabOptions_Controls[OPTCTRL_FRAME_DECREMENT].val];
        pad.buttons &= ~step;
        if (step & HSD_TRIGGER_L)
            pad.tl = 0;
        if (step & HSD_TRIGGER_R)
            pad.tr = 0;
    }
    return Lead_TakeoverStep(&stc_trial_lead_rest, &pad, Record_GetCurrFrame(), Trials_Lead());
}

// a trial carried over from the import screen: Trials back on as it was
void Trials_Resume(int onload_bits)
{
    int mode = (onload_bits >> TRIAL_ONLOAD_MODE_SHIFT) & 3;
    LabOptions_Trials[OPTTRIAL_ONSUCCESS].val =
        (onload_bits & TRIAL_ONLOAD_GONEXT) ? TRIAL_SUCCESS_NEXT : TRIAL_SUCCESS_REPEAT;
    LabOptions_Trials[OPTTRIAL_AFTER].val =
        (onload_bits & TRIAL_ONLOAD_KEEPGOING) ? TRIAL_AFTER_KEEP : TRIAL_AFTER_RESET;
    LabOptions_Trials[OPTTRIAL_ATTEMPTS].val =
        (onload_bits & TRIAL_ONLOAD_PRACTICE) ? TRIAL_ATTEMPTS_PRACTICE : TRIAL_ATTEMPTS_SCORED;
    if (mode == TRIAL_OFF || mode >= TRIAL_MODE_COUNT)
        return;
    LabOptions_Trials[OPTTRIAL_MODE].val = mode;
    stc_trial_mode = mode;
    Trials_Scan();
    Trials_Begin();
}

void Trials_OnRestore(void)
{
    // a demo loop that ran through is the checklist. (Record_Restart has already
    // reset the game timer by now, so count the frames ourselves.)
    int ran = stc_trial_frames > 30;
    // an attempt of yours that ended without the clear (a clear has counted itself)
    // (one cut off before its result: Restart, the other Trials)
    // (L: a watch taken over is not an attempt: never counted)
    if (stc_trial_mode == TRIAL_TRY && !stc_trial_learning && stc_trial_target_n > 0 && ran
            && stc_trial_attempting && stc_trial_result == TRIAL_RESULT_NONE && !stc_trial_taken) {
        if (stc_trial_scored)
            Trials_Attempt(false);
        else
            Trials_Unscored();
    }
    stc_trial_result = TRIAL_RESULT_NONE;
    stc_trial_result_timer = 0;
    stc_trial_keep = false;
    stc_trial_keep_dead = 0;
    stc_trial_hits = 0;
    stc_trial_reset = 0;
    stc_trial_own = false;
    stc_trial_di = 0;
    stc_trial_hmn_lasthit = -1;
    stc_trial_departed = false;
    stc_trial_cpu_met = stc_trial_hmn_met = 0;
    stc_trial_hmn_pct = stc_trial_cpu_pct = -1;
    stc_trial_pct_t = -1;
    stc_trial_cpu_shift = 0;
    stc_trial_p0 = -1;
    stc_trial_hreset = 0;
    stc_trial_hit_taken = false;
    stc_trial_handed = false;
    stc_trial_lead_cpu_met = stc_trial_lead_hmn_met = 0;
    stc_trial_lead_hit_t = -1;
    stc_trial_judging = false;
    Trials_LeadEnd();
    // the demo's loop counts only when it played through by itself
    ran = ran && !stc_trial_cut;
    if ((stc_trial_mode == TRIAL_DEMO || stc_trial_learning) && ran) {
        if (stc_trial_steps_n > 0) {
            // Melee Lab's steps are the checklist: every one to be told from the game
            int need = 0;
            for (int i = 0; i < stc_trial_steps_n; i++)
                need += stc_trial_steps[i].check != TRIAL_CHECK_WATCH;
            stc_trial_target_n = need;
        } else {
            memcpy(stc_trial_target, stc_trial_seq, sizeof(stc_trial_target));
            stc_trial_target_n = stc_trial_seq_n;
        }
    }
    // Try It: the demo has played once, now it's yours
    if (stc_trial_learning && ran) {
        stc_trial_learning = false;
        LabOptions_Record[OPTREC_HMNMODE].val = RECMODE_HMN_OFF;
        // zekku's chances: the CPU's slot is picked for each attempt from now
        // (Record_LoadSavestate rerolls right after this)
        if (Trials_Weighted())
            Trials_UseChances();
        Record_ChangeMode_Common();
    }
    // E: the real game cleared, Phillip's options from the next attempt on
    if (stc_trial_mode == TRIAL_TRY && !stc_trial_learning && Trials_Weighted()
            && !stc_trial_chances_set) {
        Trials_UseChances();
        Record_ChangeMode_Common();
    }
    // every start of Try It's moment after that is Ready: a watch over, an
    // attempt over, a Restart
    if (stc_trial_mode == TRIAL_TRY && !stc_trial_learning) {
        Trials_WatchEnd();
        stc_trial_ready = true;
        stc_trial_attempting = false;
        // a watch from Ready ends where its recordings do
        LabOptions_Record[OPTREC_AUTORESTORE].val = AUTORESTORE_PLAYBACK_END;
        // I: Ready before a lead-in plays your recording already
        if (Trials_Lead() > 0)
            Trials_LeadArm();
    } else {
        stc_trial_ready = false;
    }
    stc_trial_frames = 0;
    stc_trial_cut = false;
    stc_trial_inherit = -2;
    stc_trial_seq_n = 0;
    stc_trial_progress = 0;
    stc_trial_cleared = false;
    stc_trial_clear_timer = 0;
    stc_trial_lasthit = -1;
    stc_trial_grabbed = false;
    stc_trial_killed = false;
    stc_trial_step_pos = 0;
    stc_trial_demo_pos = 0;
    for (int i = 0; i < TRIAL_HIST; i++) {
        stc_trial_hist[i] = 0xFFFF;
        stc_trial_hist_frames[i] = 0;
    }
    stc_trial_anim_frame = 0;
    stc_trial_fastfall = false;
    Trials_HUDBuild();
}

static int Trials_Shield(int state)
{
    return ASID_GUARDON <= state && state <= ASID_GUARDREFLECT;
}

// What the human did on this frame, for Melee Lab's steps
typedef struct TrialEvents
{
    int jump, wavedash, waveland, dash, run, lcancel, fastfall, shielddrop, platdrop,
        doublejump, shield, hit;
    int jump_flags, wavedash_flags, dash_flags, hit_flags;
    int state;          // an action state started on this frame; -1 none
    int hit_move;       // the landed hit's move (Trials_MoveClass)
} TrialEvents;

// the human's state history (stc_trial_hist, newest first): 1 when the state
// has just changed, or begun again (again: its frame counter went back down,
// Slippi's new action)
static int Trials_History(int state, int again)
{
    return Trials_HistoryPush(stc_trial_hist, stc_trial_hist_frames, state, again);
}

// What the state that just started finishes. The same rules as Melee Lab's
// stats (execution.py): a special landing is a wavedash or a waveland as
// trial_landing.inc says.
static void Trials_Transition(FighterData *hmn_data, TrialEvents *e)
{
    const u16 *h = stc_trial_hist;
    int s = h[0];
    e->state = s;
    if (s == ASID_KNEEBEND) {
        e->jump = true;
        e->jump_flags = Trials_Shield(h[1]) ? TRIAL_STEP_OOS : 0;
    }
    int before = -1;
    int landing = Trials_Landing(h, stc_trial_hist_frames, hmn_data->phys.pos.Y,
                                 stc_trial_knee_y, &before);
    if (landing == TRIAL_LANDING_WAVEDASH) {
        e->wavedash = true;
        e->wavedash_flags = Trials_Shield(before) ? TRIAL_STEP_OOS : 0;
    } else if (landing == TRIAL_LANDING_WAVELAND) {
        e->waveland = true;
    }
    if (s == ASID_DASH) {
        e->dash = true;
        if (h[1] == ASID_TURN && stc_trial_hist_frames[1] == 0 && h[2] == ASID_DASH)
            e->dash_flags = TRIAL_STEP_BACK;
    }
    if (s == ASID_RUN)
        e->run = true;
    if (s == ASID_JUMPAERIALF || s == ASID_JUMPAERIALB
            || (hmn_data->kind == FTKIND_KIRBY && 341 <= s && s <= TRIAL_KIRBY_JUMPS_LAST)
            || (hmn_data->kind == FTKIND_JIGGLYPUFF && 341 <= s && s <= TRIAL_PUFF_JUMPS_LAST))
        e->doublejump = true;
    if (s == ASID_PASS) {
        if (Trials_Shield(h[1]))
            e->shielddrop = true;
        else
            e->platdrop = true;
    }
    // the game L-cancels a landing with L, R or Z pressed in the 7 frames before it
    if (ASID_LANDINGAIRN <= s && s <= ASID_LANDINGAIRLW
            && hmn_data->input.timer_trigger_any_ignore_hitlag < TRIAL_LCANCEL)
        e->lcancel = true;
}

// A hit's move started out of shield (straight, or out of jumpsquat) or out
// of jumpsquat: the states before the first of the move's own
static int Trials_HitFlags(int move)
{
    const u16 *h = stc_trial_hist;
    int k = 0;
    while (k < TRIAL_HIST && Trials_MoveClass(h[k]) != move)
        k++;
    while (k + 1 < TRIAL_HIST && Trials_MoveClass(h[k + 1]) == move)
        k++;
    if (k + 1 >= TRIAL_HIST)
        return 0;
    int flags = 0, before = h[k + 1];
    if (before == ASID_KNEEBEND) {
        flags |= TRIAL_STEP_JC;
        before = k + 2 < TRIAL_HIST ? h[k + 2] : 0xFFFF;
    }
    if (Trials_Shield(before))
        flags |= TRIAL_STEP_OOS;
    return flags;
}

// does what happened on this frame do step s? (its flags asked for, at least)
static int Trials_StepDone(const TrialStep *s, const TrialEvents *e)
{
    int want = s->flags;
    switch (s->check)
    {
    case TRIAL_CHECK_HIT:
        return e->hit && e->hit_move == Trials_MoveClass(s->arg) && (e->hit_flags & want) == want;
    case TRIAL_CHECK_SHIELD: return e->shield;
    case TRIAL_CHECK_JUMP: return e->jump && (e->jump_flags & want) == want;
    case TRIAL_CHECK_WAVEDASH: return e->wavedash && (e->wavedash_flags & want) == want;
    case TRIAL_CHECK_WAVELAND: return e->waveland;
    case TRIAL_CHECK_DASH: return e->dash && (e->dash_flags & want) == want;
    case TRIAL_CHECK_RUN: return e->run;
    case TRIAL_CHECK_LCANCEL: return e->lcancel;
    case TRIAL_CHECK_FASTFALL: return e->fastfall;
    case TRIAL_CHECK_SHIELDDROP: return e->shielddrop;
    case TRIAL_CHECK_PLATDROP: return e->platdrop;
    case TRIAL_CHECK_DOUBLEJUMP: return e->doublejump;
    case TRIAL_CHECK_STATE: return e->state >= 0 && e->state == s->arg;
    }
    return false;       // TRIAL_CHECK_WATCH: never
}

// the next step to be told from the game, from `at` on (the ones to watch are skipped)
static int Trials_NextStep(int at)
{
    while (at < stc_trial_steps_n && stc_trial_steps[at].check == TRIAL_CHECK_WATCH)
        at++;
    return at;
}

// the next thing on the checklist is in: tick it, and clear on the last one
static void Trials_Tick(void)
{
    stc_trial_progress++;
    if (stc_trial_progress == stc_trial_target_n)
        Trials_Result(true, stc_trial_steps_n > 0 ? "GREAT! Punished" : "GREAT! All moves landed");
    Trials_HUDBuild();
}

// Melee Lab's steps on this frame: the demo's run through them (Watch Demo,
// Try It's first loop), or yours (Try It) - in order, one a frame, whatever
// else happens in between
static void Trials_Steps(FighterData *hmn_data, int changed, int landed, int move)
{
    TrialEvents e;
    memset(&e, 0, sizeof(e));
    e.state = -1;
    if (changed)
        Trials_Transition(hmn_data, &e);
    int ff = hmn_data->flags.is_fastfall;
    e.fastfall = ff && !stc_trial_fastfall;
    stc_trial_fastfall = ff;
    e.shield = Trials_Shield(hmn_data->state_id);
    if (landed) {
        e.hit = true;
        e.hit_move = move;
        e.hit_flags = Trials_HitFlags(move);
    }
    if (stc_trial_learning || stc_trial_target_n < 0 || stc_trial_mode == TRIAL_DEMO
            || stc_trial_watching != TRIAL_WATCH_NONE) {
        int at = Trials_NextStep(stc_trial_demo_pos);
        if (at < stc_trial_steps_n && Trials_StepDone(&stc_trial_steps[at], &e)) {
            stc_trial_demo_pos = at + 1;
            Trials_HUDBuild();
        }
        return;
    }
    if (stc_trial_mode != TRIAL_TRY || stc_trial_target_n <= 0 || !stc_trial_attempting)
        return;
    int at = Trials_NextStep(stc_trial_step_pos);
    if (at < stc_trial_steps_n && Trials_StepDone(&stc_trial_steps[at], &e)) {
        stc_trial_step_pos = at + 1;
        Trials_Tick();
    }
}

// the moment again from its start (Ready): after a result, or while playing
// on after one (D-Down, a death)
static void Trials_Again(void)
{
    // I: your side on its recording from the load on (Trials_LeadArm)
    if (Trials_Lead() > 0) {
        Trials_LeadArm();
        ((FighterData *)Fighter_GetGObj(0)->userdata)->pad_index = stc_null_controller;
    }
    Record_LoadSavestate(rec_state);
}

static int Trials_Dead(FighterData *d)
{
    return ASID_DEADDOWN <= d->state_id && d->state_id <= ASID_DEADUPFALLHITCAMERAICE;
}

// J: a frame of playing on after the result. Nothing is judged; the result's
// big line stays its half second (the panel keeps it); D-Down starts the
// moment over, and so does a death of either fighter, half a second after it
// (the stock is the end of the moment: the Lab would bring them back on its
// platform, which is no part of it)
static void Trials_KeptThink(FighterData *hmn_data, FighterData *cpu_data)
{
    if (stc_trial_result != TRIAL_RESULT_NONE && stc_trial_result_timer < TRIAL_RESULT_WAIT)
        stc_trial_result_timer++;
    if (Pause_CheckStatus(1) != 2) {
        for (int port = 0; port < 4; port++) {
            HSD_Pad *pad = PadGetMaster(port);
            if (pad != NULL && Lab_PortIsPlayers(port) && (pad->down & HSD_BUTTON_DPAD_DOWN)) {
                stc_trial_ddown_taken = true;
                Trials_Again();
                return;
            }
        }
    }
    if (stc_trial_keep_dead > 0 || Trials_Dead(hmn_data) || Trials_Dead(cpu_data)) {
        if (++stc_trial_keep_dead >= TRIAL_RESULT_WAIT)
            Trials_Again();
    }
}

// After the Result changed in the menu: Reset while playing on starts the
// moment over now
void Trials_ChangeAfter(GOBJ *menu_gobj, int value)
{
    if (value == TRIAL_AFTER_RESET && Trials_Kept())
        Trials_Again();
}

// K: Attempts changed in the menu: the panel says it at once; an attempt
// under way stays as it started
void Trials_ChangeAttempts(GOBJ *menu_gobj, int value)
{
    if (stc_trial_mode != TRIAL_OFF)
        Trials_HUDBuild();
}

void Trials_Think(GOBJ *hmn, GOBJ *cpu)
{
    if (stc_trial_mode == TRIAL_OFF)
        return;
    FighterData *hmn_data = hmn->userdata;
    FighterData *cpu_data = cpu->userdata;
    stc_trial_frames++;

    // (D-pad left/right are the Lab's Load / Save State, Savestates_Update;
    // the other moments of a set are in the menu)

    // J: After the Result: Keep Going - playing on from the result (a clear
    // moves on to the next moment from the menu, not by itself)
    if (stc_trial_keep) {
        Trials_KeptThink(hmn_data, cpu_data);
        return;
    }

    // the result up: half a second to see it, then Ready again - or the next
    // Trial, once this one is cleared (On Success: Next Trial)
    if (stc_trial_result != TRIAL_RESULT_NONE) {
        if (++stc_trial_result_timer == TRIAL_RESULT_WAIT) {
            if (stc_trial_result == TRIAL_RESULT_GREAT && Trials_Done()
                    && LabOptions_Trials[OPTTRIAL_ONSUCCESS].val == TRIAL_SUCCESS_NEXT
                    && stc_trials_cur >= 0 && stc_trials_cur + 1 < stc_trials_n)
                Trials_Go(1);
            else if (Trials_KeepOn() && stc_trial_attempting) {
                // (Keep Going picked in the menu while the result was up)
                Trials_KeepStart();
                Trials_HUDBuild();
            } else {
                Trials_Again();
            }
        }
        return;
    }

    // Ready: frozen at the start until you move (Trials_PauseCheck)
    if (stc_trial_ready)
        return;

    // L: Watch your game, taken over by a move once the controller has rested
    if (stc_trial_mode == TRIAL_TRY && stc_trial_watching == TRIAL_WATCH_REAL)
        Trials_WatchTakeover();

    // an attempt that has run its time: a miss, said as what it got to - or,
    // with nothing to judge, just Ready again
    if (stc_trial_mode == TRIAL_TRY && stc_trial_attempting && !stc_trial_learning
            && Record_GetCurrFrame() >= Trials_EndFrame()) {
        Trials_TimeUp(hmn_data);
        return;
    }

    // G: the lead-in over, the controller is yours (Record's takeover path) -
    // M: in free play's, sooner on a move of yours
    if (stc_trial_mode == TRIAL_TRY && stc_trial_attempting && !stc_trial_handed
            && stc_trial_watching == TRIAL_WATCH_NONE
            && (Record_GetCurrFrame() >= Trials_Lead() || Trials_LeadTakeover())) {
        stc_trial_handed = true;
        if (Trials_Lead() > 0) {
            stc_playback_cancelled_hmn = true;
            // I: the move you are in at the handover is the real game's (its
            // hits are not yours), as the move a moment starts in always was
            stc_trial_inherit = -2;
            Trials_HUDBuild();
        }
    }

    // the kill ends the list: what the demo did after it is not this trial
    int cpu_state = cpu_data->state_id;
    if (ASID_DEADDOWN <= cpu_state && cpu_state <= ASID_DEADUPFALLHITCAMERAICE)
        stc_trial_killed = true;

    // the human's states, for Melee Lab's steps
    int state = hmn_data->state_id;
    float anim = hmn_data->state.frame;
    int again = state == stc_trial_hist[0] && anim < stc_trial_anim_frame;
    stc_trial_anim_frame = anim;
    if (state == ASID_KNEEBEND)
        stc_trial_knee_y = hmn_data->phys.pos.Y;
    int changed = Trials_History(state, again);
    // the move the moment started in: over once the human's action changes
    // (or starts over)
    if (stc_trial_inherit == -2)
        stc_trial_inherit = state;
    else if (stc_trial_inherit >= 0 && (state != stc_trial_inherit || again))
        stc_trial_inherit = -1;
    int inherited = stc_trial_inherit >= 0;

    // a demo whose human was taken over is the player's, not the demo
    if ((stc_trial_mode == TRIAL_DEMO || stc_trial_learning) && stc_playback_cancelled_hmn
            && !Record_PastLastInput(0))
        stc_trial_cut = true;

    // the same test as the CPU counter options: a new attack instance put the
    // CPU in hitlag, or the CPU has just been grabbed. A hit on the CPU's
    // shield is no hit: it lands nothing (zekku's steps are hits that did
    // damage, trial_steps.py)
    int landed = false;
    if (IsHitlagVictim(cpu) && cpu_data->dmg.atk_instance_hurtby != stc_trial_lasthit) {
        stc_trial_lasthit = cpu_data->dmg.atk_instance_hurtby;
        landed = cpu_data->state_id != ASID_GUARDSETOFF;
    }
    int grabbed = CPU_IsGrabbed(cpu, hmn);
    if (grabbed && !stc_trial_grabbed)
        landed = true;
    stc_trial_grabbed = grabbed;
    int hit_any = landed;
    if (stc_trial_mode == TRIAL_TRY)
        Trials_Departure(hmn, hmn_data, cpu, cpu_data);
    // I: a hit on the CPU in the lead-in (its frame: the opening hit of a
    // punish of yours may land a frame or two before the handover)
    if (hit_any && !stc_trial_handed)
        stc_trial_lead_hit_t = Record_GetCurrFrame();
    // L: a watch taken over is free play: nothing judged, ticked or counted
    if (stc_trial_taken)
        return;
    // what the move the moment started in lands is the real game's
    if (inherited)
        landed = false;
    int move = landed ? Trials_MoveClass(hmn_data->state_id) : -1;

    // a B goal: judged on what happens, every frame of an attempt
    if (Trials_Judged()) {
        // (I: from the handover - the lead-in is your real game's)
        if (stc_trial_mode == TRIAL_TRY && stc_trial_attempting
                && stc_trial_watching == TRIAL_WATCH_NONE && stc_trial_handed) {
            // the opening hit of a punish of yours, landed just before the
            // handover, is its first hit, as when the moment starts on it
            if (!stc_trial_judging && Trials_Lead() > 0 && !hit_any && stc_trial_lead_hit_t >= 0
                    && stc_trial_lead_hit_t >= Trials_Lead() - TRIAL_HIT_SLACK)
                hit_any = true;
            stc_trial_judging = true;
            Trials_Judge(hmn_data, hmn, cpu_data, hit_any, landed);
        }
        return;
    }

    // a Trial Melee Lab sent with its steps: those are the checklist
    if (stc_trial_steps_n > 0) {
        Trials_Steps(hmn_data, changed, landed && !stc_trial_killed, move);
        return;
    }
    if (!landed)
        return;

    // the checklist is every hit the demo lands, up to the end of the
    // recording or the kill, whichever comes first
    if (stc_trial_seq_n < TRIAL_MAX && !stc_trial_killed)
        stc_trial_seq[stc_trial_seq_n++] = move;
    if (stc_trial_learning || stc_trial_target_n < 0 || stc_trial_mode == TRIAL_DEMO
            || stc_trial_watching != TRIAL_WATCH_NONE)
        Trials_HUDBuild();          // the demo's moves as they land

    if (stc_trial_mode != TRIAL_TRY || stc_trial_learning || stc_trial_target_n <= 0
            || stc_trial_watching != TRIAL_WATCH_NONE || !stc_trial_attempting)
        return;
    if (move != stc_trial_target[stc_trial_progress])
        return;
    Trials_Tick();
}

void Trials_ChangeMode(GOBJ *menu_gobj, int value)
{
    if (rec_state->is_exist != 1) {
        event_vars->Message_Display(OSD_Miscellaneous, 0, MSGCOLOR_RED,
                                    "Moments need a recording -\nimport one from zekku");
        LabOptions_Trials[OPTTRIAL_MODE].val = TRIAL_OFF;
        stc_trial_mode = TRIAL_OFF;
        return;
    }
    stc_trial_mode = value;
    if (value == TRIAL_OFF) {
        Lab_SeedsFor(NULL);
        Lab_HeldFor(NULL);
        Lab_RawFor(NULL);
        Trials_HUDShow(false);
        // (a lead-in's Ready kept your side on its recording: the Lab's again)
        Trials_LeadEnd();
        // the Lab as a Trial leaves it: CPU slot 1, the slots' own chances
        if (stc_trial_chances_set)
            LabOptions_Record[OPTREC_CPUSLOT].val = 1;
        Trials_EvenChances();
        return;
    }
    if (stc_trials_n < 0)
        Trials_Scan();
    Trials_Begin();
}

void Trials_Restart(GOBJ *menu_gobj)
{
    if (rec_state->is_exist != 1)
        return;
    // a demo restarted part way is no loop of the demo: it plays again
    if (stc_trial_mode == TRIAL_DEMO || stc_trial_learning)
        stc_trial_cut = true;
    Record_LoadSavestate(rec_state);
}

// D-pad Left, the Lab's Load State, while a moment is open (Savestates_Update
// loads the player's state: the moment's start, which the card's load saved
// there, until the player saves another with D-pad Right). As with Restart, a
// demo loop cut short is no loop of the demo. Every load is then a new start of
// the moment (Trials_OnRestore): Ready, frozen, in Try It; and an attempt runs
// to the moment's end, where the moment starts over from its own start, as the
// Lab's auto restore always goes back to the recording's savestate.
void Trials_PlayerLoad(void)
{
    if (stc_trial_mode == TRIAL_DEMO || stc_trial_learning)
        stc_trial_cut = true;
}

void Snap_CObjThink(GOBJ *gobj)
{
    if (snap_status == 1)
    {
        // take snap
        HSD_ImageDescCopyFromEFB(&snap_image, 0, 0, 0);
        snap_status = 0;
    }
}
void Savestates_Update()
{

    /*
    So i have code to do this in events.c that runs based a variable in
    the EventDesc, but i need to execute code directly after loading state
    so im just gonna do this here...
    */

    static int save_timer[4] = {0}; // Array to track save timer for each fighter
    const int SAVE_THRESHOLD = 10;
    // not when pause menu is showing
    if (Pause_CheckStatus(1) != 2)
    {
        if (lockout_timer > 0)
        {
            lockout_timer--;
        }
        else
        {
            int savestate_mask = 0;
            int loadstate_mask = 0;
            
            {
                int dpad_r = LabOptions_Controls[OPTCTRL_DPAD_RIGHT].val;
                int dpad_l = LabOptions_Controls[OPTCTRL_DPAD_LEFT].val;
                if (dpad_r == DPAD_R_SAVE_STATE) savestate_mask = HSD_BUTTON_DPAD_RIGHT;
                if (dpad_l == DPAD_L_LOAD_STATE) loadstate_mask = HSD_BUTTON_DPAD_LEFT;
                // (a moment from zekku too: the Ready card, an attempt, a watch)
            }

            // loop through all controller ports
            for (int port = 0; port < 4; port++)
            {
                HSD_Pad *pad = PadGetMaster(port);
                if (pad == NULL) continue; // Skip if no controller in this port
                // (a moment's player has claimed it: only their controller)
                if (!Lab_PortIsPlayers(port)) continue;

                // Save state (D-pad right)
                if (pad->held & savestate_mask)
                {
                    save_timer[port]++;
                    if (save_timer[port] == SAVE_THRESHOLD)
                    {
                        // save state
                        event_vars->Savestate_Save_v1(event_vars->savestate, 0);
                        stc_personal_is_rec = false;
                        event_vars->savestate_saved_while_mirrored = event_vars->loaded_mirrored;
                        save_timer[port] = 0; // Reset timer after saving
                        lockout_timer = LOCKOUT_DURATION;
                    }
                }
                else
                {
                    save_timer[port] = 0; // Reset timer if button is released
                }

                // Load state (D-pad left)
                if (pad->down & loadstate_mask)
                {
                    // load state
                    Trials_PlayerLoad();
                    Record_LoadSavestate(event_vars->savestate);
                    stc_playback_cancelled_hmn = false;
                    stc_playback_cancelled_cpu = false;

                    // re-roll random slot
                    if (LabOptions_Record[OPTREC_HMNSLOT].val == 0)
                    {
                        rec_data.hmn_rndm_slot = Record_GetRandomSlot(rec_data.hmn_inputs, LabOptions_SlotChancesHMN);
                    }
                    if (LabOptions_Record[OPTREC_CPUSLOT].val == 0)
                    {
                        rec_data.cpu_rndm_slot = Record_GetRandomSlot(rec_data.cpu_inputs, LabOptions_SlotChancesCPU);
                    }
                }
            }
        }
    }
}

// Export functions
static char *keyboard_rows[2][4] = {
    {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm,./"},
    {"!   %^  ()", "QWERTYUIOP", "ASDFGHJKL:", "ZXCVBNM<>?"}
};
int RowPixelToBlockPixel(int pixel_x, int pixel_y, int width, int height)
{

    // get block width and height
    int block_width = divide_roundup(width, 4);

    // get block num
    int block_num = ((pixel_y / 4) * block_width) + (pixel_x / 4);

    // get pixels x and y within this block
    int block_pos_x = pixel_x % 4;
    int block_pos_y = pixel_y % 4;

    // get block pixel index
    int block_pixel = (block_num * 16) + (block_pos_y * 4) + block_pos_x;

    return block_pixel;
}
void ImageScale(RGB565 *out_img, RGB565 *in_img, int OutWidth, int OutHeight, int InWidth, int InHeight)
{

    int x_ratio = (InWidth / OutWidth);
    int y_ratio = (InHeight / OutHeight);
    int px, py;
    int in_pixel, out_pixel;

    for (int y = 0; y < (OutHeight); y++)
    {
        for (int x = 0; x < (OutWidth); x++)
        {
            px = x * x_ratio;
            py = y * y_ratio;
            in_pixel = RowPixelToBlockPixel(x, y, OutWidth, OutHeight);
            out_pixel = RowPixelToBlockPixel(px, py, InWidth, InHeight);
            out_img[in_pixel] = in_img[out_pixel];
        }
    }
}
void Export_Init(GOBJ *menu_gobj)
{
    MenuData *menu_data = menu_gobj->userdata;

    // create gobj
    GOBJ *export_gobj = GObj_Create(0, 0, 0);
    ExportData *export_data = calloc(sizeof(ExportData));
    GObj_AddUserData(export_gobj, 4, HSD_Free, export_data);

    // load menu joint
    JOBJ *export_joint = JOBJ_LoadJoint(stc_lab_data->export_menu);
    GObj_AddObject(export_gobj, 3, export_joint);                                  // add to gobj
    GObj_AddGXLink(export_gobj, GXLink_Common, GXLINK_MENUMODEL, GXPRI_MENUMODEL); // add gx link
    menu_data->custom_gobj_think = Export_Think;                                   // set callback

    // save jobj pointers
    JOBJ_GetChild(export_joint, &export_data->memcard_jobj[0], EXP_MEMCARDAJOBJ, -1);
    JOBJ_GetChild(export_joint, &export_data->memcard_jobj[1], EXP_MEMCARDBJOBJ, -1);
    JOBJ_GetChild(export_joint, &export_data->screenshot_jobj, EXP_SCREENSHOTJOBJ, -1);
    JOBJ_GetChild(export_joint, &export_data->textbox_jobj, EXP_TEXTBOXJOBJ, -1);

    // hide all
    JOBJ_SetFlags(export_data->memcard_jobj[0], JOBJ_HIDDEN);
    JOBJ_SetFlags(export_data->memcard_jobj[1], JOBJ_HIDDEN);
    JOBJ_SetFlags(export_data->screenshot_jobj, JOBJ_HIDDEN);
    JOBJ_SetFlags(export_data->textbox_jobj, JOBJ_HIDDEN);

    // alloc a buffer for all of the recording data
    RecordingSave *temp_rec_save = calloc(sizeof(RecordingSave));

    // copy match data to buffer
    memcpy(&temp_rec_save->match_data, &stc_match->match, sizeof(MatchInit));
    // copy savestate to buffer
    memcpy(&temp_rec_save->savestate, rec_state, sizeof(Savestate_v1));
    // copy recordings
    for (int i = 0; i < REC_SLOTS; i++)
    {
        memcpy(&temp_rec_save->hmn_inputs[i], rec_data.hmn_inputs[i], sizeof(RecInputData));
        memcpy(&temp_rec_save->cpu_inputs[i], rec_data.cpu_inputs[i], sizeof(RecInputData));
    }

    // compress all recording data
    u8 *recording_buffer = calloc(sizeof(RecordingSave));
    int compress_size = Export_Compress(recording_buffer, (u8 *)temp_rec_save, sizeof(RecordingSave));
    HSD_Free(temp_rec_save); // free original data buffer

    // resize screenshot
    int img_size = GXGetTexBufferSize(RESIZE_WIDTH, RESIZE_HEIGHT, 4, 0, 0);
    RGB565 *orig_img = snap_image.img_ptr;
    RGB565 *new_img = calloc(img_size);
    export_data->scaled_image = new_img;
    ImageScale(new_img, orig_img, RESIZE_WIDTH, RESIZE_HEIGHT, EXP_SCREENSHOT_WIDTH, EXP_SCREENSHOT_HEIGHT);
    resized_image.img_ptr = new_img;                                            // store pointer to resized image
    export_data->screenshot_jobj->dobj->mobj->tobj->imagedesc = &resized_image; // replace pointer to imagedesc

    // get curr date
    OSCalendarTime td;
    OSTicksToCalendarTime(OSGetTime(), &td);

    // alloc a buffer to transfer to memcard
    stc_transfer_buf_size = sizeof(ExportHeader) + img_size + sizeof(ExportMenuSettings) + compress_size;
    stc_transfer_buf = calloc(stc_transfer_buf_size);

    // init header
    ExportHeader *header = (ExportHeader *)stc_transfer_buf;
    header->metadata.version = REC_VERS;
    header->metadata.image_width = RESIZE_WIDTH;
    header->metadata.image_height = RESIZE_HEIGHT;
    header->metadata.image_fmt = 4;
    header->metadata.hmn = Fighter_GetExternalID(0);
    header->metadata.hmn_costume = Fighter_GetCostumeID(0);
    header->metadata.cpu = Fighter_GetExternalID(1);
    header->metadata.cpu_costume = Fighter_GetCostumeID(1);
    header->metadata.stage_external = Stage_GetExternalID();
    header->metadata.stage_internal = Stage_ExternalToInternal(header->metadata.stage_external);
    header->metadata.month = td.mon + 1;
    header->metadata.day = td.mday;
    header->metadata.year = td.year;
    header->metadata.hour = td.hour;
    header->metadata.minute = td.min;
    header->metadata.second = td.sec;
    header->lookup.ofst_screenshot = sizeof(ExportHeader);
    header->lookup.ofst_recording = sizeof(ExportHeader) + img_size;
    header->lookup.ofst_menusettings = sizeof(ExportHeader) + img_size + compress_size;

    // copy data to buffer
    // image
    memcpy(stc_transfer_buf + header->lookup.ofst_screenshot, new_img, img_size);
    // menu settings
    ExportMenuSettings *menu_settings = (ExportMenuSettings *)(stc_transfer_buf + header->lookup.ofst_menusettings);
    menu_settings->hmn_mode = LabOptions_Record[OPTREC_HMNMODE].val;
    menu_settings->hmn_slot = LabOptions_Record[OPTREC_HMNSLOT].val;
    menu_settings->cpu_mode = LabOptions_Record[OPTREC_CPUMODE].val;
    menu_settings->cpu_slot = LabOptions_Record[OPTREC_CPUSLOT].val;
    
    // Recording replay versions are forwards and backwards compatible.
    // Since we added the Re-Record option, we cannot export it because then it would crash with an invalid
    // menu setting when importing on a version without the Re-Record setting.
    if (menu_settings->hmn_mode > RECMODE_HMN_PLAYBACK)
        menu_settings->hmn_mode = RECMODE_HMN_PLAYBACK;
    if (menu_settings->cpu_mode > RECMODE_CPU_PLAYBACK)
        menu_settings->cpu_mode = RECMODE_CPU_PLAYBACK;
        
    menu_settings->loop_inputs = LabOptions_Record[OPTREC_LOOP].val;
    menu_settings->auto_restore = LabOptions_Record[OPTREC_AUTORESTORE].val;
    // recording data
    memcpy(stc_transfer_buf + header->lookup.ofst_recording, recording_buffer, compress_size); // compressed recording

    // free compresed data buffer
    HSD_Free(recording_buffer);

    // alloc filename buffer
    export_data->filename_buffer = calloc(32 + 2); // +2 for terminator and cursor

    // initialize memcard menu
    Export_SelCardInit(export_gobj);

    menu_data->custom_gobj = export_gobj;            // set custom gobj
    menu_data->custom_gobj_think = Export_Think;     // set think function
    menu_data->custom_gobj_destroy = Export_Destroy; // set destroy function
}
int Export_Think(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;
    int can_unpause = 0;

    switch (export_data->menu_index)
    {
    case (EXMENU_SELCARD):
    {
        can_unpause = Export_SelCardThink(export_gobj);
        break;
    }
    case (EXMENU_NAME):
    {
        can_unpause = Export_EnterNameThink(export_gobj);
        break;
    }
    case (EXMENU_CONFIRM):
    {
        can_unpause = Export_ConfirmThink(export_gobj);
        break;
    }
    }

    return can_unpause;
}
void Export_Destroy(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;
    MenuData *menu_data = event_vars->menu_gobj->userdata;

    switch (export_data->menu_index)
    {
    case (EXMENU_SELCARD):
    {
        Export_SelCardExit(export_gobj);
        break;
    }
    case (EXMENU_NAME):
    {
        Export_EnterNameExit(export_gobj);
        break;
    }
    }

    // free buffer allocs
    HSD_Free(stc_transfer_buf);
    HSD_Free(export_data->filename_buffer);
    HSD_Free(export_data->scaled_image);

    // destroy gobj
    GObj_Destroy(export_gobj);

    // show menu
    menu_data->custom_gobj = 0;
    menu_data->custom_gobj_think = 0;
    menu_data->custom_gobj_destroy = 0;
}
void Export_SelCardInit(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;
    MenuData *menu_data = event_vars->menu_gobj->userdata;

    // show menu jobjs
    JOBJ_ClearFlags(export_data->memcard_jobj[0], JOBJ_HIDDEN);
    JOBJ_ClearFlags(export_data->memcard_jobj[1], JOBJ_HIDDEN);

    // create text
    Text *text_misc = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_misc = text_misc;
    text_misc->align = 1;
    text_misc->kerning = 1;
    // scale canvas
    text_misc->viewport_scale.X = MENU_CANVASSCALE;
    text_misc->viewport_scale.Y = MENU_CANVASSCALE;

    // create title text
    Text *text_title = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_title = text_title;
    text_title->kerning = 1;
    // scale canvas
    text_title->trans.X = -23;
    text_title->trans.Y = -18;
    text_title->viewport_scale.X = MENU_CANVASSCALE * 2;
    text_title->viewport_scale.Y = MENU_CANVASSCALE * 2;

    // create desc text
    Text *text_desc = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_desc = text_desc;
    text_desc->kerning = 1;
    // scale canvas
    text_desc->trans.X = -23;
    text_desc->trans.Y = 12;
    text_desc->viewport_scale.X = MENU_CANVASSCALE;
    text_desc->viewport_scale.Y = MENU_CANVASSCALE;

    Text_AddSubtext(text_title, 0, 0, "Select a Memory Card"); // add title
    Text_AddSubtext(text_desc, 0, 0, "");                      // add description

    // add dummy text
    Text_AddSubtext(text_misc, -165, 67, "Slot A");
    Text_AddSubtext(text_misc, 165, 67, "Slot B");

    // init memcard inserted status
    for (int i = 0; i < 2; i++)
    {
        export_data->is_inserted[i] = 0;
    }

    // init cursor
    export_data->menu_index = EXMENU_SELCARD;
    export_data->slot = 0;
}
int Export_SelCardThink(GOBJ *export_gobj)
{

    ExportData *export_data = export_gobj->userdata;

    int req_blocks = (divide_roundup(stc_transfer_buf_size, 8192) + 1);

    // get pausing players inputs
    HSD_Pad *pad = PadGetMaster(stc_hmn_controller);
    int inputs = pad->down;

    // update memcard info
    for (int i = 1; i >= 0; i--)
    {
        // probe slot
        u8 is_inserted;

        s32 memSize, sectorSize;
        if (CARDProbeEx(i, &memSize, &sectorSize) == CARD_RESULT_READY)
        {
            // if it was just inserted, get info
            if (export_data->is_inserted[i] == 0)
            {

                // mount card
                stc_memcard_work->is_done = 0;
                if (CARDMountAsync(i, stc_memcard_work->work_area, 0, Memcard_RemovedCallback) == CARD_RESULT_READY)
                {
                    // check card
                    Memcard_Wait();
                    stc_memcard_work->is_done = 0;
                    if (CARDCheckAsync(i, Memcard_RemovedCallback) == CARD_RESULT_READY)
                    {
                        Memcard_Wait();

                        // if we get this far, a valid memcard is inserted
                        is_inserted = 1;
                        SFX_PlayCommon(2);
                        //export_data->slot = i;  // move cursor to this

                        // get free blocks
                        s32 byteNotUsed, filesNotUsed;
                        if (CARDFreeBlocks(i, &byteNotUsed, &filesNotUsed) == CARD_RESULT_READY)
                        {
                            export_data->free_blocks[i] = (byteNotUsed / 8192);
                            export_data->free_files[i] = filesNotUsed;
                        }
                    }
                    else
                        is_inserted = 0;

                    CARDUnmount(i);
                    stc_memcard_work->is_done = 0;
                }
                else
                    is_inserted = 0;
            }
            else
                is_inserted = 1;
        }
        else
            is_inserted = 0;

        export_data->is_inserted[i] = is_inserted;
    }

    if ((inputs & HSD_BUTTON_LEFT) || (inputs & HSD_BUTTON_DPAD_LEFT))
    {
        if (export_data->slot > 0)
        {
            export_data->slot--;
            SFX_PlayCommon(2);
        }
    }

    if ((inputs & HSD_BUTTON_RIGHT) || (inputs & HSD_BUTTON_DPAD_RIGHT))
    {
        if (export_data->slot < 1)
        {
            export_data->slot++;
            SFX_PlayCommon(2);
        }
    }

    int cursor = export_data->slot;
    if ((inputs & HSD_BUTTON_A) || (inputs & HSD_BUTTON_START))
    {
        // ensure it can be saved
        if ((export_data->is_inserted[cursor] == 1) && (export_data->free_files[cursor] >= 1) && (export_data->free_blocks[cursor] >= req_blocks))
        {
            // can save move to next screen
            Export_SelCardExit(export_gobj);

            // init next menu
            Export_EnterNameInit(export_gobj);

            SFX_PlayCommon(1);

            return 0;
        }

        else
            SFX_PlayCommon(3);
    }
    else if (inputs & HSD_BUTTON_B)
    {
        Export_Destroy(export_gobj);

        // play sfx
        SFX_PlayCommon(0);

        return 0;
    }

    // update selection
    Text *text = export_data->text_misc;
    for (int i = 0; i < 2; i++)
    {
        static GXColor white = {255, 255, 255, 255};
        static GXColor yellow = {201, 178, 0, 255};
        GXColor *color;

        // highlight cursor only
        if (export_data->slot == i)
            color = &yellow;
        else
            color = &white;

        Text_SetColor(text, i, color);
    }

    // update description
    Text *text_desc = export_data->text_desc;
    if (export_data->is_inserted[cursor] == 0)
    {
        Text_SetText(text_desc, 0, "No device is inserted in Slot %s.", slots_names[cursor]);
    }
    else if (export_data->free_files[cursor] < 1)
    {
        Text_SetText(text_desc, 0, "The memory card in Slot %s does not \nhave enough free files. 1 free file is \nrequired to save.", slots_names[cursor]);
    }
    else if (export_data->free_blocks[cursor] < req_blocks)
    {
        Text_SetText(text_desc, 0, "The memory card in Slot %s does not \nhave enough free blocks. %d blocks is \nrequired to save.", slots_names[cursor], req_blocks);
    }
    else
    {
        Text_SetText(text_desc, 0, "Slot %s: %d free blocks. %d blocks will be used.", slots_names[cursor], export_data->free_blocks[cursor], req_blocks);
    }
    return 1;
}
void Export_SelCardExit(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;

    // hide menu jobjs
    JOBJ_SetFlags(export_data->memcard_jobj[0], JOBJ_HIDDEN);
    JOBJ_SetFlags(export_data->memcard_jobj[1], JOBJ_HIDDEN);

    Text_Destroy(export_data->text_title);
    Text_Destroy(export_data->text_desc);
    Text_Destroy(export_data->text_misc);
}
void Export_EnterNameInit(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;
    MenuData *menu_data = event_vars->menu_gobj->userdata;

    // show menu jobjs
    JOBJ_ClearFlags(export_data->screenshot_jobj, JOBJ_HIDDEN);
    JOBJ_ClearFlags(export_data->textbox_jobj, JOBJ_HIDDEN);

    // create keyboard text
    Text *text_keyboard = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_keyboard = text_keyboard;
    text_keyboard->align = 1;
    text_keyboard->kerning = 1;
    // scale canvas
    text_keyboard->trans.X = EXP_KEYBOARD_X;
    text_keyboard->trans.Y = EXP_KEYBOARD_Y;
    text_keyboard->viewport_scale.X = MENU_CANVASSCALE * EXP_KEYBOARD_SIZE;
    text_keyboard->viewport_scale.Y = MENU_CANVASSCALE * EXP_KEYBOARD_SIZE;
    // init keyboard
    for (int i = 0; i < 4; i++)
    {
        // iterate through columns
        for (int j = 0; j < 10; j++)
        {
            Text_AddSubtext(text_keyboard, (-(9.0 / 2.0) * 60) + (j * 60), -80 + (i * 60), "");
        }
    }
    export_data->key_cursor[0] = 0;
    export_data->key_cursor[1] = 0;
    export_data->caps_lock = 0;
    Export_EnterNameUpdateKeyboard(export_gobj);

    // create file details
    ExportHeader *header = (ExportHeader *)stc_transfer_buf;
    char *stage_name = stage_names[header->metadata.stage_internal];
    char *hmn_name = Fighter_GetName(header->metadata.hmn);
    char *cpu_name = Fighter_GetName(header->metadata.cpu);
    Text *text_filedetails = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_filedetails = text_filedetails;
    text_filedetails->kerning = 1;
    // scale canvas
    text_filedetails->trans.X = EXP_FILEDETAILS_X;
    text_filedetails->trans.Y = EXP_FILEDETAILS_Y;
    text_filedetails->viewport_scale.X = MENU_CANVASSCALE * EXP_FILEDETAILS_SIZE;
    text_filedetails->viewport_scale.Y = MENU_CANVASSCALE * EXP_FILEDETAILS_SIZE;

    Text_AddSubtext(text_filedetails, 0, 0, "Stage: %s\nHMN: %s\nCPU: %s\n\nSlot %s", stage_name, hmn_name, cpu_name, slots_names[export_data->slot]); // add title

    // create title text
    Text *text_title = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_title = text_title;
    text_title->kerning = 1;
    // scale canvas
    text_title->trans.X = -23;
    text_title->trans.Y = -18;
    text_title->viewport_scale.X = MENU_CANVASSCALE * 2;
    text_title->viewport_scale.Y = MENU_CANVASSCALE * 2;
    Text_AddSubtext(text_title, 0, 0, "Enter File Name");

    // create desc text
    Text *text_desc = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_desc = text_desc;
    text_desc->kerning = 1;
    // scale canvas
    text_desc->trans.X = -23;
    text_desc->trans.Y = 12;
    text_desc->viewport_scale.X = MENU_CANVASSCALE;
    text_desc->viewport_scale.Y = MENU_CANVASSCALE;
    Text_AddSubtext(text_desc, 0, 0, "      A: Select  B: Backspace  Y: Caps");
    Text_AddSubtext(text_desc, 0, 40, "           X: Space  Start: Confirm");

    // create filename
    Text *text_filename = Text_CreateText(2, menu_data->canvas_menu);
    export_data->text_filename = text_filename;
    text_filename->kerning = 1;
    text_filename->use_aspect = 1;
    GXColor filename_color = {225, 225, 225, 255};
    text_filename->color = filename_color;
    // scale canvas
    text_filename->trans.X = EXP_FILENAME_X;
    text_filename->trans.Y = EXP_FILENAME_Y;
    text_filename->aspect.X = EXP_FILENAME_ASPECTX;
    text_filename->aspect.Y = EXP_FILENAME_ASPECTY;
    text_filename->viewport_scale.X = MENU_CANVASSCALE * EXP_FILENAME_SIZE;
    text_filename->viewport_scale.Y = MENU_CANVASSCALE * EXP_FILENAME_SIZE;
    // init filename buffer
    export_data->filename_buffer[0] = '_';
    export_data->filename_buffer[1] = '\0';
    Text_AddSubtext(text_filename, 0, 0, export_data->filename_buffer); // add title

    // init menu variables
    export_data->menu_index = EXMENU_NAME;
    export_data->filename_cursor = 0;
}
int Export_EnterNameThink(GOBJ *export_gobj)
{

    ExportData *export_data = export_gobj->userdata;

    // get pausing players inputs
    HSD_Pad *pad = PadGetMaster(stc_hmn_controller);
    int inputs = pad->repeat;
    int input_down = pad->down;
    u8 *cursor = export_data->key_cursor;
    int update_keyboard = 0;
    int update_filename = 0;
    char *filename_buffer = export_data->filename_buffer;

    // first ensure memcard is still inserted
    s32 memSize, sectorSize;
    if (CARDProbeEx(export_data->slot, &memSize, &sectorSize) != CARD_RESULT_READY)
        goto EXIT;

    // if left
    if ((inputs & HSD_BUTTON_LEFT) || (inputs & HSD_BUTTON_DPAD_LEFT))
    {
        if (cursor[0] > 0)
        {
            cursor[0]--;
        }
        else
        {
            cursor[0] = (10 - 1);
        }
        update_keyboard = 1;
    }
    // if right
    else if ((inputs & HSD_BUTTON_RIGHT) || (inputs & HSD_BUTTON_DPAD_RIGHT))
    {
        if (cursor[0] < (10 - 1))
        {
            cursor[0]++;
        }
        else
        {
            cursor[0] = 0;
        }
        update_keyboard = 1;
    }
    // if up
    else if ((inputs & HSD_BUTTON_UP) || (inputs & HSD_BUTTON_DPAD_UP))
    {
        if (cursor[1] > 0)
        {
            cursor[1]--;
        }
        else
        {
            cursor[1] = (4 - 1);
        }
        update_keyboard = 1;
    }
    // if down
    else if ((inputs & HSD_BUTTON_DOWN) || (inputs & HSD_BUTTON_DPAD_DOWN))
    {
        if (cursor[1] < 4 - 1)
        {
            cursor[1]++;
        }
        else
        {
            cursor[1] = 0;
        }
        update_keyboard = 1;
    }
    // if A
    else if ((inputs & HSD_BUTTON_A))
    {

        // check if any remaining characters
        if (export_data->filename_cursor < 32)
        {

            // get correct set of letters
            char **keyboard_letters = keyboard_rows[export_data->caps_lock];

            // add character to buffer
            filename_buffer[export_data->filename_cursor] = keyboard_letters[cursor[1]][cursor[0]];

            // add cursor and terminator
            filename_buffer[export_data->filename_cursor + 1] = '_';
            filename_buffer[export_data->filename_cursor + 2] = '\0';

            // inc cursor
            export_data->filename_cursor++;

            // update filename
            update_filename = 1;

            // remove caps lock
            export_data->caps_lock = 0;
            update_keyboard = 1;

            SFX_PlayCommon(1);
        }
        else
        {
            SFX_PlayCommon(3);
        }
    }
    else if (inputs & HSD_BUTTON_B)
    {

        // check if can delete
        if (export_data->filename_cursor > 0)
        {
            // dec cursor
            export_data->filename_cursor--;

            // add cursor and terminator
            filename_buffer[export_data->filename_cursor] = '_';
            filename_buffer[export_data->filename_cursor + 1] = '\0';

            // update filename
            update_filename = 1;

            SFX_PlayCommon(0);
        }

        // exit here
        else if (input_down & HSD_BUTTON_B)
        {
        EXIT:
            Export_EnterNameExit(export_gobj);
            Export_SelCardInit(export_gobj);
            SFX_PlayCommon(0);
            return 0;
        }
    }
    if (inputs & HSD_BUTTON_Y)
    {
        export_data->caps_lock ^= 1;
        update_keyboard = 1;

        SFX_PlayCommon(1);
    }
    if (inputs & HSD_BUTTON_X)
    {

        // check if any remaining characters
        if (export_data->filename_cursor < 32)
        {
            // add character to buffer
            filename_buffer[export_data->filename_cursor] = ' ';

            // add cursor and terminator
            filename_buffer[export_data->filename_cursor + 1] = '_';
            filename_buffer[export_data->filename_cursor + 2] = '\0';

            // inc cursor
            export_data->filename_cursor++;

            // update filename
            update_filename = 1;

            SFX_PlayCommon(1);
        }
        else
        {
            TMLOG("max characters!\n");
        }
    }
    if (inputs & HSD_BUTTON_START)
    {
        // at least 1 character
        if (export_data->filename_cursor > 0)
        {
            Export_ConfirmInit(export_gobj);

            // play sfx
            SFX_PlayCommon(1);
        }
        else
        {
            SFX_PlayCommon(3);
        }

        return 0;
    }

    // update keyboard
    if (update_keyboard == 1)
    {
        Export_EnterNameUpdateKeyboard(export_gobj);
        SFX_PlayCommon(2);
    }

    // update filename if changed
    if (update_filename == 1)
    {
        Text_SetText(export_data->text_filename, 0, filename_buffer);
    }

    return 0;
}
void Export_EnterNameExit(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;

    // hide menu jobjs
    JOBJ_SetFlags(export_data->screenshot_jobj, JOBJ_HIDDEN);
    JOBJ_SetFlags(export_data->textbox_jobj, JOBJ_HIDDEN);

    Text_Destroy(export_data->text_title);
    Text_Destroy(export_data->text_desc);
    Text_Destroy(export_data->text_keyboard);
    Text_Destroy(export_data->text_filename);
    Text_Destroy(export_data->text_filedetails);
}
void Export_ConfirmInit(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;
    MenuData *menu_data = event_vars->menu_gobj->userdata;

    // create gobj
    GOBJ *confirm_gobj = GObj_Create(0, 0, 0);
    export_data->confirm_gobj = confirm_gobj;

    // load menu joint
    JOBJ *confirm_jobj = JOBJ_LoadJoint(stc_lab_data->export_popup);
    GObj_AddObject(confirm_gobj, 3, confirm_jobj);                                   // add to gobj
    GObj_AddGXLink(confirm_gobj, GXLink_Common, GXLINK_MENUMODEL, GXPRI_POPUPMODEL); // add gx link

    // create text
    Text *confirm_text = Text_CreateText(2, menu_data->canvas_popup);
    export_data->confirm_text = confirm_text;
    confirm_text->align = 1;
    confirm_text->kerning = 1;
    // scale canvas
    confirm_text->viewport_scale.X = MENU_CANVASSCALE;
    confirm_text->viewport_scale.Y = MENU_CANVASSCALE;
    Text_AddSubtext(confirm_text, 0, -40, "Save File to Slot %s?", slots_names[export_data->slot]);
    int yes_subtext = Text_AddSubtext(confirm_text, -60, 20, "Yes");
    GXColor yellow = {201, 178, 0, 255};
    Text_SetColor(confirm_text, yes_subtext, &yellow);
    Text_AddSubtext(confirm_text, 60, 20, "No");

    export_data->menu_index = EXMENU_CONFIRM;
    export_data->confirm_state = EXPOP_CONFIRM;
    export_data->confirm_cursor = 0;
}
int Export_ConfirmThink(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;

    // get pausing players inputs
    HSD_Pad *pad = PadGetMaster(stc_hmn_controller);
    int inputs = pad->down;

    // if unplugged exit
    s32 memSize, sectorSize;
    if (CARDProbeEx(export_data->slot, &memSize, &sectorSize) != CARD_RESULT_READY)
    {
        Export_ConfirmExit(export_gobj);
        Export_EnterNameExit(export_gobj);

        // play sfx
        SFX_PlayCommon(0);
    }

    switch (export_data->confirm_state)
    {
    case (EXPOP_CONFIRM):
    {

        int update_cursor = 0;

        if ((inputs & HSD_BUTTON_LEFT) || (inputs & HSD_BUTTON_DPAD_LEFT))
        {
            if (export_data->confirm_cursor > 0)
            {
                export_data->confirm_cursor--;
                update_cursor = 1;
            }
        }
        else if ((inputs & HSD_BUTTON_RIGHT) || (inputs & HSD_BUTTON_DPAD_RIGHT))
        {
            if (export_data->confirm_cursor < 1)
            {
                export_data->confirm_cursor++;
                update_cursor = 1;
            }
        }
        else if (inputs & HSD_BUTTON_B)
        {
            Export_ConfirmExit(export_gobj);

            // play sfx
            SFX_PlayCommon(0);

            return 0;
        }
        else if ((inputs & HSD_BUTTON_A) || (inputs & HSD_BUTTON_START))
        {

            // begin save
            if (export_data->confirm_cursor == 0)
            {

                MenuData *menu_data = event_vars->menu_gobj->userdata;

                // free current text
                Text_Destroy(export_data->confirm_text);

                // create text
                Text *confirm_text = Text_CreateText(2, menu_data->canvas_popup);
                export_data->confirm_text = confirm_text;
                confirm_text->align = 1;
                confirm_text->kerning = 1;
                // scale canvas
                confirm_text->viewport_scale.X = MENU_CANVASSCALE;
                confirm_text->viewport_scale.Y = MENU_CANVASSCALE;
                Text_AddSubtext(confirm_text, 0, -20, "");

                export_data->confirm_state = EXPOP_SAVE;

                export_status = EXSTAT_REQSAVE;

                // play sfx
                SFX_PlayCommon(1);

                return 0;
            }
            // go back to keyboard menu
            else
            {
                Export_ConfirmExit(export_gobj);

                // play sfx
                SFX_PlayCommon(0);

                return 0;
            }
        }

        if (update_cursor == 1)
        {
            for (int i = 0; i < 2; i++)
            {
                static GXColor white = {255, 255, 255, 255};
                static GXColor yellow = {201, 178, 0, 255};
                GXColor *color;

                // highlight cursor only
                if (export_data->confirm_cursor == i)
                    color = &yellow;
                else
                    color = &white;

                Text_SetColor(export_data->confirm_text, i + 1, color);
            }

            SFX_PlayCommon(2);
        }
        break;
    }
    case (EXPOP_SAVE):
    {
        // wait for save to finish
        if (Export_Process(export_gobj) == 1)
        {
            Export_ConfirmExit(export_gobj);
            Export_Destroy(export_gobj);

            // play sfx
            SFX_PlayCommon(1);

            return 0;
        }
        break;
    }
    }
    return 0;
}
void Export_ConfirmExit(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;

    GObj_Destroy(export_data->confirm_gobj);
    Text_Destroy(export_data->confirm_text);

    export_data->menu_index = EXMENU_NAME;
}
void Export_EnterNameUpdateKeyboard(GOBJ *export_gobj)
{
    ExportData *export_data = export_gobj->userdata;
    Text *text_keyboard = export_data->text_keyboard;
    u8 *cursor = export_data->key_cursor;

    // get correct set of letters
    char **keyboard_letters = keyboard_rows[export_data->caps_lock];

    // iterate through rows
    for (int i = 0; i < 4; i++)
    {
        // iterate through columns
        for (int j = 0; j < 10; j++)
        {

            int this_subtext = (i * 10) + j;

            // update letter text
            char letter[2];
            letter[0] = keyboard_letters[i][j];
            letter[1] = '\0';
            Text_SetText(text_keyboard, this_subtext, letter);

            // update letter color
            static GXColor white = {255, 255, 255, 255};
            static GXColor yellow = {201, 178, 0, 255};
            GXColor *color;
            // check for cursor
            if ((cursor[0] == j) && (cursor[1] == i))
                color = &yellow;
            else
                color = &white;
            Text_SetColor(text_keyboard, this_subtext, color);
        }
    }
}
int Export_Process(GOBJ *export_gobj)
{

    ExportData *export_data = export_gobj->userdata;
    Text *text = export_data->confirm_text;

    int finished = 0;

    // if snapshot is processing, dont update
    switch (export_status)
    {
    case (EXSTAT_REQSAVE):
    {

        int slot = export_data->slot;

        save_pre_tick = OSGetTick();

        // create filename string
        ExportHeader *header = (ExportHeader *)stc_transfer_buf;
        char filename[32];
        sprintf(filename, tm_filename, header->metadata.month, header->metadata.day, header->metadata.year, header->metadata.hour, header->metadata.minute, header->metadata.second); // generate filename based on date, time, fighters, and stage

        // save file name to metadata
        memcpy(&header->metadata.filename, export_data->filename_buffer, export_data->filename_cursor);

        // check if file exists and delete it
        s32 memSize, sectorSize;
        if (CARDProbeEx(slot, &memSize, &sectorSize) == CARD_RESULT_READY)
        {
            // mount card
            stc_memcard_work->is_done = 0;
            if (CARDMountAsync(slot, stc_memcard_work->work_area, 0, Memcard_RemovedCallback) == CARD_RESULT_READY)
            {
                // check card
                Memcard_Wait();
                stc_memcard_work->is_done = 0;
                if (CARDCheckAsync(slot, Memcard_RemovedCallback) == CARD_RESULT_READY)
                {
                    Memcard_Wait();
                    // get free blocks
                    s32 byteNotUsed, filesNotUsed;
                    if (CARDFreeBlocks(slot, &byteNotUsed, &filesNotUsed) == CARD_RESULT_READY)
                    {
                        // search for file with this name
                        for (int i = 0; i < CARD_MAX_FILE; i++)
                        {
                            CARDStat card_stat;

                            if (CARDGetStatus(slot, i, &card_stat) == CARD_RESULT_READY)
                            {
                                // check company code
                                if (strncmp(os_info->company, card_stat.company, sizeof(os_info->company)) == 0)
                                {
                                    // check game name
                                    if (strncmp(os_info->gameName, card_stat.gameName, sizeof(os_info->gameName)) == 0)
                                    {
                                        // check file name
                                        if (strncmp(filename, card_stat.fileName, sizeof(filename)) == 0)
                                        {
                                            // delete
                                            CARDDeleteAsync(slot, filename, Memcard_RemovedCallback);
                                            stc_memcard_work->is_done = 0;
                                            Memcard_Wait();
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                CARDUnmount(slot);
                stc_memcard_work->is_done = 0;
            }
        }

        // setup save
        memcpy(stc_memcard_info->file_name, &stc_save_name, sizeof(stc_save_name));
        memset(stc_memcard_info->file_desc, '\0', 32);                                                   // fill with spaces
        memcpy(stc_memcard_info->file_desc, export_data->filename_buffer, export_data->filename_cursor); // copy inputted name
        memcard_save.data = stc_transfer_buf;
        memcard_save.x4 = 3;
        memcard_save.size = stc_transfer_buf_size;
        memcard_save.xc = -1;
        Memcard_ReqSaveCreate(slot, filename, &memcard_save, stc_memcard_unk, stc_memcard_info->file_name, stc_lab_data->save_banner, stc_lab_data->save_icon, 0);

        // change status
        export_status = EXSTAT_SAVEWAIT;

        break;
    }
    case (EXSTAT_SAVEWAIT):
    {

        // wait to finish writing
        if (Memcard_CheckStatus() != 11)
        {
            // change state
            export_status = EXSTAT_DONE;
        }
        else
        {
            if (*stc_memcard_write_status == 6)
            {
                Text_SetText(text, 0, "Writing Data...");
            }
            else
            {
                Text_SetText(text, 0, "Creating File");
            }
        }

        break;
    }
    case (EXSTAT_DONE):
    {

        export_status = EXSTAT_NONE;
        finished = 1;

        Text_Destroy(text);
        break;
    }
    }

    return finished;
}
int Export_Compress(u8 *dest, u8 *source, u32 size)
{
    int compress_size = lz77Compress(source, size, dest, 8);
    return compress_size;
}

static void UpdateOverlays(GOBJ *character, EventOption *overlays) {
    FighterData *data = character->userdata;

    int *overlay_running = &stc_overlays_running[data->ply];

    for (OverlayGroup i = 0; i < OVERLAY_COUNT; i++)
    {
        // overlays go from general to specific, so we iterate in reverse
        // to use the most specific overlay possibe.
        int j = OVERLAY_COUNT - i - 1;

        int color_idx = overlays[j].val;
        if (color_idx == 0) continue;

        if (CheckOverlay(character, j))
        {
            Overlay ov = LabValues_OverlayColours[color_idx];

            if (ov.occur_once && *overlay_running == j)
                return;

            memset(&data->color[1], 0, sizeof(ColorOverlay));
            memset(&data->color[0], 0, sizeof(ColorOverlay));

            // Changes the alpha of the double jump overlay based on the number of jump used
            if (j == OVERLAY_JUMPS_USED){
                float max_jumps = (float)data->attr.max_jumps;
                float jumps_used = (float)data->jump.jumps_used;
                float alpha_factor = 1.0 - (max_jumps - jumps_used) / max_jumps;
                ov.color.a *= alpha_factor;
            }

            *overlay_running = j;
            data->color[1].hex = ov.color;
            data->color[1].color_enable = 1;
            data->flags.invisible = ov.invisible;

            if (ov.show_collision)
                data->show_hit = 1;

            if (ov.play_sound)
                SFX_PlayCommon(2);

            return;
        }
    }

    if (*overlay_running != -1) {
        memset(&data->color[1], 0, sizeof(ColorOverlay));
        memset(&data->color[0], 0, sizeof(ColorOverlay));
        data->flags.invisible = 0;
        data->show_hit = LabOptions_General[OPTGEN_HIT].val;
        *overlay_running = -1;
    }
}

static void Stage_SetFODPlatformHeight(int side) {
    int option_idx = side == 0 ? OPTSTAGE_FOD_PLAT_HEIGHT_LEFT : OPTSTAGE_FOD_PLAT_HEIGHT_RIGHT;
    int idx = LabOptions_Stage_FOD[option_idx].val;
    if (idx == 0) return; // random default
    float height = LabValues_FODPlatformHeights[idx];

    GOBJ *platform_gobj = Stage_GetMapGObj(4);
    if (side == 0)
        platform_gobj = platform_gobj->previous;

    GOBJ *stage_gobj = Stage_GetMapGObj(3);
    JOBJ *stage_jobj = stage_gobj->hsd_object;
    JOBJ *plat_jobj = stage_jobj->child->child;
    if (side != 0)
        plat_jobj = plat_jobj->sibling;

    struct FODData { u16 mode, timer; } *data = (void*)((u8*)platform_gobj->userdata + 0xC4);

    data->mode = 1;
    data->timer = 0xFF;

    plat_jobj->trans.Y = height;
    JOBJ_SetMtxDirtySub(plat_jobj);
}

static void Stage_Think(void) {
    GrExternal stage_kind = Stage_GetExternalID();
    if (stage_kind == GRKINDEXT_IZUMI) {
        Stage_SetFODPlatformHeight(0);
        Stage_SetFODPlatformHeight(1);
    }
}

// Think Function that runs after the stage and character's think functions.
// Needed to prevent data from overwritten by the native think functions.
void Event_PostThink(GOBJ *gobj)
{
    GOBJ *hmn = Fighter_GetGObj(0);
    GOBJ *cpu = Fighter_GetGObj(1);

    UpdateOverlays(hmn, LabOptions_OverlaysHMN);
    UpdateOverlays(cpu, LabOptions_OverlaysCPU);

    ActionLog_Think();
    HitboxTrails_Think();
    Stage_Think();
}

// Init Function
void Event_Init(GOBJ *gobj)
{
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *cpu_data = cpu->userdata;
    GObj_AddProc(gobj, Event_PostThink, 20);
    GObj_AddGXLink(gobj, HitboxTrails_GX, 5, 0);

    // Init runtime options...
    
    // recovery options
    EventMenu *recovery_menu = RecoveryMenus[cpu_data->kind];
    LabOptions_CPU[OPTCPU_RECOVERY].menu = recovery_menu;
    LabOptions_CPU[OPTCPU_RECOVERY].disable = recovery_menu == 0;
    
    // enable all recovery options
    if (recovery_menu) {
        for (int i = 0; i < recovery_menu->option_num; ++i)
            recovery_menu->options[i].val = 1;
    }
    
    // advanced counter options
    for (int i = 0; i < ADV_COUNTER_COUNT; ++i) {
        memcpy(
            LabOptions_AdvCounter[i],
            LabOptions_AdvCounter_Default,
            sizeof(LabOptions_AdvCounter_Default)
        );
    }
    
    // action log
    for (int i = 0; i < ACTION_LOG_MAX; ++i) {
        memcpy(
            LabOptions_ActionLog[i],
            LabOptions_ActionLog_Default,
            sizeof(LabOptions_ActionLog_Default)
        );
        LabOptions_ActionLog[i][OPTACTIONLOG_NUMBER].val = i + 1;
        LabOptions_ActionLog[i][OPTACTIONLOG_NUMBER].val_prev = i + 1;
        LabOptions_ActionLog[i][OPTACTIONLOG_ACTION].val = i;
        LabOptions_ActionLog[i][OPTACTIONLOG_ACTION].val_prev = i;
    }
    // init action log display gobj
    GOBJ *action_log_gobj = GObj_Create(0, 0, 0);
    GObj_AddGXLink(action_log_gobj, ActionLog_GX, 5, 0);
    
    // overlays
    memcpy(LabOptions_OverlaysHMN, LabOptions_OverlaysDefault, sizeof(LabOptions_OverlaysDefault));
    memcpy(LabOptions_OverlaysCPU, LabOptions_OverlaysDefault, sizeof(LabOptions_OverlaysDefault));

    // info display
    memcpy(LabOptions_InfoDisplayHMN, LabOptions_InfoDisplayDefault, sizeof(LabOptions_InfoDisplayDefault));
    memcpy(LabOptions_InfoDisplayCPU, LabOptions_InfoDisplayDefault, sizeof(LabOptions_InfoDisplayDefault));
    LabOptions_InfoDisplayHMN[OPTINF_PRESET].OnChange = Lab_ChangeInfoPresetHMN;
    LabOptions_InfoDisplayCPU[OPTINF_PRESET].OnChange = Lab_ChangeInfoPresetCPU;

    // saved options
    Memcard *memcard = stc_memcard;

    // load input display option, resetting if invalid
    if (memcard->TM_LabCPUInputDisplay < LabOptions_General[OPTGEN_INPUT].value_num)
        LabOptions_General[OPTGEN_INPUT].val = memcard->TM_LabCPUInputDisplay;
    else
        memcard->TM_LabCPUInputDisplay = LabOptions_General[OPTGEN_INPUT].val;

    // load frame advance option, resetting if invalid
    u8 advance_btn = memcard->TM_LabFrameAdvanceButton & 0xF;
    u8 decrement_btn = memcard->TM_LabFrameAdvanceButton >> 4;
    
    if (advance_btn < LabOptions_Controls[OPTCTRL_FRAME_ADVANCE].value_num) {
        LabOptions_Controls[OPTCTRL_FRAME_ADVANCE].val = advance_btn;
    } else {
        memcard->TM_LabFrameAdvanceButton &= 0xF0;
        memcard->TM_LabFrameAdvanceButton |= LabOptions_Controls[OPTCTRL_FRAME_ADVANCE].val;
    }

    // load frame decrement option, resetting if invalid
    if (decrement_btn < LabOptions_Controls[OPTCTRL_FRAME_DECREMENT].value_num) {
        LabOptions_Controls[OPTCTRL_FRAME_DECREMENT].val = decrement_btn;
    } else {
        memcard->TM_LabFrameAdvanceButton &= 0x0F;
        memcard->TM_LabFrameAdvanceButton |= LabOptions_Controls[OPTCTRL_FRAME_DECREMENT].val << 4;
    }

    u8 dpad_u = memcard->TM_LabDPadUD & 0xF;
    u8 dpad_d = memcard->TM_LabDPadUD >> 4;

    // load dpad up option, resetting if invalid
    if (dpad_u < LabOptions_Controls[OPTCTRL_DPAD_UP].value_num) {
        LabOptions_Controls[OPTCTRL_DPAD_UP].val = dpad_u;
    } else {
        memcard->TM_LabDPadUD &= 0xF0;
        memcard->TM_LabDPadUD |= LabOptions_Controls[OPTCTRL_DPAD_UP].val;
    }

    // load dpad down option, resetting if invalid
    if (dpad_d < LabOptions_Controls[OPTCTRL_DPAD_DOWN].value_num) {
        LabOptions_Controls[OPTCTRL_DPAD_DOWN].val = dpad_d;
    } else {
        memcard->TM_LabDPadUD &= 0x0F;
        memcard->TM_LabDPadUD |= LabOptions_Controls[OPTCTRL_DPAD_DOWN].val << 4;
    }

    u8 dpad_l = memcard->TM_LabDPadLR & 0xF;
    u8 dpad_r = memcard->TM_LabDPadLR >> 4;

    // load dpad left option, resetting if invalid
    if (dpad_l < LabOptions_Controls[OPTCTRL_DPAD_LEFT].value_num) {
        LabOptions_Controls[OPTCTRL_DPAD_LEFT].val = dpad_l;
    } else {
        memcard->TM_LabDPadLR &= 0xF0;
        memcard->TM_LabDPadLR |= LabOptions_Controls[OPTCTRL_DPAD_LEFT].val;
    }

    // load dpad right option, resetting if invalid
    if (dpad_r < LabOptions_Controls[OPTCTRL_DPAD_RIGHT].value_num) {
        LabOptions_Controls[OPTCTRL_DPAD_RIGHT].val = dpad_r;
    } else {
        memcard->TM_LabDPadLR &= 0x0F;
        memcard->TM_LabDPadLR |= LabOptions_Controls[OPTCTRL_DPAD_RIGHT].val << 4;
    }

    // load overlays, resetting if invalid
    int overlay_save_count = sizeof(memcard->TM_LabSavedOverlays_HMN) / sizeof(OverlaySave);
    for (int i = 0; i < overlay_save_count; ++i) {
        OverlaySave save_hmn = memcard->TM_LabSavedOverlays_HMN[i];
        if (save_hmn.overlay != 0) {
            // ensure valid
            if (
                save_hmn.group < countof(LabOptions_OverlaysHMN)
                && save_hmn.overlay < countof(LabValues_OverlayColours)
            ) {
                LabOptions_OverlaysHMN[save_hmn.group].val = save_hmn.overlay;
            } else {
                memcard->TM_LabSavedOverlays_HMN[i] = (OverlaySave){0};
            }
        }

        OverlaySave save_cpu = memcard->TM_LabSavedOverlays_CPU[i];
        if (save_cpu.overlay != 0) {
            // ensure valid
            if (
                save_cpu.group < countof(LabOptions_OverlaysCPU)
                && save_cpu.overlay < countof(LabValues_OverlayColours)
            ) {
                LabOptions_OverlaysCPU[save_cpu.group].val = save_cpu.overlay;
            } else {
                memcard->TM_LabSavedOverlays_CPU[i] = (OverlaySave){0};
            }
        }
    }

    u32 enabled_osds = memcard->TM_OSDEnabled;
    for (int i = 0; i < LabMenu_OSDs.option_num; i++)
        LabOptions_OSDs[i].val = (enabled_osds >> LabOSD_ID[i]) & 1;

    // character rng options
    {
        CharacterRngOptions hmn_rng_data = character_rng_options[hmn_data->kind];
        CharacterRngOptions cpu_rng_data = character_rng_options[cpu_data->kind];
        if (hmn_rng_data.len != 0 || cpu_rng_data.len != 0) {
            LabOptions_Main[OPTLAB_CHAR_RNG].disable = 0;
            u8 current_option = 0;
            for (int i = 0; i < hmn_rng_data.len; ++i) {
                if (current_option == OPTCHARRNG_MAXCOUNT)
                    assert("too many character rng options");
                LabMenu_CharacterRng.options[current_option++] = hmn_rng_data.options[i];
            }
            // only if cpu is different from hmn
            if (hmn_rng_data.options != cpu_rng_data.options) {
                for (int i = 0; i < cpu_rng_data.len; ++i) {
                    if (current_option == OPTCHARRNG_MAXCOUNT)
                        assert("too many character rng options");
                    LabMenu_CharacterRng.options[current_option++] = cpu_rng_data.options[i];
                }
            }
            LabMenu_CharacterRng.option_num = current_option;
        }
    }

    // stage options
    EventMenu *stage_menu = stage_menus[Stage_GetExternalID()];
    if (stage_menu != NULL) {
        LabOptions_Main[OPTLAB_STAGE].disable = 0;
        LabOptions_Main[OPTLAB_STAGE].menu = stage_menu;
    }

    // Aitch: replace HSD_Randi call in stadium transformation code with lwz r3, TRANSFORMATION_ID_PTR
    // No way around this hack really, we can't fake the transformation well because loading is done immediately after
    // the randi call, so we would have to decompile the entire 50k asm line function and reverse engineer the state machine.
    // Directly overwriting the asm is the best call for now imo.
    // This needs to be done here in init, as dolphin will jit the function when it runs and overwriting won't do anything.
    *(u32*)(0x801d463c) = 0x806d3778;

    event_vars->savestate_saved_while_mirrored = false;
    event_vars->loaded_mirrored = false;

    // get this events assets
    stc_lab_data = Archive_GetPublicAddress(event_vars->event_archive, "lab");

    // Init Info Display
    infodisp_gobj_hmn = InfoDisplay_Init(0);
    infodisp_gobj_cpu = InfoDisplay_Init(1);

    // update to show/hide
    InfoDisplay_Update(infodisp_gobj_hmn, LabOptions_InfoDisplayHMN, Fighter_GetGObj(0), NULL);
    InfoDisplay_Update(infodisp_gobj_cpu, LabOptions_InfoDisplayCPU, Fighter_GetGObj(1), infodisp_gobj_hmn);

    // Init DIDraw
    DIDraw_Init();

    // Init Recording
    Record_Init();

    // Init Input Display
    Inputs_Init();

    // store hsd_update functions
    HSD_Update *hsd_update = stc_hsd_update;
    hsd_update->checkPause = Update_CheckPause;
    hsd_update->checkAdvance = Update_CheckAdvance;

    // determine controllers
    stc_hmn_controller = Fighter_GetControllerPort(hmn_data->ply);
    stc_cpu_controller = (stc_hmn_controller+1) % 4;
    stc_null_controller = (stc_cpu_controller+1) % 4;
    // (a moment's player: whoever presses first on its Ready card, Trials_Claim)
    stc_hmn_claimed = false;
    memset(stc_claim_rest, 0, sizeof(stc_claim_rest));
    event_vars->player_port = 0;

    // set CPU AI to no_act 15
    cpu_data->cpu.ai = 15;

    // change team - homing missiles don't move towards characters on same team
    hmn_data->team = 0;
    cpu_data->team = 1;

    // check to immediately load recording
    if (*onload_fileno != -1)
    {
        int onload_bits = *onload_slot;
        Record_MemcardLoad(onload_bits & TRIAL_ONLOAD_SLOT, *onload_fileno);
        LabOptions_Record[OPTREC_SAVE_LOAD] = Record_Load;
        if (onload_bits & TRIAL_ONLOAD_AUTOSTART)
            Trials_Resume(onload_bits);

        // When we load rwing savestates, we don't want infinite shields by default. This would cause desyncs galore.
        LabOptions_CPU[OPTCPU_SHIELD].val = CPUINFSHIELD_OFF;
    }

    // Aitch: VERY nice for debugging. Please don't remove.
    TMLOG("HMN: %x\tCPU: %x\n", (u32)hmn_data, (u32)cpu_data);
}

// Update Function
// Grey out options that depend on another option, so it is obvious which ones
// are actually in play rather than silently ignored. This lives in Event_Update
// rather than Event_Think because the menu keeps updating while the game is
// paused, and Event_Think does not run then - the rows would only refresh after
// closing and reopening the menu.
static void Lab_UpdateOptionAvailability(void)
{
    // Moments: the Moment row (the menu's last) only for a set of more than
    // one, saying which it is ("2/5"); a single moment, or none, ends at Restart
    EventMenu *moments = &LabMenu_Trials;
    moments->option_num = stc_trials_n > 1 ? OPTTRIAL_COUNT : OPTTRIAL_MOMENT;
    EventOption *row = &LabOptions_Trials[OPTTRIAL_MOMENT];
    row->value_num = stc_trials_n > 1 ? stc_trials_n : 1;
    row->val = stc_trials_cur >= 0 && stc_trials_cur < row->value_num ? stc_trials_cur + 1 : 1;
    sprintf(stc_trial_moment_format, "%%d/%d", row->value_num);
    if (moments->cursor + moments->scroll >= moments->option_num) {
        moments->scroll = 0;
        moments->cursor = moments->option_num - 1;
    }

    int tdi = LabOptions_CPU[OPTCPU_TDI].val;
    int sdi = LabOptions_CPU[OPTCPU_SDIDIR].val;
    int slideoff_on = (tdi == CPUTDI_SLIDEOFF);

    LabOptions_CPU[OPTCPU_SLIDEOFFELSE].disable = !slideoff_on;
    LabOptions_CPU[OPTCPU_DICHANCES].disable = (tdi != CPUTDI_CHANCES);
    LabOptions_CPU[OPTCPU_AIRCHANCES].disable =
        (CPUCounterActionsAir[LabOptions_CPU[OPTCPU_CTRAIR].val] != CPUACT_CHANCES);
    LabOptions_CPU[OPTCPU_SDIGROUNDELSE].disable = (sdi != SDIDIR_TOWARDGROUND);

    int reset_on = LabOptions_Combo[OPTCOMBO_RESET].val;
    int goal = LabOptions_Combo[OPTCOMBO_GOAL].val;
    int rnd_pcnt = LabOptions_Combo[OPTCOMBO_RNDPCNT].val;

    LabOptions_Combo[OPTCOMBO_DELAY].disable = !reset_on;
    LabOptions_Combo[OPTCOMBO_PCNTMIN].disable = !rnd_pcnt;
    LabOptions_Combo[OPTCOMBO_PCNTMAX].disable = !rnd_pcnt;
    LabOptions_Combo[OPTCOMBO_GOALHITS].disable = (goal != COMBOGOAL_HITS);
    LabOptions_Combo[OPTCOMBO_GOALSTREAK].disable = (goal == COMBOGOAL_OFF);
    LabOptions_Combo[OPTCOMBO_SUCCESSOSD].disable = (goal == COMBOGOAL_OFF);

    int dk_on = LabOptions_ComboDK[OPTDK_RANDOMIZE].val;
    int dk_range = (LabOptions_ComboDK[OPTDK_MODE].val == 0);

    LabOptions_ComboDK[OPTDK_MODE].disable = !dk_on;
    LabOptions_ComboDK[OPTDK_MIN].disable = !dk_on || !dk_range;
    LabOptions_ComboDK[OPTDK_MAX].disable = !dk_on || !dk_range;
    LabOptions_ComboDK[OPTDK_OSD].disable = !dk_on;

}

void Event_Update(void)
{
    Lab_UpdateOptionAvailability();

    if (Pause_CheckStatus(1) != 2) {
        float speed = LabOptions_GameSpeeds[LabOptions_General[OPTGEN_SPEED].val];
        HSD_SetSpeedEasy(speed);
    } else {
        HSD_SetSpeedEasy(1.0);
    }

    // Toggle frame advance
    HSD_Pad *pad = PadGetMaster(stc_hmn_controller);
    int frame_advance_mask = 0;
    // (a Trial playing on after its result has D-Down as Reset)
    if (LabOptions_Controls[OPTCTRL_DPAD_DOWN].val == DPAD_D_FRAME_ADVANCE && !Trials_TakesDDown())
        frame_advance_mask = HSD_BUTTON_DPAD_DOWN;
    if (pad->down & frame_advance_mask)
        LabOptions_General[OPTGEN_FRAME].val ^= 1;

    // update DI draw
    DIDraw_Update();

    // update info display
    InfoDisplay_Update(infodisp_gobj_hmn, LabOptions_InfoDisplayHMN, Fighter_GetGObj(0), NULL);
    InfoDisplay_Update(infodisp_gobj_cpu, LabOptions_InfoDisplayCPU, Fighter_GetGObj(1), infodisp_gobj_hmn);

    // Check for savestates
    Savestates_Update();
}

void Event_Think_LabState_Normal(GOBJ *event) {
    // Aitch: TODO - is there a good reason why we need both Record_Think and this function?
    // There could be a priority issue, where we need to call Record_Think after the cpu inputs are decided for whatever reason.
    // I think it makes sense to fold the two into a single function, if possible.
    // Or, call Record_Think from this function rather than it being a callback.

    LabData *eventData = event->userdata;
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *cpu_data = cpu->userdata;
    HSD_Pad *pad = PadGetEngine(hmn_data->pad_index);

    Trials_Think(hmn, cpu);

    static int move_timer = 0;
    const int MOVE_THRESHOLD = 10;
    // Move CPU
    if (lockout_timer > 0)
    {
        lockout_timer--;
    }
    else
    {
        int place_cpu_mask = 0;
        // (a moment's D-Down is Watch your game only on the Ready card, where
        // the game is held and this never runs; playing on after a result,
        // Keep Going, has it as Reset)
        if (LabOptions_Controls[OPTCTRL_DPAD_DOWN].val == DPAD_D_PLACE_CPU && !Trials_Kept())
            place_cpu_mask = HSD_BUTTON_DPAD_DOWN;
    
        if (pad->held & place_cpu_mask)
        {
            move_timer++;
            if (move_timer == MOVE_THRESHOLD)
            {
                // handle timer logic
                move_timer = 0;
                lockout_timer = LOCKOUT_DURATION;

                // ensure CPU is not dead
                if (cpu_data->flags.dead == 0)
                {
                    // ensure player is grounded
                    int isGround = 0;
                    if (hmn_data->phys.air_state == 0)
                    {

                        // check for ground in front of player
                        Vec3 coll_pos;
                        int line_index;
                        int line_kind;
                        Vec3 line_unk;
                        float fromX = (hmn_data->phys.pos.X) + (hmn_data->facing_direction * 16);
                        float toX = fromX;
                        float fromY = (hmn_data->phys.pos.Y + 5);
                        float toY = fromY - 10;
                        isGround = GrColl_RaycastGround(&coll_pos, &line_index, &line_kind, &line_unk, -1, -1, -1, 0, fromX, fromY, toX, toY, 0);
                        if (isGround == 1)
                        {

                            // do this for every subfighter (thanks for complicated code ice climbers)
                            int is_moved = 0;
                            for (int i = 0; i < 2; i++)
                            {
                                GOBJ *this_fighter = Fighter_GetSubcharGObj(cpu_data->ply, i);

                                if (this_fighter != 0)
                                {

                                    FighterData *this_fighter_data = this_fighter->userdata;

                                    if ((this_fighter_data->flags.sleep == 0) && (this_fighter_data->flags.dead == 0))
                                    {

                                        is_moved = 1;

                                        // place CPU here
                                        this_fighter_data->phys.pos = coll_pos;
                                        this_fighter_data->coll_data.ground_index = line_index;

                                        // facing player
                                        this_fighter_data->facing_direction = hmn_data->facing_direction * -1;

                                        // set grounded
                                        this_fighter_data->phys.air_state = 0;
                                        //Fighter_SetGrounded(this_fighter);

                                        // kill velocity
                                        Fighter_KillAllVelocity(this_fighter);

                                        // enter wait
                                        Fighter_EnterWait(this_fighter);

                                        // update ECB
                                        this_fighter_data->coll_data.topN_Curr = this_fighter_data->phys.pos; // move current ECB location to new position
                                        Coll_ECBCurrToPrev(&this_fighter_data->coll_data);
                                        this_fighter_data->cb.Coll(this_fighter);

                                        // update camera box
                                        Fighter_UpdateCameraBox(this_fighter);
                                        this_fighter_data->camera_subject->boundleft_curr = this_fighter_data->camera_subject->boundleft_proj;
                                        this_fighter_data->camera_subject->boundright_curr = this_fighter_data->camera_subject->boundright_proj;

                                        // init CPU logic (for nana's popo position history...)
                                        int cpu_kind = Fighter_GetCPUKind(this_fighter_data->ply);
                                        int cpu_level = Fighter_GetCPULevel(this_fighter_data->ply);
                                        Fighter_CPUInitialize(this_fighter_data, cpu_kind, cpu_level, 0);

                                        // place subfighter in the Z axis
                                        if (this_fighter_data->flags.ms == 1)
                                        {
                                            ftCommonData *ft_common = *stc_ftcommon;
                                            this_fighter_data->phys.pos.Z = ft_common->ms_zjostle_max * -1;
                                        }
                                    }
                                }
                            }

                            if (is_moved == 1)
                            {
                                CPUResetVars();
                            }
                        }
                    }

                    // play SFX
                    if (isGround == 0)
                    {
                        SFX_PlayCommon(3);
                    }
                    else
                    {
                        SFX_Play(221);
                    }
                }
            }
        }
        else
        {
            move_timer = 0;
        }
    }

    int hmn_mode = LabOptions_Record[OPTREC_HMNMODE].val;
    int cpu_mode = LabOptions_Record[OPTREC_CPUMODE].val;

    int cpu_control = false;
    
    HSD_Pad *hmn_pad = PadGetMaster(stc_hmn_controller);
    int sticks = fabs(hmn_pad->fstickX) >= STICK_DEADZONE
        || fabs(hmn_pad->fstickY) >= STICK_DEADZONE
        || fabs(hmn_pad->fsubstickX) >= STICK_DEADZONE
        || fabs(hmn_pad->fsubstickY) >= STICK_DEADZONE;
    int triggers = hmn_pad->ftriggerLeft >= TRIGGER_DEADZONE
        || hmn_pad->ftriggerRight >= TRIGGER_DEADZONE;
    int buttons = hmn_pad->held & (HSD_BUTTON_A | HSD_BUTTON_B | HSD_BUTTON_X | HSD_BUTTON_Y | 
            HSD_BUTTON_DPAD_UP | HSD_TRIGGER_L | HSD_TRIGGER_R | HSD_TRIGGER_Z);
    bool takeover_input = (buttons | triggers | sticks) != 0;
    
    bool fastforwarding = stc_recording_target_frame >= 0;

    int takeover_target;
    if (hmn_mode == RECMODE_HMN_RERECORD)
        takeover_target = TAKEOVER_HMN;
    else if (cpu_mode == RECMODE_CPU_RERECORD)
        takeover_target = TAKEOVER_CPU;
    else
        takeover_target = LabOptions_Record[OPTREC_TAKEOVER].val;

    switch (cpu_mode)
    {
    case (RECMODE_CPU_OFF):
    {
        Fighter_SetSlotType(cpu_data->ply, 1);
        cpu_data->pad_index = stc_cpu_controller;
        CPUThink(event, hmn, cpu);

        break;
    }
    case (RECMODE_CPU_PLAYBACK):
    {
        if (takeover_input && !fastforwarding && takeover_target == TAKEOVER_CPU)
            stc_playback_cancelled_cpu = true;
        
        if (takeover_target != TAKEOVER_CPU && !stc_playback_cancelled_cpu) {
            switch (LabOptions_Record[OPTREC_PLAYBACK_COUNTER].val) {
            case PLAYBACKCOUNTER_OFF:
                break;
            case PLAYBACKCOUNTER_ENDS:
                stc_playback_cancelled_cpu |= Record_PastLastInput(1);
                break;
            case PLAYBACKCOUNTER_ON_HIT_CPU:
                if (
                    (IsHitlagVictim(cpu) && eventData->cpu_lasthit != cpu_data->dmg.atk_instance_hurtby)
                    || CPU_IsGrabbed(cpu, hmn)
                ) {
                    eventData->cpu_countertimer = 0;
                    eventData->cpu_hitnum++;
                    eventData->cpu_lasthit = cpu_data->dmg.atk_instance_hurtby;
                    eventData->cpu_hitkind = HITKIND_DAMAGE;
                }
                
                if (eventData->cpu_hitnum != 0) {
                    CounterInfo info = GetCounterInfo();
                    if (!info.disable) {
                        stc_playback_cancelled_cpu = true;
                        eventData->cpu_state = CPUSTATE_COUNTER;
                    } else if (!InHitstunAnim(cpu_data->state_id) || HitstunEnded(cpu)) {
                        eventData->cpu_countertimer++;
                    }
                }
                
                break;
            case PLAYBACKCOUNTER_ON_HIT_HMN:
                stc_playback_cancelled_cpu |= IsHitlagVictim(hmn);
                break;
            case PLAYBACKCOUNTER_ON_HIT_EITHER:
                stc_playback_cancelled_cpu |= IsHitlagVictim(cpu) || IsHitlagVictim(hmn);
                break;
            }
        }
        
        if (!stc_playback_cancelled_cpu) {
            Fighter_SetSlotType(cpu_data->ply, 0);
            cpu_data->pad_index = stc_cpu_controller;
        } else if (takeover_target == TAKEOVER_CPU) {
            Fighter_SetSlotType(cpu_data->ply, 0);
            cpu_data->pad_index = stc_hmn_controller;
            cpu_control = true;
        } else {
            Fighter_SetSlotType(cpu_data->ply, 1);
            cpu_data->pad_index = stc_cpu_controller;
            CPUThink(event, hmn, cpu);
        }

        break;
    }
    case (RECMODE_CPU_CONTROL):
    case (RECMODE_CPU_RECORD):
    {
        cpu_control = true;

        Fighter_SetSlotType(cpu_data->ply, 0);
        cpu_data->pad_index = stc_hmn_controller;

        break;
    }
    case (RECMODE_CPU_RERECORD):
    {
        cpu_control = true;
        
        Fighter_SetSlotType(cpu_data->ply, 0);
        cpu_data->pad_index = stc_hmn_controller;

        if (takeover_input && takeover_target == TAKEOVER_CPU)
            stc_playback_cancelled_cpu = true;
        
        break;
    }
    }

    if (!cpu_control) {
        if ((hmn_mode == RECMODE_HMN_PLAYBACK || hmn_mode == RECMODE_HMN_RERECORD)
            && (Record_PastLastInput(0) || (takeover_input && takeover_target == TAKEOVER_HMN))
            && !fastforwarding
        ) {
            stc_playback_cancelled_hmn = true;
        }

        if (stc_playback_cancelled_hmn || hmn_mode != RECMODE_HMN_PLAYBACK)
            hmn_data->pad_index = stc_hmn_controller;
        else
            hmn_data->pad_index = stc_null_controller;
    } else {
        hmn_data->pad_index = stc_null_controller;
    }

    for (int i = 0; i < REC_SLOTS; i++) {
        int slot_menu_idx = OPTSLOTCHANCE_1 + i;

        // if slot newly created

        if (rec_data.hmn_inputs[i]->num != 0 && LabOptions_SlotChancesHMN[slot_menu_idx].disable) {
            s16 *chances[REC_SLOTS];
            int chance_count = EnabledSlotChances(LabOptions_SlotChancesHMN, chances);

            LabOptions_SlotChancesHMN[slot_menu_idx].disable = 0;
            if (chance_count) {
                LabOptions_SlotChancesHMN[slot_menu_idx].val = 100 / chance_count;
                chances[chance_count++] = &LabOptions_SlotChancesHMN[slot_menu_idx].val;
                DistributeChances(chances, chance_count);
            } else {
                LabOptions_SlotChancesHMN[slot_menu_idx].val = 100;
            }
        }

        if (rec_data.cpu_inputs[i]->num != 0 && LabOptions_SlotChancesCPU[slot_menu_idx].disable) {
            s16 *chances[REC_SLOTS];
            int chance_count = EnabledSlotChances(LabOptions_SlotChancesCPU, chances);

            LabOptions_SlotChancesCPU[slot_menu_idx].disable = 0;
            if (chance_count) {
                LabOptions_SlotChancesCPU[slot_menu_idx].val = 100 / chance_count;
                chances[chance_count++] = &LabOptions_SlotChancesCPU[slot_menu_idx].val;
                DistributeChances(chances, chance_count);
            } else {
                LabOptions_SlotChancesCPU[slot_menu_idx].val = 100;
            }
        }
    }
}

// Think Function
void Event_Think(GOBJ *event)
{
    // Save a minor state at event start, so people can reset if they SD.
    // This cannot be done in Event_Init, so we do it here.
    if (!event_vars->savestate->is_exist) {
        event_vars->Savestate_Save_v1(event_vars->savestate, Savestate_Silent);
        stc_personal_is_rec = false;
        event_vars->savestate_saved_while_mirrored = event_vars->loaded_mirrored;
    }

    if (ActionLog_IsShowing())
        Match_HideTimer();
    else
        Match_ShowTimer();
    
    LabData *eventData = event->userdata;

    Lab_CustomOSDsThink();

    // get fighter data
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *cpu_data = cpu->userdata;
    HSD_Pad *pad = PadGetEngine(hmn_data->pad_index);
    
    // We allow negative values to track how long we have not been in lockout for.
    // If the CPU is in hitlag, do not finish the lockout. This prevents insta techs
    // when the tech windows is the 1f between hitlag and knockdown.
    if (cpu_data->flags.hitlag == 0 || eventData->cpu_tech_lockout > 2)
        eventData->cpu_tech_lockout--;

    Lab_RecordKnockdownMoves(hmn_data);

    // remember a recent roll, for slideoff DI
    if (Lab_IsRollState(cpu_data->state_id))
        slideoff_roll_window = SLIDEOFF_ROLL_WINDOW;
    else if (slideoff_roll_window > 0)
        slideoff_roll_window--;

    // Disable the D-pad up button according to the OPTGEN_TAUNT value
    if (LabOptions_Controls[OPTCTRL_DPAD_UP].val == DPAD_U_DISABLED)
    {
        pad->held &= ~PAD_BUTTON_DPAD_UP;
    }

    // lock percent if enabled
    if (LabOptions_CPU[OPTCPU_LOCKPCNT].val)
    {
        cpu_data->dmg.percent = cpu_locked_percent;
        Fighter_SetHUDDamage(1, cpu_locked_percent);
    }

    if (LabOptions_General[OPTGEN_HMNPCNTLOCK].val)
    {
        hmn_data->dmg.percent = hmn_locked_percent;
        Fighter_SetHUDDamage(0, hmn_locked_percent);
    }        

    // update menu's percent
    LabOptions_General[OPTGEN_HMNPCNT].val = hmn_data->dmg.percent;
    LabOptions_CPU[OPTCPU_PCNT].val = cpu_data->dmg.percent;

    Lab_ComboResetThink(hmn, hmn_data, cpu, cpu_data, eventData);
    
    // reset stale moves
    if (LabOptions_General[OPTGEN_STALE].val == 0)
    {
        for (int i = 0; i < 6; i++)
        {
            // check if fighter exists
            GOBJ *fighter = Fighter_GetGObj(i);
            if (fighter != 0)
            {
                // reset stale move table
                int *staleMoveTable = Fighter_GetStaleMoveTable(i);
                memset(staleMoveTable, 0, 0x2C);
            }
        }
    }

    // apply intangibility
    if (LabOptions_CPU[OPTCPU_INTANG].val == 1)
    {
        cpu_data->flags.no_reaction_always = 1;
        cpu_data->flags.nudge_disable = 1;
        cpu_data->grab.vuln = 0x1FF;
        cpu_data->dmg.percent = 0;
        Fighter_SetHUDDamage(cpu_data->ply, 0);

        // if new state, apply colanim
        if (cpu_data->TM.state_frame <= 1)
        {
            Fighter_ColAnim_Apply(cpu_data, INTANG_COLANIM, 0);
        }
    }
    else
    {
        cpu_data->flags.no_reaction_always = 0;
        cpu_data->flags.nudge_disable = 0;
    }

    // apply invisibility
    if (IsTechAnim(cpu_data->state_id)) {
        // get distinguishable frame from lookup table
        u32 char_id = cpu_data->kind;
        if (char_id >= countof(tech_frame_distinguishable))
            assert("invalid character kind causing read out of bounds");

        int frame_distinguishable = tech_frame_distinguishable[char_id];

        // apply if tech anim is after distinguishable frame and invulnerable
        if (frame_distinguishable != -1) {
            // state frame is 0-indexed but frame distinguishable is 1-indexed, so add 1
            int state_frame = cpu_data->TM.state_frame + 1;

            int invisible = LabOptions_Tech[OPTTECH_INVISIBLE].val;
            if (invisible) {
                int delay = LabOptions_Tech[OPTTECH_INVISIBLE_DELAY].val;
                int after = state_frame > frame_distinguishable + delay;
                cpu_data->flags.invisible = after && state_frame < 20;
            }

            int sound = LabOptions_Tech[OPTTECH_SOUND].val;
            if (sound && state_frame == frame_distinguishable)
                SFX_Play(287); // 249 also ok
        }
    }

    // update shield deterioration
    int inf_shield = 0;
    switch (LabOptions_CPU[OPTCPU_SHIELD].val)
    {
        case CPUINFSHIELD_OFF:
            break;
        case CPUINFSHIELD_UNTIL_HIT:
            inf_shield = eventData->cpu_hitshield == 0;
            break;
        case CPUINFSHIELD_ON:
            inf_shield = 1;
            break;
    }

    if (inf_shield)
    {
        int health = LabOptions_CPU[OPTCPU_SHIELDHEALTH].val;
        for (int i = 0; i < 6; i++)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                GOBJ *fighter = Fighter_GetSubcharGObj(i, ch);
                if (fighter == 0) continue;
                FighterData *data = fighter->userdata;
                data->shield.health = health;
            }
        }
    }
    
    if (LabOptions_CPU[OPTCPU_SET_POS].OnSelect == Lab_FinishMoveCPU) {
        // set CPU position

        if (cpu_data->phys.air_state == 0) // if is grounded
            Fighter_EnterFall(cpu);

        Fighter_KillAllVelocity(cpu);
        cpu_data->phys.pos.Y += cpu_data->attr.gravity; // remove small initial gravity delta

        HSD_Pad *pad = PadGetMaster(stc_hmn_controller);
        cpu_data->phys.pos.X += pad->fstickX * 1.5;
        cpu_data->phys.pos.Y += pad->fstickY * 1.5;
    } else if (LabOptions_CPU[OPTCPU_CTRL_BY].val != CTRLBY_NONE) {
        // cpu controlled by another port

        int port = LabOptions_CPU[OPTCPU_CTRL_BY].val - CTRLBY_PORT_1;
        Fighter_SetSlotType(cpu_data->ply, 0);
        cpu_data->pad_index = port;
    } else {
        // normal cpu

        Event_Think_LabState_Normal(event);
    }
}

void ActionLog_Think(void) {
    GOBJ *hmn = Fighter_GetGObj(0);
    FighterData *hmn_data = hmn->userdata;

    u8 action_idx = 0;
    bool start = false;
    HSD_Pad *pad = PadGetEngine(hmn_data->pad_index);
    for (u8 i = 0; i < ACTION_LOG_MAX; ++i) {
        int state_id = LabOptions_ActionLog[i][OPTACTIONLOG_STATE].val;
        int state_frame = LabOptions_ActionLog[i][OPTACTIONLOG_FRAME].val;
        int lstick_x = LabOptions_ActionLog[i][OPTACTIONLOG_LSTICK_X].val;
        int lstick_y = LabOptions_ActionLog[i][OPTACTIONLOG_LSTICK_Y].val;
        int ff = LabOptions_ActionLog[i][OPTACTIONLOG_FASTFALL].val;
        int iasa = LabOptions_ActionLog[i][OPTACTIONLOG_IASA].val;

        if (
            hmn_data->state_id == state_id
            && hmn_data->TM.state_frame >= state_frame
            && (
                (lstick_x <= 0 && pad->stickX <= lstick_x)
                || (lstick_x >= 0 && pad->stickX >= lstick_x)
            )
            && (
                (lstick_y <= 0 && pad->stickY <= lstick_y)
                || (lstick_y >= 0 && pad->stickY >= lstick_y)
            )
            && (!ff || hmn_data->flags.is_fastfall)
            && (!iasa || CheckIASA(hmn_data))
        ) {
            action_idx = LabOptions_ActionLog[i][OPTACTIONLOG_ACTION].val;
            start = action_idx == 0; // the special 0 action resets log
        }
    }
    if (start) {
        action_log_cur = 0;
        memset(action_log, 0, sizeof(action_log));
    } else if (action_log_cur < countof(action_log)) {
        action_log[action_log_cur++] = action_idx;
    }
}

void ActionLog_GX(GOBJ *gobj, int pass) {
    if (pass == 2 && ActionLog_IsShowing()) {
        char *key_names[ACTION_LOG_MAX];
        GXColor key_colours[ACTION_LOG_MAX];

        int key_count = 0;
        for (int i = 0; i < ACTION_LOG_MAX; ++i) {
            EventOption *page = LabOptions_ActionLog[i];
            if (page[OPTACTIONLOG_STATE].val && page[OPTACTIONLOG_ACTION].val) {
                key_names[key_count] = action_log_state_name_buffers[i];
                key_colours[key_count] = action_colors[page[OPTACTIONLOG_ACTION].val];
                key_count++;
            }
        }

        event_vars->HUD_DrawActionLogBar(action_log, action_colors, countof(action_log));
        event_vars->HUD_DrawActionLogKey(key_names, key_colours, key_count);
    }
}

static HitboxTrail *HitboxTrails_Add(void) {
    HitboxTrail *trail = &hitbox_trails[hitbox_trail_i];
    hitbox_trail_i = (hitbox_trail_i + 1) % countof(hitbox_trails);
    return trail;
}

static GXColor HitboxTrails_Color(int dmg) {
    u8 r = 255;
    u8 g = 128 - (u8)(dmg * 10) / 2;
    u8 b = g;
    return (GXColor) { r, g, b, 200 };
}

void HitboxTrails_Think(void) {
    if (!LabOptions_HitboxTrails[OPTHITBOXTRAILS_ENABLED].val)
        return;

    for (int ply = 0; ply < 4; ++ply) {
        GOBJ *ft = Fighter_GetGObj(ply);
        if (!ft) continue;

        FighterData *ft_data = ft->userdata;
        for (u32 hit_i = 0; hit_i < countof(ft_data->hitbox); ++hit_i) {
            ftHit *hit = &ft_data->hitbox[hit_i];
            if (!hit->active) continue;
            
            GXColor color = HitboxTrails_Color(hit->dmg);

            int overlay_idx = stc_overlays_running[ply];
            if (overlay_idx >= 0) {
                if (ply == 0)
                    color = LabValues_OverlayColours[LabOptions_OverlaysHMN[overlay_idx].val].color;
                else if (ply == 1)
                    color = LabValues_OverlayColours[LabOptions_OverlaysCPU[overlay_idx].val].color;
            }

            *HitboxTrails_Add() = (HitboxTrail) {
                .a = hit->pos_prev,
                .b = hit->pos,
                .size = hit->size,
                .color = color,
                .frame_created = event_vars->game_timer,
            };
        }
    }

    for (GOBJ *gobj = (*stc_gobj_lookup)[MATCHPLINK_ITEM]; gobj; gobj = gobj->next) {
        ItemData *item = gobj->userdata;

        for (u32 hit_i = 0; hit_i < countof(item->hitbox); ++hit_i) {
            itHit *hit = &item->hitbox[hit_i];
            if (!hit->active) continue;

            *HitboxTrails_Add() = (HitboxTrail) {
                .a = hit->pos_prev,
                .b = hit->pos,
                .size = hit->size,
                .color = HitboxTrails_Color(hit->dmg),
                .frame_created = event_vars->game_timer,
            };
        }
    }
}

void HitboxTrails_GX(GOBJ *gobj, int pass) {
    if (!LabOptions_HitboxTrails[OPTHITBOXTRAILS_ENABLED].val)
        return;

    int decay_const = LabValues_HitboxTrailDecayConst[LabOptions_HitboxTrails[OPTHITBOXTRAILS_DECAY].val];
    int decay_factor = LabValues_HitboxTrailDecayFactor[LabOptions_HitboxTrails[OPTHITBOXTRAILS_DECAY].val];

    if (pass == 2) {
        int game_timer = event_vars->game_timer;

        for (u32 i = 0; i < countof(hitbox_trails); ++i) {
            HitboxTrail *hit = &hitbox_trails[i];
            if (hit->size == 0) continue;
            if (hit->frame_created > event_vars->game_timer) continue;

            static GXColor hit_ambient = {0, 0, 0, 0};
            GXColor hit_diffuse = hit->color;

            int elapsed = game_timer - hit->frame_created;
            int fade = (elapsed - decay_const) * decay_factor;
            if (fade < 0) fade = 0;
            if (fade >= hit_diffuse.a) continue;
            hit_diffuse.a -= fade;

            Develop_DrawSphere(hit->size, &hit->a, &hit->b, &hit_diffuse, &hit_ambient);
        }
    }
}

CounterInfo GetCounterInfo(void) {
    LabData *eventData = event_vars->event_gobj->userdata;
    CounterInfo info = {0};
    
    // determine counter logic
    EventOption *adv_options = NULL;
    int logic = CTRLOGIC_DEFAULT;
    
    int hitidx = eventData->cpu_hitnum - 1;
    if (hitidx < 0) {
        hitidx = 0;
        OSReport("cpu_hitnum not incremented!\n");
    }
    
    if (hitidx < ADV_COUNTER_COUNT) {
        adv_options = LabOptions_AdvCounter[hitidx];
        logic = adv_options[OPTCTR_LOGIC].val;
    }
    
    // get default action
    info.counter_delay = LabOptions_CPU[OPTCPU_CTRFRAMES].val;
    if (eventData->cpu_hitkind == HITKIND_SHIELD) {
        int ctr = LabOptions_CPU[OPTCPU_CTRSHIELD].val;
        info.action_id = CPUCounterActionsShield[ctr];
    } else if (eventData->cpu_groundstate == 0) {
        int ctr = LabOptions_CPU[OPTCPU_CTRGRND].val;
        info.action_id = CPUCounterActionsGround[ctr];
    } else {
        int ctr = LabOptions_CPU[OPTCPU_CTRAIR].val;
        info.action_id = CPUCounterActionsAir[ctr];
    }
    
    // find action and delay for this hit
    if (info.action_id == CPUACT_RANDOMADV) {
        // ignore custom logic
    } else if (logic == CTRLOGIC_DEFAULT) {
        // do nothing, use default action
    } else if (logic == CTRLOGIC_DISABLED) {
        info.disable = 1;
    } else if (logic == CTRLOGIC_CUSTOM) {
        if (eventData->cpu_hitkind == HITKIND_SHIELD) {
            info.counter_delay = adv_options[OPTCTR_DELAYSHIELD].val;
            int ctr = adv_options[OPTCTR_CTRSHIELD].val;
            info.action_id = CPUCounterActionsShield[ctr];
        } else if (eventData->cpu_groundstate == 0) {
            info.counter_delay = adv_options[OPTCTR_DELAYGRND].val;
            int ctr = adv_options[OPTCTR_CTRGRND].val;
            info.action_id = CPUCounterActionsGround[ctr];
        } else {
            info.counter_delay = adv_options[OPTCTR_DELAYAIR].val;
            int ctr = adv_options[OPTCTR_CTRAIR].val;
            info.action_id = CPUCounterActionsAir[ctr];
        }
    } else {
        assert("invalid counter logic");
    }
    
    if (info.action_id == CPUACT_CHANCES)
        info.action_id = Lab_AirChanceAction();

    if (eventData->cpu_countertimer < info.counter_delay)
        info.disable = 1;

    return info;
}

// Initial Menu
EventMenu *Event_Menu = &LabMenu_Main;

// helper fns ######################################################

static int IsTechAnim(int state) {
    return state == ASID_PASSIVE || state == ASID_PASSIVESTANDF || state == ASID_PASSIVESTANDB;
}

// Clean up percentages so the total is 100, evenly distributing the change.
static void DistributeChances(s16 *chances[], unsigned int chance_count) {
    if (chance_count == 0) return;

    int sum = 0;
    for (u32 t = 0; t < chance_count; ++t)
        sum += *chances[t];

    int delta = 100 - sum;
    int change;
    if (sum > 100) { change = -1; } else { change = 1; }

    // Aitch: We could always start on the first chance, but when adding a new slot we should distribute starting
    // on the largest (if decreasing) or smallest (if increasing) option.
    // This fixes percents when rounding: for example, three options will have chances 33, 33, and 34.
    // When we add a new event to this, if we always start on the first option,
    // then the resulting percents will be 24, 25, 25, 26.
    // When we start on the largest/smallest option then they will all be 25 as expected.
    int option = 0;
    int min = 999;
    for (u32 t = 0; t < chance_count; ++t) {
        int check = (int)*chances[t] * change;
        if (check < min) {
            min = check;
            option = t;
        }
    }

    // Keep adding/removing from next option until all needed change to revert to 100% is applied.
    // Algorithm is pretty garbage, but it should be quick enough.
    while (delta)
    {
        s16 *opt_val = chances[option];
        int prev_chance = (int)*opt_val;
        int new_chance = prev_chance + change;

        if (0 <= new_chance && new_chance <= 100) {
            *opt_val = new_chance;
            delta -= change;
        }

        option = (option + 1) % chance_count;
    }
}

// Clean up percentages so the total is always 100.
// The next percentage is modified.
static void ReboundChances(s16 *chances[], unsigned int chance_count, int just_changed_option) {
    if (chance_count == 0) return;

    int sum = 0;
    for (u32 t = 0; t < chance_count; ++t)
        sum += *chances[t];

    int delta = 100 - sum;
    // keep adding/removing from next option chance until all needed change to revert to 100% is applied
    while (delta)
    {
        int rebound_option = (just_changed_option + 1) % chance_count;

        s16 *opt_val = chances[rebound_option];
        int prev_chance = (int)*opt_val;

        int new_chance = prev_chance + delta;
        if (new_chance < 0) {
            *opt_val = 0;
            delta = new_chance;
        } else if (new_chance > 100) {
            *opt_val = 100;
            delta = new_chance - 100;
        } else {
            *opt_val = (u16)new_chance;
            delta = 0;
        }

        just_changed_option = rebound_option;
    }
}

static int pow_n(int x, int n)
{
    int res = 1;
    for (; n; n--)
        res *= x;
    return res;
}

// lz77 functions credited to https://github.com/andyherbert/lz1
static u32 lz77Compress(u8 *uncompressed_text, u32 uncompressed_size, u8 *compressed_text, u8 pointer_length_width)
{
    u16 pointer_pos, temp_pointer_pos, output_pointer, pointer_length, temp_pointer_length;
    u32 compressed_pointer, output_size, coding_pos, output_lookahead_ref, look_behind, look_ahead;
    u16 pointer_pos_max, pointer_length_max;
    pointer_pos_max = pow_n(2, 16 - pointer_length_width);
    pointer_length_max = pow_n(2, pointer_length_width);

    *((u32 *)compressed_text) = uncompressed_size;
    *(compressed_text + 4) = pointer_length_width;
    compressed_pointer = output_size = 5;

    for (coding_pos = 0; coding_pos < uncompressed_size; ++coding_pos)
    {
        pointer_pos = 0;
        pointer_length = 0;
        for (temp_pointer_pos = 1; (temp_pointer_pos < pointer_pos_max) && (temp_pointer_pos <= coding_pos); ++temp_pointer_pos)
        {
            look_behind = coding_pos - temp_pointer_pos;
            look_ahead = coding_pos;
            for (temp_pointer_length = 0; uncompressed_text[look_ahead++] == uncompressed_text[look_behind++]; ++temp_pointer_length)
                if (temp_pointer_length == pointer_length_max)
                    break;
            if (temp_pointer_length > pointer_length)
            {
                pointer_pos = temp_pointer_pos;
                pointer_length = temp_pointer_length;
                if (pointer_length == pointer_length_max)
                    break;
            }
        }
        coding_pos += pointer_length;
        if ((coding_pos == uncompressed_size) && pointer_length)
        {
            output_pointer = (pointer_length == 1) ? 0 : ((pointer_pos << pointer_length_width) | (pointer_length - 2));
            output_lookahead_ref = coding_pos - 1;
        }
        else
        {
            output_pointer = (pointer_pos << pointer_length_width) | (pointer_length ? (pointer_length - 1) : 0);
            output_lookahead_ref = coding_pos;
        }
        *((u16 *)(compressed_text + compressed_pointer)) = output_pointer;
        compressed_pointer += 2;
        *(compressed_text + compressed_pointer++) = *(uncompressed_text + output_lookahead_ref);
        output_size += 3;
    }

    return output_size;
}

static u32 lz77Decompress(u8 *compressed_text, u8 *uncompressed_text)
{
    u8 pointer_length_width;
    u16 input_pointer, pointer_length, pointer_pos, pointer_length_mask;
    u32 compressed_pointer, coding_pos, pointer_offset, uncompressed_size;

    uncompressed_size = *((u32 *)compressed_text);
    pointer_length_width = *(compressed_text + 4);
    compressed_pointer = 5;

    pointer_length_mask = pow_n(2, pointer_length_width) - 1;

    for (coding_pos = 0; coding_pos < uncompressed_size; ++coding_pos)
    {
        input_pointer = *((u16 *)(compressed_text + compressed_pointer));
        compressed_pointer += 2;
        pointer_pos = input_pointer >> pointer_length_width;
        pointer_length = pointer_pos ? ((input_pointer & pointer_length_mask) + 1) : 0;
        if (pointer_pos)
            for (pointer_offset = coding_pos - pointer_pos; pointer_length > 0; --pointer_length)
                uncompressed_text[coding_pos++] = uncompressed_text[pointer_offset++];
        *(uncompressed_text + coding_pos) = *(compressed_text + compressed_pointer++);
    }

    return coding_pos;
}

// adapted from decomp github.com/doldecomp/melee/blob/7f0e2ddb83fa974b64b05d0a7e5b374cf12c0541/src/melee/ft/ftwalljump.c
static bool CanWalljump(GOBJ* fighter) {
    FighterData *fighter_data = fighter->userdata;
    CollData* coll_data = &fighter_data->coll_data;

    return fighter_data->flags.can_walljump && (coll_data->envFlags & ((1u << 11) | (1u << 5))) != 0;
}

static bool CheckHasJump(GOBJ *g) {
    FighterData *data = g->userdata;
    int max_jumps = data->attr.max_jumps;
    int jumps_used = data->jump.jumps_used;

    return jumps_used < max_jumps;
}
