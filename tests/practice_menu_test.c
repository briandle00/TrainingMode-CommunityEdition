// Host test for the practice loop's event options by name (F2) and the
// practice file's layout. Runs on the PC, not the GameCube:
//
//     tests/run_host_tests.sh
//
// The option lookup and value parsing are src/practice_menu.inc, the same file
// practice.c includes; the menu types below mirror src/menu.h's fields that
// code reads. The file layout is src/practice.h itself, checked against the
// offsets CHANGES.md documents.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;

typedef uint64_t u64;
typedef struct GOBJ GOBJ;
typedef struct EventDesc EventDesc;

// src/menu.h, the parts practice_menu.inc reads
typedef struct EventMenu EventMenu;
typedef struct EventOption
{
    u8 kind;
    u8 disable;
    s16 value_min;
    u16 value_num;
    s16 val;
    s16 val_prev;
    char *name;
    char *desc[4];
    union {
        EventMenu *menu;
        const char **values;
        const char *format;
        const char *value_string;
    };
    void (*OnChange)(GOBJ *menu_gobj, int value);
    void (*OnSelect)(GOBJ *menu_gobj);
} EventOption;
struct EventMenu
{
    char *name;
    u8 option_num;
    u8 scroll;
    u8 cursor;
    EventOption *options;
    EventMenu *prev;
    void *shortcuts;
};
enum option_kind {
    OPTKIND_MENU,
    OPTKIND_STRING,
    OPTKIND_INT,
    OPTKIND_FUNC,
    OPTKIND_INFO,
    OPTKIND_TOGGLE,
};

// (practice.h declares Practice_Held with events.h's held-item record, which this test does not need)
typedef struct PracticeHeldItem PracticeHeldItem;
#include "../src/practice.h"
#include "../src/practice_menu.inc"
#include "../src/practice_ring.inc"

#define countof(a) (sizeof(a) / sizeof((a)[0]))

