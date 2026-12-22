// Host test for what takes over Watch your game (src/trial_takeover.inc, the
// file lab.c includes): at rest, a move, and the gap between. Runs on the PC:
//
//     tests/run_host_tests.sh

#include <stdio.h>

#include "../src/trial_takeover.inc"

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

#define BTN_A 0x100
#define BTN_L 0x40

static TakeoverPad stick(float x, float y) { TakeoverPad p = {0}; p.sx = x; p.sy = y; return p; }
static TakeoverPad cstick(float x, float y) { TakeoverPad p = {0}; p.cx = x; p.cy = y; return p; }
static TakeoverPad trig(int l, int r) { TakeoverPad p = {0}; p.tl = l; p.tr = r; return p; }
static TakeoverPad btn(int b) { TakeoverPad p = {0}; p.buttons = b; return p; }

// frames of a watch: returns the frame it takes over on (-1 none)
static int run(const TakeoverPad *frames, int n)
{
    int armed = 0;
    for (int i = 0; i < n; i++)
        if (Takeover_Step(&armed, &frames[i]))
            return i;
    return -1;
}

int main(void)
{
    // rest: dead center, drift inside the game's dead zone (22 of 80), a trigger resting low
    CHECK(Takeover_AtRest(&(TakeoverPad){0}), "center is rest");
    CHECK(Takeover_AtRest(&(TakeoverPad){.sx = 22 / 80.f, .sy = -0.25f, .cx = 0.2f, .cy = -22 / 80.f,
                                          .tl = 29, .tr = 12}), "drift inside the dead zone is rest");
    CHECK(!Takeover_AtRest(&(TakeoverPad){.sx = 23 / 80.f}), "23 units is past the dead zone");
    CHECK(!Takeover_AtRest(&(TakeoverPad){.tl = 30}), "a trigger at 30 is not rest");
    CHECK(!Takeover_AtRest(&(TakeoverPad){.buttons = BTN_A}), "a button held is not rest");

    // a move: 32 units on any axis of either stick, a trigger at 56, any button
    CHECK(Takeover_Moved(&(TakeoverPad){.sx = 32 / 80.f}), "main stick 32 units moves");
    CHECK(Takeover_Moved(&(TakeoverPad){.sy = -1.f}), "main stick down moves");
    CHECK(Takeover_Moved(&(TakeoverPad){.cy = 32 / 80.f}), "C-stick 32 units moves");
    CHECK(Takeover_Moved(&(TakeoverPad){.tr = 56}), "a trigger at 56 moves");
    CHECK(Takeover_Moved(&(TakeoverPad){.buttons = BTN_L}), "digital L moves");

    // the gap: neither
    for (int u = 23; u <= 31; u++) {
        TakeoverPad p = stick(u / 80.f, 0), c = cstick(0, -u / 80.f);
        CHECK(!Takeover_AtRest(&p) && !Takeover_Moved(&p), "main stick %d units is neither", u);
        CHECK(!Takeover_AtRest(&c) && !Takeover_Moved(&c), "C-stick %d units is neither", u);
    }
    for (int t = 30; t <= 55; t++) {
        TakeoverPad p = trig(t, 0);
        CHECK(!Takeover_AtRest(&p) && !Takeover_Moved(&p), "trigger %d is neither", t);
    }

    // a watch: the D-Down press with the stick already held takes nothing over
    {
        TakeoverPad f[] = {stick(0, -1), stick(0, -1), stick(0, -1)};
        CHECK(run(f, 3) == -1, "a stick held from the start never takes over");
    }
    // ...let go (drift inside the dead zone), then a press: that frame
    {
        TakeoverPad f[] = {stick(0, -1), stick(0.1f, -0.25f), stick(0.1f, -0.25f), btn(BTN_A)};
        CHECK(run(f, 4) == 3, "rest with drift arms it, the press takes over");
    }
    // a worn controller: stick sitting at 26 units, trigger resting at 40 - never fires
    {
        TakeoverPad worn = {.sx = 26 / 80.f, .tl = 40};
        TakeoverPad f[] = {{0}, worn, worn, worn, worn};
        CHECK(run(f, 5) == -1, "a worn controller at rest after arming never fires");
    }
    // ...nor arms: centered never, it sits in the gap from the start, then a real press
    {
        TakeoverPad worn = {.sx = 26 / 80.f};
        TakeoverPad f[] = {worn, worn, btn(BTN_A)};
        CHECK(run(f, 3) == -1, "never at rest: a press does not take over");
    }
    // a trigger resting low and drift together still arm it; a real trigger press fires
    {
        TakeoverPad f[] = {trig(60, 0), (TakeoverPad){.sx = -0.2f, .tl = 20}, trig(80, 20)};
        CHECK(run(f, 3) == 2, "a trigger pressed after rest takes over");
    }
    // a stick crossing the gap slowly fires only past 32 units
    {
        TakeoverPad f[] = {stick(0, 0), stick(0.3f, 0), stick(0.35f, 0), stick(0.39f, 0), stick(0.4f, 0)};
        CHECK(run(f, 5) == 4, "a slow push takes over at 32 units");
    }

    if (failures) {
        printf("trial_takeover_test: %d failed\n", failures);
        return 1;
    }
    printf("trial_takeover_test: all passed\n");
    return 0;
}
