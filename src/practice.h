#ifndef PRACTICE_H
#define PRACTICE_H

// Melee Lab edition, the practice loop (see "Practice loop" in CHANGES.md).
//
// Melee Lab puts one small file on the memory card before it starts Dolphin -
// what to open - and reads the same file back after Dolphin has closed - how it
// went. One 8 KB block: the request at the start, the results at 0x100, a
// routine's steps at 0x1200 and event options at 0x1400. The card is big-endian
// like the GameCube, so the structs below are the file.
//
// Versions. A version 1 request is the first 0x30 bytes with zeros after them;
// version 2 adds the fields from 0x30 on and the steps and options blocks;
// version 3 the run ring; version 4 the punish a Trial is about (0x38);
// version 5 the chance of each CPU recording slot in a Trial (0x80);
// version 6 what each Trial is and what it is judged on (0x84);
// version 7 the request's trial flags (0x37): After the Result and Attempts,
// and the results' count of attempts played in Practice (0x11E).
// The magic stays "MLP1" either way, so an older build still opens what a
// version 2 request's header names (Melee Lab writes a routine's first step
// into the header too) and ignores the rest.

#define PRACTICE_FILENAME "MLPRACTICE"
#define PRACTICE_SIZE 8192                 // one card block
#define PRACTICE_VERSION 7                 // what this build reads and writes
#define PRACTICE_ROWS 64
#define PRACTICE_STEPS 8
#define PRACTICE_OPTIONS 32
#define PRACTICE_STEPS_AT 0x1200
#define PRACTICE_OPTIONS_AT 0x1400
#define PRACTICE_IDLE_FRAMES 30            // when the request leaves it at 0
#define PRACTICE_LATE_V1 2                 // frames late a timing pass allows in a v1 request
#define PRACTICE_RING_AT 0x1120            // the run ring's header (version 3)
#define PRACTICE_REC_PER_BLOCK 256         // 32-byte run records in an 8 KB block
#define PRACTICE_BLOCKS_MAX 64             // a longer file's extra blocks are left alone

enum PracticeKind
{
    PRACTICE_NONE,
    PRACTICE_TRIAL, // a Melee Lab recording, played as a Trial in the Lab
    PRACTICE_EVENT, // an event, by the name it has in the menu
};

// what Melee Lab asks for (offset 0x000)
typedef struct PracticeRequest
{
    char magic[4];      // 0x00 "MLP1"
    u32 id;             // 0x04 Melee Lab's number for this launch, echoed in the results
    u8 kind;            // 0x08 PracticeKind
    u8 trial_mode;      // 0x09 1 Watch Demo, 2 Try It (the Lab's TRIAL_DEMO / TRIAL_TRY)
    u8 next_on_success; // 0x0A 1: a clear moves on to the next trial of the set
    u8 fighter;         // 0x0B an event's fighter (external id); 0xFF: pick it on the CSS
    u8 costume;         // 0x0C
    u8 stage;           // 0x0D an event's stage (external id); 0xFF: pick it on the SSS
    u8 idle_frames;     // 0x0E frames without input before unsaved results are written
    u8 pad;             // 0x0F
    char target[32];    // 0x10 trial: its file name on the card (TMREC_...); event: its name
    // version 2 - all zero in a version 1 request
    u8 version;         // 0x30 0 (version 1) or 2
    u8 cpu;             // 0x31 the CPU's fighter (external id), 0xFF: the event's own.
                        //      Sheik is asked for as Zelda (18); 19 is read as 18
    u8 cpu_costume;     // 0x32
    u8 late_frames;     // 0x33 timing counts: a pass is at most this many frames late
    u8 options_n;       // 0x34 option records in use at 0x1400
    u8 steps_n;         // 0x35 routine steps in use at 0x1200; 0: no routine
    u8 routine_flags;   // 0x36 PRACTICE_ROUTINE_*
    u8 trial_flags;     // 0x37 version 7: PRACTICE_TRIAL_* for every Trial it opens; padding before
} PracticeRequest;      // 0x38

