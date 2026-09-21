#include "events.h"
#include "practice.h"
#include <stddef.h>

// Melee Lab edition, the practice loop: boot straight into what Melee Lab asked
// for, and keep a tally of how it goes on the card for Melee Lab to read after
// Dolphin closes. Part of the event menu file, which stays loaded from boot to
// power off, so everything here lives through every scene change.
//
// Nothing happens unless the request file is on the card: started from the
// menus, this edition behaves exactly as before.

// Event Mode's major scene (Scene.EventMode in ASM/Globals.s). Its first minor
// is the CSS; the event select screen is part of the main menu.
#define PRACTICE_MAJOR_EVENT 0x2B

// The import screen's hand-off to the Lab, the same bits the Lab's Trials use
// (TRIAL_ONLOAD_* in lab_common.h, which is the Lab's own header).
static s8 *stc_onload_fileno = R13_OFFSET(-0x4670);
static s8 *stc_onload_slot = R13_OFFSET(-0x466F);
#define ONLOAD_GONEXT 0x08
#define ONLOAD_MODE_SHIFT 4
#define ONLOAD_AUTOSTART 0x40

char *GetEventName(int page, int event);
int GetPageEventNum(int page);
int GetPageNum(void);

static PracticeFile stc_practice;
static int stc_practice_on = false;     // a request was on the card at boot
static int stc_practice_dirty = false;  // results not written yet
static int stc_practice_idle = 0;       // frames nobody has touched a controller
static int stc_practice_row = -1;       // what is being practised now
static int stc_practice_css = false;    // pick the event's fighter on the CSS ourselves
static EventDesc *stc_practice_staged = NULL; // an event whose stage we set, to put back

// The card library's work area (CARD_WORKAREA_SIZE, 5 blocks) and the file's
// buffer, both our own. Melee's work area pointer is only set up in some scenes:
// in an event other than the Lab it is NULL, and mounting with it froze the game.
// Offset by hand to 32 bytes, which the card's DMA needs and a static in a
// relocated file isn't promised.
#define PRACTICE_WORKAREA (5 * 8192)
static u8 stc_practice_work_raw[PRACTICE_WORKAREA + 32];
static u8 stc_practice_buf_raw[PRACTICE_SIZE + 32];

static void *Practice_WorkArea(void)
{
    return (void *)(((u32)stc_practice_work_raw + 31) & ~31);
}

static u8 *Practice_Buffer(void)
{
    return (u8 *)(((u32)stc_practice_buf_raw + 31) & ~31);
}

static void Practice_Wait(void)
{
    while (stc_memcard_work->is_done == 0)
        blr2();
}

// the same mount the Lab's import does, with our own work area
static int Practice_Mount(int slot)
{
    s32 mem_size, sector_size;
    if (CARDProbeEx(slot, &mem_size, &sector_size) != CARD_RESULT_READY)
        return false;
    stc_memcard_work->is_done = 0;
    if (CARDMountAsync(slot, Practice_WorkArea(), 0, Memcard_RemovedCallback) != CARD_RESULT_READY)
        return false;
    Practice_Wait();
    stc_memcard_work->is_done = 0;
    if (CARDCheckAsync(slot, Memcard_RemovedCallback) != CARD_RESULT_READY) {
        CARDUnmount(slot);
        stc_memcard_work->is_done = 0;
        return false;
    }
    Practice_Wait();
    return true;
}

static void Practice_Unmount(int slot)
{
    CARDUnmount(slot);
    stc_memcard_work->is_done = 0;
}

// the whole file, at boot
static int Practice_Transfer(int write)
{
    int ok = false;
    CARDFileInfo info;
    if (CARDOpen(0, PRACTICE_FILENAME, &info) != CARD_RESULT_READY)
        return false;
    u8 *buffer = Practice_Buffer();
    if (write) {
        memcpy(buffer, &stc_practice, PRACTICE_SIZE);
        ok = CARDWrite(&info, buffer, PRACTICE_SIZE, 0) == CARD_RESULT_READY;
    } else {
        ok = CARDRead(&info, buffer, PRACTICE_SIZE, 0) == CARD_RESULT_READY;
        if (ok)
            memcpy(&stc_practice, buffer, PRACTICE_SIZE);
    }
    CARDClose(&info);
    return ok;
}

