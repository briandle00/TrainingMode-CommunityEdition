// The human's state history, and what a special landing (LandingFallSpecial)
// finishes in it, for Melee Lab's steps: a wavedash, a waveland, or neither.
// lab.c includes this; so does the host test (tests/trial_landing_test.c),
// with the action states defined as their numbers.
//
// The same rules as Melee Lab's stats (execution.py, trial_steps.py):
//   - a wavedash is a jumpsquat, then its airdodge in the TRIAL_WD_ATTEMPT
//     frames from the first frame out of jumpsquat, landing within
//     TRIAL_WD_TO_GROUND frames of it. The window is Slippi's 15 frames
//     (a jumpsquat in the 15 up to the landing), measured from when the
//     fastest character can act, for every character: Fox's 3-frame
//     jumpsquat leaves 12, and Bowser's 8 gets the same 12.
//   - an airdodge on the first frame out of jumpsquat (frame 1) lands on the
//     frame it comes: the jumpsquat goes straight into the landing, and no
//     airdodge or jump frame is ever seen. One on a later frame can land the
//     same way off its jump. Both are wavedashes.
//   - a waveland is any other airdodge that lands within TRIAL_WL_TO_GROUND.
//
// h: the human's states, newest first (h[0] the landing that just started);
// frames: the frames after the first each lasted. *before is the state before
// the jumpsquat (out of shield or not) when it is a wavedash.

#define TRIAL_LANDING_NONE 0
#define TRIAL_LANDING_WAVEDASH 1
#define TRIAL_LANDING_WAVELAND 2

// slippi-js's wavedash look-back (actions.ts:342; Melee Lab's
// slippi_stats.WAVEDASH_LOOKBACK), and the fewest jumpsquat frames any
// character has (Fox, Sheik, the Ice Climbers, Pikachu, Samus: 3)
#define TRIAL_WD_LOOKBACK 15
#define TRIAL_FASTEST_JUMPSQUAT 3
#define TRIAL_WD_ATTEMPT (TRIAL_WD_LOOKBACK - TRIAL_FASTEST_JUMPSQUAT)
#define TRIAL_WD_TO_GROUND 10
#define TRIAL_WL_TO_GROUND 12

#define TRIAL_HIST 8

// One frame's state into the history (h: newest first; frames: the frames
// after the first each lasted). 1 when the state has just changed, or begun
// again (again: a dash back out of a dash is the same action state, facing
// the other way).
static int Trials_HistoryPush(u16 *h, u16 *frames, int state, int again)
{
    if (state == h[0] && !again) {
        if (frames[0] < 0xFFFF)
            frames[0]++;
        return 0;
    }
    for (int i = TRIAL_HIST - 1; i > 0; i--) {
        h[i] = h[i - 1];
        frames[i] = frames[i - 1];
    }
    h[0] = state;
    frames[0] = 0;
    return 1;
}

static int Trials_Landing(const u16 *h, const u16 *frames, int *before)
{
    if (h[0] != ASID_LANDINGFALLSPECIAL)
        return TRIAL_LANDING_NONE;
    int dodged = h[1] == ASID_ESCAPEAIR;
    int k = dodged ? 2 : 1;
    int air = 0;                    // frames out of jumpsquat before the airdodge
    if (h[k] == ASID_JUMPF || h[k] == ASID_JUMPB) {
        air = frames[k] + 1;
        k++;
    }
    if (h[k] == ASID_KNEEBEND && air < TRIAL_WD_ATTEMPT
            && (!dodged || frames[1] + 1 <= TRIAL_WD_TO_GROUND)) {
        *before = h[k + 1];
        return TRIAL_LANDING_WAVEDASH;
    }
    if (dodged && frames[1] + 1 <= TRIAL_WL_TO_GROUND)
        return TRIAL_LANDING_WAVELAND;
    return TRIAL_LANDING_NONE;
}