#define PRACTICE_ROUTINE_SHUFFLE 0x01   // play the steps in a random order
// After the Result: Keep Going - a judged attempt plays on from where it is,
// the CPU the Lab's, instead of the moment starting over (lab.c, Trials)
#define PRACTICE_TRIAL_KEEP_GOING 0x01
// Attempts: Practice - judged and shown, never counted (no attempt, pass or
// run record; the results' `unscored` says how many there were)
#define PRACTICE_TRIAL_UNSCORED 0x02

// Version 4: the punish a Trial is about. Melee Lab's reversal Trials send
// the punish Phillip found as a line - "WD OoS > grab" - right after the
// request's header (0x38), and the proving run as a list of steps, each thing
// it did in order - "Shield", "Wavedash OoS", "Grab" - in block 0's gap after
// the run ring's header (0x1140). The Trial's panel says the line, and the
// steps are its checklist instead of the hits the demo lands, each ticked
// from the game as it's done (lab.c, Trials). All zeros: no punish, the
// checklist is the demo's hits, as before. An older build never reads either.
#define PRACTICE_PUNISH_STEPS 8
#define PRACTICE_PUNISH_STEPS_AT 0x1140

typedef struct PracticePunish
{
    char trial[32];     // 0x38 the Trial it goes with, by its recording's name (its row's)
    char text[32];      // 0x58 the punish in a line: "WD OoS > grab"; empty: no line
    u8 steps_n;         // 0x78 steps in use at 0x1140
    u8 pad[7];          // 0x79
} PracticePunish;       // 0x48, to 0x80

// Version 5: which CPU recording slot a Trial plays. A Melee Lab recording
// has the real game in CPU slot 1 and Phillip's simulations of the moment in
// slots 2-6. A Trial plays slot 1, as before, unless the request has a
// chance for each slot for it: then Try It's attempts (after the demo, which
// is always slot 1) play a slot picked by those chances, again at every
// restore - the Lab's own Recording > CPU Slot > Random with the slot
// chances set to them. Watch Demo always plays slot 1.
//
// The chances are a table of PracticeSlotChances, one a Trial by its
// recording's name, at `at` in block 0: Melee Lab puts it after the option
// records in use (0x1400 + options_n * 0x60), which nothing else writes. A
// table that would overlap them, or run past the block, is not read. An
// older build never reads any of it, and its Trials play slot 1.
#define PRACTICE_SLOTS 6

typedef struct PracticeSlotTable
{
    u8 n;               // 0x80 Trials in the table; 0: none, every Trial plays slot 1
    u8 pad;             // 0x81
    u16 at;             // 0x82 where the table is in block 0
} PracticeSlotTable;    // 0x04, to 0x84

typedef struct PracticeSlotChances
{
    char trial[32];     // 0x00 the Trial, by its recording's name (its row's)
    u8 chance[PRACTICE_SLOTS]; // 0x20 percent for CPU slots 1-6, 100 in all; an empty slot's is dropped
    u8 pad[2];          // 0x26
} PracticeSlotChances;  // 0x28

