#ifndef EVENTS_H
#define EVENTS_H

#include "../MexTK/mex.h"
#include "menu.h"
#include "savestate.h"
#include <stdint.h>

// the edition's name - rename it here and it changes everywhere it shows
#define TM_EDITION "zekku"
// what the title screen and every match's corner show: the name alone
#define TM_VERSSHORT TM_EDITION
#define TM_VERSLONG "TM Community Edition v1.4 - " TM_EDITION " Edition"
#define EVENT_DATASIZE 512
#define TM_FUNC -(50 * 4)

#define ANALOG_TRIGGER_THRESHOLD 43

// disable all logs in release mode. Logs go to the emulator's log only:
// nothing is drawn over the game, whatever the build (the on-screen console
// is a separate opt-in, TM_DEBUG_CONSOLE)
#if TM_DEBUG
#if TM_DEBUG_CONSOLE
#define TMLOG(...) do { \
    DevelopText_AddString(event_vars->db_console_text, __VA_ARGS__); \
    OSReport(__VA_ARGS__); \
} while (0)
#else
#define TMLOG(...) OSReport(__VA_ARGS__)
#endif
#define TMLOG_ONCE(...) do { \
    static int __logged_once = 0; \
    if (!__logged_once) { \
        __logged_once = 1; \
        TMLOG(__VA_ARGS__); \
    } \
} while (0)
#else
#define TMLOG(...) (void)0
#endif

typedef struct EventMatchData //r8
{
    unsigned int timer : 2;
    unsigned int matchType : 3;
    unsigned int hideGo : 1;
    unsigned int hideReady : 1;
    unsigned int isCreateHUD : 1;       // Display Stocks/Percents/Timer
    unsigned int timerRunOnPause : 1;
    unsigned int isCheckForZRetry : 1;
    unsigned int isShowScore : 1;
    unsigned int isRunStockLogic : 1;
    unsigned int isDisableHit : 1;
    unsigned int useKOCounter : 1;
    unsigned int timerSeconds : 32;   // 0xFFFFFFFF
} EventMatchData;
enum CSSID {
    CSSID_DOCTOR_MARIO   = 1 << 0,
    CSSID_MARIO          = 1 << 1,
    CSSID_LUIGI          = 1 << 2,
    CSSID_BOWSER         = 1 << 3,
    CSSID_PEACH          = 1 << 4,
    CSSID_YOSHI          = 1 << 5,
    CSSID_DONKEY_KONG    = 1 << 6,
    CSSID_CAPTAIN_FALCON = 1 << 7,
    CSSID_GANONDORF      = 1 << 8,
    CSSID_FALCO          = 1 << 9,
    CSSID_FOX            = 1 << 10,
    CSSID_NESS           = 1 << 11,
    CSSID_ICE_CLIMBERS   = 1 << 12,
    CSSID_KIRBY          = 1 << 13,
    CSSID_SAMUS          = 1 << 14,
    CSSID_ZELDA          = 1 << 15,
    CSSID_LINK           = 1 << 16,
    CSSID_YOUNG_LINK     = 1 << 17,
    CSSID_PICHU          = 1 << 18,
    CSSID_PIKACHU        = 1 << 19,
    CSSID_JIGGLYPUFF     = 1 << 20,
    CSSID_MEWTWO         = 1 << 21,
    CSSID_GAME_AND_WATCH = 1 << 22,
    CSSID_MARTH          = 1 << 23,
    CSSID_ROY            = 1 << 24
};
// This order must match the EventJumpTable in Globals.s
enum JumpTableIndex {
    JUMP_AMSAHTECH,
    JUMP_ATTACKONSHIELD,
    JUMP_COMBO,
    JUMP_ESCAPESHIEK,
    JUMP_GRABMASH,
    JUMP_LEDGESTALL,
    JUMP_LEDGETECH,
    JUMP_LEDGETECHCOUNTER,
    JUMP_MULTISHINE,
    JUMP_REACTION,
    JUMP_REVERSAL,
    JUMP_SDITRAINING,
    JUMP_SHIELDDROP,
    JUMP_SLIDEOFF,
    JUMP_WAVESHINESDI
};
typedef struct AllowedCharacters
{
    // whitelist bitfields of CSSID_* characters
    int hmn;
    int cpu;
} AllowedCharacters;
typedef struct EventDesc
{
    char *eventName;
    char *eventDescription;
    char *eventFile;
    int jumpTableIndex;
    char *eventCSSFile;
    u8 disable_hazards : 1; // removes stage hazards
    u8 force_sopo : 1;
    u8 CSSType;
    AllowedCharacters allowed_characters;
    s8 playerKind;                    // -1 = use selected fighter
    s8 cpuKind;                       // -1 = no CPU
    s16 stage;                        // -1 = use selected stage
    u8 scoreType;
    u8 callbackPriority;
    EventMatchData *matchData;
} EventDesc;
typedef struct EventPage
{
    char *name;
    int eventNum;
    EventDesc **events;
} EventPage;