// At boot, waiting on the card is fine - nothing is on screen yet.
static void Practice_WriteNow(void)
{
    stc_practice.res.writes++;
    if (Practice_Mount(0)) {
        Practice_Transfer(true);
        Practice_Unmount(0);
    }
    stc_practice_dirty = false;
    stc_practice_idle = 0;
}

// Anywhere else a write goes in steps, one per frame, so the game never stands
// still waiting on the card (a whole write is about 20 frames of card time).
enum PracticeWriteState
{
    PW_IDLE,
    PW_MOUNT,
    PW_CHECK,
    PW_WRITE,
};
static int stc_pw_state = PW_IDLE;
static volatile int stc_pw_done = 0;
static volatile s32 stc_pw_result = 0;
static CARDFileInfo stc_pw_info;

static void Practice_CardDone(s32 chan, s32 result)
{
    stc_pw_result = result;
    stc_pw_done = 1;
}

static void Practice_WriteStart(void)
{
    if (stc_pw_state != PW_IDLE)
        return;                   // one at a time; the dirty flag brings the next
    if (Memcard_CheckStatus() == 11)
        return;                   // Melee is saving: after it
    s32 mem_size, sector_size;
    if (CARDProbeEx(0, &mem_size, &sector_size) != CARD_RESULT_READY)
        return;
    stc_practice.res.writes++;
    memcpy(Practice_Buffer(), &stc_practice, PRACTICE_SIZE);
    stc_practice_dirty = false;
    stc_practice_idle = 0;
    stc_pw_done = 0;
    TMLOG("practice: write %d\n", stc_practice.res.writes);
    if (CARDMountAsync(0, Practice_WorkArea(), 0, Practice_CardDone) != CARD_RESULT_READY) {
        stc_practice_dirty = true;
        return;
    }
    stc_pw_state = PW_MOUNT;
}

static void Practice_WriteStep(void)
{
    if (stc_pw_state == PW_IDLE || !stc_pw_done)
        return;
    int ok = stc_pw_result == CARD_RESULT_READY;
    stc_pw_done = 0;
    switch (stc_pw_state)
    {
    case PW_MOUNT:
        if (ok && CARDCheckAsync(0, Practice_CardDone) == CARD_RESULT_READY) {
            stc_pw_state = PW_CHECK;
            return;
        }
        break;
    case PW_CHECK:
        if (ok && CARDOpen(0, PRACTICE_FILENAME, &stc_pw_info) == CARD_RESULT_READY) {
            if (CARDWriteAsync(&stc_pw_info, Practice_Buffer(), PRACTICE_SIZE, 0, Practice_CardDone)
                    == CARD_RESULT_READY) {
                stc_pw_state = PW_WRITE;
                return;
            }
            CARDClose(&stc_pw_info);
        }
        break;
    case PW_WRITE:
        CARDClose(&stc_pw_info);
        break;
    }
    // done, or given up on: either way the card is let go of
    if (!ok || stc_pw_state != PW_WRITE)
        stc_practice_dirty = true;
    CARDUnmount(0);
    stc_pw_state = PW_IDLE;
}

// a file on the card by its name, as the import screen numbers them
static int Practice_FindFile(int slot, const char *name)
{
    for (int i = 0; i < CARD_MAX_FILE; i++) {
        CARDStat stat;
        if (CARDGetStatus(slot, i, &stat) != CARD_RESULT_READY)
            continue;
        if (strncmp(stat.fileName, name, CARD_FILENAME_MAX) == 0)
            return i;
    }
    return -1;
}

// an event by its menu name ("L-Cancel Training"; the menu's own has a newline)
static int Practice_FindEvent(const char *name, int *page_out, int *event_out)
{
    for (int page = 0; page <= GetPageNum(); page++) {
        for (int event = 0; event <= GetPageEventNum(page); event++) {
            const char *a = GetEventName(page, event), *b = name;
            while (*a && *a != '\n' && *a == *b) { a++; b++; }
            if ((*a == 0 || *a == '\n') && *b == 0) {
                *page_out = page;
                *event_out = event;
                return true;
            }
        }
    }
    return false;
}