// Version 6: what each Trial is (zekku's trials v2, 2026-10-20). A table of
// PracticeTrialGoal, one a Trial by its recording's name, at `at` in block 0
// (zekku puts it after the slot table, or after the option records when there
// is none). It names the kind of moment for the Ready screen, the goal the
// Trial is judged on (B), how many clears it takes, which CPU slot plays
// Phillip's line with the human's slot 2 (D-Up), the frames the real game's
// hits came on (D: the CPU stops pressing the real game's buttons once an
// attempt goes another way) and the tier of Phillip's options (E). A Trial the
// table doesn't name is a version 5 Trial: its checklist is the demo's.
enum PracticeGoalKind
{
    PRACTICE_GOAL_DEMO,     // 0 the moves the demo lands, in order (the version 5 Trial)
    PRACTICE_GOAL_FREE,     // 1 free play, nothing judged
    PRACTICE_GOAL_STEPS,    // 2 the punish's steps (PracticePunish), in order
    PRACTICE_GOAL_HITS,     // 3 n hits in one punish, Slippi's: they never actionable 45 frames in a row
    PRACTICE_GOAL_KILL,     // 4 the stock, before they stand on the stage again
    PRACTICE_GOAL_DI,       // 5 the stick on the first hit's last hitlag frame within tol of di
    PRACTICE_GOAL_ESCAPE,   // 6 a punish on you, on how it went: alive, under n percent, or a hit of yours
    PRACTICE_GOAL_COUNT
};
#define PRACTICE_GOAL_TIERED 0x01   // flags: Phillip's options (the slot chances) after a clear
#define PRACTICE_GOAL_PUNISH 0x02   // flags: a punish's stock (a miss is "they got out")
#define PRACTICE_GOAL_LOST 0x08     // flags: ESCAPE - the real game lost the stock in this punish
#define PRACTICE_GOAL_LEAD 0x10     // flags: FREE - play its lead (a lead-in before the takeover, trial_lead.inc)
#define PRACTICE_GOAL_HITS_N 8

typedef struct PracticeGoalTable
{
    u8 n;               // 0x84 Trials in the table; 0: none
    u8 pad;             // 0x85
    u16 at;             // 0x86 where the table is in block 0
} PracticeGoalTable;    // 0x04, to 0x88

typedef struct PracticeTrialGoal
{
    char trial[32];     // 0x00 the Trial, by its recording's name (its row's)
    char kind[20];      // 0x20 the moment's kind as the Ready screen says it ("Missed Edgeguard")
    u8 goal;            // 0x34 PracticeGoalKind
    u8 n;               // 0x35 hits to land (GOAL_HITS)
    u8 clears;          // 0x36 Greats that clear it (0: 5)
    u8 line_slot;       // 0x37 CPU slot (2-6) playing Phillip's line with HMN slot 2; 0 none
    s16 di;             // 0x38 the DI's angle in degrees (0 right, 90 up); -1 none
    u8 di_tol;          // 0x3A how far off it may be, degrees
    u8 flags;           // 0x3B PRACTICE_GOAL_*
    u16 cpu_hits[PRACTICE_GOAL_HITS_N]; // 0x3C frames from the savestate the real game's hits on the CPU came on; 0xFFFF none
    u16 hmn_hits[PRACTICE_GOAL_HITS_N]; // 0x4C ... and on the human
    u16 end;            // 0x5C the frame the judging ends on (0: the recording's end)
    u16 lead;           // 0x5E a judged goal, or FREE with the LEAD flag: frames of your own real game before you take over (0: none)
} PracticeTrialGoal;    // 0x60

// how a step is told from the game (PracticePunishStep.check)
enum PracticeCheck
{
    PRACTICE_CHECK_WATCH,       //  0 not told: shown "(watch the demo)", never ticked, never waited on
    PRACTICE_CHECK_HIT,         //  1 a hit or grab lands with the move `arg` (its action state)
    PRACTICE_CHECK_SHIELD,      //  2 in shield
    PRACTICE_CHECK_JUMP,        //  3 jumpsquat starts
    PRACTICE_CHECK_WAVEDASH,    //  4 jumpsquat, an airdodge in 8 frames of it, landing in 10 of that
    PRACTICE_CHECK_WAVELAND,    //  5 an airdodge that lands in 12 frames, not a wavedash
    PRACTICE_CHECK_DASH,        //  6 a dash starts
    PRACTICE_CHECK_RUN,         //  7 a run starts
    PRACTICE_CHECK_LCANCEL,     //  8 an aerial lands L-cancelled
    PRACTICE_CHECK_FASTFALL,    //  9 a fastfall
    PRACTICE_CHECK_SHIELDDROP,  // 10 through a platform out of shield
    PRACTICE_CHECK_PLATDROP,    // 11 through a platform, not out of shield
    PRACTICE_CHECK_DOUBLEJUMP,  // 12 a double jump
    PRACTICE_CHECK_STATE,       // 13 the action state `arg` starts (a roll, a spotdodge...)
    PRACTICE_CHECK_COUNT,
};

