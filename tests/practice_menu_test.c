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
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;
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

#include "../src/practice.h"
#include "../src/practice_menu.inc"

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

int main(void)
{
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
