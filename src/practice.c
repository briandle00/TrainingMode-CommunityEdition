#include "events.h"
#include "practice.h"
#include <stddef.h>

// the run ring: its pure parts, which the host test runs too
#include "practice_ring.inc"
// the character select's human and CPU slots (by port), host-tested too
#include "css_slots.inc"

// Melee Lab edition, the practice loop: boot straight into what Melee Lab asked
// for, and keep a tally of how it goes on the card for Melee Lab to read after
// Dolphin closes. Part of the event menu file, which stays loaded from boot to
// power off, so everything here lives through every scene change.
//
// Nothing happens unless the request file is on the card: started from the
// menus, this edition behaves exactly as before.

// the file is the structs: hold them to the offsets CHANGES.md gives
_Static_assert(sizeof(PracticeRequest) == 0x38, "request header");
_Static_assert(sizeof(PracticeRow) == 0x40, "results row");
_Static_assert(offsetof(PracticeFile, res) == 0x100, "results");
_Static_assert(offsetof(PracticeResults, version) == 0x18, "results version");
_Static_assert(offsetof(PracticeResults, rows) == 0x20, "results rows");
_Static_assert(sizeof(PracticeStep) == 0x40, "step");
_Static_assert(sizeof(PracticeOption) == 0x60, "option");
_Static_assert(offsetof(PracticeFile, steps) == PRACTICE_STEPS_AT, "steps");
_Static_assert(offsetof(PracticeFile, options) == PRACTICE_OPTIONS_AT, "options");
_Static_assert(sizeof(PracticeFile) == PRACTICE_SIZE, "one card block");
_Static_assert(offsetof(PracticeFile, punish) == 0x38, "punish");
_Static_assert(offsetof(PracticeFile, punish_steps) == PRACTICE_PUNISH_STEPS_AT, "punish steps");
_Static_assert(sizeof(PracticePunishStep) == 0x18, "punish step");
_Static_assert(offsetof(PracticeFile, slots) == 0x80, "slot table header");
_Static_assert(sizeof(PracticeSlotChances) == 0x28, "slot chances");

// Event Mode's major scene (Scene.EventMode in ASM/Globals.s). Its first minor
// is the CSS; the event select screen is part of the main menu.
#define PRACTICE_MAJOR_EVENT 0x2B

// The import screen's hand-off to the Lab, the same bits the Lab's Trials use
// (TRIAL_ONLOAD_* in lab_common.h, which is the Lab's own header).
static s8 *stc_onload_fileno = R13_OFFSET(-0x4670);
static s8 *stc_onload_slot = R13_OFFSET(-0x466F);
#define ONLOAD_KEEPGOING 0x02
#define ONLOAD_PRACTICE 0x04
#define ONLOAD_GONEXT 0x08
#define ONLOAD_MODE_SHIFT 4
#define ONLOAD_AUTOSTART 0x40

// Where the Training-type CSS keeps the CPU it last had (Restore Event CPU.asm
// reads it back when the CSS comes up): character and costume, memcard + 0xD10.
#define PRACTICE_CPU_BACKUP (0xD10 + 140)
#define PRACTICE_CPU_COSTUME_BACKUP (0xD10 + 143)

#define PRACTICE_OSD_MISC 15            // OSD_Miscellaneous (osds.h)
#define PRACTICE_ADVANCE_FRAMES 150     // "Goal reached" on screen before the next step
#define PRACTICE_CHAR_NUM 26            // external ids 0 (Falcon) .. 25 (Ganondorf)
#define PRACTICE_OPTIONS_FRAME 1        // the match frame an event's options are set on

// Melee's card save, and the code cache flush the event menu file's loader
// uses (TRK_flush_cache: "Load eventMenu.dat.asm")
#define PRACTICE_SAVE_FN 0x8001cc84     // Memcard_SaveIfChanged (MexTK/melee.link)
#define PRACTICE_PPC_BLR 0x4e800020
static void (*Practice_FlushCode)(void *start, u32 size) = (void *)0x80328f50;

char *GetEventName(int page, int event);
int GetPageEventNum(int page);
int GetPageNum(void);

static PracticeFile stc_practice;
static int stc_practice_on = false;     // a request was on the card at boot
static int stc_practice_dirty = false;  // results not written yet
static int stc_practice_idle = 0;       // frames nobody has touched a controller
static int stc_practice_row = -1;       // what is being practised now
static EventDesc *stc_practice_staged = NULL; // an event whose stage we set, to put back

// What is being played: a routine's step, or the request itself as a step of
// its own. stc_step is the step's record index, -1 for a plain request.
static PracticeStep stc_plain;
static PracticeStep *stc_cur = NULL;
static int stc_step = -1;
static int stc_steps_n = 0;
static u8 stc_order[PRACTICE_STEPS];    // record indexes in the order they're played
static int stc_order_pos = 0;
static s16 stc_fileno[PRACTICE_STEPS];  // a trial step's file on the card
static s16 stc_plain_fileno = -1;
static int stc_step_page = -1, stc_step_event = -1; // the event its options belong to
static int stc_advance = -1;            // frames until the next step; -1: not moving on
static int stc_advance_wait = 0;        // frames spent waiting for the card after that

// set up by a step for the event's CSS, the first time it comes up
static int stc_css_fighter = false;     // pick your fighter (and stage) and go
static int stc_css_cpu = false;         // put the CPU on the CSS
static u8 stc_css_cpu_kind, stc_css_cpu_costume;
static int stc_css_run_fighter, stc_css_run_cpu; // what the CSS proc under way does

// the match being played
static int stc_in_lab = false;
static int stc_obs_kind = -1;           // an asm event being watched (its JumpTableIndex)
static int stc_rec_kind = 0;            // what this match's attempts record as (PRACTICE_REC_*)
static int stc_detail_set = false;      // the event's own numbers for the next attempt
static int stc_detail[3];

// the run ring (version 3): on when the file has one (practice_ring.inc)
static int stc_ring_on = false;
static PracticeRingState stc_ring;
static int stc_ring_dirty = false;      // the head block has runs not on the card yet
static int stc_file_blocks = 1;         // the file's length, in blocks
static u8 stc_ring_raw[2][PRACTICE_SIZE + 32];
#define PRACTICE_PENDING 64             // runs made while a write has the card
static PracticeRecord stc_pending[PRACTICE_PENDING];
static int stc_pending_n = 0;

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

