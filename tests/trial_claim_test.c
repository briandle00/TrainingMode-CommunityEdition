// Host test for who plays a moment (src/trial_claim.inc, the file lab.c
// includes): the first controller to press on the Ready card, what counts as
// a press, and the free ports for the CPU and the spare. Runs on the PC:
//
//     tests/run_host_tests.sh

#include <stdio.h>

#include "../src/trial_takeover.inc"
#include "../src/trial_claim.inc"

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

#define BTN_A 0x100

static ClaimPad none(void) { ClaimPad c = {0}; return c; }
static ClaimPad idle(void) { ClaimPad c = {0}; c.plugged = 1; return c; }
static ClaimPad press(void) { ClaimPad c = idle(); c.pressed = 1; return c; }
static ClaimPad stick(float x) { ClaimPad c = idle(); c.now.sx = x; return c; }
static ClaimPad trig(int t) { ClaimPad c = idle(); c.now.tl = t; return c; }
static ClaimPad held(int b) { ClaimPad c = idle(); c.now.buttons = b; return c; }

// frames of the Ready card, four ports a frame: (the frame it is claimed on) * 10 + the port, -1 none
static int run(ClaimPad frames[][4], int n, int first)
{
    int rest[4] = {0};
    for (int i = 0; i < n; i++) {
        int p = Claim_Step(rest, frames[i], first);
        if (p >= 0)
            return i * 10 + p;
    }
    return -1;
}

int main(void)
{
    // nothing pressed: nobody, however long
    {
        ClaimPad f[][4] = {{idle(), idle(), idle(), idle()}, {idle(), idle(), idle(), idle()}};
        CHECK(run(f, 2, 0) == -1, "four idle controllers claim nothing");
    }
    // a press on port 3 (an adapter's third slot) while the guess is port 1
    {
        ClaimPad f[][4] = {{idle(), none(), idle(), none()}, {idle(), none(), press(), none()}};
        CHECK(run(f, 2, 0) == 12, "D-Down on port 3 claims port 3 (got %d)", run(f, 2, 0));
    }
    // the first to press wins: port 3 on frame 1, port 1 on frame 2 is too late
    {
        ClaimPad f[][4] = {{idle(), none(), idle(), none()}, {idle(), none(), press(), none()},
                           {press(), none(), idle(), none()}};
        CHECK(run(f, 3, 0) == 12, "the earlier press wins");
    }
    // both on one frame: the port the game plays first, else the lower
    {
        ClaimPad f[][4] = {{press(), none(), press(), none()}};
        CHECK(run(f, 1, 2) == 2, "a tie goes to the port the game plays");
        CHECK(run(f, 1, 1) == 0, "a tie with neither the game's port goes to the lower");
    }
    // a stick: rest first, then a push past 32 units on that port
    {
        ClaimPad f[][4] = {{idle(), stick(0), none(), none()}, {idle(), stick(0.45f), none(), none()}};
        CHECK(run(f, 2, 0) == 11, "a stick pushed after rest claims (got %d)", run(f, 2, 0));
    }
    // a stick sitting off center from the start never claims, nor does it creep in the gap
    {
        ClaimPad f[][4] = {{idle(), stick(0.6f), none(), none()}, {idle(), stick(0.6f), none(), none()},
                           {idle(), stick(-0.7f), none(), none()}};
        CHECK(run(f, 3, 0) == -1, "a stick never at rest claims nothing");
        ClaimPad g[][4] = {{stick(0), none(), none(), none()}, {stick(0.3f), none(), none(), none()},
                           {stick(0.39f), none(), none(), none()}};
        CHECK(run(g, 3, 1) == -1, "drift past the dead zone but under 32 units claims nothing");
    }
    // a trigger resting part-way down (an unused controller) never claims; a real press after rest does
    {
        ClaimPad f[][4] = {{none(), trig(70), none(), none()}, {none(), trig(90), none(), none()}};
        CHECK(run(f, 2, 0) == -1, "a trigger resting at 70 claims nothing");
        ClaimPad g[][4] = {{none(), trig(20), none(), none()}, {none(), trig(60), none(), none()}};
        CHECK(run(g, 2, 0) == 11, "a trigger pressed after rest claims");
    }
    // ...but a fresh button press on a worn controller is meant
    {
        ClaimPad worn = stick(0.6f);
        worn.pressed = 1;
        ClaimPad f[][4] = {{stick(0.6f), none(), none(), none()}, {worn, none(), none(), none()}};
        CHECK(run(f, 2, 3) == 10, "a button press claims even with the stick off center");
    }
    // a button held from before (never newly pressed) claims nothing and does not arm the stick
    {
        ClaimPad f[][4] = {{held(BTN_A), none(), none(), none()}, {held(BTN_A), none(), none(), none()}};
        CHECK(run(f, 2, 0) == -1, "a button stuck down claims nothing");
    }
    // a port with no controller plugged in claims nothing, whatever it reads
    {
        ClaimPad ghost = press();
        ghost.plugged = 0;
        ClaimPad f[][4] = {{ghost, none(), none(), none()}};
        CHECK(run(f, 1, 0) == -1, "an unplugged port claims nothing");
    }

    // the CPU's port and the spare: never the player's, a port with no controller first
    {
        int plugged[4] = {1, 0, 1, 0};          // adapter slots 1 and 3
        int cpu = Claim_FreePort(2, 0, plugged);
        int spare = Claim_FreePort(2, 1 << cpu, plugged);
        CHECK(cpu == 3 && spare == 1, "player 3: CPU on 4, spare on 2 (got %d, %d)", cpu + 1, spare + 1);
        cpu = Claim_FreePort(0, 0, plugged);
        spare = Claim_FreePort(0, 1 << cpu, plugged);
        CHECK(cpu == 1 && spare == 3, "player 1: CPU on 2, spare on 4 (got %d, %d)", cpu + 1, spare + 1);
    }
    {
        int all[4] = {1, 1, 1, 1};              // four controllers: the ports after the player's
        int cpu = Claim_FreePort(3, 0, all);
        CHECK(cpu == 0 && Claim_FreePort(3, 1 << cpu, all) == 1, "all plugged: the next ports");
        int one[4] = {0, 1, 0, 0};
        CHECK(Claim_FreePort(1, 0, one) == 2, "player 2 alone: CPU on 3");
    }

    (void)Takeover_Step;                        // (the watch's, tested in trial_takeover_test)
    if (failures) {
        printf("trial_claim_test: %d failed\n", failures);
        return 1;
    }
    printf("trial_claim_test: all passed\n");
    return 0;
}