typedef struct evFunction
{
    void (*Event_Init)(GOBJ *event);
    void (*Event_Update)(void);
    void (*Event_Think)(GOBJ *event);
    EventMenu **menu_start;
} evFunction;

typedef Vec2 Tri[3];

typedef struct Rect
{
    float x, y, w, h;
} Rect;

static inline void RectShrink(Rect *dst, float size)
{
    dst->x += size;
    dst->y += size;
    dst->w -= size * 2.f;
    dst->h -= size * 2.f;
}

static inline void RectCentreW(Rect *dst, float new_w)
{
    float dx = dst->w - new_w;
    dst->x += dx * 0.5;
    dst->w -= dx;
}

static inline void RectCentreH(Rect *dst, float new_h)
{
    float dy = dst->h - new_h;
    dst->y += dy * 0.5;
    dst->h -= dy;
}

static inline void RectSplitL(Rect *dst, Rect *src, float size, float padding)
{
    *dst = (Rect) { src->x, src->y, size, src->h };
    src->x += size + padding;
    src->w -= size + padding;
}

static inline void RectSplitR(Rect *dst, Rect *src, float size, float padding)
{
    *dst = (Rect) { src->x + src->w - size, src->y, size, src->h };
    src->w -= size + padding;
}

static inline void RectSplitU(Rect *dst, Rect *src, float size, float padding)
{
    *dst = (Rect) { src->x, src->y, src->w, size };
    src->y += size + padding;
    src->h -= size + padding;
}

static inline void RectSplitD(Rect *dst, Rect *src, float size, float padding)
{
    *dst = (Rect) { src->x, src->y + src->h - size, src->w, size };
    src->h -= size + padding;
}

// GFX_Start and GFX_AddVtx is an incomplete reimplementation of the PRIM_LITE functions.
// I don't know why, but it very occasionally crashes on console.
// This reimplementation aims to not crash on console.

typedef struct GFX_Params {
    u8 shape; // GX_TRIANGLES, GX_LINES, etc.
    u8 size; // width of lines and points

    // more fields may be added in the future
} GFX_Params;

void GFX_Start(u16 vtx_count, GFX_Params params);

// This is an inline function to avoid calling a function pointer for every single vtx.
// It just writes to the gx_pipe anyways.
//
// EXPECTS PREMULTIPLIED COLORS
static inline void GFX_AddVtx(f32 x, f32 y, f32 z, GXColor color) {
    gx_pipe->d.F32 = x;
    gx_pipe->d.F32 = y;
    gx_pipe->d.F32 = z;
    gx_pipe->d.U8 = color.r;
    gx_pipe->d.U8 = color.g;
    gx_pipe->d.U8 = color.b;
    gx_pipe->d.U8 = color.a;
}

void HUD_DrawRects(Rect *rects, GXColor *colors, int count);
void HUD_DrawTris(Tri *tris, GXColor *colors, int count);
void HUD_DrawText(const char *text, Rect *pos, float size);
void HUD_DrawTextEx(
    const char *text, Rect *pos, float size,
    GXColor text_color, GXColor border_color,
    float border_offset, int align
);
Rect HUD_DrawActionLogBar(u8 *action_log, GXColor *color_lookup, int log_count);
void HUD_DrawActionLogKey(char **action_names, GXColor *action_colors, int action_count);
void HUD_DrawInfoPanel(const char **label, const char **info, int count);