#define PRACTICE_STEP_OOS 0x01  // out of shield: jump, wavedash, a hit's move (straight or from jumpsquat)
#define PRACTICE_STEP_JC 0x02   // a hit's move out of jumpsquat (JC grab)
#define PRACTICE_STEP_BACK 0x04 // a dash the other way from one before it, in 30 frames

typedef struct PracticePunishStep
{
    u8 check;           // 0x00 PracticeCheck
    u8 flags;           // 0x01 PRACTICE_STEP_*
    u16 arg;            // 0x02 HIT, STATE: the action state
    char label[20];     // 0x04 as the panel says it: "Wavedash OoS", "JC grab", "Nair"
} PracticePunishStep;   // 0x18

// one thing practised: a trial (by its recording's name) or an event
typedef struct PracticeRow
{
    char name[32];      // 0x00
    u32 attempts;       // 0x20
    u32 passes;         // 0x24
    u32 best_progress;  // 0x28 trials: most checklist moves landed in order in one attempt
    u32 goal;           // 0x2C trials: moves on the checklist
    u32 best_streak;    // 0x30 most passes in a row
    u32 streak;         // 0x34 passes in a row right now
    u32 frames;         // 0x38 frames played on it, pauses not counted
    u32 step;           // 0x3C the routine step it was played in, record index + 1; 0 outside one
} PracticeRow;          // 0x40

#define PRACTICE_BOOTED 1         // went straight into the target
#define PRACTICE_NOTFOUND 2       // no such trial or event: stayed in the menus
#define PRACTICE_CPU_REFUSED 4    // the event doesn't take that CPU: it got its own
#define PRACTICE_OPTION_FAILED 8  // an option record's result is not "set"
#define PRACTICE_ROUTINE_DONE 16  // the routine's last step reached its goal

// what TM-CE writes back (offset 0x100)
typedef struct PracticeResults
{
    char magic[4];      // 0x100 "MLR1"
    u32 id;             // 0x104 the request's
    u32 writes;         // 0x108 one more every time the file is written
    u32 status;         // 0x10C PRACTICE_BOOTED / _NOTFOUND / ... bits
    u32 rows_n;         // 0x110
    u32 scene;          // 0x114 the scene it last got to: major << 8 | minor
    u32 version;        // 0x118 PRACTICE_VERSION of the build that wrote it (0: version 1)
    u8 step;            // 0x11C the routine step being played, record index; 0xFF: none
    u8 steps_done;      // 0x11D steps whose goal was reached
    u8 unscored;        // 0x11E version 7: Trial attempts played in Practice, not counted (to 255)
    u8 pad;             // 0x11F
    PracticeRow rows[PRACTICE_ROWS]; // 0x120
} PracticeResults;      // to 0x1120

// A routine's step (offset 0x1200, 64 bytes each): what the request's header
// says for a single launch, plus a goal that moves on to the next step.
enum PracticeGoal
{
    PRACTICE_GOAL_NONE,     // stays on this step
    PRACTICE_GOAL_PASSES,   // passes
    PRACTICE_GOAL_ATTEMPTS, // attempts
    PRACTICE_GOAL_SECONDS,  // seconds played
    PRACTICE_GOAL_STREAK,   // passes in a row
    PRACTICE_GOAL_PROGRESS, // best progress (eggs, poles, shines, GALINT...)
};

enum PracticeStepStatus
{
    PRACTICE_STEP_WAITING,  // not played yet
    PRACTICE_STEP_PLAYING,  // started
    PRACTICE_STEP_REACHED,  // its goal was reached
    PRACTICE_STEP_NOTFOUND, // no such trial or event: skipped
};