// Runs at the end of the boot memory card screen, which has just asked for the
// main menu. With a request on the card, ask for Event Mode instead, with the
// event already picked - its CSS is the first thing that comes up.
void Practice_Boot(void)
{
    if (!Practice_Mount(0))
        return;
    int read = Practice_Transfer(false);
    int file_no = -1;
    PracticeRequest *req = &stc_practice.req;
    int valid = read && strncmp(req->magic, "MLP1", 4) == 0;
    if (valid && req->kind == PRACTICE_TRIAL)
        file_no = Practice_FindFile(0, req->target);
    Practice_Unmount(0);
    if (!valid)
        return;

    stc_practice_on = true;
    PracticeResults *res = &stc_practice.res;
    memset(res, 0, sizeof(*res));
    memcpy(res->magic, "MLR1", 4);
    res->id = req->id;

    int page, event;
    int found = false;
    if (req->kind == PRACTICE_TRIAL && file_no >= 0 && Practice_FindEvent("Training Lab", &page, &event)) {
        // the Lab's import screen takes it from here: the same hand-off as a
        // trial with other fighters (lab_css.c, Trials_AutostartThink)
        *stc_onload_fileno = file_no;
        *stc_onload_slot = ONLOAD_AUTOSTART | ((req->trial_mode & 3) << ONLOAD_MODE_SHIFT)
            | (req->next_on_success ? ONLOAD_GONEXT : 0);
        found = true;
    } else if (req->kind == PRACTICE_EVENT && Practice_FindEvent(req->target, &page, &event)) {
        EventDesc *desc = GetEventDesc(page, event);
        if (req->fighter != 0xFF) {
            stc_memcard->EventBackup.c_kind = req->fighter;
            stc_memcard->EventBackup.costume = req->costume;
            stc_practice_css = true;
        }
        // a stage chosen for it skips the stage select, as the Lab's import
        // does; EventLoad puts the event back to asking
        if (req->stage != 0xFF && desc->stage == -1) {
            desc->stage = req->stage;
            stc_practice_staged = desc;
        }
        found = true;
    }
    if (found) {
        stc_memcard->TM_EventPage = page;
        stc_memcard->EventBackup.event = event;
        Scene_SetNextMajor(PRACTICE_MAJOR_EVENT);
        res->status |= PRACTICE_BOOTED;
    } else {
        res->status |= PRACTICE_NOTFOUND;
    }
    // written now so Melee Lab can tell a build that reads requests from one
    // that doesn't, even if nothing gets played
    Practice_WriteNow();
    TMLOG("practice: boot, target found %d\n", found);
}

// on the event's CSS: pick the fighter and go, as pressing Start would
static void Practice_CSSThink(GOBJ *gobj)
{
    static int wait = 0;
    if (++wait < 3)
        return;                   // let the screen finish coming up
    wait = 0;
    GObj_Destroy(gobj);

    PracticeRequest *req = &stc_practice.req;
    VSMinorData *css = *stc_css_minorscene;
    Preload *preload = Preload_GetTable();
    css->vs_data.match_init.playerData[0].c_kind = req->fighter;
    css->vs_data.match_init.playerData[0].costume = req->costume;
    preload->queued.fighters[0].kind = req->fighter;
    preload->queued.fighters[0].costume = req->costume;
    if (req->stage != 0xFF) {
        css->vs_data.match_init.stage = req->stage;
        preload->queued.stage = req->stage;
    }
    Preload_Update();
    *stc_css_exitkind = 1;
}

void Practice_SceneChange(void)
{
    if (!stc_practice_on)
        return;
    // where the game got to, written with the next save. Not written here: the
    // card never answers in the middle of a scene change (the game hung on it)
    stc_practice.res.scene = (stc_scene_info->major_curr << 8) | stc_scene_info->minor_curr;
    stc_practice_dirty = true;
    if (!stc_practice_css)
        return;
    if (stc_scene_info->major_curr != PRACTICE_MAJOR_EVENT || stc_scene_info->minor_curr != 0)
        return;
    stc_practice_css = false;     // the first time only: the CSS is yours after that
    GOBJ *gobj = GObj_Create(0, 0, 0);
    GObj_AddProc(gobj, Practice_CSSThink, 8);
}