typedef struct RNGControl
{
    u8 peach_item;      // 0x0
    u8 peach_fsmash;    // 0x1
    u8 luigi_misfire;   // 0x2
    u8 gnw_hammer;      // 0x3
    u8 nana_throw;      // 0x4
    // a played-back Trial's recorded seed, put back at each fighter's input
    // point too (ASM Recorded Seed.asm at 8006ad10; lab.c Lab_SeedHook)
    void (*seed_hook)(GOBJ *fighter);   // 0x8
} RNGControl;

typedef struct HUDCamData {
    bool hide;
    int canvas;
    u32 text_cache_used;
    Text *text_cache[32];
} HUDCamData;

#define EventVarsFlag_ForceGameLoop (1u << 0) // forces the update loop to continuously run

// An item a fighter holds on a Trial's first frame, or a shot of its in the
// air there, as the replay had it (MLHELD on the card, practice.c
// Practice_Held; lab.c Lab_HeldGive)
#define PRACTICE_HELD_ITEMS 8
#define PRACTICE_HELD_FLYING 1   // flags: a shot in the air (a laser, a needle), not in a hand
typedef struct PracticeHeldItem
{
    u8 ply;             // the Lab's fighter slot: 0 the player's, 1 the CPU's (its owner)
    u8 sub;             // 0 (a second fighter of a slot is not given items)
    u16 kind;           // the game's item kind (99 turnip, 6 Bob-omb, 7 Mr. Saturn, 12 beam sword, 58/59 bombs;
                        // in the air: 54/55 Fox's and Falco's lasers, 79 Sheik's needle)
    u8 face;            // a turnip's face (0-7)
    u8 state;           // the item's state in the replay
    u16 flags;          // PRACTICE_HELD_FLYING or 0
    float timer;        // the item's life timer (the replay's expiration timer)
    float x;            // where it is
    float y;
    float facing;       // the item's facing direction
    float vx;           // (in the air) its velocity
    float vy;
    u16 instance;       // (in the air) the attack instance it carries (the replay's)
    u8 attack;          // (in the air) the attack it carries: its owner's move that made it (18 neutral B)
    u8 x23;             // 0
} PracticeHeldItem;     // 36 bytes