// the layout, as CHANGES.md gives it
_Static_assert(sizeof(PracticeRequest) == 0x38, "request header");
_Static_assert(offsetof(PracticeRequest, target) == 0x10, "target");
_Static_assert(offsetof(PracticeRequest, version) == 0x30, "version");
_Static_assert(offsetof(PracticeRequest, cpu) == 0x31, "cpu");
_Static_assert(offsetof(PracticeRequest, late_frames) == 0x33, "late frames");
_Static_assert(offsetof(PracticeRequest, routine_flags) == 0x36, "routine flags");
_Static_assert(offsetof(PracticeFile, res) == 0x100, "results");
_Static_assert(offsetof(PracticeFile, res) + offsetof(PracticeResults, version) == 0x118, "results version");
_Static_assert(offsetof(PracticeFile, res) + offsetof(PracticeResults, step) == 0x11C, "results step");
_Static_assert(offsetof(PracticeFile, res) + offsetof(PracticeResults, rows) == 0x120, "rows");
_Static_assert(sizeof(PracticeRow) == 0x40, "row");
_Static_assert(offsetof(PracticeRow, step) == 0x3C, "row step");
_Static_assert(offsetof(PracticeFile, steps) == 0x1200, "steps");
_Static_assert(sizeof(PracticeStep) == 0x40, "step");
_Static_assert(offsetof(PracticeStep, goal_kind) == 0x28, "goal kind");
_Static_assert(offsetof(PracticeStep, goal) == 0x2A, "goal");
_Static_assert(offsetof(PracticeStep, order) == 0x2C, "order");
_Static_assert(offsetof(PracticeFile, options) == 0x1400, "options");
_Static_assert(sizeof(PracticeOption) == 0x60, "option");
_Static_assert(offsetof(PracticeOption, path) == 0x04, "path");
_Static_assert(offsetof(PracticeOption, value) == 0x40, "value");
_Static_assert(sizeof(PracticeFile) == 8192, "one card block");
// version 4: the punish a Trial is about, after the request's header
_Static_assert(offsetof(PracticeFile, punish) == 0x38, "punish");
_Static_assert(offsetof(PracticeFile, punish) + offsetof(PracticePunish, text) == 0x58, "punish text");
_Static_assert(offsetof(PracticeFile, punish) + offsetof(PracticePunish, steps_n) == 0x78, "punish steps n");
_Static_assert(sizeof(PracticePunish) == 0x48, "punish size");
_Static_assert(offsetof(PracticeFile, punish_steps) == 0x1140, "punish steps");
_Static_assert(sizeof(PracticePunishStep) == 0x18, "punish step");
_Static_assert(offsetof(PracticePunishStep, arg) == 0x02, "punish step arg");
_Static_assert(offsetof(PracticePunishStep, label) == 0x04, "punish step label");
_Static_assert(PRACTICE_CHECK_STATE == 13, "the checks' numbers are the file's");
// version 5: where the CPU slot chances are, and each Trial's row of them
_Static_assert(offsetof(PracticeFile, slots) == 0x80, "slot table");
_Static_assert(offsetof(PracticeFile, slots) + offsetof(PracticeSlotTable, at) == 0x82, "slot table at");
_Static_assert(sizeof(PracticeSlotChances) == 0x28, "slot chances");
_Static_assert(offsetof(PracticeSlotChances, chance) == 0x20, "slot chances' percents");
_Static_assert(PRACTICE_SLOTS == 6, "six CPU slots");
// version 3: the ring's header in block 0's gap, and the 32-byte run record
_Static_assert(offsetof(PracticeFile, ring) == 0x1120, "ring header");
_Static_assert(sizeof(PracticeRing) == 0x20, "ring header size");
_Static_assert(offsetof(PracticeRing, next_seq) == 0x08, "next seq");
_Static_assert(offsetof(PracticeRing, slot) == 0x0C, "slot");
_Static_assert(offsetof(PracticeRing, capacity) == 0x10, "capacity");
_Static_assert(offsetof(PracticeRing, boots) == 0x14, "boots");
_Static_assert(offsetof(PracticeRing, dropped) == 0x18, "dropped");
_Static_assert(sizeof(PracticeRecord) == 0x20, "record");
_Static_assert(offsetof(PracticeRecord, seq) == 0x08, "record seq");
_Static_assert(offsetof(PracticeRecord, frame) == 0x0C, "record frame");
_Static_assert(offsetof(PracticeRecord, kind) == 0x10, "record kind");
_Static_assert(offsetof(PracticeRecord, boot) == 0x16, "record boot");
_Static_assert(offsetof(PracticeRecord, v0) == 0x18, "record v0");
_Static_assert(offsetof(PracticeRecord, v1) == 0x1C, "record v1");
_Static_assert(offsetof(PracticeRecord, v2) == 0x1E, "record v2");
_Static_assert(PRACTICE_REC_PER_BLOCK * sizeof(PracticeRecord) == 8192, "a block of records");

// a menu shaped like the Lab's and Edgeguard's -----------------------------

static const char *overlay_names[] = {"None", "Red", "Green", "Blue", "Yellow", "White", "Black",
    "Remove Overlay", "Show Collision", "Invisible", "Play Sound"};
static const char *strengths[] = {"Weak", "Normal", "Hard", "Shallow", "Custom"};
static const char *sides[] = {"Random", "Left", "Right"};

static EventOption opts_overlays[] = {
    {.kind = OPTKIND_STRING, .name = "Actionable", .values = overlay_names, .value_num = 11},
    {.kind = OPTKIND_STRING, .name = "Can Fastfall", .values = overlay_names, .value_num = 11},
};
static EventMenu menu_overlays = {.name = "HMN Color Overlays", .option_num = 2, .options = opts_overlays};

static EventOption opts_osds[] = {
    {.kind = OPTKIND_TOGGLE, .name = "Act OoLag"},
    {.kind = OPTKIND_TOGGLE, .name = "Fastfall Timing"},
    {.kind = OPTKIND_TOGGLE, .name = "Act OoHitstun"},
};
static EventMenu menu_osds = {.name = "OSDs", .option_num = 3, .options = opts_osds};

