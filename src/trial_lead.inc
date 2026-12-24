// Free play's lead-in (Trials item M, practice-loop-lead): a moment of free
// play can start before the frame you take over on, your own real game
// playing both sides up to it. lab.c includes this after trial_takeover.inc;
// so does the host test (tests/trial_lead_test.c).
//
//   which rows: a judged goal's lead as before (item I); a free-play row's
//            lead only with the lead flag (TRIAL_GOAL_LEAD), which zekku sets
//            only for a build that has the mark (TRIAL_LEAD_MARK) - an older
//            build reads a free row's lead as nothing.
//   the bar: a countdown to the hand-over, its share of the full width
//            (lead - t) / lead on frame t of the attempt, none from the
//            hand-over on.
//   taking over early: any move before the hand-over (trial_takeover.inc's
//            rest then a move), the controller having rested since the
//            attempt started - the move that started it from Ready is no
//            takeover, and a press held from Ready through the lead-in
//            becomes yours at the hand-over, as before.

#define TRIAL_GOAL_LEAD 0x10
// (in the build, for zekku's check that it plays a free row's lead: practice.FREE_LEAD_MARKS)
#define TRIAL_LEAD_MARK "MLLEAD1"

// frames of your real game before the hand-over, for a row of goal kind
// `judged` (a judged goal) or `free` (free play), its flags and lead
static int Lead_Frames(int judged, int free, int flags, int lead)
{
    if (lead <= 0)
        return 0;
    if (judged)
        return lead;
    return free && (flags & TRIAL_GOAL_LEAD) ? lead : 0;
}

// the countdown bar's share of its full width on frame t of a lead of
// `lead` frames: 1 on the first, 0 from the hand-over on
static float Lead_BarLeft(int lead, int t)
{
    if (lead <= 0 || t >= lead)
        return 0.f;
    if (t < 0)
        t = 0;
    return (float)(lead - t) / (float)lead;
}

// one frame of a lead-in: true on the frame you take over early. *armed is
// whether the controller has been at rest since the attempt started
static int Lead_TakeoverStep(int *armed, const TakeoverPad *p, int t, int lead)
{
    int moved = Takeover_Step(armed, p);
    return moved && t < lead;
}