typedef struct EventVars
{
    EventDesc *event_desc;                                                                   // event information
    evMenu *menu_assets;                                                                     // menu assets
    GOBJ *event_gobj;                                                                        // event gobj
    GOBJ *menu_gobj;                                                                         // event menu gobj
    RNGControl *rng;                                                                         // rng struct pointer
    int game_timer;                                                                          // amount of game frames passed
    u32 flags;                                                                               // misc flags
    int (*Savestate_Save_v1)(Savestate_v1 *savestate, int flags);                                  // function pointer to save state
    int (*Savestate_Load_v1)(Savestate_v1 *savestate, int flags);                                  // function pointer to load state
    GOBJ *(*Message_Display)(int msg_kind, int queue_num, int msg_color, char *format, ...); // function pointer to display message
    int (*Tip_Display)(int lifetime, char *fmt, ...);
    void (*Tip_Destroy)(void);      // function pointer to destroy tip
    Savestate_v1 *savestate;       // points to the events main savestate

    // To allow minor savestates during mirrored playback, 
    // we need to record if the minor savestate was saved duting mirroring.
    // Otherwise, the savestate will be loaded as mirrored AGAIN.
    int savestate_saved_while_mirrored;
    int loaded_mirrored;

    evFunction evFunction;      // event specific functions
    HSD_Archive *event_archive; // event archive header
    DevText *db_console_text;
    Text *watermark;
    GOBJ *hudcam_gobj;
    void (*GFX_Start)(u16 vtx_count, GFX_Params params);
    void (*HUD_DrawRects)(Rect *rects, GXColor *colors, int count);
    void (*HUD_DrawTris)(Tri *tris, GXColor *colors, int count);
    void (*HUD_DrawText)(const char *text, Rect *pos, float size);
    void (*HUD_DrawTextEx)(
        const char *text, Rect *pos, float size,
        GXColor text_color, GXColor border_color,
        float border_offset, int align
    );
    Rect (*HUD_DrawActionLogBar)(u8 *action_log, GXColor *color_lookup, int log_count);
    void (*HUD_DrawActionLogKey)(char **action_names, GXColor *action_colors, int action_count);
    void (*HUD_DrawInfoPanel)(const char **label, const char **info, int count);

    // Melee Lab edition, the practice loop (practice.c): what is being
    // practised, each attempt at it, and "write the results now"
    void (*Practice_Row)(const char *name);
    void (*Practice_Attempt)(int passed, int progress, int goal);
    void (*Practice_Save)(void);
    // ...and the event's own numbers for the next attempt's run record
    void (*Practice_Detail)(int v0, int v1, int v2);
    // ...and whether the request's options are still to be set (an event
    // whose first frame does something the options change waits for them)
    int (*Practice_OptionsDue)(void);
    // ...and "write the results now and wait for it", for a count made as
    // the match ends (Eggs-ercise's and Slalom's minute)
    void (*Practice_SaveNow)(void);
    // ...and the punish a Trial is about, from the request (version 4): its
    // line and its steps (PracticePunishStep); -1 when there's none for this Trial
    int (*Practice_Punish)(const char *trial, const char **text, const void **steps);
    // ...and an attempt on a row of its own beside the event's: the row's
    // name, the run record's kind (PRACTICE_REC_*), passed or not
    void (*Practice_Count)(const char *row, int kind, int passed);
    // ...and the chance of each CPU recording slot a Trial plays, from the
    // request (version 5): percent for slots 1-6; 0 when it gives none
    int (*Practice_SlotChances)(const char *trial, u8 *chance);
    // ...and what the Trial is, from the request (version 6): its
    // PracticeTrialGoal copied into `goal`; its row in the table, from 1 (a
    // Trial attempt's run record carries it); 0 when the request names none
    int (*Practice_TrialGoal)(const char *trial, void *goal);
    // ...and a Trial attempt played in Practice: not counted, only how many
    // (version 7)
    void (*Practice_Unscored)(void);
    // ...and the game's recorded random seed of each frame of a Trial's
    // recording (MLSEEDS on the card): how many frames (0: none), their seeds,
    // a step (not 0: frame k's seed is rows[0] + (k - 1) * step), and per
    // frame the draws from its start to the first fighter's input (255: none)
    int (*Practice_Seeds)(const char *trial, const u32 **rows, u32 *step, const u8 **draws);
    // ...and the items the fighters hold on a Trial's first frame (MLHELD on
    // the card): how many (0: none) and the items
    int (*Practice_Held)(const char *trial, const PracticeHeldItem **items);
    // the port the event has given its player (from 1; 0: none): the pause
    // menu then opens and closes on that controller's Start only (the Lab:
    // a moment's player, the first controller to press on its Ready card)
    int player_port;
    // ...and the controllers' own stick bytes of each frame of a Trial's
    // recording (MLRAW on the card): how many frames (0: none) and per frame
    // the human's then the CPU's raw stick, raw C-stick and the processed
    // bytes they go with (8 signed bytes each)
    int (*Practice_Raw)(const char *trial, const s8 **rows);
} EventVars;
#define event_vars_ptr_loc ((EventVars**)0x803d7054)
#define event_vars (*event_vars_ptr_loc)

// Function prototypes
EventDesc *GetEventDesc(int page, int event);
void EventInit(int page, int eventID, MatchInit *matchData);
void EventLoad(void);
int Text_AddSubtextManual(Text *text, char *string, int posx, int posy, int scalex, int scaley);
GOBJ *GOBJToID(GOBJ *gobj);
FighterData *FtDataToID(FighterData *fighter_data);
JOBJ *BoneToID(FighterData *fighter_data, JOBJ *bone);
GOBJ *IDToGOBJ(GOBJ *id_as_ptr);
FighterData *IDToFtData(FighterData *id_as_ptr);
JOBJ *IDToBone(FighterData *fighter_data, JOBJ *id_as_ptr);
void UpdateDevCamera(void);
void EventUpdate(void);
void Event_IncTimer(GOBJ *gobj);
void Events_StoreEventScore(int event_id, int score);
int Events_GetSavedScore(int event_id);
void Event_Retry(void);
void Events_SetEventAsPlayed(int event_id);
void Test_Think(GOBJ *gobj);
void Hazards_Disable(void);
void TM_CreateWatermark(void);

