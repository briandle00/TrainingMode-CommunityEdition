// Host test for what a Trial's step checklist calls a wavedash or a waveland
// (src/trial_landing.inc, the file lab.c includes). Runs on the PC, not the
// GameCube:
//
//     tests/run_host_tests.sh
//
// Each case is a run of action states, one a frame, as the game's fighter
// state reads them (Trials_Think samples state_id once a frame): they go
// through the same history code lab.c keeps, and the landing is judged where
// it starts. The runs are the shapes Melee Lab sees in Slippi replays.

#include <stdint.h>
#include <stdio.h>

typedef uint16_t u16;

// MexTK/include/fighter.h's action states, by number (Slippi's)
enum {
    ASID_WAIT = 0x0E,
    ASID_KNEEBEND = 0x18,
    ASID_JUMPF = 0x19,
    ASID_JUMPB = 0x1A,
    ASID_JUMPAERIALF = 0x1B,
    ASID_FALL = 0x1D,
    ASID_LANDINGFALLSPECIAL = 0x2B,
    ASID_GUARDON = 0xB2,
    ASID_GUARD = 0xB3,
    ASID_ESCAPEAIR = 0xEC,
};

#include "../src/trial_landing.inc"

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

typedef struct Run { int state, n; } Run;

// the runs played a frame at a time; what the first special landing was, and
// the state before its jumpsquat
static int judge(const Run *runs, int count, int *before)
{
    u16 h[TRIAL_HIST], f[TRIAL_HIST];
    for (int i = 0; i < TRIAL_HIST; i++) {
        h[i] = 0xFFFF;
        f[i] = 0;
    }
    *before = -1;
    for (int r = 0; r < count; r++) {
        for (int k = 0; k < runs[r].n; k++) {
            if (Trials_HistoryPush(h, f, runs[r].state, 0) && runs[r].state == ASID_LANDINGFALLSPECIAL)
                return Trials_Landing(h, f, before);
        }
    }
    return -1;
}

#define JUDGE(want, want_before, ...) do { \
    const Run runs[] = {__VA_ARGS__}; \
    int before; \
    int got = judge(runs, sizeof(runs) / sizeof(runs[0]), &before); \
    CHECK(got == (want), "%s: %d, wanted %d", #__VA_ARGS__, got, (want)); \
    if ((want) == TRIAL_LANDING_WAVEDASH) \
        CHECK(before == (want_before), "%s: before 0x%x, wanted 0x%x", #__VA_ARGS__, before, (want_before)); \
} while (0)

int main(void)
{
    const int WD = TRIAL_LANDING_WAVEDASH, WL = TRIAL_LANDING_WAVELAND, NO = TRIAL_LANDING_NONE;

    // frame 1: the airdodge lands on the frame it comes, so the jumpsquat goes
    // straight into the landing - Fox's 3 frames, and Bowser's 8
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WD, ASID_GUARD, {ASID_GUARD, 5}, {ASID_KNEEBEND, 8}, {ASID_LANDINGFALLSPECIAL, 10});
    // frame 1 with the airdodge seen (it came on the first frame and floated one)
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_ESCAPEAIR, 1},
          {ASID_LANDINGFALLSPECIAL, 10});
    // frame 2: a jump frame, then the airdodge - seen, or landed on the frame it came
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, 1}, {ASID_ESCAPEAIR, 2},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WD, ASID_GUARD, {ASID_GUARD, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPB, 1},
          {ASID_LANDINGFALLSPECIAL, 10});
    // Bowser: the window counts from the end of his 8-frame jumpsquat, so frame
    // 2 is in it (it counted from the start: frame 1 alone, and never seen)
    JUDGE(WD, ASID_GUARD, {ASID_GUARD, 5}, {ASID_KNEEBEND, 8}, {ASID_JUMPF, 1}, {ASID_ESCAPEAIR, 1},
          {ASID_LANDINGFALLSPECIAL, 10});
    // the window is Slippi's 15 frames less Fox's 3-frame jumpsquat: 12 from
    // the first frame out of jumpsquat, frame 12 the last in it, whatever the
    // jumpsquat - Bowser's too
    _Static_assert(TRIAL_WD_ATTEMPT == 12, "15 - 3");
    const int last = TRIAL_WD_ATTEMPT - 1;           // jump frames before frame 12
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 8}, {ASID_JUMPF, last}, {ASID_ESCAPEAIR, 3},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WL, 0, {ASID_WAIT, 5}, {ASID_KNEEBEND, 8}, {ASID_JUMPF, last + 1}, {ASID_ESCAPEAIR, 3},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, last}, {ASID_ESCAPEAIR, 3},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WL, 0, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, last + 1}, {ASID_ESCAPEAIR, 3},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, last},
          {ASID_LANDINGFALLSPECIAL, 10});
    // past the window, a jump that came down with no airdodge seen is no wavedash
    JUDGE(NO, 0, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, last + 1},
          {ASID_LANDINGFALLSPECIAL, 10});
    // the airdodge that took too long to come down: 10 frames is a wavedash,
    // 11 a waveland, 13 neither
    JUDGE(WD, ASID_WAIT, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, 1}, {ASID_ESCAPEAIR, 10},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WL, 0, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, 1}, {ASID_ESCAPEAIR, 11},
          {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(NO, 0, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, 1}, {ASID_ESCAPEAIR, 13},
          {ASID_LANDINGFALLSPECIAL, 10});
    // a waveland: an airdodge out of a fall, or out of a double jump
    JUDGE(WL, 0, {ASID_FALL, 10}, {ASID_ESCAPEAIR, 4}, {ASID_LANDINGFALLSPECIAL, 10});
    JUDGE(WL, 0, {ASID_WAIT, 5}, {ASID_KNEEBEND, 3}, {ASID_JUMPF, 2}, {ASID_JUMPAERIALF, 3},
          {ASID_ESCAPEAIR, 3}, {ASID_LANDINGFALLSPECIAL, 10});
    // a special landing out of a fall with no airdodge seen is neither
    JUDGE(NO, 0, {ASID_FALL, 10}, {ASID_LANDINGFALLSPECIAL, 10});

    if (failures) {
        printf("%d failed\n", failures);
        return 1;
    }
    printf("trial_landing_test: all passed\n");
    return 0;
}
