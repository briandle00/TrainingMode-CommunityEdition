// Melee Lab edition: which of the character select's player slots are the
// human's and the CPU's. The Training-type character select keeps each player
// in match_init.playerData at their PORT's index (GetSelectedFighterIdOnCssForHmn
// reads the human at *stc_css_hmnport), and the match takes its fighters from
// there. Writing a recording's fighters into slots 0 and 1 is right only for a
// human on port 1: with the human on port 4 the CPU is on port 1, so the human
// kept their own pick and the CPU became the recording's human (two Marths
// where a moment had Marth and Captain Falcon). Pure, so the host test runs it.

static inline void CssSlots_Pick(int hmn_port, int cpu_port, int *hmn_slot, int *cpu_slot)
{
    if (hmn_port < 0 || hmn_port > 3)
        hmn_port = 0;
    if (cpu_port < 0 || cpu_port > 3 || cpu_port == hmn_port)
        cpu_port = hmn_port == 0 ? 1 : 0;   // (the first other port)
    *hmn_slot = hmn_port;
    *cpu_slot = cpu_port;
}