// GX Link args
#define GXLINK_MENUMODEL 12
#define GXPRI_MENUMODEL 80
#define GXLINK_MENUTEXT 12
#define GXPRI_MENUTEXT GXPRI_MENUMODEL + 1

#define GXLINK_HUD 18
#define GXPRI_HUD 78

// Message
void Message_Init(void);
GOBJ *Message_Display(int msg_kind, int queue_num, int msg_color, char *format, ...);
void Message_Manager(GOBJ *mngr_gobj);
void Message_Destroy(GOBJ **msg_queue, int msg_num);
void Message_Add(GOBJ *msg_gobj, int queue_num);
void Message_CObjThink(GOBJ *gobj);

void HUD_CObjThink(GOBJ *gobj);

#define MSGQUEUE_NUM 7
#define MSGQUEUE_SIZE 8
#define MSGQUEUE_GENERAL 6
enum MsgState
{
    MSGSTATE_WAIT,
    MSGSTATE_SHIFT,
    MSGSTATE_DELETE,
};
enum MsgArea
{
    MSGKIND_P1,
    MSGKIND_P2,
    MSGKIND_P3,
    MSGKIND_P4,
    MSGKIND_P5,
    MSGKIND_P6,
    MSGKIND_GENERAL,
};
typedef struct MsgData
{
    Text *text;      // text pointer
    int kind;        // the type of message this is
    int state;       // unused atm
    int prev_index;  // used to animate the messages position during shifts
    int orig_index;  // used to tell if the message moved throughout the course of the frame
    int anim_timer;  // used to track animation frame
    int lifetime;    // amount of frames after spawning to kill this message
    int alive_timer; // amount of frames this message has been alive for
} MsgData;
typedef struct MsgMngrData
{
    COBJ *cobj;
    int state;
    int canvas;
    GOBJ *msg_queue[MSGQUEUE_NUM][MSGQUEUE_SIZE]; // array 7 is for miscellaneous messages, not related to a player
} MsgMngrData;

enum MsgColors
{
    MSGCOLOR_WHITE,
    MSGCOLOR_GREEN,
    MSGCOLOR_RED,
    MSGCOLOR_YELLOW
};

#define MSGTIMER_SHIFT 6
#define MSGTIMER_DELETE 6
#define MSG_LIFETIME (2 * 60)
#define MSG_LINEMAX 3  // lines per message
#define MSG_CHARMAX 32 // characters per line
#define MSG_HUDYOFFSET 8
#define MSGJOINT_SCALE 3
#define MSGJOINT_X 0
#define MSGJOINT_Y 0
#define MSGJOINT_Z 0
#define MSGTEXT_BASESCALE 1.4
#define MSGTEXT_BASEWIDTH (330 / MSGTEXT_BASESCALE)
#define MSGTEXT_BASEX 0
#define MSGTEXT_BASEY -1
#define MSGTEXT_YOFFSET 30

// GX stuff
#define MSG_GXLINK 13
#define MSG_GXPRI 80
#define MSGTEXT_GXPRI MSG_GXPRI + 1
#define MSG_COBJLGXLINKS (1 << MSG_GXLINK)
#define MSG_COBJLGXPRI 8

typedef struct TipMgr
{
    GOBJ *gobj;   // tip gobj
    Text *text;   // tip text object
    int state;    // state this tip is in. 0 = in, 1 = wait, 2 = out
    int lifetime; // tips time spent onscreen
} TipMgr;

int Tip_Display(int lifetime, char *fmt, ...);
void Tip_Destroy(void); // 0 = immediately destroy, 1 = force exit
void Tip_Think(GOBJ *gobj);
void Tip_Init(void);

#define TIP_TXTJOINT 2

#endif