static EventOption opts_general[] = {
    {.kind = OPTKIND_INT, .name = "Player Percent", .value_num = 999},
    {.kind = OPTKIND_MENU, .name = "HMN Color Overlays", .menu = &menu_overlays},
    {.kind = OPTKIND_MENU, .name = "OSD Menu", .menu = &menu_osds},
    {.kind = OPTKIND_INT, .name = "Offset", .value_min = -5, .value_num = 11},
};
static EventMenu menu_general = {.name = "General", .option_num = 4, .options = opts_general};

static EventOption opts_custom[] = {
    {.kind = OPTKIND_INT, .name = "Knockback Min", .value_num = 301},
    {.kind = OPTKIND_INT, .name = "Knockback Max", .value_num = 301},
};
static EventMenu menu_custom = {.name = "Custom Hit Strength", .option_num = 2, .options = opts_custom};

static EventOption opts_main[] = {
    {.kind = OPTKIND_MENU, .name = "General", .menu = &menu_general},
    {.kind = OPTKIND_MENU, .name = "Recovery Options", .menu = NULL}, // set at Event_Init
    {.kind = OPTKIND_STRING, .name = "Hit Strength", .values = strengths, .value_num = 5},
    {.kind = OPTKIND_MENU, .name = "Customize Hit Strength", .menu = &menu_custom},
    {.kind = OPTKIND_STRING, .name = "Side", .values = sides, .value_num = 3},
    {.kind = OPTKIND_INFO, .name = "Frame"},
    {.kind = OPTKIND_FUNC, .name = "Exit"},
};
static EventMenu menu_main = {.name = "Main", .option_num = countof(opts_main), .options = opts_main};

// ---------------------------------------------------------------------------

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

// what setting path = value would do: the result, and the value it sets
static int set(const char *path, const char *value, EventOption **which, int *val)
{
    EventOption *o = Practice_FindOption(&menu_main, path, 0);
    if (which)
        *which = o;
    if (o == NULL)
        return PRACTICE_OPT_NO_OPTION;
    return Practice_OptionValue(o, value, val);
}

static void expect(const char *path, const char *value, int result, EventOption *want, int want_val)
{
    EventOption *o = NULL;
    int val = -12345;
    int r = set(path, value, &o, &val);
    CHECK(r == result, "%s = %s: result %d, wanted %d", path, value, r, result);
    if (want)
        CHECK(o == want, "%s: found %s, wanted %s", path, o ? o->name : "nothing", want->name);
    if (result == PRACTICE_OPT_SET)
        CHECK(val == want_val, "%s = %s: value %d, wanted %d", path, value, val, want_val);
}

// the ring, against a card of BLOCKS blocks: appends, and a "write" that puts
// the full block and the head block on the card as practice.c's does
#define BLOCKS 4
static uint8_t card[BLOCKS][8192];
static uint8_t rambuf[2][8192];
static PracticeRing hdr;
static PracticeRingState ring;

static void ring_reset(void)
{
    memset(card, 0, sizeof(card));
    memset(rambuf, 0, sizeof(rambuf));
    memset(&hdr, 0, sizeof(hdr));
    hdr.capacity = (BLOCKS - 1) * PRACTICE_REC_PER_BLOCK;
    hdr.next_seq = 1;
    ring.hdr = &hdr;
    ring.buf[0] = rambuf[0];
    ring.buf[1] = rambuf[1];
    PracticeRing_Start(&ring);
}

static void ring_write(void)
{
    if (ring.full_block >= 0)
        memcpy(card[ring.full_block], ring.buf[ring.full_buf], 8192);
    memcpy(card[ring.cur_block], ring.buf[ring.cur], 8192);
    PracticeRing_Written(&ring);
}

static int ring_append(int v0)
{
    PracticeRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.kind = PRACTICE_REC_LCANCEL;
    rec.v0 = v0;
    return PracticeRing_Append(&ring, &rec);
}

