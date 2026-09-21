#ifndef PRACTICE_H
#define PRACTICE_H

// Melee Lab edition, the practice loop (see "Practice loop" in CHANGES.md).
//
// Melee Lab puts one small file on the memory card before it starts Dolphin -
// what to open - and reads the same file back after Dolphin has closed - how it
// went. One 8 KB block: the request at the start, the results at 0x100. The
// card is big-endian like the GameCube, so the structs below are the file.

#define PRACTICE_FILENAME "MLPRACTICE"
#define PRACTICE_SIZE 8192                 // one card block
#define PRACTICE_ROWS 64
#define PRACTICE_IDLE_FRAMES 30            // when the request leaves it at 0

enum PracticeKind
{
    PRACTICE_NONE,
    PRACTICE_TRIAL, // a Melee Lab recording, played as a Trial in the Lab
    PRACTICE_EVENT, // an event, by the name it has in the menu
};

// what Melee Lab asks for (offset 0x000)
typedef struct PracticeRequest
{
    char magic[4];      // "MLP1"
    u32 id;             // Melee Lab's number for this launch, echoed in the results
    u8 kind;            // PracticeKind
    u8 trial_mode;      // 1 Watch Demo, 2 Try It (the Lab's TRIAL_DEMO / TRIAL_TRY)
    u8 next_on_success; // 1: a clear moves on to the next trial of the set
    u8 fighter;         // an event's fighter (external id); 0xFF: pick it on the CSS
    u8 costume;
    u8 stage;           // an event's stage (external id); 0xFF: pick it on the SSS
    u8 idle_frames;     // frames without input before unsaved results are written
    u8 pad;
    char target[32];    // trial: its file name on the card (TMREC_...); event: its name
} PracticeRequest;      // 0x30

// one thing practised: a trial (by its recording's name) or an event
typedef struct PracticeRow
{
    char name[32];
    u32 attempts;
    u32 passes;
    u32 best_progress;  // trials: most checklist moves landed in order in one attempt
    u32 goal;           // trials: moves on the checklist
    u32 best_streak;    // most passes in a row
    u32 streak;         // passes in a row right now
    u32 frames;         // frames played on it, pauses not counted
    u32 reserved;
} PracticeRow;          // 0x40

#define PRACTICE_BOOTED 1     // went straight into the target
#define PRACTICE_NOTFOUND 2   // no such trial or event: stayed in the menus

// what TM-CE writes back (offset 0x100)
typedef struct PracticeResults
{
    char magic[4];      // "MLR1"
    u32 id;             // the request's
    u32 writes;         // one more every time the file is written
    u32 status;         // PRACTICE_BOOTED / PRACTICE_NOTFOUND
    u32 rows_n;
    u32 scene;          // the scene it last got to: major << 8 | minor
    u32 reserved[2];
    PracticeRow rows[PRACTICE_ROWS]; // 0x120
} PracticeResults;

typedef struct PracticeFile
{
    PracticeRequest req;
    u8 pad[0x100 - sizeof(PracticeRequest)];
    PracticeResults res;
    u8 rest[PRACTICE_SIZE - 0x100 - sizeof(PracticeResults)];
} PracticeFile;

void Practice_Boot(void);
void Practice_SceneChange(void);
void Practice_EventLoad(EventDesc *desc);
void Practice_Update(void);
void Practice_Tick(void);
void Practice_Row(const char *name);
void Practice_Attempt(int passed, int progress, int goal);
void Practice_Save(void);

#endif