typedef struct PracticeStep
{
    char target[32];    // 0x00 as the header's target
    u8 kind;            // 0x20 PracticeKind
    u8 trial_mode;      // 0x21
    u8 next_on_success; // 0x22
    u8 fighter;         // 0x23 0xFF: pick it on the CSS
    u8 costume;         // 0x24
    u8 stage;           // 0x25 0xFF: pick it on the SSS
    u8 cpu;             // 0x26 0xFF: the event's own
    u8 cpu_costume;     // 0x27
    u8 goal_kind;       // 0x28 PracticeGoal
    u8 status;          // 0x29 TM-CE: PracticeStepStatus
    u16 goal;           // 0x2A how many of goal_kind
    u8 order;           // 0x2C TM-CE: its place in the order played, from 1; 0 not yet
    u8 pad[19];         // 0x2D
} PracticeStep;         // 0x40

// An event option to set, by the name it has in the menu (offset 0x1400,
// 96 bytes each). Set as picking it in the menu would: the value changes and
// the option's own OnChange runs.
enum PracticeOptionResult
{
    PRACTICE_OPT_PENDING,   // not applied yet (its event hasn't loaded)
    PRACTICE_OPT_SET,       // set
    PRACTICE_OPT_NO_OPTION, // no option by that name in the event's menu
    PRACTICE_OPT_BAD_VALUE, // not one of its values, or out of its range
    PRACTICE_OPT_NOT_VALUE, // a submenu, an action or a label: nothing to set
    PRACTICE_OPT_NO_MENU,   // the event has no menu this can walk (the older asm events)
};

typedef struct PracticeOption
{
    u8 step;            // 0x00 the routine step it belongs to (record index); 0 without a routine
    u8 result;          // 0x01 TM-CE: PracticeOptionResult
    u8 pad[2];          // 0x02
    char path[60];      // 0x04 "OSDs > Fastfall Timing" ('>' or '/' between menus), or a name alone
    char value[32];     // 0x40 as the menu shows it: "Play Sound", "On", "104"
} PracticeOption;       // 0x60

// Version 3: every run of a counted event, as a record in a ring that fills
// the file's blocks after the first. The ring's header sits in block 0's gap
// between the results and the steps (0x1120). Melee Lab makes the file that
// long, and drains the ring by sequence number.
typedef struct PracticeRing
{
    char magic[4];      // 0x00 "MLRB": the file has a ring (blocks 1..n-1)
    u32 ring_id;        // 0x04 Melee Lab's, so it can tell this ring from another's
    u32 next_seq;       // 0x08 the sequence number the next record gets (from 1)
    u32 slot;           // 0x0C where the next record goes: 0..capacity-1
    u32 capacity;       // 0x10 records the ring holds: 256 a block after the first
    u16 boots;          // 0x14 one more every boot: runs of one sitting share it
    u16 pad;            // 0x16
    u32 dropped;        // 0x18 records lost because the ring couldn't take them
    u32 reserved;       // 0x1C
} PracticeRing;         // 0x20

enum PracticeRecordKind
{
    PRACTICE_REC_NONE,
    PRACTICE_REC_LCANCEL,       // 1 an aerial landing in L-Cancel Training
    PRACTICE_REC_LEDGEDASH,     // 2 a ledgedash
    PRACTICE_REC_WAVEDASH,      // 3 a wavedash
    PRACTICE_REC_EDGEGUARD,     // 4 an Edgeguard Training launch, resolved
    PRACTICE_REC_EGGS,          // 5 an Eggs-ercise minute
    PRACTICE_REC_SLALOM,        // 6 a Slalom minute
    PRACTICE_REC_SHINE,         // 7 a Shined Blind run
    PRACTICE_REC_AMSAH,         // 8 an Amsah-Tech hit
    PRACTICE_REC_LEDGETECH,     // 9 a Ledgetech hit
    PRACTICE_REC_REVERSAL,      // 10 a hit on your shield in Reversal Training
    PRACTICE_REC_COMBO,         // 11 a combo in Combo Training
    PRACTICE_REC_ACTOOLAG,      // 12 the Lab's Act OoLag overlay
    PRACTICE_REC_FASTFALL,      // 13 the Lab's Fastfall Timing overlay
    PRACTICE_REC_ACTOOHITSTUN,  // 14 the Lab's Act OoHitstun overlay
    PRACTICE_REC_TRIAL,         // 15 a Trial attempt (Try It)
    PRACTICE_REC_CHASE,         // 16 the Lab's chase after a throw (Practice_Count)
};

