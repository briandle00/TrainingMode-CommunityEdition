// Who plays a moment (zekku's moments, the owner's rule of 2026-12-23):
// whichever controller makes the first input on the Ready card is the
// player, for that moment and every restart of it. The port the game was set
// up with (zekku's guess from the person's Dolphin settings) is only who
// plays until a controller presses; a second controller is then nobody's.
// lab.c includes this after trial_takeover.inc; so does the host test
// (tests/trial_claim_test.c).
//
// What claims, a port at a time:
//   a button newly pressed this frame (the pad's `down`): A, B, X, Y, Z,
//     digital L or R, Start, any D-pad direction. A press is meant; a button
//     stuck down from before is never newly pressed.
//   a stick or an analog trigger moved (Takeover_Moved: 32 of 80 units on a
//     stick axis, 56 on a trigger), only on a controller seen at rest first
//     (Takeover_AtRest, a flag per port): a stick sitting off center or a
//     trigger resting part-way down never rests, so it never claims by
//     itself however long it sits there.
//   nothing on a port with no controller plugged in (the game's error byte).
// Two on one frame: the port the game already plays first, then 1 to 4.

typedef struct ClaimPad
{
    int plugged;                // the game sees a controller on this port
    int pressed;                // a button newly down this frame (A B X Y Z L R Start D-pad)
    TakeoverPad now;            // its sticks, triggers and held buttons this frame
} ClaimPad;

// One frame of the Ready card: rest[] the ports seen at rest so far (kept
// between frames). Returns the port (0-3) that is the player from this
// frame, or -1: none pressed.
static int Claim_Step(int rest[4], const ClaimPad pads[4], int first)
{
    int got = -1;
    for (int k = -1; k < 4; k++) {
        int p = k < 0 ? first : k;
        if (p < 0 || p > 3 || (k >= 0 && p == first))
            continue;
        const ClaimPad *c = &pads[p];
        if (!c->plugged) {
            rest[p] = 0;
            continue;
        }
        int claims = c->pressed || (rest[p] && Takeover_Moved(&c->now));
        if (Takeover_AtRest(&c->now))
            rest[p] = 1;
        if (claims && got < 0)
            got = p;
    }
    return got;
}

// A port for the CPU or the Lab's spare (the one a recording plays your
// side through): not one in `taken` (a bit a port), the first after the
// player's with no controller plugged in, else the first after it - so a
// second controller is on no fighter's port whenever a port is free.
static int Claim_FreePort(int player, int taken, const int plugged[4])
{
    taken |= 1 << player;
    for (int i = 1; i < 4; i++) {
        int p = (player + i) % 4;
        if (!(taken & (1 << p)) && !plugged[p])
            return p;
    }
    for (int i = 1; i < 4; i++) {
        int p = (player + i) % 4;
        if (!(taken & (1 << p)))
            return p;
    }
    return (player + 1) % 4;
}
