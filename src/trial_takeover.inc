// What takes over Watch your game (Trials item L): the controller at rest,
// then a move. lab.c includes this; so does the host test
// (tests/trial_takeover_test.c). Two thresholds a control, with a gap
// between them, so a worn controller resting a little off center neither
// fires a takeover nor is kept from arming one:
//
//   at rest: every stick axis (main and C) inside the game's own dead zone,
//            |v| <= 0.2750 (22 of 80 units: Melee reads it as 0), so stick
//            drift inside the dead zone is still rest; both analog triggers
//            under 30 (of a full press's 140; a trigger resting at 10-29
//            is rest); no button held.
//   a move:  a stick axis at |v| >= 0.4000 (32 of 80 units: 10 past the dead
//            zone's edge), an analog trigger at 56 or more (40% of a full
//            press, past the game's own light shield at 43), or a button
//            held (A, B, X, Y, Z, digital L or R) - buttons count as they are.
//
// Between the two (a stick at 23-31 units, a trigger at 30-55) is neither:
// it does not arm a takeover and does not fire one.

#define TAKEOVER_STICK_REST 0.2750f
#define TAKEOVER_STICK_MOVE 0.4000f
#define TAKEOVER_TRIGGER_REST 30
#define TAKEOVER_TRIGGER_MOVE 56

typedef struct TakeoverPad
{
    int buttons;                // held: A, B, X, Y, Z, digital L and R only (no D-pad, no Start)
    float sx, sy, cx, cy;       // main stick and C-stick, -1..1 (raw / 80)
    int tl, tr;                 // analog triggers, 0..255 (a full press about 140)
} TakeoverPad;

static float Takeover_Abs(float v) { return v < 0 ? -v : v; }

static float Takeover_StickMax(const TakeoverPad *p)
{
    float m = Takeover_Abs(p->sx);
    if (Takeover_Abs(p->sy) > m) m = Takeover_Abs(p->sy);
    if (Takeover_Abs(p->cx) > m) m = Takeover_Abs(p->cx);
    if (Takeover_Abs(p->cy) > m) m = Takeover_Abs(p->cy);
    return m;
}

static int Takeover_AtRest(const TakeoverPad *p)
{
    return p->buttons == 0 && Takeover_StickMax(p) <= TAKEOVER_STICK_REST
        && p->tl < TAKEOVER_TRIGGER_REST && p->tr < TAKEOVER_TRIGGER_REST;
}

static int Takeover_Moved(const TakeoverPad *p)
{
    return p->buttons != 0 || Takeover_StickMax(p) >= TAKEOVER_STICK_MOVE
        || p->tl >= TAKEOVER_TRIGGER_MOVE || p->tr >= TAKEOVER_TRIGGER_MOVE;
}

// One frame of the watch: *armed is whether the controller has been at rest
// since the watch began (or since the menu was last up). Returns true on the
// frame to take over: armed, and a move.
static int Takeover_Step(int *armed, const TakeoverPad *p)
{
    if (Takeover_AtRest(p)) {
        *armed = 1;
        return 0;
    }
    return *armed && Takeover_Moved(p);
}