// what a reader finds on the card: every record with a seq, at most one each
static int ring_read(uint32_t *seqs, int max, int32_t *v0_of_max)
{
    int n = 0;
    uint32_t top = 0;
    for (int b = 1; b < BLOCKS; b++) {
        PracticeRecord *r = (PracticeRecord *)card[b];
        for (int i = 0; i < PRACTICE_REC_PER_BLOCK; i++) {
            if (r[i].seq == 0 || n >= max)
                continue;
            seqs[n++] = r[i].seq;
            if (r[i].seq > top) {
                top = r[i].seq;
                *v0_of_max = r[i].v0;
            }
        }
    }
    return n;
}

static void ring_tests(void)
{
    const int cap = (BLOCKS - 1) * PRACTICE_REC_PER_BLOCK;
    static uint32_t seqs[BLOCKS * PRACTICE_REC_PER_BLOCK];
    int32_t v0_top = -1;

    // written every 50 runs, over three laps: the newest capacity - 255 runs
    // are all on the card, each once, and the slot has wrapped
    ring_reset();
    const int total = 3 * cap + 17;
    for (int i = 1; i <= total; i++) {
        CHECK(ring_append(i), "run %d dropped", i);
        if (i % 50 == 0)
            ring_write();
    }
    ring_write();
    CHECK(hdr.next_seq == (uint32_t)total + 1, "next seq %u", hdr.next_seq);
    CHECK(hdr.slot == (uint32_t)(total % cap), "slot %u after wrapping", hdr.slot);
    CHECK(hdr.dropped == 0, "dropped %u", hdr.dropped);
    int n = ring_read(seqs, countof(seqs), &v0_top);
    CHECK(v0_top == total, "newest run's v0 %d", v0_top);
    CHECK(n >= cap - (PRACTICE_REC_PER_BLOCK - 1) && n <= cap, "%d runs on the card", n);
    static uint8_t seen[4 * 3 * PRACTICE_REC_PER_BLOCK + 64];
    memset(seen, 0, sizeof(seen));
    for (int i = 0; i < n; i++) {
        CHECK(seqs[i] >= 1 && seqs[i] <= (uint32_t)total, "seq %u out of range", seqs[i]);
        CHECK(!seen[seqs[i]], "seq %u twice", seqs[i]);
        seen[seqs[i]] = 1;
    }
    for (int q = total - (cap - PRACTICE_REC_PER_BLOCK) + 1; q <= total; q++)
        CHECK(seen[q], "run %d missing from the newest %d", q, cap - PRACTICE_REC_PER_BLOCK);

    // never written: the head block fills, then the next; after that runs are
    // dropped (and counted) until a write frees the full block
    ring_reset();
    for (int i = 1; i <= 2 * PRACTICE_REC_PER_BLOCK; i++)
        CHECK(ring_append(i), "run %d dropped early", i);
    CHECK(!ring_append(9999), "a run past two unwritten blocks was kept");
    CHECK(!ring_append(9999), "...and the next");
    CHECK(hdr.dropped == 2, "dropped %u", hdr.dropped);
    CHECK(hdr.next_seq == 2 * PRACTICE_REC_PER_BLOCK + 1, "a dropped run took a seq");
    ring_write();
    CHECK(ring_append(1), "a run after the write was dropped");
    ring_write();
    n = ring_read(seqs, countof(seqs), &v0_top);
    CHECK(n == 2 * PRACTICE_REC_PER_BLOCK + 1, "%d runs on the card", n);

    // a ring too small to be one is left alone
    ring_reset();
    hdr.capacity = 100;
    CHECK(!ring_append(1), "a ring of 100 took a run");
}