static u8 *Practice_RingBuffer(int i)
{
    return (u8 *)(((u32)stc_ring_raw[i] + 31) & ~31);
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
    // the file's length, as its directory entry has it (CARDOpen's own length
    // field came back as one block for a longer file)
    CARDStat stat;
    stc_file_blocks = CARDGetStatus(0, info.fileNo, &stat) == CARD_RESULT_READY
        ? (int)(stat.length / PRACTICE_SIZE) : 1;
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

// What a write puts on the card: block 0 (a snapshot of the request, results
// and the ring's header), then the ring's full block and head block if they
// have runs the card hasn't. The ring's buffers are written as they are: no
// run goes in them while a write is under way (Practice_RecordRun queues it).
typedef struct PracticeWriteItem
{
    int block;
    u8 *buf;
} PracticeWriteItem;
static PracticeWriteItem stc_pw_items[3];
static int stc_pw_n = 0, stc_pw_i = 0;
static int stc_pw_has_full = false;

static void Practice_BuildWrites(void)
{
    stc_practice.res.writes++;
    memcpy(Practice_Buffer(), &stc_practice, PRACTICE_SIZE);
    stc_pw_items[0] = (PracticeWriteItem){ 0, Practice_Buffer() };
    stc_pw_n = 1;
    stc_pw_has_full = false;
    if (stc_ring_on) {
        if (stc_ring.full_block >= 0) {
            stc_pw_items[stc_pw_n++] = (PracticeWriteItem){ stc_ring.full_block,
                                                           stc_ring.buf[stc_ring.full_buf] };
            stc_pw_has_full = true;
        }
        if (stc_ring_dirty)
            stc_pw_items[stc_pw_n++] = (PracticeWriteItem){ stc_ring.cur_block,
                                                           stc_ring.buf[stc_ring.cur] };
        stc_ring_dirty = false;
    }
    for (int i = 0; i < stc_pw_n; i++)
        DCFlushRange(stc_pw_items[i].buf, PRACTICE_SIZE);
    stc_practice_dirty = false;
    stc_practice_idle = 0;
}

// a write done: the full block's buffer is free; or not: all of it again
static void Practice_WriteDone(int ok)
{
    if (ok) {
        if (stc_pw_has_full)
            PracticeRing_Written(&stc_ring);
    } else {
        stc_practice_dirty = true;
        if (stc_ring_on)
            stc_ring_dirty = true;
    }
    stc_pw_has_full = false;
}

// runs made while the card was busy, into the ring now
static void Practice_DrainPending(void)
{
    for (int i = 0; i < stc_pending_n; i++) {
        if (PracticeRing_Append(&stc_ring, &stc_pending[i]))
            stc_ring_dirty = true;
        stc_practice_dirty = true;
    }
    stc_pending_n = 0;
}

// At boot, waiting on the card is fine - nothing is on screen yet. (And at a
// match's very end, Practice_SaveNow.)
static void Practice_WriteNow(void)
{
    Practice_BuildWrites();
    int ok = false;
    if (Practice_Mount(0)) {
        CARDFileInfo info;
        if (CARDOpen(0, PRACTICE_FILENAME, &info) == CARD_RESULT_READY) {
            ok = true;
            for (int i = 0; i < stc_pw_n && ok; i++)
                ok = CARDWrite(&info, stc_pw_items[i].buf, PRACTICE_SIZE,
                               stc_pw_items[i].block * PRACTICE_SIZE) == CARD_RESULT_READY;
            CARDClose(&info);
        }
        Practice_Unmount(0);
    }
    Practice_WriteDone(ok);
    Practice_DrainPending();
}

// one block of the file, at boot (the ring's head block)
static int Practice_ReadBlock(int block, u8 *buf)
{
    CARDFileInfo info;
    if (CARDOpen(0, PRACTICE_FILENAME, &info) != CARD_RESULT_READY)
        return false;
    int ok = CARDRead(&info, buf, PRACTICE_SIZE, block * PRACTICE_SIZE) == CARD_RESULT_READY;
    CARDClose(&info);
    return ok;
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
    Practice_BuildWrites();
    stc_pw_done = 0;
    if (CARDMountAsync(0, Practice_WorkArea(), 0, Practice_CardDone) != CARD_RESULT_READY) {
        Practice_WriteDone(false);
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
            stc_pw_i = 0;
            if (CARDWriteAsync(&stc_pw_info, stc_pw_items[0].buf, PRACTICE_SIZE, 0, Practice_CardDone)
                    == CARD_RESULT_READY) {
                stc_pw_state = PW_WRITE;
                return;
            }
            CARDClose(&stc_pw_info);
        }
        break;
    case PW_WRITE:
        // the next block of this write, or the end of it
        if (ok && ++stc_pw_i < stc_pw_n) {
            PracticeWriteItem *it = &stc_pw_items[stc_pw_i];
            if (CARDWriteAsync(&stc_pw_info, it->buf, PRACTICE_SIZE, it->block * PRACTICE_SIZE,
                               Practice_CardDone) == CARD_RESULT_READY)
                return;
            ok = false;
        }
        CARDClose(&stc_pw_info);
        break;
    }
    // done, or given up on: either way the card is let go of
    Practice_WriteDone(ok && stc_pw_state == PW_WRITE);
    CARDUnmount(0);
    stc_pw_state = PW_IDLE;
    Practice_DrainPending();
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

// an event by its menu name ("L-Cancel Training"; the menu's own has a newline,
// and Eggs-ercise's a space before it)
static int Practice_FindEvent(const char *name, int *page_out, int *event_out)
{
    for (int page = 0; page <= GetPageNum(); page++) {
        for (int event = 0; event <= GetPageEventNum(page); event++) {
            const char *a = GetEventName(page, event), *b = name;
            while (*a && *a != '\n' && *a == *b) { a++; b++; }
            while (*a == ' ')
                a++;
            if ((*a == 0 || *a == '\n') && *b == 0) {
                *page_out = page;
                *event_out = event;
                return true;
            }
        }
    }
    return false;
}

// names, menu paths and values: the parts the host test runs too
#include "practice_menu.inc"

////////////////////////
/// The CPU (F1)     ///
////////////////////////

// external id -> the CSSID_* bit the events' allowed lists use (events.h)
static const u8 stc_cssid_bit[PRACTICE_CHAR_NUM] = {
    7,  // 0 Captain Falcon
    6,  // 1 Donkey Kong
    10, // 2 Fox
    22, // 3 Game & Watch
    13, // 4 Kirby
    3,  // 5 Bowser
    16, // 6 Link
    2,  // 7 Luigi
    1,  // 8 Mario
    23, // 9 Marth
    21, // 10 Mewtwo
    11, // 11 Ness
    4,  // 12 Peach
    19, // 13 Pikachu
    12, // 14 Ice Climbers
    20, // 15 Jigglypuff
    14, // 16 Samus
    5,  // 17 Yoshi
    15, // 18 Zelda (and Sheik)
    15, // 19 Sheik: a Zelda transform on the CSS
    9,  // 20 Falco
    17, // 21 Young Link
    0,  // 22 Dr. Mario
    24, // 23 Roy
    18, // 24 Pichu
    8,  // 25 Ganondorf
};

// Whether this event takes this CPU. An event that picks its own (Amsah-Tech's
// Marth) only "takes" the one it already has; one without a CPU takes none; a
// Training-type CSS takes any its allowed list has.
static int Practice_CPUAllowed(EventDesc *desc, int cpu)
{
    if (cpu < 0 || cpu >= PRACTICE_CHAR_NUM)
        return false;
    if (desc->CSSType != SLCHRKIND_TRAINING || desc->cpuKind != -1) {
        int own = desc->cpuKind;
        if (own == CKIND_SHEIK)
            own = CKIND_ZELDA;
        return own != -1 && own == cpu;
    }
    int mask = desc->allowed_characters.cpu;
    return mask == -1 || (mask & (1 << stc_cssid_bit[cpu])) != 0;
}

////////////////////////
/// Steps and boot   ///
////////////////////////

// A plain request is played as a step of its own
static void Practice_PlainStep(void)
{
    PracticeRequest *req = &stc_practice.req;
    PracticeStep *s = &stc_plain;
    memset(s, 0, sizeof(*s));
    memcpy(s->target, req->target, sizeof(s->target));
    s->target[sizeof(s->target) - 1] = 0;
    s->kind = req->kind;
    s->trial_mode = req->trial_mode;
    s->next_on_success = req->next_on_success;
    s->fighter = req->fighter;
    s->costume = req->costume;
    s->stage = req->stage;
    s->cpu = req->version >= 2 ? req->cpu : 0xFF;
    s->cpu_costume = req->version >= 2 ? req->cpu_costume : 0;
}

// Point Event Mode at a step: its event picked, the trial handed to the Lab's
// import screen, or the fighter, stage and CPU readied for the event's CSS.
// Changes nothing when its trial or event isn't there.
static int Practice_Setup(PracticeStep *s, int file_no)
{
    int page, event;
    int is_trial = s->kind == PRACTICE_TRIAL;
    s->target[sizeof(s->target) - 1] = 0;
    if (is_trial ? file_no < 0 || !Practice_FindEvent("Training Lab", &page, &event)
                 : s->kind != PRACTICE_EVENT || !Practice_FindEvent(s->target, &page, &event))
        return false;

    // a stage still set from the last step goes back to asking first
    if (stc_practice_staged != NULL) {
        stc_practice_staged->stage = -1;
        stc_practice_staged = NULL;
    }
    stc_css_fighter = false;
    stc_css_cpu = false;

    if (is_trial) {
        // the Lab's import screen takes it from here: the same hand-off as a
        // trial with other fighters (lab_css.c, Trials_AutostartThink)
        *stc_onload_fileno = file_no;
        // (After the Result and Attempts are the request's, for every Trial
        // it opens: version 7; before it Reset and Scored, as always)
        int flags = stc_practice.req.version >= 7 ? stc_practice.req.trial_flags : 0;
        *stc_onload_slot = ONLOAD_AUTOSTART | ((s->trial_mode & 3) << ONLOAD_MODE_SHIFT)
            | (s->next_on_success ? ONLOAD_GONEXT : 0)
            | ((flags & PRACTICE_TRIAL_KEEP_GOING) ? ONLOAD_KEEPGOING : 0)
            | ((flags & PRACTICE_TRIAL_UNSCORED) ? ONLOAD_PRACTICE : 0);
    } else {
        // no moment left pending from a step before: the Lab's character
        // select would open it again (lab_css.c, OnCSSLoad) in place of this
        // step - a Training Lab step after a moment's
        *stc_onload_fileno = -1;
        *stc_onload_slot = 0;
        EventDesc *desc = GetEventDesc(page, event);
        if (s->fighter != 0xFF) {
            stc_memcard->EventBackup.c_kind = s->fighter;
            stc_memcard->EventBackup.costume = s->costume;
            stc_css_fighter = true;
        }
        // a stage chosen for it skips the stage select, as the Lab's import
        // does; EventLoad puts the event back to asking
        if (s->stage != 0xFF && desc->stage == -1) {
            desc->stage = s->stage;
            stc_practice_staged = desc;
        }
        if (s->cpu != 0xFF) {
            int cpu = s->cpu == CKIND_SHEIK ? CKIND_ZELDA : s->cpu;
            if (!Practice_CPUAllowed(desc, cpu)) {
                stc_practice.res.status |= PRACTICE_CPU_REFUSED;
            } else if (desc->cpuKind == -1) {
                stc_css_cpu = true;
                stc_css_cpu_kind = cpu;
                stc_css_cpu_costume = s->cpu_costume;
                // the CSS brings its last CPU back when it comes up: make that
                // this one. (A restricted list starts on its first CPU instead;
                // the CSS proc sets it there.)
                if (desc->allowed_characters.cpu == -1) {
                    ((u8 *)stc_memcard)[PRACTICE_CPU_BACKUP] = cpu;
                    ((u8 *)stc_memcard)[PRACTICE_CPU_COSTUME_BACKUP] = s->cpu_costume;
                }
            }
        }
    }
    stc_memcard->TM_EventPage = page;
    stc_memcard->EventBackup.event = event;
    stc_step_page = page;
    stc_step_event = event;
    return true;
}

// the next playable step from stc_order_pos on; steps that aren't there are
// marked and passed over
static int Practice_Begin(void)
{
    PracticeResults *res = &stc_practice.res;
    if (stc_steps_n == 0) {
        stc_step = -1;
        stc_cur = &stc_plain;
        return Practice_Setup(&stc_plain, stc_plain_fileno);
    }
    while (stc_order_pos < stc_steps_n) {
        int i = stc_order[stc_order_pos];
        PracticeStep *s = &stc_practice.steps[i];
        if (Practice_Setup(s, stc_fileno[i])) {
            stc_step = i;
            stc_cur = s;
            s->status = PRACTICE_STEP_PLAYING;
            s->order = stc_order_pos + 1;
            res->step = i;
            return true;
        }
        s->status = PRACTICE_STEP_NOTFOUND;
        stc_order_pos++;
    }
    stc_step = -1;
    stc_cur = NULL;
    res->step = 0xFF;
    return false;
}

// The ring, if the file has one: its header checked, and the block the next
// run goes in read into RAM (it may have runs of a sitting before). With the
// card mounted, at boot.
static void Practice_RingBoot(void)
{
    PracticeRing *h = &stc_practice.ring;
    stc_ring_on = false;
    if (strncmp(h->magic, "MLRB", 4) != 0 || stc_file_blocks < 2)
        return;
    int blocks = stc_file_blocks < PRACTICE_BLOCKS_MAX ? stc_file_blocks : PRACTICE_BLOCKS_MAX;
    u32 cap = (blocks - 1) * PRACTICE_REC_PER_BLOCK;
    if (h->capacity == 0 || h->capacity > cap)
        h->capacity = cap;
    h->capacity -= h->capacity % PRACTICE_REC_PER_BLOCK;
    if (h->capacity < PRACTICE_REC_PER_BLOCK)
        return;
    if (h->slot >= h->capacity)
        h->slot = 0;
    if (h->next_seq == 0)
        h->next_seq = 1;
    stc_ring.hdr = h;
    stc_ring.buf[0] = Practice_RingBuffer(0);
    stc_ring.buf[1] = Practice_RingBuffer(1);
    PracticeRing_Start(&stc_ring);
    if (!Practice_ReadBlock(stc_ring.cur_block, stc_ring.buf[0]))
        return;                   // not the ring we thought: leave it be
    h->boots++;
    stc_ring_on = true;
}

// The game's random seeds for the request's Trials (MLSEEDS, a file of its
// own beside the request): "MLS3", a count, a row per Trial (its name, where
// its seeds start in the file, how many frames, a step, where its draw counts
// start), then the seeds: one a recording frame, or one alone when the step
// makes the rest (Slippi Online sets frame k's seed to the first one's + k *
// 0x10000); and a byte a frame: the draws the game made from the frame's start
// to the first fighter's input (255: not known). Read whole at boot; lab.c
// puts them back while a Trial plays.
#define SEEDS_FILENAME "MLSEEDS"
#define SEEDS_BLOCKS 4
#define SEEDS_TRIALS 16
typedef struct PracticeSeedsTrial
{
    char trial[32];
    u32 at;
    u32 n;              // recording frames with a seed
    u32 step;           // not 0: one seed stored, frame k's = it + (k - 1) * step
    u32 draws_at;       // n bytes: the draws to the first fighter's input
} PracticeSeedsTrial;
typedef struct PracticeSeedsHead
{
    char magic[4];
    u32 n;
    PracticeSeedsTrial trials[SEEDS_TRIALS];
} PracticeSeedsHead;
static u8 stc_seeds_raw[SEEDS_BLOCKS * PRACTICE_SIZE + 32];
static u32 stc_seeds_size = 0;      // bytes read; 0: no file

static u8 *Practice_SeedsBuffer(void)
{
    return (u8 *)(((u32)stc_seeds_raw + 31) & ~31);
}

static void Practice_SeedsBoot(void)
{
    stc_seeds_size = 0;
    CARDFileInfo info;
    if (CARDOpen(0, SEEDS_FILENAME, &info) != CARD_RESULT_READY)
        return;
    CARDStat stat;
    u32 size = CARDGetStatus(0, info.fileNo, &stat) == CARD_RESULT_READY ? stat.length : 0;
    if (size > SEEDS_BLOCKS * PRACTICE_SIZE)
        size = SEEDS_BLOCKS * PRACTICE_SIZE;
    if (size >= sizeof(PracticeSeedsHead)
            && CARDRead(&info, Practice_SeedsBuffer(), size, 0) == CARD_RESULT_READY
            && strncmp((char *)Practice_SeedsBuffer(), "MLS3", 4) == 0)
        stc_seeds_size = size;
    CARDClose(&info);
}

int Practice_Seeds(const char *trial, const u32 **rows, u32 *step, const u8 **draws)
{
    PracticeSeedsHead *h = (PracticeSeedsHead *)Practice_SeedsBuffer();
    *rows = NULL;
    *step = 0;
    *draws = NULL;
    if (!stc_practice_on || stc_seeds_size == 0 || trial == NULL)
        return 0;
    int n = h->n < SEEDS_TRIALS ? h->n : SEEDS_TRIALS;
    for (int i = 0; i < n; i++) {
        PracticeSeedsTrial *t = &h->trials[i];
        if (strncmp(t->trial, trial, sizeof(t->trial) - 1) != 0)
            continue;
        u32 stored = t->step ? 1 : t->n;
        if (t->n == 0 || t->at < sizeof(PracticeSeedsHead) || (t->at & 3)
                || t->at + stored * 4 > stc_seeds_size)
            return 0;
        *rows = (const u32 *)(Practice_SeedsBuffer() + t->at);
        *step = t->step;
        if (t->draws_at >= sizeof(PracticeSeedsHead) && t->draws_at + t->n <= stc_seeds_size)
            *draws = Practice_SeedsBuffer() + t->draws_at;
        return t->n;
    }
    return 0;
}

// The controllers' own stick bytes for the request's Trials (MLRAW, a file of
// its own beside the request): "MLW1", a count, a row per Trial (its name,
// where its frames start, how many), then per recording frame from 1 and per
// fighter (the human's, then the CPU's) eight signed bytes: the stick, the
// C-stick as the controller gave them (Slippi's raw analog bytes; where the
// replay has none, its processed byte) and the recording's own processed
// bytes they go with. Read whole at boot; lab.c writes them to the pad as the
// recording plays (UCF reads the controller's own byte, not the processed one).
#define RAW_FILENAME "MLRAW"
#define RAW_BLOCKS 4
#define RAW_TRIALS 16
typedef struct PracticeRawTrial
{
    char trial[32];
    u32 at;
    u32 n;              // recording frames
} PracticeRawTrial;
typedef struct PracticeRawHead
{
    char magic[4];
    u32 n;
    PracticeRawTrial trials[RAW_TRIALS];
} PracticeRawHead;
static u8 stc_raw_file[RAW_BLOCKS * PRACTICE_SIZE + 32];
static u32 stc_raw_size = 0;        // bytes read; 0: no file

static u8 *Practice_RawBuffer(void)
{
    return (u8 *)(((u32)stc_raw_file + 31) & ~31);
}

static void Practice_RawBoot(void)
{
    stc_raw_size = 0;
    CARDFileInfo info;
    if (CARDOpen(0, RAW_FILENAME, &info) != CARD_RESULT_READY)
        return;
    CARDStat stat;
    u32 size = CARDGetStatus(0, info.fileNo, &stat) == CARD_RESULT_READY ? stat.length : 0;
    if (size > RAW_BLOCKS * PRACTICE_SIZE)
        size = RAW_BLOCKS * PRACTICE_SIZE;
    if (size >= sizeof(PracticeRawHead)
            && CARDRead(&info, Practice_RawBuffer(), size, 0) == CARD_RESULT_READY
            && strncmp((char *)Practice_RawBuffer(), "MLW1", 4) == 0)
        stc_raw_size = size;
    CARDClose(&info);
}

int Practice_Raw(const char *trial, const s8 **rows)
{
    PracticeRawHead *h = (PracticeRawHead *)Practice_RawBuffer();
    *rows = NULL;
    if (!stc_practice_on || stc_raw_size == 0 || trial == NULL)
        return 0;
    int n = h->n < RAW_TRIALS ? h->n : RAW_TRIALS;
    for (int i = 0; i < n; i++) {
        PracticeRawTrial *t = &h->trials[i];
        if (strncmp(t->trial, trial, sizeof(t->trial) - 1) != 0)
            continue;
        if (t->n == 0 || t->at < sizeof(PracticeRawHead) || t->at + t->n * 16 > stc_raw_size)
            return 0;
        *rows = (const s8 *)(Practice_RawBuffer() + t->at);
        return t->n;
    }
    return 0;
}

// The items the fighters hold on a Trial's first frame (MLHELD, a file of its
// own beside the request; the save state has no items): "MLH1", a count, then
// per Trial its name and up to PRACTICE_HELD_ITEMS items (PracticeHeldItem).
// Read whole at boot; lab.c puts them in the fighters' hands at each load.
#define HELD_FILENAME "MLHELD"
#define HELD_TRIALS 16
typedef struct PracticeHeldTrial
{
    char trial[32];
    u32 n;
    PracticeHeldItem items[PRACTICE_HELD_ITEMS];
} PracticeHeldTrial;
typedef struct PracticeHeldFile
{
    char magic[4];
    u32 n;
    PracticeHeldTrial trials[HELD_TRIALS];
} PracticeHeldFile;
_Static_assert(sizeof(PracticeHeldFile) <= PRACTICE_SIZE, "one card block");
_Static_assert(sizeof(PracticeHeldItem) == 36, "the app's practice.HELD_ITEM");
static u8 stc_held_raw[PRACTICE_SIZE + 32];
static bool stc_held_ok = false;

static PracticeHeldFile *Practice_HeldBuffer(void)
{
    return (PracticeHeldFile *)(((u32)stc_held_raw + 31) & ~31);
}

static void Practice_HeldBoot(void)
{
    stc_held_ok = false;
    CARDFileInfo info;
    if (CARDOpen(0, HELD_FILENAME, &info) != CARD_RESULT_READY)
        return;
    CARDStat stat;
    u32 size = CARDGetStatus(0, info.fileNo, &stat) == CARD_RESULT_READY ? stat.length : 0;
    if (size >= PRACTICE_SIZE
            && CARDRead(&info, Practice_HeldBuffer(), PRACTICE_SIZE, 0) == CARD_RESULT_READY
            && strncmp(Practice_HeldBuffer()->magic, "MLH2", 4) == 0)
        stc_held_ok = true;
    CARDClose(&info);
}

int Practice_Held(const char *trial, const PracticeHeldItem **items)
{
    PracticeHeldFile *h = Practice_HeldBuffer();
    *items = NULL;
    if (!stc_practice_on || !stc_held_ok || trial == NULL)
        return 0;
    int n = h->n < HELD_TRIALS ? h->n : HELD_TRIALS;
    for (int i = 0; i < n; i++) {
        PracticeHeldTrial *t = &h->trials[i];
        if (strncmp(t->trial, trial, sizeof(t->trial) - 1) != 0)
            continue;
        *items = t->items;
        return t->n < PRACTICE_HELD_ITEMS ? t->n : PRACTICE_HELD_ITEMS;
    }
    return 0;
}

// Runs at the end of the boot memory card screen, which has just asked for the
// main menu. With a request on the card, ask for Event Mode instead, with the
// event already picked - its CSS is the first thing that comes up.
void Practice_Boot(void)
{
    if (!Practice_Mount(0))
        return;
    int read = Practice_Transfer(false);
    PracticeRequest *req = &stc_practice.req;
    int valid = read && strncmp(req->magic, "MLP1", 4) == 0;
    if (valid) {
        // every trial the request names, found while the card is mounted
        Practice_PlainStep();
        stc_plain_fileno = stc_plain.kind == PRACTICE_TRIAL ? Practice_FindFile(0, stc_plain.target) : -1;
        stc_steps_n = req->version >= 2 ? req->steps_n : 0;
        if (stc_steps_n > PRACTICE_STEPS)
            stc_steps_n = PRACTICE_STEPS;
        for (int i = 0; i < stc_steps_n; i++) {
            PracticeStep *s = &stc_practice.steps[i];
            s->target[sizeof(s->target) - 1] = 0;
            stc_fileno[i] = s->kind == PRACTICE_TRIAL ? Practice_FindFile(0, s->target) : -1;
        }
        Practice_RingBoot();
        Practice_SeedsBoot();
        Practice_HeldBoot();
        Practice_RawBoot();
    }
    Practice_Unmount(0);
    if (!valid)
        return;

    stc_practice_on = true;
    PracticeResults *res = &stc_practice.res;
    memset(res, 0, sizeof(*res));
    memcpy(res->magic, "MLR1", 4);
    res->id = req->id;
    res->version = PRACTICE_VERSION;
    res->step = 0xFF;
    if (req->version >= 2) {
        // what TM-CE fills in starts clean
        for (int i = 0; i < PRACTICE_STEPS; i++) {
            stc_practice.steps[i].status = PRACTICE_STEP_WAITING;
            stc_practice.steps[i].order = 0;
        }
        // (the options in use only: version 5's slot table can follow them)
        int options_n = req->options_n < PRACTICE_OPTIONS ? req->options_n : PRACTICE_OPTIONS;
        for (int i = 0; i < options_n; i++)
            stc_practice.options[i].result = PRACTICE_OPT_PENDING;
    }

    // Nothing asked for (kind 0): the file is there to record every run. Boot
    // goes on to the main menu exactly as it would without it.
    if (req->kind == PRACTICE_NONE) {
        Practice_WriteNow();
        return;
    }

    // the routine's order: as written, or shuffled (the boot RNG is the same
    // every boot, so the card's clock and the request id seed this one)
    for (int i = 0; i < stc_steps_n; i++)
        stc_order[i] = i;
    if (stc_steps_n > 1 && (req->routine_flags & PRACTICE_ROUTINE_SHUFFLE)) {
        u32 seed = req->id ^ (u32)OSGetTick();
        for (int i = stc_steps_n - 1; i > 0; i--) {
            seed = seed * 1664525u + 1013904223u;
            int j = (seed >> 16) % (i + 1);
            u8 t = stc_order[i];
            stc_order[i] = stc_order[j];
            stc_order[j] = t;
        }
    }
    stc_order_pos = 0;

    int found = Practice_Begin();
    if (found) {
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

// on the event's CSS: the CPU, and your fighter - then go, as pressing Start
// would. Without a fighter in the request the CSS is left for you.
static void Practice_CSSThink(GOBJ *gobj)
{
    static int wait = 0;
    if (++wait < 3)
        return;                   // let the screen finish coming up
    wait = 0;
    GObj_Destroy(gobj);

    PracticeStep *s = stc_cur;
    VSMinorData *css = *stc_css_minorscene;
    Preload *preload = Preload_GetTable();
    // each in its player's own slot, the human's port and the CPU's (css_slots.inc)
    int hmn_slot, cpu_slot;
    CssSlots_Pick(*stc_css_hmnport, *stc_css_cpuport, &hmn_slot, &cpu_slot);
    if (stc_css_run_cpu) {
        css->vs_data.match_init.playerData[cpu_slot].c_kind = stc_css_cpu_kind;
        css->vs_data.match_init.playerData[cpu_slot].costume = stc_css_cpu_costume;
        preload->queued.fighters[1].kind = stc_css_cpu_kind;
        preload->queued.fighters[1].costume = stc_css_cpu_costume;
    }
    if (!stc_css_run_fighter || s == NULL) {
        Preload_Update();
        return;
    }
    css->vs_data.match_init.playerData[hmn_slot].c_kind = s->fighter;
    css->vs_data.match_init.playerData[hmn_slot].costume = s->costume;
    preload->queued.fighters[0].kind = s->fighter;
    preload->queued.fighters[0].costume = s->costume;
    if (s->stage != 0xFF) {
        css->vs_data.match_init.stage = s->stage;
        preload->queued.stage = s->stage;
        // the stage select is skipped for an event with a stage of its own:
        // the Lab's CSS puts its own back to "ask" as it comes up, after boot
        // set it, so it is set (again) here
        EventDesc *desc = GetEventDesc(stc_memcard->TM_EventPage, stc_memcard->EventBackup.event);
        if (desc->stage == -1) {
            desc->stage = s->stage;
            stc_practice_staged = desc;
        }
    }
    Preload_Update();
    *stc_css_exitkind = 1;
}

////////////////////////
/// Counting (F3)    ///
////////////////////////

// the row tag for what is played now: the step's record index + 1
static u32 Practice_Tag(void)
{
    return stc_step >= 0 ? (u32)stc_step + 1 : 0;
}

// the row for this name (in this step), made if it is new; -1 when full
static int Practice_RowIndex(const char *name)
{
    char clean[32];
    int n = 0;
    while (name[n] && name[n] != '\n' && n < 31) {
        clean[n] = name[n];
        n++;
    }
    while (n > 0 && clean[n - 1] == ' ')
        n--;                      // "Eggs-ercise " is Eggs-ercise
    clean[n] = 0;
    PracticeResults *res = &stc_practice.res;
    u32 tag = Practice_Tag();
    for (u32 i = 0; i < res->rows_n; i++) {
        if (res->rows[i].step == tag && strncmp(res->rows[i].name, clean, sizeof(clean)) == 0)
            return i;
    }
    if (res->rows_n >= PRACTICE_ROWS)
        return -1;                // full: stop counting rather than overwrite
    PracticeRow *row = &res->rows[res->rows_n];
    memset(row, 0, sizeof(*row));
    memcpy(row->name, clean, sizeof(clean));
    row->step = tag;
    // worth a write by itself: Melee Lab can tell "it opened" from "it never got there"
    stc_practice_dirty = true;
    return res->rows_n++;
}

void Practice_Row(const char *name)
{
    if (!stc_practice_on)
        return;
    stc_practice_row = Practice_RowIndex(name);
}

// The punish the request says a Trial is about (version 4), for the Trial's
// panel: its line ("" for none) and its steps (PracticePunishStep, the
// checklist). Returns how many steps there are, or -1 when the request has no
// punish for this Trial - any other Trial of a set, a routine, a request from
// before version 4, a session nobody asked for. A step this build doesn't
// know how to tell is kept, to be watched (PRACTICE_CHECK_WATCH).
int Practice_Punish(const char *trial, const char **text, const void **steps)
{
    static char line[32];
    static PracticePunishStep kept[PRACTICE_PUNISH_STEPS];
    PracticePunish *p = &stc_practice.punish;
    if (!stc_practice_on || stc_practice.req.version < 4 || trial == NULL
            || (p->text[0] == 0 && p->steps_n == 0)
            || strncmp(p->trial, trial, sizeof(p->trial) - 1) != 0)
        return -1;
    memcpy(line, p->text, sizeof(line));
    line[sizeof(line) - 1] = 0;
    int n = p->steps_n < PRACTICE_PUNISH_STEPS ? p->steps_n : PRACTICE_PUNISH_STEPS;
    for (int i = 0; i < n; i++) {
        kept[i] = stc_practice.punish_steps[i];
        kept[i].label[sizeof(kept[i].label) - 1] = 0;
        if (kept[i].check >= PRACTICE_CHECK_COUNT)
            kept[i].check = PRACTICE_CHECK_WATCH;
    }
    *text = line;
    *steps = kept;
    return n;
}

// The chance of each CPU recording slot the request gives a Trial (version 5),
// percent for slots 1-6, into `chance`. Returns 1 when it gives this Trial
// some, 0 when not - any Trial it doesn't name, a table that isn't where it
// can be, a request from before version 5, a session nobody asked for: the
// Trial plays slot 1, as it always did.
int Practice_SlotChances(const char *trial, u8 *chance)
{
    PracticeSlotTable *t = &stc_practice.slots;
    if (!stc_practice_on || stc_practice.req.version < 5 || trial == NULL || t->n == 0)
        return 0;
    int options_n = stc_practice.req.options_n < PRACTICE_OPTIONS
        ? stc_practice.req.options_n : PRACTICE_OPTIONS;
    u32 first = PRACTICE_OPTIONS_AT + options_n * sizeof(PracticeOption);
    if (t->at < first || t->at + (u32)t->n * sizeof(PracticeSlotChances) > PRACTICE_SIZE)
        return 0;
    PracticeSlotChances *row = (PracticeSlotChances *)((u8 *)&stc_practice + t->at);
    for (int i = 0; i < t->n; i++, row++) {
        if (strncmp(row->trial, trial, sizeof(row->trial) - 1) != 0)
            continue;
        int sum = 0;
        for (int s = 0; s < PRACTICE_SLOTS; s++) {
            chance[s] = row->chance[s] <= 100 ? row->chance[s] : 100;
            sum += chance[s];
        }
        return sum > 0;
    }
    return 0;
}

// What the request says a Trial is (version 6): its PracticeTrialGoal, copied
// into `goal` with its strings ended. Returns its row in the table, from 1,
// when the request names this Trial (a Trial attempt's run record carries it),
// 0 when not - a Trial it doesn't name, a table that isn't where it can be, a
// request from before version 6: the Trial is a version 5 one.
int Practice_TrialGoal(const char *trial, void *goal)
{
    PracticeGoalTable *t = &stc_practice.goals;
    if (!stc_practice_on || stc_practice.req.version < 6 || trial == NULL || t->n == 0)
        return 0;
    int options_n = stc_practice.req.options_n < PRACTICE_OPTIONS
        ? stc_practice.req.options_n : PRACTICE_OPTIONS;
    u32 first = PRACTICE_OPTIONS_AT + options_n * sizeof(PracticeOption);
    if (t->at < first || t->at + (u32)t->n * sizeof(PracticeTrialGoal) > PRACTICE_SIZE)
        return 0;
    PracticeTrialGoal *row = (PracticeTrialGoal *)((u8 *)&stc_practice + t->at);
    for (int i = 0; i < t->n; i++, row++) {
        if (strncmp(row->trial, trial, sizeof(row->trial) - 1) != 0)
            continue;
        PracticeTrialGoal *out = goal;
        *out = *row;
        out->trial[sizeof(out->trial) - 1] = 0;
        out->kind[sizeof(out->kind) - 1] = 0;
        if (out->goal >= PRACTICE_GOAL_COUNT)
            out->goal = PRACTICE_GOAL_FREE;     // a goal this build can't judge judges nothing
        return i + 1;
    }
    return 0;
}

static void Practice_Message(int color, const char *format, const char *arg)
{
    Message_Display(PRACTICE_OSD_MISC, MSGQUEUE_GENERAL, color, (char *)format, arg);
}

// A routine's step reached its goal: say so, and move on in a moment. Goals
// count every row played in the step (a trial set's trials, the Lab's timing
// rows as well as the Lab's own).
static void Practice_CheckGoal(void)
{
    if (stc_step < 0 || stc_advance >= 0)
        return;
    PracticeStep *s = &stc_practice.steps[stc_step];
    if (s->status != PRACTICE_STEP_PLAYING || s->goal_kind == PRACTICE_GOAL_NONE || s->goal == 0)
        return;
    PracticeResults *res = &stc_practice.res;
    u32 have = 0;
    for (u32 i = 0; i < res->rows_n; i++) {
        PracticeRow *row = &res->rows[i];
        if (row->step != Practice_Tag())
            continue;
        switch (s->goal_kind)
        {
        case PRACTICE_GOAL_PASSES: have += row->passes; break;
        case PRACTICE_GOAL_ATTEMPTS: have += row->attempts; break;
        case PRACTICE_GOAL_SECONDS: have += row->frames / 60; break;
        case PRACTICE_GOAL_STREAK: if (row->best_streak > have) have = row->best_streak; break;
        case PRACTICE_GOAL_PROGRESS: if (row->best_progress > have) have = row->best_progress; break;
        }
    }
    if (have < s->goal)
        return;
    s->status = PRACTICE_STEP_REACHED;
    res->steps_done++;
    stc_practice_dirty = true;
    if (stc_order_pos + 1 >= stc_steps_n) {
        res->status |= PRACTICE_ROUTINE_DONE;
        Practice_Message(MSGCOLOR_GREEN, "Goal reached\nRoutine done!%s", "");
    } else {
        PracticeStep *next = &stc_practice.steps[stc_order[stc_order_pos + 1]];
        Practice_Message(MSGCOLOR_GREEN, "Goal reached\nNext: %s\nA on the next screen",
                         next->kind == PRACTICE_TRIAL ? "a moment" : next->target);
        stc_advance = PRACTICE_ADVANCE_FRAMES;
        stc_advance_wait = 0;
    }
    Practice_Save();
}

// The next step, readied for its CSS: false when none of the rest is there.
// Leaving a match - ours or the event ending it - comes back to the event
// select screen with the next event picked; A there opens its CSS, which picks
// and starts it by itself. (Nothing of ours runs on that screen to press it:
// neither a proc made at the scene change nor its borrowed think ran there.)
static int Practice_NextSetup(void)
{
    stc_advance = -1;
    stc_order_pos++;
    stc_practice_dirty = true;
    if (!Practice_Begin()) {
        stc_practice.res.status |= PRACTICE_ROUTINE_DONE;
        return false;
    }
    return true;
}

static void Practice_NextStep(void)
{
    if (!Practice_NextSetup()) {
        Practice_Message(MSGCOLOR_WHITE, "Routine done!%s", "");
        return;
    }
    // leave the match the way the events' Exit does
    memset(event_vars->rng, 0, sizeof(*event_vars->rng));
    stc_match->state = 3;
    Match_EndVS();
}

// A run into the ring (when there is one): who, where, when, and the event's
// own numbers. Made while a write has the card, it waits in stc_pending.
static void Practice_RecordRun(int kind, int passed, int v0, int v1, int v2)
{
    if (!stc_ring_on || kind == PRACTICE_REC_NONE)
        return;
    PracticeRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.ticks = OSGetTime();
    rec.frame = stc_match->time_frames;
    rec.kind = kind;
    rec.result = passed ? 1 : 0;
    GOBJ *hmn = Fighter_GetGObj(0);
    GOBJ *cpu = Fighter_GetGObj(1);
    rec.fighter = hmn ? Fighter_GetExternalID(((FighterData *)hmn->userdata)->ply) : 0xFF;
    rec.cpu = cpu ? Fighter_GetExternalID(((FighterData *)cpu->userdata)->ply) : 0xFF;
    rec.stage = Stage_GetExternalID();
    rec.flags = (stc_cur != NULL ? PRACTICE_REC_REQUESTED : 0) | (stc_step >= 0 ? PRACTICE_REC_ROUTINE : 0);
    rec.boot = stc_practice.ring.boots;
    rec.v0 = v0;
    rec.v1 = v1 < -32768 ? -32768 : v1 > 32767 ? 32767 : v1;
    rec.v2 = v2 < -32768 ? -32768 : v2 > 32767 ? 32767 : v2;
    if (stc_pw_state != PW_IDLE) {
        if (stc_pending_n < PRACTICE_PENDING)
            stc_pending[stc_pending_n++] = rec;
        else
            stc_practice.ring.dropped++;
    } else if (PracticeRing_Append(&stc_ring, &rec)) {
        stc_ring_dirty = true;
    }
    stc_practice_dirty = true;
}

// the event's own numbers for its next attempt's run (instead of progress, goal)
void Practice_Detail(int v0, int v1, int v2)
{
    stc_detail[0] = v0;
    stc_detail[1] = v1;
    stc_detail[2] = v2;
    stc_detail_set = true;
}

static void Practice_AttemptRow(int row_i, int kind, int passed, int progress, int goal)
{
    if (!stc_practice_on)
        return;
    if (stc_detail_set)
        Practice_RecordRun(kind, passed, stc_detail[0], stc_detail[1], stc_detail[2]);
    else
        Practice_RecordRun(kind, passed, progress, goal, 0);
    stc_detail_set = false;
    if (row_i < 0)
        return;
    PracticeRow *row = &stc_practice.res.rows[row_i];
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
    Practice_CheckGoal();
}

void Practice_Attempt(int passed, int progress, int goal)
{
    Practice_AttemptRow(stc_practice_row, stc_rec_kind, passed, progress, goal);
}

// A Trial attempt played in Practice (Trials > Attempts): judged on screen,
// never counted - no attempt, pass or run record, only how many there were
// (the results' `unscored`, version 7), so zekku can say the sitting was
// practice rather than "nothing counted"
void Practice_Unscored(void)
{
    if (!stc_practice_on)
        return;
    if (stc_practice.res.unscored < 255)
        stc_practice.res.unscored++;
    stc_practice_dirty = true;
}

// An attempt on a row of its own, beside the event's (the Lab's chase after
// a throw): its run record is `kind` (PRACTICE_REC_*), with Practice_Detail's
// numbers when they were given.
void Practice_Count(const char *row, int kind, int passed)
{
    if (!stc_practice_on || row == NULL)
        return;
    Practice_AttemptRow(Practice_RowIndex(row), kind, passed, 0, 0);
}

// a timing pass is at most this many frames late
int Practice_LateFrames(void)
{
    return stc_practice.req.version >= 2 ? stc_practice.req.late_frames : PRACTICE_LATE_V1;
}

// The Lab's timing overlays, counted off the message they put on screen: all
// three print "Frame N" with frame 1 the first frame you could have, so N - 1
// is how late it was. Each gets a row of its own, next to the Lab's.
static const struct { const char *prefix; const char *row; int rec; } stc_osd_counts[] = {
    { "Act OoWait\n", "Training Lab: Act OoLag", PRACTICE_REC_ACTOOLAG },  // the Act OoLag toggle
    { "Act OoAutocancel\n", "Training Lab: Act OoLag", PRACTICE_REC_ACTOOLAG }, // (the same)
    { "Fastfall\n", "Training Lab: Fastfall Timing", PRACTICE_REC_FASTFALL },
    { "Act OoHitstun\n", "Training Lab: Act OoHitstun", PRACTICE_REC_ACTOOHITSTUN },
};

int Practice_OSDKind(const char *format)
{
    if (!stc_practice_on || !stc_in_lab || format == NULL)
        return -1;
    for (u32 i = 0; i < countof(stc_osd_counts); i++) {
        const char *p = stc_osd_counts[i].prefix;
        if (strncmp(format, p, strlen(p)) == 0)
            return i;
    }
    return -1;
}

void Practice_OSDMessage(int queue_num, int kind, int value)
{
    if (kind < 0 || kind >= (int)countof(stc_osd_counts))
        return;
    GOBJ *hmn = Fighter_GetGObj(0);
    if (hmn == NULL || ((FighterData *)hmn->userdata)->ply != queue_num)
        return;                   // the CPU's own overlay
    // One act, one count. The Act OoWait overlay puts its message up on two
    // frames running for a single act (its check looks back over the last
    // six states, and Wait is still among them the frame after) - the same
    // kind and the same frame number a frame apart. Seen live: four jumps
    // out of Wait came back as eight attempts.
    static int last_kind = -1, last_value = -1, last_timer = -100;
    int now = event_vars->game_timer;
    if (kind == last_kind && value == last_value && now - last_timer <= 2 && now >= last_timer)
        return;
    last_kind = kind;
    last_value = value;
    last_timer = now;
    int late = value - 1;
    if (late < 0)
        late = 0;
    int n = Practice_LateFrames();
    Practice_Detail(value, late, n);
    Practice_AttemptRow(Practice_RowIndex(stc_osd_counts[kind].row), stc_osd_counts[kind].rec,
                        late <= n, 0, n);
}

// write now, without waiting for a quiet moment (a trial's clear)
void Practice_Save(void)
{
    if (stc_practice_on && stc_practice_dirty)
        Practice_WriteStart();
}

// Write now and wait for it: for a count made as the match ends on the same
// frame (Shined Blind's), which a write one step a frame wouldn't finish -
// and outside a match nothing of ours writes. A write already under way is
// finished first. The game stands still for the card's time (a third of a
// second), at a moment it is ending anyway.
void Practice_SaveNow(void)
{
    if (!stc_practice_on)
        return;
    while (stc_pw_state != PW_IDLE) {
        while (!stc_pw_done)
            blr2();
        Practice_WriteStep();
    }
    Practice_WriteNow();
}

// a frame of play (the match timer's proc, which pausing stops)
void Practice_Tick(void)
{
    if (!stc_practice_on || stc_practice_row < 0)
        return;
    // time played is worth keeping current too, but not worth more than a
    // write every ten seconds
    PracticeRow *row = &stc_practice.res.rows[stc_practice_row];
    if (++row->frames % 600 == 0)
        stc_practice_dirty = true;
    if (row->frames % 60 == 0)
        Practice_CheckGoal();
}

////////////////////////
/// Options (F2)     ///
////////////////////////

// Set one option as picking it in the menu does (EventMenu_ChangeOptionVal,
// minus redrawing a menu that isn't open): the value, then its OnChange.
static int Practice_SetOption(EventMenu *menu, PracticeOption *po)
{
    po->path[sizeof(po->path) - 1] = 0;
    po->value[sizeof(po->value) - 1] = 0;
    EventOption *o = Practice_FindOption(menu, po->path, 0);
    if (o == NULL)
        return PRACTICE_OPT_NO_OPTION;
    int val = 0;
    int result = Practice_OptionValue(o, po->value, &val);
    if (result != PRACTICE_OPT_SET)
        return result;
    o->val_prev = o->val;
    o->val = val;
    if (o->OnChange)
        o->OnChange(event_vars->menu_gobj, val);
    return PRACTICE_OPT_SET;
}

// The step's options, into the event that has just loaded - if it is the
// step's event (wander off to another and it's left alone). An event file is
// loaded fresh every match, so this runs every time the event loads.
static void Practice_ApplyOptions(EventMenu *menu)
{
    PracticeRequest *req = &stc_practice.req;
    if (req->version < 2 || req->options_n == 0 || stc_cur == NULL)
        return;
    if (stc_memcard->TM_EventPage != stc_step_page || stc_memcard->EventBackup.event != stc_step_event)
        return;
    int want = stc_step >= 0 ? stc_step : 0;
    int n = req->options_n < PRACTICE_OPTIONS ? req->options_n : PRACTICE_OPTIONS;
    // Melee's own card save is held off while they are set, and "changed" put
    // back after: the Lab's OSD toggles save the card from their OnChange, and
    // in a session this boots, Melee's save crashes (an invalid read in the
    // OS's memcpy) - from the load, the first frame, two seconds in, from any
    // caller (CHANGES.md, "Things that went wrong"). The first instruction of
    // Memcard_SaveIfChanged is a blr meanwhile; the toggles still take, only
    // Melee's save file doesn't get them (the request sets them every time).
    u32 *save_fn = (u32 *)PRACTICE_SAVE_FN;
    u32 save_first = *save_fn;
    int memcard_changed = stc_memcard_state->memcard_changed;
    *save_fn = PRACTICE_PPC_BLR;
    Practice_FlushCode(save_fn, 4);
    for (int i = 0; i < n; i++) {
        PracticeOption *po = &stc_practice.options[i];
        if (po->step != want)
            continue;
        po->result = menu ? Practice_SetOption(menu, po) : PRACTICE_OPT_NO_MENU;
        if (po->result != PRACTICE_OPT_SET)
            stc_practice.res.status |= PRACTICE_OPTION_FAILED;
    }
    *save_fn = save_first;
    Practice_FlushCode(save_fn, 4);
    stc_memcard_state->memcard_changed = memcard_changed;
    stc_practice_dirty = true;
}

////////////////////////
/// Scenes and match ///
////////////////////////

// the asm events have no C of their own to count with: watch the fighters
static void Practice_WatchThink(GOBJ *gobj);

// what an event's attempts record as
static int Practice_RecKind(EventDesc *desc)
{
    static const struct { const char *file; int kind; } files[] = {
        { "lcancel", PRACTICE_REC_LCANCEL }, { "ledgedash", PRACTICE_REC_LEDGEDASH },
        { "wavedash", PRACTICE_REC_WAVEDASH }, { "edgeguard", PRACTICE_REC_EDGEGUARD },
        { "eggs", PRACTICE_REC_EGGS }, { "slalom", PRACTICE_REC_SLALOM },
        { "lab", PRACTICE_REC_TRIAL },
    };
    if (desc->eventFile != NULL) {
        for (u32 i = 0; i < countof(files); i++) {
            if (strncmp(desc->eventFile, files[i].file, 16) == 0)
                return files[i].kind;
        }
        return PRACTICE_REC_NONE;
    }
    switch (desc->jumpTableIndex)
    {
    case JUMP_MULTISHINE: return PRACTICE_REC_SHINE;
    case JUMP_AMSAHTECH: return PRACTICE_REC_AMSAH;
    case JUMP_LEDGETECH: return PRACTICE_REC_LEDGETECH;
    case JUMP_REVERSAL: return PRACTICE_REC_REVERSAL;
    case JUMP_COMBO: return PRACTICE_REC_COMBO;
    }
    return PRACTICE_REC_NONE;
}

void Practice_EventLoad(EventDesc *desc)
{
    stc_rec_kind = Practice_RecKind(desc);
    stc_detail_set = false;
    if (stc_practice_staged != NULL) {
        stc_practice_staged->stage = -1;
        stc_practice_staged = NULL;
    }
    stc_in_lab = desc->eventFile != NULL && strncmp(desc->eventFile, "lab", 4) == 0;
    // the Lab's rows are its trials when it opened for one (Trials_Begin names
    // them); otherwise every event, the Lab too, is a row of its own
    if (stc_in_lab && stc_cur != NULL && stc_cur->kind == PRACTICE_TRIAL)
        stc_practice_row = -1;
    else
        Practice_Row(desc->eventName);
}

// After the event's own init, menu and all (EventLoad): the options are set
// on the match's first frame (PRACTICE_OPTIONS_FRAME), from EventUpdate - which
// runs before the event's think, so Edgeguard's first launch (on that frame)
// already has them - and not while our own write has the card.
static EventMenu *stc_options_menu = NULL;
static int stc_options_due = false;

void Practice_EventReady(EventMenu *menu)
{
    if (!stc_practice_on)
        return;
    stc_options_menu = menu;
    stc_options_due = true;
}

// The options are set on the match's first frame unless our own write has
// the card then - and the write the boot starts is often still going on that
// frame, so they come a few frames late. An event that acts on its first
// frame (Edgeguard's first launch) asks this and waits: seen live, the first
// launch of a Custom 280-300 knockback request went out at the default
// strength.
int Practice_OptionsDue(void)
{
    return stc_practice_on && stc_options_due;
}

////////////////////////
/// Asm event watch  ///
////////////////////////

// Per match. Amsah-Tech and Ledgetech: a hit opens an attempt, a tech closes it
// as a pass, landing without one (or anything else) as a miss. Shined Blind:
// shines in a run. Reversal: how late you act out of shield. Combo Training:
// hits in a combo, and whether it killed.
static int stc_w_prev_state = -1;
static int stc_w_prev_hitstun = 0;
static float stc_w_prev_percent = 0;
static int stc_w_open = false;
static int stc_w_frames = 0;
static int stc_w_count = 0;
static int stc_w_best = 0;
static float stc_w_pct0 = 0, stc_w_pct_top = 0;   // a combo's percent at its start, and its top

// the match timer, as the asm events read it (MatchInfo_LoadSeconds and
// MatchInfo_LoadSubSeconds in ASM/Globals.s)
static int (*MatchInfo_LoadSeconds)(void) = (void *)0x8016aeec;
static int (*MatchInfo_LoadSubSeconds)(void) = (void *)0x8016aefc;

enum { OOS_IDLE, OOS_STUN, OOS_WAIT };

static int Practice_InDamage(int st)
{
    return (st >= ASID_DAMAGEHI1 && st <= ASID_DAMAGEFLYROLL) || st == ASID_DAMAGEFALL;
}

static int Practice_IsTech(int st)
{
    return st >= ASID_PASSIVE && st <= ASID_PASSIVECEIL;
}

// hit, knocked down, grabbed or thrown: the victim of a combo can't get out yet
static int Practice_Stuck(FighterData *d)
{
    int st = d->state_id;
    return d->flags.hitstun || d->flags.hitlag || Practice_InDamage(st)
        || (st >= ASID_DOWNBOUNDU && st <= ASID_DOWNSPOTD) || Practice_IsTech(st)
        || (st >= ASID_CAPTUREPULLEDHI && st <= ASID_CAPTUREJUMP)
        || (st >= ASID_THROWNF && st <= ASID_THROWNLWWOMEN)
        || (st >= ASID_THROWNFF && st <= ASID_THROWNFLW);
}

static void Practice_WatchTech(FighterData *h)
{
    int st = h->state_id;
    int hitstun = h->flags.hitstun;
    if (!stc_w_open) {
        if (hitstun && !stc_w_prev_hitstun) {
            stc_w_open = true;
            stc_w_frames = 0;
        }
    } else {
        stc_w_frames++;
        if (Practice_IsTech(st)) {
            Practice_Detail(stc_w_frames, st, 0);
            Practice_Attempt(true, 0, 0);
            stc_w_open = false;
        } else if (st == ASID_DOWNBOUNDU || st == ASID_DOWNBOUNDD || h->flags.dead
                || stc_w_frames > 300
                || (!hitstun && !h->flags.hitlag && !Practice_InDamage(st))) {
            Practice_Detail(stc_w_frames, h->flags.dead ? -1 : st, 0);
            Practice_Attempt(false, 0, 0);
            stc_w_open = false;
        }
    }
    stc_w_prev_hitstun = hitstun;
}

static void Practice_WatchShine(FighterData *h)
{
    // Fox's and Falco's shine on the ground and in the air, from its first
    // frame, as the event scores it
    int st = h->state_id;
    if ((st == 0x168 || st == 0x16D) && st != stc_w_prev_state)
        stc_w_count++;
    // The run ends where the event ends it (MultishineThink: no seconds left,
    // subseconds 59), the match with it. For Shined Blind this proc runs just
    // before the event's think (Practice_MatchStart), so it sees that frame -
    // a count made after it would never reach the card: writes happen in a
    // match, and this one goes back to the event select screen.
    if (!stc_w_open && MatchInfo_LoadSeconds() == 0 && MatchInfo_LoadSubSeconds() == 59) {
        stc_w_open = true;        // counted
        Practice_Attempt(stc_w_count > 0 && stc_w_count >= stc_w_best, stc_w_count, stc_w_best);
        Practice_SaveNow();
    }
}

static void Practice_WatchOoS(FighterData *h)
{
    int st = h->state_id;
    int n = Practice_LateFrames();
    switch (stc_w_open)
    {
    case OOS_IDLE:
        if (st == ASID_GUARDSETOFF)
            stc_w_open = OOS_STUN;
        break;
    case OOS_STUN:
        if (st == ASID_GUARDSETOFF)
            break;
        stc_w_frames = 0;         // the first frame you could act
        stc_w_open = OOS_WAIT;
        __attribute__((fallthrough)); // this frame is judged too
    case OOS_WAIT:
        if (st == ASID_GUARDSETOFF) {
            stc_w_open = OOS_STUN; // hit again before acting
        } else if (h->flags.hitstun || h->flags.dead || Practice_InDamage(st)) {
            Practice_Detail(stc_w_frames, -1, n);
            Practice_Attempt(false, 0, n);
            stc_w_open = OOS_IDLE;
        } else if (st == ASID_GUARDON || st == ASID_GUARD || st == ASID_GUARDOFF
                || st == ASID_GUARDREFLECT) {
            if (++stc_w_frames > 60) {
                Practice_Detail(stc_w_frames, st, n);
                Practice_Attempt(false, 0, n);
                stc_w_open = OOS_IDLE;
            }
        } else {
            Practice_Detail(stc_w_frames, st, n);
            Practice_Attempt(stc_w_frames <= n, 0, n);
            stc_w_open = OOS_IDLE;
        }
        break;
    }
}

static void Practice_WatchCombo(FighterData *c)
{
    float pct = c->dmg.percent;
    int st = c->state_id;
    int grabbed = (st >= ASID_CAPTUREPULLEDHI && st <= ASID_CAPTUREJUMP)
        || (st >= ASID_THROWNF && st <= ASID_THROWNLWWOMEN)
        || (st >= ASID_THROWNFF && st <= ASID_THROWNFLW);
    // a hit adds damage and leaves them in hitlag, hitstun or a grab (the
    // event's own percent buttons only add damage)
    int hit = pct > stc_w_prev_percent + 0.01f
        && (c->flags.hitlag || c->flags.hitstun || Practice_InDamage(st) || grabbed);
    if (!stc_w_open) {
        if (hit) {
            stc_w_open = true;
            stc_w_count = 1;
            stc_w_frames = 0;
            stc_w_pct0 = stc_w_prev_percent;
            stc_w_pct_top = pct;
        }
    } else {
        stc_w_frames++;
        if (!c->flags.dead && pct > stc_w_pct_top)
            stc_w_pct_top = pct;
        int damage = (int)(stc_w_pct_top - stc_w_pct0);
        // dead as soon as it is in a dead state: a star KO spends its first
        // frames in DeadUpStar without the dead flag, and out of hitstun,
        // which used to end the combo there as a miss (seen live: an up-smash
        // at 180% that star-KO'd came back a miss)
        if (c->flags.dead || (st >= ASID_DEADDOWN && st <= ASID_DEADUPFALLHITCAMERAICE)) {
            Practice_Detail(stc_w_count, damage, stc_w_frames);
            Practice_Attempt(true, stc_w_count, 0);
            stc_w_open = false;
        } else if (pct < stc_w_prev_percent - 0.01f) {
            Practice_Detail(stc_w_count, damage, stc_w_frames);
            Practice_Attempt(false, stc_w_count, 0); // put back to a saved position
            stc_w_open = false;
        } else if (hit) {
            stc_w_count++;
        } else if (!Practice_Stuck(c)) {
            Practice_Detail(stc_w_count, damage, stc_w_frames);
            Practice_Attempt(false, stc_w_count, 0);
            stc_w_open = false;
        }
    }
    stc_w_prev_percent = pct;
}

static void Practice_WatchThink(GOBJ *gobj)
{
    Practice_Tick();
    Practice_Update();
    GOBJ *hmn = Fighter_GetGObj(0);
    GOBJ *cpu = Fighter_GetGObj(1);
    FighterData *h = hmn ? hmn->userdata : NULL;
    FighterData *c = cpu ? cpu->userdata : NULL;
    if (h == NULL)
        return;
    switch (stc_obs_kind)
    {
    case JUMP_AMSAHTECH:
    case JUMP_LEDGETECH:
        Practice_WatchTech(h);
        break;
    case JUMP_MULTISHINE:
        Practice_WatchShine(h);
        break;
    case JUMP_REVERSAL:
        Practice_WatchOoS(h);
        break;
    case JUMP_COMBO:
        if (c)
            Practice_WatchCombo(c);
        break;
    }
    stc_w_prev_state = h->state_id;
}

// A match starts, any event (StartOSDs, which the C events' EventLoad and every
// asm event's own load both call). The asm events have no EventLoad: their row,
// their options (none can be set) and a proc to count them and write are here.
void Practice_MatchStart(void)
{
    stc_obs_kind = -1;
    stc_rec_kind = PRACTICE_REC_NONE;
    stc_advance = -1;
    stc_in_lab = false;
    stc_options_due = false;
    if (!stc_practice_on)
        return;
    EventDesc *desc = GetEventDesc(stc_memcard->TM_EventPage, stc_memcard->EventBackup.event);
    if (desc == NULL || desc->eventFile != NULL)
        return;                   // a C event: EventLoad does it

    stc_obs_kind = desc->jumpTableIndex;
    stc_w_prev_state = -1;
    stc_w_prev_hitstun = 0;
    stc_w_prev_percent = 0;
    stc_w_open = false;
    stc_w_frames = 0;
    stc_w_count = 0;
    stc_w_best = Events_GetSavedScore(stc_memcard->EventBackup.event);
    Practice_EventLoad(desc);
    // their options can't be set (no C menu): marked so now, as no match
    // timer runs here for Practice_Update to wait on
    Practice_ApplyOptions(NULL);
    // after the event's own think, to see the frame it made (priority 20, as
    // the OSDs) - but Shined Blind's just before it (its think is 17), to see
    // the frame it ends the run on
    GOBJ *gobj = GObj_Create(0, 7, 0);
    GObj_AddProc(gobj, Practice_WatchThink, stc_obs_kind == JUMP_MULTISHINE ? 16 : 20);
}

void Practice_SceneChange(void)
{
    if (!stc_practice_on)
        return;
    stc_obs_kind = -1;
    // A step whose goal was reached as its match ended by itself (Eggs-ercise's
    // minute, Shined Blind's ten seconds), or was left from the pause menu while
    // "Goal reached" was up: the next step is readied from here.
    if (stc_advance >= 0)
        Practice_NextSetup();
    // where the game got to, written with the next save. Not written here: the
    // card never answers in the middle of a scene change (the game hung on it)
    stc_practice.res.scene = (stc_scene_info->major_curr << 8) | stc_scene_info->minor_curr;
    stc_practice_dirty = true;
    if (!stc_css_fighter && !stc_css_cpu)
        return;
    if (stc_scene_info->major_curr != PRACTICE_MAJOR_EVENT || stc_scene_info->minor_curr != 0)
        return;
    GOBJ *gobj = GObj_Create(0, 0, 0);
    GObj_AddProc(gobj, Practice_CSSThink, 8);
    // the first time only: the CSS is yours after that
    stc_css_run_fighter = stc_css_fighter;
    stc_css_run_cpu = stc_css_cpu;
    stc_css_fighter = false;
    stc_css_cpu = false;
}

// Every frame, paused or not: a write under way takes its next step, and
// unsaved results start one at a quiet moment - the pause menu, or no buttons,
// sticks or triggers for a while, which is also what reaching for the mouse to
// close Dolphin looks like. (The write doesn't stall the game, but the card
// is Melee's too: the less it is held mid-play, the less there is to collide.)
// A routine moving on waits for its "Goal reached" and for the write.
void Practice_Update(void)
{
    if (!stc_practice_on)
        return;
    Practice_WriteStep();
    if (stc_options_due) {
        // not while our own write has the card; and ours waits for them
        if (stc_pw_state != PW_IDLE || event_vars->game_timer < PRACTICE_OPTIONS_FRAME)
            return;
        stc_options_due = false;
        Practice_ApplyOptions(stc_options_menu);
    }
    int paused = Pause_CheckStatus(1) == 2;
    if (stc_advance > 0 && !paused)
        stc_advance--;
    if (stc_advance == 0) {
        // the results first, unless the card won't take them (two seconds)
        if (stc_pw_state == PW_IDLE && (!stc_practice_dirty || ++stc_advance_wait > 120)) {
            Practice_NextStep();
            return;
        }
        if (stc_pw_state == PW_IDLE)
            Practice_WriteStart();
        return;
    }
    if (!stc_practice_dirty || stc_pw_state != PW_IDLE)
        return;
    int limit = stc_practice.req.idle_frames ? stc_practice.req.idle_frames : PRACTICE_IDLE_FRAMES;
    if (!paused) {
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
