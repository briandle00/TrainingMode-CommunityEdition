// The human's state history, and what a special landing (LandingFallSpecial)
// finishes in it, for Melee Lab's steps: a wavedash, a waveland, or neither.
// lab.c includes this; so does the host test (tests/trial_landing_test.c),
// with the action states defined as their numbers.
//
// Slippi's own rule (slippi-js actions.ts handleActionWavedash; Melee Lab's
// slippi_stats._wavedash), so a step Melee Lab reads off a replay is the one
// ticked here:
//   - a special landing that starts straight out of an airdodge or a jump or
//     fall state (KneeBend .. FallAerialB) is a wavedash or a waveland;
//   - if the 15 frames up to it hold nothing but the airdodge (and the
//     landing), it is neither: a late airdodge into the ground;
//   - with a jumpsquat in those 15 frames it is a wavedash, unless 5 or more
//     of them were airborne jump or fall frames and the height changed from
//     the last jumpsquat frame by more than 0.1 (a jump onto a platform: a
//     waveland);
//   - with none, a waveland.
// Until 2026-09-30 a wavedash was an airdodge in 12 frames of the jumpsquat
// landing in 10, and a waveland any other airdodge landing in 12.
//
// h: the human's states, newest first (h[0] the landing that just started);
// frames: the frames after the first each lasted. y_land: the height on the
// landing's frame; y_knee: the height on the last jumpsquat frame. *before is
// the state before the jumpsquat (out of shield or not) when it is a wavedash.

#define TRIAL_LANDING_NONE 0
#define TRIAL_LANDING_WAVEDASH 1
#define TRIAL_LANDING_WAVELAND 2

// slippi-js's wavedash look-back (actions.ts:342), the airborne jump frames
// and the height change that make a jump onto a platform a waveland (:384-395)
#define TRIAL_WD_LOOKBACK 15
#define TRIAL_PLATFORM_JUMP_FRAMES 5
#define TRIAL_SAME_HEIGHT 0.1f
#define TRIAL_JUMP_FIRST 0x18    // CONTROLLED_JUMP_START: KneeBend
#define TRIAL_JUMP_LAST 0x22     // CONTROLLED_JUMP_END: FallAerialB

#define TRIAL_HIST 16

// One frame's state into the history (h: newest first; frames: the frames
// after the first each lasted). 1 when the state has just changed, or begun
// again (again: its frame counter went back down, Slippi's new action).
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

static int Trials_Landing(const u16 *h, const u16 *frames, float y_land, float y_knee,
                          int *before)
{
    if (h[0] != ASID_LANDINGFALLSPECIAL)
        return TRIAL_LANDING_NONE;
    int prev = h[1];
    if (prev != ASID_ESCAPEAIR && !(TRIAL_JUMP_FIRST <= prev && prev <= TRIAL_JUMP_LAST))
        return TRIAL_LANDING_NONE;
    // the last 15 frames, newest first: the landing's one, then each run back
    u16 kinds[TRIAL_WD_LOOKBACK];
    int nkinds = 0, left = TRIAL_WD_LOOKBACK, airborne = 0, knee = -1;
    for (int k = 0; k < TRIAL_HIST && left > 0 && h[k] != 0xFFFF; k++) {
        int len = k == 0 ? 1 : frames[k] + 1;
        if (len > left)
            len = left;
        left -= len;
        int seen = 0;
        for (int i = 0; i < nkinds; i++)
            seen |= kinds[i] == h[k];
        if (!seen)
            kinds[nkinds++] = h[k];
        if (TRIAL_JUMP_FIRST < h[k] && h[k] <= TRIAL_JUMP_LAST)
            airborne += len;
        if (h[k] == ASID_KNEEBEND && knee < 0)
            knee = k;
    }
    int dodge = 0;
    for (int i = 0; i < nkinds; i++)
        dodge |= kinds[i] == ASID_ESCAPEAIR;
    if (nkinds == 2 && dodge)
        return TRIAL_LANDING_NONE;
    if (knee < 0)
        return TRIAL_LANDING_WAVELAND;
    float dy = y_land - y_knee;
    if (airborne >= TRIAL_PLATFORM_JUMP_FRAMES && (dy > TRIAL_SAME_HEIGHT || dy < -TRIAL_SAME_HEIGHT))
        return TRIAL_LANDING_WAVELAND;
    *before = knee + 1 < TRIAL_HIST ? h[knee + 1] : 0xFFFF;
    return TRIAL_LANDING_WAVEDASH;
}
