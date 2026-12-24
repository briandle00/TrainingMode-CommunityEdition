// Host test for free play's lead-in (src/trial_lead.inc, the file lab.c
// includes after trial_takeover.inc): which rows play a lead, the countdown
// bar, and a move taking over before the hand-over. Runs on the PC:
//
//     tests/run_host_tests.sh

#include <stdio.h>
#include <string.h>

#include "../src/trial_takeover.inc"
#include "../src/trial_lead.inc"

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

#define BTN_A 0x100
#define TIMELINE 0x04

static TakeoverPad rest(void) { TakeoverPad p = {0}; return p; }
static TakeoverPad btn(int b) { TakeoverPad p = {0}; p.buttons = b; return p; }
static TakeoverPad stick(float x) { TakeoverPad p = {0}; p.sx = x; return p; }

// frames of a lead-in from the attempt's start: the frame a move takes over
// on (-1 none before the hand-over)
static int run(const TakeoverPad *frames, int n, int lead)
{
    int armed = 0;
    for (int t = 0; t < n; t++)
        if (Lead_TakeoverStep(&armed, &frames[t], t, lead))
            return t;
    return -1;
}

int main(void)
{
    // which rows: a judged goal's lead as it was; free play's only with the flag; none for none
    CHECK(Lead_Frames(1, 0, 0, 30) == 30, "a judged goal's lead");
    CHECK(Lead_Frames(1, 0, TRIAL_GOAL_LEAD, 30) == 30, "a judged goal's lead, the flag or not");
    CHECK(Lead_Frames(0, 1, TIMELINE, 60) == 0, "free play without the flag: an older app's row");
    CHECK(Lead_Frames(0, 1, TIMELINE | TRIAL_GOAL_LEAD, 60) == 60, "free play with the flag");
    CHECK(Lead_Frames(0, 1, TRIAL_GOAL_LEAD, 0) == 0, "the flag and no lead");
    CHECK(Lead_Frames(0, 1, TRIAL_GOAL_LEAD, -5) == 0, "a lead under nothing is none");
    CHECK(Lead_Frames(0, 0, TRIAL_GOAL_LEAD, 60) == 0, "neither judged nor free (a demo's row)");
    CHECK(strcmp(TRIAL_LEAD_MARK, "MLLEAD1") == 0, "the mark zekku looks for (practice.FREE_LEAD_MARKS)");

    // the bar: full on the first frame, shrinking a frame at a time, gone on the hand-over
    CHECK(Lead_BarLeft(60, 0) == 1.f, "full at the start");
    CHECK(Lead_BarLeft(60, 30) == 0.5f, "half way");
    CHECK(Lead_BarLeft(60, 59) > 0.f && Lead_BarLeft(60, 59) < 0.02f, "a frame left: a sliver");
    CHECK(Lead_BarLeft(60, 60) == 0.f, "none on the hand-over");
    CHECK(Lead_BarLeft(60, 200) == 0.f, "none after it");
    CHECK(Lead_BarLeft(0, 0) == 0.f, "none without a lead");
    CHECK(Lead_BarLeft(120, -3) == 1.f, "full before the first frame");
    float last = 2.f;
    int shrinks = 1;
    for (int t = 0; t < 120; t++) {
        float v = Lead_BarLeft(120, t);
        shrinks &= v < last;
        last = v;
    }
    CHECK(shrinks, "shrinks every frame");

    // taking over early: the move that started the attempt from Ready, held, is no takeover
    TakeoverPad held[60];
    for (int t = 0; t < 60; t++)
        held[t] = btn(BTN_A);
    CHECK(run(held, 60, 60) == -1, "a press held from Ready through the lead-in: the hand-over's");
    // let go, then press: yours on the press
    TakeoverPad again[60];
    for (int t = 0; t < 60; t++)
        again[t] = t < 5 ? btn(BTN_A) : (t < 20 ? rest() : btn(BTN_A));
    CHECK(run(again, 60, 60) == 20, "rested, then a press: taken over on it (%d)", run(again, 60, 60));
    // a stick tilt past the move threshold, after rest
    TakeoverPad tilt[60];
    for (int t = 0; t < 60; t++)
        tilt[t] = t < 10 ? rest() : stick(0.5f);
    CHECK(run(tilt, 60, 60) == 10, "a stick tilt takes over");
    // a stick inside the gap (23-31 units) is no move
    for (int t = 0; t < 60; t++)
        tilt[t] = t < 10 ? rest() : stick(28 / 80.f);
    CHECK(run(tilt, 60, 60) == -1, "a stick in the gap is no move");
    // a press on or after the hand-over frame is not an early takeover (the hand-over is)
    TakeoverPad late[80];
    for (int t = 0; t < 80; t++)
        late[t] = t < 60 ? rest() : btn(BTN_A);
    CHECK(run(late, 80, 60) == -1, "a press on the hand-over is the hand-over's");
    // the frame before it still is
    for (int t = 0; t < 80; t++)
        late[t] = t < 59 ? rest() : btn(BTN_A);
    CHECK(run(late, 80, 60) == 59, "a press the frame before the hand-over");

    if (failures == 0)
        printf("trial_lead_test: ok\n");
    return failures ? 1 : 0;
}