void Practice_EventLoad(EventDesc *desc)
{
    if (stc_practice_staged != NULL) {
        stc_practice_staged->stage = -1;
        stc_practice_staged = NULL;
    }
    // the Lab's rows are its trials (Trials_Begin names them)
    if (strncmp(desc->eventFile, "lab", 4) != 0)
        Practice_Row(desc->eventName);
    else
        stc_practice_row = -1;
}

// the row for this name, made if it is new
void Practice_Row(const char *name)
{
    if (!stc_practice_on)
        return;
    char clean[32];
    int n = 0;
    while (name[n] && name[n] != '\n' && n < 31) {
        clean[n] = name[n];
        n++;
    }
    clean[n] = 0;
    PracticeResults *res = &stc_practice.res;
    for (u32 i = 0; i < res->rows_n; i++) {
        if (strncmp(res->rows[i].name, clean, sizeof(clean)) == 0) {
            stc_practice_row = i;
            return;
        }
    }
    if (res->rows_n >= PRACTICE_ROWS) {
        stc_practice_row = -1;    // full: stop counting rather than overwrite
        return;
    }
    PracticeRow *row = &res->rows[res->rows_n];
    memset(row, 0, sizeof(*row));
    memcpy(row->name, clean, sizeof(clean));
    stc_practice_row = res->rows_n++;
    // worth a write by itself: Melee Lab can tell "it opened" from "it never got there"
    stc_practice_dirty = true;
}

void Practice_Attempt(int passed, int progress, int goal)
{
    if (!stc_practice_on || stc_practice_row < 0)
        return;
    PracticeRow *row = &stc_practice.res.rows[stc_practice_row];
    row->attempts++;
    if (passed) {
        row->passes++;
        row->streak++;
        if (row->streak > row->best_streak)
            row->best_streak = row->streak;
    } else {
        row->streak = 0;
    }
    if (progress > 0 && (u32)progress > row->best_progress)
        row->best_progress = progress;
    if (goal > 0)
        row->goal = goal;
    stc_practice_dirty = true;
}

// write now, without waiting for a quiet moment (a trial's clear)
void Practice_Save(void)
{
    if (stc_practice_on && stc_practice_dirty)
        Practice_WriteStart();
}

// a frame of play (the match timer's proc, which pausing stops)
void Practice_Tick(void)
{
    if (!stc_practice_on || stc_practice_row < 0)
        return;
    // time played is worth keeping current too, but not worth more than a
    // write every ten seconds
    if (++stc_practice.res.rows[stc_practice_row].frames % 600 == 0)
        stc_practice_dirty = true;
}

// Every frame, paused or not: a write under way takes its next step, and
// unsaved results start one at a quiet moment - the pause menu, or no buttons,
// sticks or triggers for a while, which is also what reaching for the mouse to
// close Dolphin looks like. (The write doesn't stall the game, but the card
// is Melee's too: the less it is held mid-play, the less there is to collide.)
void Practice_Update(void)
{
    if (!stc_practice_on)
        return;
    Practice_WriteStep();
    if (!stc_practice_dirty || stc_pw_state != PW_IDLE)
        return;
    int limit = stc_practice.req.idle_frames ? stc_practice.req.idle_frames : PRACTICE_IDLE_FRAMES;
    if (Pause_CheckStatus(1) != 2) {
        for (int i = 0; i < 4; i++) {
            HSD_Pad *pad = PadGetMaster(i);
            if (pad == NULL)
                continue;
            if (pad->held || fabs(pad->fstickX) > 0.3 || fabs(pad->fstickY) > 0.3
                    || fabs(pad->fsubstickX) > 0.3 || fabs(pad->fsubstickY) > 0.3
                    || pad->ftriggerLeft > 0.3 || pad->ftriggerRight > 0.3) {
                stc_practice_idle = 0;
                return;
            }
        }
        if (++stc_practice_idle < limit)
            return;
    }
    Practice_WriteStart();
}