#define PRACTICE_REC_REQUESTED 0x01   // flags: the sitting was booted by a request
#define PRACTICE_REC_ROUTINE 0x02     // ...in a routine's step

// one run (32 bytes); v0..v2 are the event's own, see CHANGES.md
typedef struct PracticeRecord
{
    u64 ticks;          // 0x00 OSGetTime when it ended: 40.5 MHz ticks since 2000-01-01
    u32 seq;            // 0x08 its sequence number (0: an empty slot)
    u32 frame;          // 0x0C frames into the match (the match's own count)
    u8 kind;            // 0x10 PracticeRecordKind
    u8 result;          // 0x11 1 pass, 0 miss
    u8 fighter;         // 0x12 your fighter (external id)
    u8 stage;           // 0x13 stage (external id)
    u8 cpu;             // 0x14 the CPU's fighter (external id); 0xFF none
    u8 flags;           // 0x15 PRACTICE_REC_*
    u16 boot;           // 0x16 the ring's boots when it was made
    s32 v0;             // 0x18
    s16 v1;             // 0x1C
    s16 v2;             // 0x1E
} PracticeRecord;       // 0x20

typedef struct PracticeFile
{
    PracticeRequest req;                                             // 0x0000
    PracticePunish punish;                                           // 0x0038 (version 4)
    PracticeSlotTable slots;                                         // 0x0080 (version 5)
    PracticeGoalTable goals;                                         // 0x0084 (version 6)
    u8 pad[0x100 - sizeof(PracticeRequest) - sizeof(PracticePunish) - sizeof(PracticeSlotTable)
           - sizeof(PracticeGoalTable)];
    PracticeResults res;                                             // 0x0100
    PracticeRing ring;                                               // 0x1120
    PracticePunishStep punish_steps[PRACTICE_PUNISH_STEPS];          // 0x1140 (version 4)
    PracticeStep steps[PRACTICE_STEPS];                              // 0x1200
    PracticeOption options[PRACTICE_OPTIONS];                        // 0x1400
} PracticeFile;

void Practice_Boot(void);
void Practice_SceneChange(void);
void Practice_MatchStart(void);
void Practice_EventLoad(EventDesc *desc);
void Practice_EventReady(EventMenu *menu);
void Practice_Update(void);
void Practice_Tick(void);
void Practice_Row(const char *name);
void Practice_Attempt(int passed, int progress, int goal);
void Practice_Unscored(void);
void Practice_Count(const char *row, int kind, int passed);
void Practice_Save(void);
void Practice_Detail(int v0, int v1, int v2);
int Practice_OptionsDue(void);
void Practice_SaveNow(void);
int Practice_OSDKind(const char *format);
void Practice_OSDMessage(int queue_num, int kind, int value);
int Practice_Punish(const char *trial, const char **text, const void **steps);
int Practice_SlotChances(const char *trial, u8 *chance);
int Practice_TrialGoal(const char *trial, void *goal);
int Practice_Seeds(const char *trial, const u32 **rows, u32 *step, const u8 **draws);
int Practice_Held(const char *trial, const PracticeHeldItem **items);
int Practice_Raw(const char *trial, const s8 **rows);

#endif