int main(void)
{
    ring_tests();
    // full paths, from the top
    expect("General > HMN Color Overlays > Can Fastfall", "Play Sound", PRACTICE_OPT_SET, &opts_overlays[1], 10);
    expect("General > OSD Menu > Fastfall Timing", "On", PRACTICE_OPT_SET, &opts_osds[1], 1);
    // '/' between menus, spaces or not
    expect("General/OSD Menu/Act OoLag", "Off", PRACTICE_OPT_SET, &opts_osds[0], 0);
    // a submenu by the title of the menu it opens (the drill map's "OSDs")
    expect("OSDs > Fastfall Timing", "on", PRACTICE_OPT_SET, &opts_osds[1], 1);
    // a path starting further down
    expect("HMN Color Overlays > Actionable", "Play Sound", PRACTICE_OPT_SET, &opts_overlays[0], 10);
    // a name alone, anywhere
    expect("Act OoHitstun", "1", PRACTICE_OPT_SET, &opts_osds[2], 1);
    expect("Knockback Min", "75", PRACTICE_OPT_SET, &opts_custom[0], 75);
    expect("Customize Hit Strength > Knockback Max", "120", PRACTICE_OPT_SET, &opts_custom[1], 120);
    // case aside
    expect("hit strength", "custom", PRACTICE_OPT_SET, &opts_main[2], 4);
    expect("Side", "Left", PRACTICE_OPT_SET, &opts_main[4], 1);
    // numbers as the menu prints them, and their range
    expect("Player Percent", "104%", PRACTICE_OPT_SET, &opts_general[0], 104);
    expect("Player Percent", "998", PRACTICE_OPT_SET, &opts_general[0], 998);
    expect("Player Percent", "999", PRACTICE_OPT_BAD_VALUE, &opts_general[0], 0);
    expect("Player Percent", "-1", PRACTICE_OPT_BAD_VALUE, &opts_general[0], 0);
    expect("Player Percent", "lots", PRACTICE_OPT_BAD_VALUE, &opts_general[0], 0);
    expect("Player Percent", "", PRACTICE_OPT_BAD_VALUE, &opts_general[0], 0);
    expect("Offset", "-5", PRACTICE_OPT_SET, &opts_general[3], -5);
    expect("Offset", "5", PRACTICE_OPT_SET, &opts_general[3], 5);
    expect("Offset", "6", PRACTICE_OPT_BAD_VALUE, &opts_general[3], 0);
    // values that aren't one of the list's
    expect("Side", "Middle", PRACTICE_OPT_BAD_VALUE, &opts_main[4], 0);
    expect("Fastfall Timing", "Yes", PRACTICE_OPT_BAD_VALUE, &opts_osds[1], 0);
    // nothing to set
    expect("Exit", "On", PRACTICE_OPT_NOT_VALUE, &opts_main[6], 0);
    expect("Frame", "1", PRACTICE_OPT_NOT_VALUE, &opts_main[5], 0);
    expect("Customize Hit Strength", "1", PRACTICE_OPT_NOT_VALUE, &opts_main[3], 0);
    // no such option, or a path through something that isn't a menu
    expect("Fastfall", "On", PRACTICE_OPT_NO_OPTION, NULL, 0);
    expect("Player Percent > Fastfall Timing", "On", PRACTICE_OPT_NO_OPTION, NULL, 0);
    expect("General > Fastfall Timing > Act OoLag", "On", PRACTICE_OPT_NO_OPTION, NULL, 0);
    expect("Recovery Options > Up B", "On", PRACTICE_OPT_NO_OPTION, NULL, 0);
    expect("", "On", PRACTICE_OPT_NO_OPTION, NULL, 0);
    // the last part is the option's own name: a title alone doesn't name it
    expect("General > OSDs", "On", PRACTICE_OPT_NO_OPTION, NULL, 0);

    int n = 0;
    CHECK(Practice_ParseInt(" 12f", &n) && n == 12, "12f");
    CHECK(!Practice_ParseInt("1f2", &n), "1f2");
    CHECK(Practice_NameEq("Eggs", "eGGs") && !Practice_NameEq("Egg", "Eggs") && !Practice_NameEq(NULL, ""),
          "NameEq");

    if (failures) {
        printf("%d failed\n", failures);
        return 1;
    }
    printf("practice_menu_test: all passed\n");
    return 0;
}
