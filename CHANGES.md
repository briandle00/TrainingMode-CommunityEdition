# Personal changes

A personal fork of TM-CE. `personal` is upstream `master` plus everything
below; `melee-lab` is `personal` plus the Melee Lab edition section and the
`build.sh` fix under Building.

## Melee Lab edition

The build that works with Melee Lab (the replay analysis app, now named
zekku.gg). The edition's name is one define, `TM_EDITION` in `src/events.h`
("zekku.gg"). The title screen and the corner of every match show the name
alone, "zekku.gg" (`TM_VERSSHORT`); the full version, wherever TM-CE shows
it, keeps the credit: "TM Community Edition v1.4 - zekku.gg Edition"
(`TM_VERSLONG`). The owner's "20DK" build tag is gone from both. The Lab's
Trials name the app the same way: "No zekku.gg trials on the card", "Trials
need a recording - import one from zekku.gg", and Next/Previous Trial's
descriptions ("The next zekku.gg trial on the memory card."). The card file
and the recordings keep their names (MLPRACTICE, a recording's "ML " prefix).

### Trials

`Main Menu -> Trials`, for recordings imported from Melee Lab (a moment from
a real game: the savestate is the position, the recordings are what happened
next, or what Phillip did instead).

| Option | |
|---|---|
| Trial | Off / Watch Demo / Try It |
| On Success | Repeat / Next Trial |
| Next Trial, Previous Trial | move through the set |
| Restart | back to the start of the moment |

- **The set** is every recording on the card whose name starts `ML ` (Melee
  Lab writes them), in name order - Melee Lab names them by game date and
  time, then the moment's time. While Trials is on, **D-Pad Right/Left** is
  next/previous trial (instead of save/load state).
- **Watch Demo** sets both recordings to Playback (slot 1), Auto Restore to
  Playback Ends and Loop off, and restores; it loops. Each loop that plays
  through records the moves the human side lands - the checklist. It ends at
  the demo's kill: what the demo does after the CPU dies is not part of the
  trial, so the checklist is every hit the demo lands up to the end of the
  recording or the kill, whichever comes first.
- **Try It** plays the demo once to learn the checklist, then hands you the
  human side (HMN Mode Off) against the CPU's recording, on repeat. The
  checklist ticks off as the same moves land in the same order; other hits in
  between don't break it. All of them: CLEAR, a sound, and a second later the
  moment again (On Success: Repeat) or the next trial (Next Trial; the last
  trial repeats).
- A move is what a player would call it: every angle of a tilt or smash is one
  move, dash grab is grab, slow and quick ledge/getup attacks are one; a
  special is its own state. "Landed" is the CPU counter options' test: a new
  attack instance puts the CPU in hitlag, or the CPU has just been grabbed.
  A hit on the CPU's shield lands nothing (zekku's own steps are hits that
  did damage).
- **What doesn't count** (2026-10-20, branch `practice-loop-trial-review`;
  the owner: "one time I just did nothing and it counted as a pass"):
  - *The move the moment starts in.* A savestate can land inside a move:
    tm_replay steps back from a punish's first hitlag frame to the last clean
    one, which is the opening move's startup. What that move lands is the
    real game's, not yours: it is neither on the checklist (in the demo) nor
    ticks it (in Try It). The move is over once the human's action changes or
    starts over. Before this, a one-hit punish's Trial cleared by itself
    every second with the controller untouched (33 of 33 in 38 s), and a
    longer one ticked its first move for free. A Trial whose only hits came
    from that move has nothing to copy: `no hits to copy`, `free play:
    nothing counted` (it was "get where it ends up", which judged nothing).
  - *A demo loop cut short.* A new start (Next/Previous Trial, D-Pad
    Left/Right, Trial changed in the menu, the next trial after a clear) now
    starts with no frames played: before, the restore that starts it took the
    frames of what played before for a demo that ran through, so Try It
    skipped its demo and used the last loop's moves (another Trial's, or a
    half-played Watch Demo's) as the checklist. Restart during the demo, or
    taking the demo's human over (Playback Takeover), makes that loop not the
    demo: its moves are not the checklist and the demo plays again.

### Trials v2 (branch `practice-loop-trials-v2`, 2026-10-20)

The owner's pick from the review's proposal (zekku's `PROPOSAL.txt`, A-F).

- **A. Ready.** Try It opens frozen on the moment's first frame (the Lab's
  pause, as Recording's Start Paused holds it) and nothing moves until you
  do. A card in the middle of the screen says what it is and what to press:

      Trial 2/5 - Missed Edgeguard
      Goal: ...                      (when there is one)
      Move to start
      D-Down: Watch your game
      D-Up: Watch Phillip            (when zekku sent Phillip's line)
      D-Left/Right: Other Trials     (when the set has more than one)

  Any stick, button or trigger starts the attempt at once; D-Down plays your
  real game once (both recordings, slot 1; Playback Takeover off while it
  plays) and D-Up Phillip's line once (HMN slot 2 with the CPU slot zekku
  names), each "Watching your game" / "Watching Phillip's line" on the panel,
  then Ready again; D-Left/Right go to the other Trials from the Ready
  screen too. After every attempt - the recording run out, or a clear - it
  is Ready again. In Trials D-Down no longer places the CPU. Watch Demo (the
  menu's) judges nothing and says "watch the demo" all along, never "0 of 2
  landed". A Trial whose checklist is the demo's (zekku names no goal for
  it) plays the demo once first, as Try It did, then holds at Ready.
  - **Whoever presses first plays** (the owner's rule, 2026-12-23). On the
    Ready card the first controller to press, on any port, is the player for
    the moment and every restart of it (`src/trial_claim.inc`, host-tested in
    `tests/trial_claim_test.c`); the port the match was set up with is only
    the player's until then, and nothing starts before a press. A press is a
    button newly down (A, B, X, Y, Z, L, R, Start, the D-pad) or a stick or
    analog trigger moved as far as a takeover's move (32 of 80 units, a
    trigger at 56) on a controller seen at rest first, so a stick sitting off
    center or a trigger resting part-way down never claims it; an unplugged
    port never does. With the pause menu up only Start counts. From the claim
    the CPU and the Lab's spare port go to ports with no controller where
    there are such, and the other controllers are nobody's: Load and Save
    State, D-Down's Reset and the pause menu's Start (`EventVars.player_port`)
    answer the player's controller only.
- **C. A result you can read.** An attempt ends in words, big in the middle of
  the screen on a green or red band for half a second with a sound, the
  panel's top line saying the same, then Ready: "GREAT! Punished" (a punish's
  steps all done), "GREAT! All moves landed" (the demo's), "MISS - 2 of 3
  steps", "MISS - 2 of 3 hits". The Trial judges the end itself (the
  attempt's time is the CPU recording's, or zekku's end frame; no auto
  restore during an attempt), counts the attempt then and saves at once. The
  Ready card keeps "Great 2 / 5", five Greats (or zekku's clears) clear it -
  "Cleared - Great 5 / 5" - and On Success: Next Trial moves on once it is
  cleared (it was after every pass). A Trial with nothing to judge just
  starts over at Ready.
- **B. One goal per kind, judged on what happened** (`PracticeTrialGoal.goal`;
  the card's "Goal:" line, and the panel's second row in an attempt):
  - *hits n* - "Keep it going - 3 hits": hits landed on the CPU in one punish,
    the move the moment starts in too, the punish over by Slippi's rule (they
    in control - slippi-js's isInControl - then 46 frames without being hit
    or grabbed). "GREAT! 3 hits" at the n-th; "GREAT! Stock taken" if they
    die first; "MISS - 2 of 3 hits" once the punish is over or the time is.
  - *kill* - "Take the stock": they die, and a move of yours touched them
    (not the one the moment starts in) or you were on the ledge - "GREAT!
    Stock taken". A missed edgeguard's miss is "MISS - they got back" (they
    grounded and in control) or "MISS - they lived" (the time); a punish's
    (flag) "MISS - they got out" (the punish over). A death with nothing of
    yours is "MISS - they fell on their own".
  - *di* - "DI it away": the first hit you take, its last hitlag frame, the
    stick at least half way out and within the tolerance of zekku's angle
    (Phillip's DI): "GREAT! DI'd away", else "MISS - DI was in"; no hit
    taken, "MISS - no hit to DI".
  - *free* - "Free play - no goal": nothing counted, Ready at the end.
  - *steps* - a punish's steps, as before ("Punish it - WD OoS > grab").
- **D. A CPU that stops pretending.** With the real game's hit frames from
  zekku (the goal's `cpu_hits`/`hmn_hits` and its timeline flag), an attempt
  is checked against them every frame: a hit on either fighter the real game
  didn't have within 3 frames, or one it had that hasn't come 3 frames after,
  and the CPU leaves its recording for the rest of the attempt - Recording's
  CPU Counter path (`stc_playback_cancelled_cpu`), the Lab's CPU with its
  counter actions and recovery - instead of pressing the real game's buttons
  at nothing. Watches never leave the recording.
  A hit, for this, is what zekku's list of the real game's hits is: a rise in
  that fighter's percent of more than half a percent from the frame before,
  while being hit (hitlag, a damage state, held or thrown) - not a new hitlag
  attack instance, which a pummel or a throw never puts on the one held (the
  first build left a grab's recording at its first pummel, and a hands-off
  attempt got out of a grab the real game was thrown out of). A rise only
  counts from the recording's frame just before, so a savestate's load is
  never one.
- **E. Phillip's options as the next tier.** A tiered Trial (the goal's flag,
  with the Trial's slot chances in the version 5 table) plays CPU slot 1,
  their real game, until it is cleared; from then on each attempt picks one of
  Phillip's options by his odds (slots 2-6, the real game left out), with
  Greats of their own - the Ready card's "vs Phillip's options  Great 1 / 5".
  On Success: Next Trial waits for the last tier. A Trial with slot chances
  and no tier flag plays them from the start, as version 5 did.
- **G. A punish on you, judged on how it went for you** (goal *escape*, 6;
  2026-11-17, after "DI it away" passed the moment the stick was held at
  Phillip's angle and failed an ASDI down into a true punish). The rule: a
  Trial passes on what happened to you, never on one prescribed input.
  - The savestate starts `lead` frames (the goal's last u16, which was
    padding) before the opening hit. From Ready, your own real game plays
    the lead-in with nothing taking it over, the panel saying "Here it
    comes"; on the hit's first hitlag frame the controller is yours
    (`stc_playback_cancelled_hmn`, Record's takeover path) and the panel
    says "Get out": DI, SDI, ASDI, teching and mashing are all yours.
  - Judged from the takeover: "GREAT! Hit back" when a hit of yours lands;
    "MISS - lost the stock" when you die. Once the punish on you is over by
    Slippi's rule (you in control, then 46 frames without being hit or
    grabbed), or the attempt's end frame comes (zekku's: the real punish's
    end and a little after): "GREAT! Survived" / "GREAT! Got out alive"
    where the real game lost the stock (the flag `LOST`, 0x08), else
    "GREAT! Took only 12%" under `n` percent taken since the takeover
    (zekku sends the real game's damage less a clear margin), else "MISS -
    took 30% (need <24%)". Never hit at all: "GREAT! Not hit".
  - The card's goal is the outcome - "Take less than 24%", or "Survive it"
    with the flag - and Phillip's DI, when zekku sends one, is a hint on a
    row of its own, labeled as his: "Phillip: DI up-left".
  - After a different DI the CPU still leaves its recording once the
    attempt departs from the real game's hits (D), so "not caught by the
    real follow-up" counts as getting out; the tiered Trial's second tier
    (E) is Phillip's own follow-ups.
  - A build from before this reads goal 6 as free play (practice.c's
    `PRACTICE_GOAL_COUNT`), so zekku only sends it to an ISO that has it.
  - An attempt whose opening hit is not on you 3 frames after the takeover
    is not judged: "Not judged - the hit missed", red, never counted. The
    hit lands on the takeover's frame in the real game; when it does not,
    the lead-in went another way (tm_replay's savestate is not every bit of
    the game's state - a fighter mid-aerial can come out of it a few frames
    off), and a hands-off attempt used to pass it as "GREAT! Not hit".
  - zekku only offers goal 6 where its simulator, playing the moment with
    your controller at rest and the opponent's real follow-up under this
    file's rules (D and H included), gets a MISS.
- **H. The CPU's recording re-timed to your hits** (2026-11-17; the idea is
  Petey's - 0xburn's - opponent timing buffer in his Combo Coach for TM-CE,
  no code of it used). A hit of yours on the CPU more than 3 and up to 8
  frames (`TRIAL_RETIME`) off a real one it has not had is that hit: from
  then on the CPU plays its recording that much later or earlier
  (`Trials_CPUShift`, read by Record_Update's playback), so its DI, SDI,
  tech and everything after come on your hit, not on the real game's
  frame - a retried punish meets their real reactions to your timing. The
  hits on you are compared on the CPU's shifted frame too, and a real hit
  on the CPU counts as missed only 8 frames after it. Within 3 frames
  nothing shifts, so a replay of the real game stays the real game; further
  off than 8 the attempt has gone its own way (D). zekku's end-to-end test
  plays your real inputs 4 frames late: the second hit landed 6 late and
  the CPU stayed on its recording, where the build before left it 3 frames
  after the real hit's frame.
- **I. Fair attempts** (practice-loop-fair, 2026-11-17).
  - A lead-in on every judged goal: zekku sends one (about half a second,
    30 frames) for a punish of yours too, and the controller is yours on the
    moment's frame; the move you are in then is the real game's.
  - The lead-in is checked against the real game's hits, whatever CPU slot
    plays: a hit it did not have before the handover is "No result - extra
    hit", one of its hits up to the handover that does not come within 3
    frames is "No result - the hit missed"; neither is counted.
  - The frame a load runs before Ready holds the game reads the recording's
    first input on both sides (it had none: a controller at rest, then a
    fresh press on the next frame - a shield held with the stick down became
    a spot dodge and every attempt after the first was "No result"), and
    your side stays on its recording through Ready.
  - Hits goal: a CPU that dies counts only when you caused it (a hit of
    yours, or you holding the ledge): "MISS - they fell on their own".
  - D and H (departure, re-timing) only after the handover and only while
    the CPU plays slot 1: with one of Phillip's options (slots 2-6) the
    CPU's hits are that run's, and leaving it cut the option short.
  - Words: "Survive", "Take under 24%", "MISS - took 30% (goal: under
    24%)". The panel's rows are 40 characters (80 bytes a row) so the
    longest result fits.
- **J. After the Result** (Trials menu; practice-loop-keep-going, 2026-11-18).
  Reset (the default): the moment starts over half a second after a result,
  as before. Keep Going: the result is judged, said and counted the same,
  and play goes on from there. From the frame it is decided the CPU is the
  Lab's (D's departure path: its CPU Options, as installed random DI, random
  tech and getting back to the stage) and the controller is yours if a
  lead-in still had it; nothing more is judged. The panel adds "D-Down:
  Reset" (and "D-Left/Right: Other Trials" in a set). D-Down, a death of
  either fighter (half a second after it), the other Trials or Restart
  start the moment over; a clear does not move on to the next Trial by
  itself (D-Right does). Picking Reset in the menu while playing on starts
  it over at once. D-Down is never Frame Advance while it is Reset.
- **K. Attempts** (Trials menu). Scored (the menu's default, and every
  request before version 7): every attempt counts, as before. Practice: each
  attempt is judged and its result said the same, and none is counted - no
  attempt, Great, clear or run record; the results' `unscored` says how many
  there were. An attempt counts as the option was when it started. The
  panel always says which: "Practice: not counted", or "Scored: Great 2 / 5"
  (in place of the Ready card's "Great 2 / 5" row; "Scored: Phillip's
  options, Great 1 / 5" on the second tier). The Lab's chase count stays out
  of a Trial in Practice and out of play after a result. Both options ride
  through the import screen as `onload_slot` bits 1 and 2.
- **L. Take over your game** (branch `tm-takeover`, on practice-loop-dpad-stock).
  While D-Down plays your real game the panel adds "Any Input: Take Over"
  (and a watch no longer shows the "free play: nothing counted" row). The
  panel's watch rows are "Your Game" and "Phillip's Game" (they were
  "Watching your game" and "Watching Phillip's line", squeezed to fit).
  Let go of the controller, then move: from that frame your side is yours (Record's takeover
  path, as G's handover) and the CPU carries on with the opponent's real
  inputs, so a throw the replay already did meets their real DI. The D-Down
  press, or anything held from the watch's first frame, takes nothing over;
  so does a press with the menu up (it needs rest again after). Only Watch
  your game, not Watch Phillip. From the takeover the panel says "Free
  Play": nothing is judged, said or counted (no attempt, Great, run
  record or `unscored`), and D and H run as in an attempt - the real game's
  hits the watch played (3 frames either side) are had, the CPU's recording
  on the real game's frames until a hit of yours 4-8 frames off moves it, a
  hit the real game did not have makes it the Lab's CPU. It ends as an
  attempt with nothing to judge: at its end frame Ready again (Keep Going:
  plays on, D-Down Reset). D-Left, Restart and the other moments start the
  moment over as always. No change to the practice file. Rest and a move
  have a gap between them (`src/trial_takeover.inc`, host-tested in
  `tests/trial_takeover_test.c`), so a worn controller neither fires it nor
  is kept from arming it: at rest is both sticks inside the game's own dead
  zone (|v| <= 0.2750, 22 of 80 units: drift there still arms), both analog
  triggers under 30 and no button; a move is a stick axis at 0.4000 (32
  units) or more, an analog trigger at 56 or more (40% of a full press of
  about 140, past the game's light shield at 43), or a button (A, B, X, Y,
  Z, digital L or R). A stick at 23-31 units or a trigger at 30-55 is
  neither.
- **M. A lead-in before free play** (branch `practice-lead`, on first-press).
  A free-play row with the goal flag `PRACTICE_GOAL_LEAD` (0x10) plays its
  `lead` as a judged goal's (I): your real game, both sides, from the save
  state to the frame you take over on, the controller yours there. zekku
  sends it a second before the simulation's takeover (more when you were
  already committed then, two seconds at most), so the moment no longer
  starts mid-move or a frame before the input it needs. Nothing in it is
  judged or said (no "No result"); its hits are had, so D and H run from
  the hand-over as in a watch taken over. A white bar over the stage counts
  down to the hand-over (no text). Let go of the controller, then move, and
  it is yours from that frame, before the hand-over (L's rest and a move);
  the press that started it from Ready, held, takes nothing over and is
  yours at the hand-over. Every start again plays it again: D-Left,
  Restart, Ready after its time is up (now through `Trials_Again`, which
  puts your side on its recording from the load on). Without the flag a
  free row's lead is nothing, as before, and an older build ignores the
  flag: zekku sends the earlier save state only to a build with the mark
  `MLLEAD1` (`TRIAL_LEAD_MARK`). The rules are `src/trial_lead.inc`,
  host-tested in `tests/trial_lead_test.c`. No change to the practice
  file's layout.
- **Practice file version 7**: the request's `trial_flags` (0x37, padding
  before): `PRACTICE_TRIAL_KEEP_GOING`, `PRACTICE_TRIAL_UNSCORED` for every
  Trial it opens; the results' `unscored` (0x11E).
- **Practice file version 6** (`PracticeTrialGoal` in practice.h): a table of
  what each Trial is, by its name, at 0x84 - the moment's kind for the card,
  the goal, Greats to clear it, the CPU slot of Phillip's line, the DI, the
  real game's hit frames. A Trial it doesn't name is a version 5 Trial.
- **The checklist stays on screen** while the trial is up, in the same info
  panel the other trainers use (`HUD_DrawInfoPanel` from a GX link, like
  `laserland.c`): `Trial 3/12` with how many of the moves are in, then one row
  a move - `done`, `<- next`, or blank - as a 2D fighter's trial list. While
  the demo plays, the rows fill in as it lands them. A long trial scrolls a
  window of six rows around the next move. It used to be a single OSD message,
  which faded a few seconds in: with nothing left on screen, a one-move trial
  looked like it was passing by itself.
- **The punish, step by step** (Melee Lab's reversal Trials, practice file
  version 4). A Trial Melee Lab sends as the punish for a missed reversal
  comes with that punish in a line and with the proving run as a list of
  steps - every movement, technique and hit it did, in order, the way a
  fighting game's trial mode lists them (Under Night In-Birth's, say):
  `Shield`, `Wavedash OoS`, `Grab`; `Shield`, `Jump OoS`, `Nair`. The panel
  says the line under the Trial's row (`Punish` / `WD OoS > grab`), in Watch
  Demo and in Try It, and the steps are the checklist in place of the hits
  the demo lands. Each is ticked from the game on the frame it happens, in
  order, whatever else happens in between; the header counts them
  (`2 of 3 done`) and the last one is CLEAR. What each check is:
  | check | ticks when |
  |---|---|
  | shield | you are in a shield state (GuardOn..GuardReflect) |
  | jump | jumpsquat starts; out of shield: from a shield state |
  | wavedash | jumpsquat, then an airdodge in the 12 frames from the first frame out of it (Slippi's 15-frame window, measured from when the fastest character can act, for every character: Bowser's 8-frame jumpsquat gets the same 12), landing (LandingFallSpecial) within 10 frames of the airdodge; or the jumpsquat, or its jump, going straight into that landing within those 12 frames - the airdodge on the frame it landed, which is how every frame-1 wavedash looks; out of shield: a shield state before the jumpsquat (`src/trial_landing.inc`, host-tested in `tests/trial_landing_test.c`) |
  | waveland | an airdodge that lands within 12 frames, not a wavedash |
  | dash | a dash starts; back: the other way from the last one, within 30 frames (a dash back out of a dash is Dash again, facing the other way) |
  | run, double jump | the state starts |
  | L-cancel | an aerial's landing starts with L, R or Z pressed in the 7 frames before it (`timer_trigger_any_ignore_hitlag`, as `lcancel.c`) |
  | fastfall | the fastfall flag comes on |
  | shield drop, platform drop | Pass starts, from a shield state or not |
  | hit | a hit or grab lands (the CPU counter options' test) with the move asked for (`Trials_MoveClass`, which now also counts CatchPull, CatchDashPull and CatchWait as the grab); out of shield / out of jumpsquat when the states before the move's first were |
  | state | the action state asked for starts (a spotdodge, a roll, a ledge grab, an airdodge) |
  | watch | never: shown `(watch the demo)`, skipped - a hit from a laser or an item, which the fighter's state can't tell |
  The numbers are Melee Lab's own stats' (`execution.py`), so a step ticks
  here when the app would count it. They're read off the human's last eight
  action states, kept each frame. While the demo plays, each step's row
  says `in the demo` as the demo does it. Without a punish (any other
  Trial, a request from before version 4) the panel and the checklist are
  the demo's hits, as before. With the line the list shows five rows at a
  time, so the panel is no taller. The panel's rows are one array of
  label-and-info rows (`stc_trial_panel`) that Melee Lab's end-to-end tests
  read out of RAM.
- **Moving between trials**: one with the same fighters and stage loads in
  place (`Record_MemcardLoad`). Any other goes back through the import
  screen: the Lab puts the file number in `onload_fileno` and packs the card
  slot (bit 0), Trials mode (bits 4-5), On Success (bit 3) and an autostart
  flag (bit 6) into `onload_slot` (`TRIAL_ONLOAD_*`, `lab_common.h`), then
  exits; the import screen sees the flag and does what pressing A on that file
  does; the Lab masks the slot back out and switches Trials on again.
- **Which CPU slot a Trial plays** (practice file version 5). A Melee Lab
  recording has the real game in CPU slot 1 and Phillip's simulations of the
  moment in slots 2-6. A Trial plays slot 1, as it always did, unless the
  request gives that Trial a chance for each slot. Then Try It's attempts,
  once the demo has played (always slot 1: the human's recording is the real
  game's), set Recording > CPU Slot to Random with the slot chances set to
  the request's - an empty slot's dropped, the rest scaled to 100 - so every
  restore picks a slot again (`Record_RerollSlotRNG`). Watch Demo stays on
  slot 1. Leaving Trials, or a Trial without chances, puts the Lab's own
  even chances back. Every Try It attempt's run record says the CPU slot it
  was against (v2, 1-6).
- State lives in statics in `src/lab.c`, not `LabData` (whose layout is saved
  in savestates); the hooks are `Trials_Think` at the top of
  `Event_Think_LabState_Normal`, `Trials_OnRestore` at the end of
  `Record_Restart` and `Trials_OnMemcardLoad` in `Record_MemcardLoad`.

### Practice loop

Melee Lab can start this build straight into a trial, an event or a routine
(several of them, one after another), and read back how it went after
Dolphin closes. It all goes through one file on the memory card, `MLPRACTICE`
(Dolphin's GCI folder calls it `01-GTME-MLPRACTICE.gci`): Melee Lab writes the
request before it starts Dolphin, TM-CE writes the results into the same file
while you play. With no such file on the card nothing below happens, and the
build behaves as before. The code is `src/practice.c` (with
`src/practice_menu.inc`), built into `eventMenu.dat` (the event menu file,
loaded from boot to power off, so its state survives every scene change).

#### The file

One 8 KB block, big-endian; the structs in `src/practice.h` are the file, and
`_Static_assert`s in `practice.c` and the host test hold them to the offsets
below. Four parts:

| offset | size | | written by |
|---|---|---|---|
| 0x0000 | 0x38 | the request | Melee Lab |
| 0x0038 | 0x48 | the punish a Trial is about: its line (version 4) | Melee Lab |
| 0x0080 | 0x04 | where the CPU slot chances are (version 5) | Melee Lab |
| 0x0100 | 0x1020 | the results: a header, then 64 rows | TM-CE |
| 0x1120 | 0x20 | the run ring's header (version 3) | TM-CE; Melee Lab makes it |
| 0x1140 | 8 x 0x18 | the punish's steps (version 4) | Melee Lab |
| 0x1200 | 8 x 0x40 | a routine's steps (version 2) | Melee Lab; TM-CE fills in status and order |
| 0x1400 | 32 x 0x60 | event options (version 2) | Melee Lab; TM-CE fills in results |
| after the options in use | n x 0x28 | each Trial's CPU slot chances (version 5) | Melee Lab |

**Versions.** Version 1 is the first 0x30 bytes of the request with zeros
after them, and results with nothing at 0x118. Version 2 adds the request's
bytes from 0x30, the steps and options blocks, and the results' version and
step fields. The request's magic stays `"MLP1"`: this build reads a version 1
request exactly as before (`version` 0 there), and an older build reading a
version 2 request opens what its header names and ignores the rest - which is
why Melee Lab writes a routine's first step into the header as well. The
results' `version` says which the build that wrote them speaks. Version 3
adds the run ring; version 4 the punish at 0x38 and its steps at 0x1140,
bytes every earlier build leaves alone (they were zero padding), so a
version 3 build opens a version 4 Trial and counts it as it always did.
Version 5 adds the CPU slot chances: a table after the option records in use,
found through 0x80. An older build never reads it (its Trials play slot 1);
it only marks every option record's result as pending at boot, a byte of the
table included, where this build marks the records in use.

**The request** (0x0000):

| offset | type | |
|---|---|---|
| 0x00 | char[4] | `"MLP1"` |
| 0x04 | u32 | request id, echoed in the results |
| 0x08 | u8 | kind: 1 trial, 2 event; 0 nothing to open - the file only records runs (version 3) |
| 0x09 | u8 | trial mode: 1 Watch Demo, 2 Try It |
| 0x0A | u8 | 1: a clear moves on to the next trial of the set |
| 0x0B | u8 | your fighter (external id); 0xFF: pick it on the CSS |
| 0x0C | u8 | your costume |
| 0x0D | u8 | stage (external id); 0xFF: pick it on the stage select |
| 0x0E | u8 | frames without input before unsaved results are written (0: 30) |
| 0x0F | u8 | unused, 0 |
| 0x10 | char[32] | target: a trial's file name on the card (`TMREC_...`, the GCI header's), or an event's name in the menu (`L-Cancel Training`) |
| 0x30 | u8 | version: 0 (version 1), 2, 3 (the run ring), or 4 (the punish) |
| 0x31 | u8 | the CPU's fighter (external id); 0xFF: the event's own. Sheik is asked for as Zelda (18), as the Training CSS has her; 19 is read as 18 |
| 0x32 | u8 | the CPU's costume |
| 0x33 | u8 | frames late a timing attempt may be and still pass (Reversal, the Lab's timing overlays); a version 1 request counts with 2 |
| 0x34 | u8 | option records in use at 0x1400 (up to 32) |
| 0x35 | u8 | routine steps in use at 0x1200 (up to 8); 0: no routine |
| 0x36 | u8 | routine flags: bit 0, shuffle the steps |
| 0x37 | u8 | unused, 0 |

**The punish** (0x0038, version 4; all zeros: none):

| offset | type | |
|---|---|---|
| 0x38 | char[32] | the Trial it goes with, by its recording's name (the name its results row gets) |
| 0x58 | char[32] | the punish in a line, ASCII: `WD OoS > grab`; empty: no line |
| 0x78 | u8 | steps in use at 0x1140 (up to 8) |
| 0x79 | u8[7] | unused, 0 |

**The punish's steps** (0x1140, version 4, in block 0's gap after the ring's
header; 8 x 24 bytes):

| offset | type | |
|---|---|---|
| 0x00 | u8 | check: 0 watch, 1 hit, 2 shield, 3 jump, 4 wavedash, 5 waveland, 6 dash, 7 run, 8 L-cancel, 9 fastfall, 10 shield drop, 11 platform drop, 12 double jump, 13 state; one this build doesn't know is watched |
| 0x01 | u8 | flags: 1 out of shield, 2 out of jumpsquat, 4 a dash back |
| 0x02 | u16 | hit, state: the action state (a hit's move as `Trials_MoveClass` groups them) |
| 0x04 | char[20] | the row's label, ASCII: `Wavedash OoS`, `JC grab`, `Nair` |

A Trial's results row counts the steps: its goal is how many there are to
tick (the watched ones aren't), its best progress how many an attempt got.

**The CPU slot chances** (version 5; 0x80 all zeros: none, every Trial
plays slot 1):

| offset | type | |
|---|---|---|
| 0x80 | u8 | Trials in the table |
| 0x81 | u8 | unused, 0 |
| 0x82 | u16 | where the table is in block 0: after the option records in use (0x1400 + options x 0x60), which nothing else writes; a table that would overlap them or run past the block is not read |

and each of the table's rows (0x28 bytes):

| offset | type | |
|---|---|---|
| 0x00 | char[32] | the Trial, by its recording's name (the name its results row gets) |
| 0x20 | u8[6] | percent for CPU slots 1-6, 100 in all; an empty slot's is dropped and the rest scaled |
| 0x26 | u8[2] | unused, 0 |

**The results** (0x0100):

| offset | type | |
|---|---|---|
| 0x100 | char[4] | `"MLR1"` |
| 0x104 | u32 | the request's id |
| 0x108 | u32 | writes so far |
| 0x10C | u32 | status bits: 1 booted into the target; 2 no such target, stayed in the menus; 4 the event doesn't take that CPU (it got its own); 8 some option wasn't set (see its record); 16 the routine's last step reached its goal |
| 0x110 | u32 | rows in use |
| 0x114 | u32 | scene it last got to: major << 8, minor |
| 0x118 | u32 | version of the build that wrote it: 4 (3 before the punish, 2 before the run ring, 0 from a version 1 build) |
| 0x11C | u8 | the routine step being played, by record index; 0xFF none |
| 0x11D | u8 | steps whose goal was reached |
| 0x11E | u8[2] | unused |
| 0x120 | 64 x 0x40 | rows |

A **row** (64 bytes): 0x00 name (char[32]), then u32s: 0x20 attempts, 0x24
passes, 0x28 best progress, 0x2C goal, 0x30 best streak, 0x34 current streak,
0x38 frames played (pauses not counted), 0x3C the routine step it was played
in, as record index + 1 (0 outside a routine; a reserved 0 in version 1). A
row is one name within one step: the same event in two steps is two rows.

A **routine step** (0x1200 + 64 x i): 0x00 target (char[32]), then u8s: 0x20
kind, 0x21 trial mode, 0x22 next on a clear, 0x23 fighter, 0x24 costume, 0x25
stage, 0x26 CPU, 0x27 CPU costume - all as in the request - 0x28 goal kind,
0x29 status (TM-CE: 0 not played yet, 1 started, 2 goal reached, 3 no such
trial or event, passed over); 0x2A u16 goal; 0x2C u8 the place it was played
in, from 1 (TM-CE; with shuffle, this is the order); 0x2D..0x3F unused. Goal
kinds, counted over every row of the step (a set's trials, the Lab and its
timing rows): 0 none (the routine stays on this step), 1 passes, 2 attempts,
3 seconds played, 4 passes in a row (the best streak), 5 best progress.

An **option** (0x1400 + 96 x i): 0x00 u8 the step it belongs to, by record
index (0 without a routine); 0x01 u8 result (TM-CE: 0 not applied - its event
never loaded; 1 set; 2 no option by that name; 3 not one of its values, or out
of its range; 4 a submenu, action or label, nothing to set; 5 the event is one
of the older asm events, whose menus this can't walk); 0x02 unused; 0x04 path
(char[60]); 0x40 value (char[32]).

#### The run ring (version 3)

Version 3 records every run of a counted event - who, where, when, and the
event's own numbers - so Melee Lab can keep scores Refrag-style. The records
live in a ring in the file's blocks after the first; the counters above stay
as they were. The request's version byte is 3, the results' too. A file that
is one block long, or has no ring header, records nothing and reads as
before; a version 1 or 2 request still boots as it did.

**Always record.** A file whose request kind is 0 (nothing to open) is there
only to record: boot goes on to the main menu exactly as it does without the
file, and every run of the session - free practice, any event - goes into the
ring. Melee Lab leaves such a file on the card whenever no practice of its
own is under way. With no file on the card nothing is recorded, and the
build behaves as before.

**The ring's header** (block 0, 0x1120 - the gap between the results and the
steps; 32 bytes):

| offset | type | |
|---|---|---|
| 0x1120 | char[4] | `"MLRB"`: the file has a ring |
| 0x1124 | u32 | ring id (Melee Lab's; it keeps it from file to file) |
| 0x1128 | u32 | the sequence number the next run gets (from 1) |
| 0x112C | u32 | the slot the next run goes in, 0..capacity-1 |
| 0x1130 | u32 | capacity: 256 runs a block after the first (TM-CE sets it from the file's length, at most 63 blocks of runs, a whole number of blocks) |
| 0x1134 | u16 | boots: one more every boot with the ring; a run carries it, so runs of one sitting share it |
| 0x1136 | u16 | unused |
| 0x1138 | u32 | dropped: runs lost because the ring couldn't take them |
| 0x113C | u32 | unused |

**A run** (32 bytes, 256 to a block, slot n at block 1 + n / 256):

| offset | type | |
|---|---|---|
| 0x00 | u64 | `OSGetTime()` as it ended: 40.5 MHz ticks since 2000-01-01, Dolphin's clock (the PC's local time) |
| 0x08 | u32 | sequence number; 0 is an empty slot |
| 0x0C | u32 | frames into the match (`stc_match->time_frames`) |
| 0x10 | u8 | kind (below) |
| 0x11 | u8 | 1 pass, 0 miss (the same judgement as the counters) |
| 0x12 | u8 | your fighter, external id (`Fighter_GetExternalID`) |
| 0x13 | u8 | stage, external id |
| 0x14 | u8 | the CPU's fighter, external id; 0xFF none |
| 0x15 | u8 | flags: 1 a request-booted sitting, 2 a routine's step |
| 0x16 | u16 | the ring's boots when it was made |
| 0x18 | s32 | v0 |
| 0x1C | s16 | v1 |
| 0x1E | s16 | v2 |

**What each event records** (kind: one record is ... ; v0, v1, v2):

| kind | a record is | v0 | v1 | v2 |
|---|---|---|---|---|
| 1 L-Cancel Training | an aerial landing the counter counts | the press nearest the window (the last at or before landing, else the first after), in frames from the landing frame: the window is -6..0, below it early, above it late | the landing's action state (which aerial) | flags: 1 edge cancel, 2 no press, 4 the aerial hit something (hitlag during it), 8 fastfalled |
| 2 Ledgedash Training | a ledgedash the counter counts | GALINT: intangible frames left; negative, frames vulnerable; -99 past 24 | the airdodge's angle x 10, 0 without one | 0 when it got as far as landing; a miss before: 1 died, 2 the airdodge ran out, 3 a ledge action, 4 on the ground some other way |
| 3 Wavedash Training | a wavedash (or a failed one) | the airdodge's frame, counted from the jump | its angle x 10 | the frame a perfect one comes out on |
| 4 Edgeguard Training | a launch that resolves (D-Pad left's reset isn't one) | frames from the launch | how it ended - 1 the CPU died, 2 you died, 3 it grabbed the ledge, 4 knocked down on stage, 5 actionable on stage, 6 actionable high above - plus the angle << 8 | the knockback |
| 5 Eggs-ercise | a timed minute | eggs | your saved best before it | 0 |
| 6 Slalom | a timed minute | poles passed (Slalom has no finish line: it counts poles in a minute, no gates to miss) | your saved best before it | 0 |
| 7 Shined Blind | the ten seconds | shines | your saved best before it | 0 |
| 8 Amsah-Tech, 9 Ledgetech Training | a hit that put you in hitstun | frames from it to the tech or the miss | the state it ended in (a tech, `DownBound`, ...; -1 you died) | 0 |
| 10 Reversal Training | shieldstun ending | frames after your first actionable frame | the state you acted into; -1 hit first | the late frames allowed |
| 11 Combo Training | a combo | hits | damage it did (percent) | frames it lasted |
| 12 Act OoLag, 13 Fastfall Timing, 14 Act OoHitstun | the overlay's message about you | the frame it showed | frames late (frame - 1) | the late frames allowed |
| 15 Trial (Try It) | an attempt | checklist moves landed in order | moves on the checklist | the CPU slot it was against, 1-6 (version 5; 0 before), in the low byte; the Trial's row in the request's goal table, from 1, in the high byte (0: a Trial the request doesn't name, or a build before practice-loop-trials-v2-polish) |

An event reports its own numbers through `event_vars->Practice_Detail(v0, v1,
v2)` just before `Practice_Attempt`; without it a record's v0 and v1 are the
attempt's progress and goal.

**How it's kept.** RAM holds the head block (read from the card at boot, so
runs of an earlier sitting in it are kept) and, once that fills, the full one
until a write has put it on the card - two 8 KB buffers. A write now puts
block 0 (with the ring's header), the full block if there is one, and the
head block on the card, one after the other in the same card steps as
before. While a write is under way new runs wait in a queue of 64; after it
they go in. Starting a block clears it, so the ring holds capacity - 255 runs
for certain and capacity at best; a run that finds the full block still
unwritten (256 runs with no write between - the idle rule writes long
before) is dropped and counted. The file's length comes from its directory entry (`CARDGetStatus`):
`CARDOpen`'s `CARDFileInfo.length` said one block for a 16-block file, and
the ring stayed off until this was found live. `src/practice_ring.inc` is the ring's pure
part, which the host test runs.

**Capacity.** Melee Lab's file is 16 blocks by default (a setting, 4-64):
15 x 256 = 3,840 runs, 3,585 for certain - about an hour and a half of
L-Cancel Training's landings at a steady 40 a minute, between two reads.
Melee Lab reads the ring when Training Mode closes, at start-up and before it
writes a practice file; a longer spell of free practice with Melee Lab never
started laps the ring, and the oldest runs go (the reader sees the gap in
sequence numbers).

**Melee's own save is never asked for** by any of this: records and writes use
the practice code's own card calls and work area. What always-record changes
in a normal boot: the card is mounted and the file read at boot (that was so
in every boot of this build already), and while playing our file is written
at quiet moments, one step a frame. The crash in Melee's save (below) was
seen in sessions a request booted; whether it happens in a normal boot too is
not known - no save could be forced there without a controller - so it is on
the owner's list. If our write were under way when the Lab's own recording
import or export mounts the card, that could collide; it was so for trial
clears already.

#### Booting into it

`OnBoot` runs at the end of the boot memory card screen, which has just asked
for the main menu. `Practice_Boot` reads the file there and, when the target
exists, asks for Event Mode (major `0x2B`) instead, with the event already
picked (`TM_EventPage`, `EventBackup.event`) - Event Mode's first scene is the
event's CSS. The results header is written right away, so Melee Lab can tell
a build that reads requests from one that doesn't. A plain request is played
as a one-step routine with no goal, so both go through the same code
(`Practice_Setup`).

- A **trial** picks the Lab and hands the file number to the import screen with
  the same `onload_*` bits a trial with other fighters uses (autostart, Try It
  or Watch Demo, next on success): the import screen imports it by itself and
  the Lab turns Trials on. Every trial a request or its steps name is looked up
  on the card at boot, while it is mounted anyway.
- An **event** gets its fighter and stage the way the Lab's import does it: the
  first time the event's CSS comes up, a proc sets the fighter (and stage) in
  the CSS and the preload table and leaves the CSS as Start would. A stage
  given in the request is written into the event's `EventDesc` so the stage
  select is skipped, and put back to "ask" when the match loads. The Lab's CSS
  puts its own stage back to "ask" as it comes up, after boot set it, so the
  CSS proc sets it again: a Lab request with a stage used to stop at the stage
  select. Without a fighter in the request the CSS is left for you, with the
  fighter preselected from `EventBackup`. Menu names match with the menu's
  trailing space or newline ignored (Eggs-ercise's is `"Eggs-ercise \n"`).

#### The CPU

With a CPU in the request, the same CSS proc puts it in the CSS's second slot
and the preload table (`playerData[1]`, `queued.fighters[1]`), which is where
`EventInit` takes a Training-type event's CPU from. For an event whose list of
CPUs is open (the Lab, Combo, Reversal, Techchase...) it is also written where
the Training CSS keeps its last CPU (memcard + 0xD10 + 140, costume + 143), so
the CSS comes up with it even when you pick your own fighter. A CPU the event
doesn't take is refused with status bit 4 and the event gets its own: an event
with a CPU of its own (Amsah-Tech's Marth, SDI's Fox) takes only that one; a
Training-type event takes what its `allowed_characters.cpu` list has
(Edgeguard: Fox, Falco, Sheik, Falcon, Marth); the other event CSSs have no CPU
to set.

Which CPU a Training-type event got before this, when the request skipped its
CSS: the CSS's own - for an open list the CPU last picked on any Training-type
CSS (the backup above, which `Restore Event CPU.asm` puts back), and for a
restricted list always the first CPU in `CSSID` order, whatever was picked
before: Edgeguard Training always started on Captain Falcon.

#### Options by name

An option record sets one of the event's menu options as picking it in the
pause menu would: the value changes (`val_prev` kept), then the option's own
`OnChange` runs, so its side effects happen as they do from the menu (the
Lab's OSD toggles turn the OSDs on, Edgeguard's custom knockback turns Hit
Strength to Custom). They are applied in record order on the match's first
frame, from `EventUpdate`, which runs before the event's think - Edgeguard's
first launch, on that frame, already has them - and every time the step's
event loads: an event file is loaded fresh each match, options and all, so a
Retry gets them again. Wander off to another event from the menus and it is
left alone.

One side effect is held back: Melee's own card save. The Lab's OSD toggles
save the card from their `OnChange`, and in a session this build boots,
Melee's save crashes (below). While the options are set, the first
instruction of `Memcard_SaveIfChanged` (0x8001cc84) is a `blr`, and Melee's
"changed" flag is put back afterwards, so nothing saves them later either:
the OSDs are on for the session, and Melee's save file keeps what it had
(the request sets them every time).

- The **path** names menus down to the option, `>` or `/` between them, spaces
  around them and case ignored: `General > HMN Color Overlays > Can Fastfall`.
  A submenu can also be named by the title of the menu it opens - the Lab's
  "OSD Menu" opens "OSDs", so `OSDs > Fastfall Timing` works. The path may
  start from any menu down, and a name alone is looked for everywhere: the
  event's top menu first, then each submenu, depth first; the first match
  wins. The last part must be the option's own name.
- The **value** is what the menu shows: one of a list's names (`Play Sound`,
  `Custom`), a number in range (`104`; `104%` or `12f` as the menu prints them
  is fine), or `On` / `Off` for a toggle (`1` / `0` too).
- Actions (Exit, Save Positions...), labels and submenus have nothing to set
  and are refused, never run. Greyed-out options are set all the same: the Lab
  greys them each frame from the options they depend on, and those are
  usually in the same request.
- The older asm events (Combo Training, Reversal, Amsah-Tech, Ledgetech, Shined
  Blind and the rest with `eventFile = 0`) draw their menus in asm, which this
  can't walk: their options come back as 5.

#### Routines

Up to 8 steps, each a trial or event with its own fighter, stage, CPU,
options and goal. The first playable step boots as a single request does.
When a step's goal is reached the step is marked, "Goal reached / Next: ... /
A on the next screen" comes up, and 150 frames later (not counting pauses) the
results are written and the match is left the way the events' Exit does. That
lands on the event select screen with the next step's event picked: **one
press of A** there opens its CSS, which picks the fighter, stage and CPU and
starts it by itself. When the match ends by itself first (Eggs-ercise's
minute, Shined Blind's ten seconds) or you leave it from the pause menu while
"Goal reached" is up, the next step is set up at that scene change instead and
lands in the same place. A step whose trial or event isn't there is marked 3
and passed over. After the last step, "Routine done!" and status bit 16; you
stay where you are. Shuffle orders the steps at boot, seeded by the request id
and the clock (the game's own RNG is the same every boot).

Why the press: nothing of ours runs on the event select screen. A proc made at
the scene change never ran there, borrowing its minor's think or the frame
callback didn't either (they are read before the hook), and asking for Event
Mode from the scene change hook itself was undone as the screen came up. Boot
gets away with it because `OnBoot` runs in the memory card screen's own
decide. A hook in the ESS's per-frame asm (`Custom ESS Button Actions.asm`)
calling into C would do it; not tried.

#### Counting

Each thing practised is a row, by name. The Lab's rows are its trials when it
opened for one (`Trials_Begin` names the row after the recording, which is the
name Melee Lab gave it); any other event's row is the event, the Lab too
(`EventLoad`, or for the asm events `StartOSDs`, which every event's match
start calls). What an attempt and a pass are, event by event:

| event | attempt | pass | progress, goal |
|---|---|---|---|
| Trials, Try It | a restore after playing, or the clear | the clear (written at once, while CLEAR is up) | checklist moves landed in order, of the checklist's |
| L-Cancel Training | every aerial landing its counter counts | an l-cancel or edge cancel | |
| Ledgedash Training | every ledgedash its counter counts | GALINT left | GALINT on a pass, so best progress is the best GALINT |
| Wavedash Training | every wavedash its counter counts | a wavedash | |
| Edgeguard Training | each launch that resolves: the CPU dies, grabs the ledge, is actionable on the stage or high above it, or lies knocked down, or you die (D-Pad left's reset isn't one) | the CPU died and you didn't | |
| Eggs-ercise | a timed minute that runs out (Free Practice counts none) | as many eggs as your saved best, or more (and at least one) | eggs, of your saved best |
| Slalom | a timed minute that runs out | as many poles as your saved best, or more | poles, of your saved best |
| Shined Blind | the ten seconds running out, where the event ends it | as many shines as your saved best, or more | shines, of your saved best |
| Amsah-Tech, Ledgetech Training | a hit that puts you in hitstun | a tech (in place, roll, wall, wall jump, ceiling) before anything else | |
| Reversal Training | shieldstun ending (a hit on your shield) | your first action out of shield comes at most N frames after the first frame you could act (N: request byte 0x33) | goal is N |
| Combo Training | a combo: from a hit on the CPU until it can act again (out of hitstun, hitlag, knockdown, tech, grab and throw), or is put back to a saved position | the combo killed | hits in the combo |
| Training Lab, timing overlays | each "Act OoLag" (Act OoWait / Act OoAutocancel), "Fastfall Timing" or "Act OoHitstun" message about your fighter | the frame N it shows, less 1, is at most the late frames (byte 0x33) | goal is the late frames |
| Training Lab, the chase after a throw | a throw's release, resolved (row `Training Lab: Chase`, its own beside the Lab's) | the CPU hit (its percent up) or grabbed again before it could act, or within 3 frames of its first free one | |

- The timing overlays count off the message they put on screen, so only while
  the overlay is on, and only what it reports: the fastfall overlay shows the
  fastfalls you did, not the ones you missed. Each has a row of its own next
  to the Lab's: `Training Lab: Act OoLag`, `Training Lab: Fastfall Timing`,
  `Training Lab: Act OoHitstun`. The hook is at the top of `Message_Display`,
  which every OSD, asm or C, goes through.
- The asm events have no C of their own, so a proc made at their match start
  (`Practice_MatchStart`, from `StartOSDs`) watches the fighters' action
  states: it counts, keeps the time played and writes the results. It runs at
  priority 20, after the event's think, except Shined Blind's (16, before its
  17): its shines are the event's own test (its two shine states, first frame)
  and its end is the event's own (no seconds left, subseconds 59), which ends
  the match on that frame - the proc has to see it first. That count is
  written at once and waited for (a third of a second): a write one step a
  frame would not finish before the match is gone, and nothing writes outside
  a match. The asm events have no match timer (`game_timer` is the C events'
  `EventLoad`'s), so their options are marked 5 at match start.
- The Watch Demo loop counts nothing; the other events open and count time
  played only (Techchase, Powershield, SDI, the Lab's own play...).
- Frames played are counted by the match timer's proc, so pauses don't count.

#### Writing

When something changed and nobody has touched a controller (buttons, sticks,
triggers) for the request's idle frames (30 when 0), or the pause menu is up -
which is also what reaching for the mouse to close Dolphin looks like - plus
at every trial clear, at a routine step's goal, and every ten seconds of play
to keep the time current. A write goes one card step per frame (mount, check,
open and write, close), so the game never stands still for it. Dolphin puts a
GCI folder's changes on disk within a second and again when it stops. The asm
events' proc stops while paused, so in their pause menu a write waits for you
to unpause - the idle rule still covers them.

Things that went wrong on the way, or might, for whoever touches this next:

- Melee's own card work area pointer (`stc_memcard_work->work_area`) is NULL in
  a match of any event but the Lab (the Lab's import sets it up), and mounting
  the card with it froze the game for good. The practice code has a work area
  of its own (and its own 32-byte aligned transfer buffer).
- Nothing touches the card during a scene change: the scene reached is only
  noted then, and written with the next write. The first version wrote from
  the scene change hook and froze there too - most likely the same work area,
  but it was not tried again.
- A write only takes its steps in a match. One started just as a match ends
  (a trial's clear, the minute running out at a goal) finishes in the next
  match, or not at all; if that next scene is the Lab's import screen, it
  reads the card while ours is still mounted. Leaving for the next step
  ourselves waits for the write (two seconds at most). Eggs-ercise's and
  Slalom's minute end with a "GAME!" long enough for theirs to finish (seen);
  Shined Blind's doesn't, hence the waited-for write above.
- **Melee's own card save crashes in a session this build boots** (an invalid
  read from 0x30311801 in the OS's copy routine, PC 0x80003230). Seen from the
  Lab's OSD toggles set by a request, at the match's load, its first frame, a
  second in and later, and with a plain `Memcard_SaveIfChanged()` forced two
  seconds into a Lab session with no options at all - so it is not the
  options. The likeliest cause is that boot goes from the memory card screen
  straight to Event Mode, past the main menu. Anything that saves Melee's card
  in such a session is suspect: toggling an OSD in the Lab's pause menu, and
  a new best in Eggs-ercise or Slalom (whose score is stored in the save).
  This was already so in the first version; it needs checking with a
  controller (the owner's manual checks list).
- `TMLOG` in the default build (`build.sh` without the release flag compiles
  with `TM_DEBUG`) writes to the dev console too, and a line much longer than
  its 32 columns crashed `DevelopText_AddString`: keep them short.

#### Tests

`tests/run_host_tests.sh` builds `tests/practice_menu_test.c` with the PC's
gcc and runs it: the option lookup and value parsing from
`src/practice_menu.inc` against a menu shaped like the Lab's and Edgeguard's,
the file layout from `src/practice.h` against the offsets above, and the run
ring (`src/practice_ring.inc`) over three laps of a four-block ring: every
run of the newest capacity - 255 on the card exactly once, the slot wrapping,
and runs past two unwritten blocks dropped and counted. Melee
Lab's side (`practice.py`) has its own tests against fixture card files.

Checked live, version 3: a request-booted Eggs-ercise and Slalom each record
their minute (kind 5 and 6, frame 3600, Fox, Battlefield / Final Destination,
the request flag, the wall clock's time, sequence numbers carried on from
the file's header), and a kind-0 file boots to the event select screen as
without it, with the ring armed (its boots count 1).

Checked live (a throwaway Dolphin copy with no controller bound, the request
written by Melee Lab's `practice.py`, the results read back after it closed):
a version 1 request boots and counts as before; Edgeguard with CPU Falco,
Custom 75-120, Player Percent 104 and Side Left comes up with all of them
(seen on screen) and the two bad options come back 2 and 3; the Lab with a
Falco CPU on Final Destination and four options by path, title and name;
Amsah-Tech with a Fox CPU refused (bit 4) and its option 5; Shined Blind's
run counted at its end; a routine's seconds goal and Eggs-ercise's attempts
goal reached and marked, landing on the event select screen with the next
event picked. Not checked (they need a controller): passes by play in each
event, the timing overlays' counts, Reversal and Combo Training's counting,
a trial as a routine step.

Checked with a controller since: Melee Lab's end-to-end tests
(`tests/test_e2e_tmce.py` there) play each event on a pipe controller, timed
by the game's frames read from its RAM, and compare the card with what was
played. Passes and misses as played, exactly: L-Cancel, Wavedash (a failed
one too: an airdodge up from jumpsquat), Ledgedash (GALINT 11-12 straight off
the reset, none after waiting), Reversal (frame 1 after shieldstun and 12
late), the Lab's Fastfall Timing and Act OoLag overlays, Shined Blind's
shines, Combo Training's hits and a kill; a trial as a routine step works.
Four things they found, fixed on `practice-loop-f-e2e`:

- **Act OoLag counted every act twice.** The Act OoWait overlay puts its
  message up on two frames running for one act, and each was an attempt:
  four jumps out of Wait came back as eight. `Practice_OSDMessage` now drops
  the same kind with the same frame number within two frames.
- **A star KO in Combo Training was a miss.** The victim spends the star
  KO's first frames in DeadUpStar out of hitstun and without the dead flag,
  and the watch ended the combo there. The dead states now count as dead.
- **Edgeguard's first launch ignored the options.** The options wait until
  our own card write is done, the boot's write is usually still going on
  the match's first frame, and Edgeguard launches on that frame: a Custom
  280-300 request's first launch went out at the default strength. Edgeguard
  now does its first-frame setup on the first frame the options are in
  (`event_vars->Practice_OptionsDue`, a new entry at the end of EventVars).
- **Eggs-ercise's and Slalom's minute could be lost.** The run is counted on
  the frame the match ends (`Match_EndImmediate`), and a write goes one step
  a frame only in a match - while the ten-second write falls on that very
  frame (3600). Seen: 23 eggs, a new best, came back as 0 attempts. Both now
  write at once and wait for it, as Shined Blind does
  (`event_vars->Practice_SaveNow`, after `Practice_OptionsDue`).

Still not passed by a script: Amsah-Tech and Ledgetech's techs. Every hit
counts as an attempt, but the stick the game reads during the hitlag (down
for Amsah's ASDI, in toward the wall for Ledgetech) changes nothing - the
launch is the same to the unit with the stick held or neutral - so the tech
never happens. Whether that is these asm events or the scripted input is for
a check with a real controller.

### Opponent prep: weighted choices and the chase count

Melee Lab's opponent prep (branch `practice-loop-prep`) plays a scouted
player's habits back after a throw: their techs and getups (the Lab's own Tech
Options chances), and now what they do before they land and how they DI.

- **Counter Action (Air): Chances.** A value of its own at the end of the list,
  with an **Air Chances** menu in CPU Options: Air Wait, Air Jump Neutral, Air
  Jump Away, Air Jump Toward, Air Airdodge, Air Nair, Fair, Bair, Uair, Dair,
  Air Up B, Air Side B Toward, Air Side B Away, Air Down B and Air Neutral B
  Chance. Each is a weight (0-100, not a percent of the others, so nothing
  rebalances): once a hit, `GetCounterInfo` picks one in proportion to all of
  them (`Lab_AirChanceAction`; all 0 is None). **Wait** is no action: the CPU
  holds still in the air until it lands, over the stage, and its tech chances
  take over if it lands in tumble. Before this a CPU in the air with nothing
  to do went to the recovery logic: out of a low-percent throw Fox jumped every
  time, whatever the counter action said (the Lab's default is Jump Neutral).
- **Trajectory DI: Chances.** After Slide Off in the list (Slide Off Else now
  stops before both), with a **DI Chances** menu: DI Toward, Away, Up, Down
  and None Chance, weights the same way, picked at each hit in `CPUOnHit`: the
  stick toward or away from the opponent (the way to them is the throw's or
  hit's own `dir`), straight up or down, or none.
- **The chase count.** From a throw's release until it resolves, the Lab
  watches: the CPU hit (its percent going up, the throw's own damage and Fox's
  and Falco's lasers while you are still throwing excepted) or grabbed again
  before it could act, or within 3 frames of its first free one, is a pass;
  3 free frames with no hit is a miss; a restore or a death closes it
  uncounted. Each is an attempt on the row `Training Lab: Chase` through the
  new `Practice_Count(row, kind, passed)` (`event_vars->Practice_Count`, at the
  end of EventVars) and a run record of kind 16 (`PRACTICE_REC_CHASE`): v0 the
  frames from the release, v1 your throw's state, v2 the CPU's state when it
  resolved.

The chance menus are grayed out unless their option is Chances, and set by
name like any other option (Melee Lab sends only the weights that aren't 0).

Checked live (Melee Lab's tests/test_e2e_prep.py in melee-lab-beta, a
savestate of a real throw from a public replay, the pipe controller): Marth's
up-throw on Fox at 21% with Air Wait 100 comes down with no jump, twice; with
Air Jump Away 100 Fox jumps away, twice; DI Away 100 puts Fox further from
Marth than DI Toward 100; a forward throw with no follow-up is one miss, and
Marth's own follow-up played back from the replay (Fox's real DI set as DI
Toward 100) is one pass, 36 frames after the release.

### Edgeguard Training: Side

A `Side` option (Random / Left / Right) above Exit: Random is the event as it
was, a coin flip every reset; Left or Right always sends the CPU off that side
of the stage (left is `ledge_positions[0]`), for practising the side your
misses are on. Melee Lab sets it by name like any other option.

## Combo Training (the asm event)

Both of these live in
`ASM/training-mode/Custom Events/Custom Event Code - Rewrite.asm`.

### DK cargo throw DI

DK's cargo throws use `ThrownFF`..`ThrownFLw` (`0x10F`..`0x112`), not the normal
`ThrownF`..`ThrownLwWomen` (`0xEF`..`0xF3`). Two places hardcoded the normal
range, so cargo throw DI worked in Lab but not in Combo Training:

- `ComboTrainingCheckForThrowAngle` returned `-1` for cargo throws, so Survival DI
  and Combo DI fell back to the stored knockback angle at `0x1848`, which is never
  populated during a throw.
- The "always DI the direction of the angle" gate in ComboDI skipped them too.

Both now accept the cargo throw range as well.

Also fixes a typo just below the second gate: the `Above90` check compared `r3`,
still holding the action state, against `269` instead of `r24`, the backed up
angle. Normal throw states are 239–243 so it always took the same branch, and no
throw has an angle >= 269, making the correction a no-op for existing throws and
necessary for cargo throws, whose states are 271–274.

Sent upstream as [#350].

### Double Jump escape option

A fourth `Post Hitstun Action` that tap jumps out with no intangibility, so the
CPU stays punishable. The existing Invincible option also jumps out, but bundles
30 frames of intangibility.

Its reset timer only starts once the jump is actually out, and it hands off to
the spotdodge path once grounded, so landing doesn't cut the punish window short.

Worth knowing for anyone editing this: all three `PostHitstunAction` dispatches
fall through to their *second* handler on an unmatched value, so a new option
needs an explicit branch at each one. Miss a site and it silently behaves like
Invincible rather than erroring.

Sent upstream as [#351].

## Lab (main training mode)

### Combo Training menu

`Main Menu -> Combo Training`:

| Option | |
|---|---|
| Auto Reset | return to the saved position once the CPU recovers from a combo |
| Reset Delay | frames to wait before resetting |
| Escape Option | Custom / Airdodge / Double Jump / Attack |
| Percent Switch | swap the whole CPU and tech setup at this percent, 0 disables |
| Knockdown Move | which of your moves to read |
| Stale Level | how stale to assume that move is |
| Set Switch to Knockdown % | set the switch to where that move starts knocking down |
| Save as Low Percent | snapshot every CPU and tech option as the low set |
| Save as High Percent | snapshot every CPU and tech option as the high set |
| Randomize Position | Off / On Stage / On Platform / Anywhere |
| Randomize Facing | randomize which way you face |
| Randomize Percent | give the CPU a random percent in the range below |
| Percent Low / High | bounds of that range |
| Goal | Off / Hit Count / Kill |
| Goal Hit Count | hits needed to clear a setup |
| Goal Streak | times in a row a setup must be cleared |
| Show Success Rate | print how often the goal is being cleared |
| Show Move Data | print each move's real hitbox values |
| Survival DI Moves | submenu, per-move survival DI checklist |
| DK Options | submenu, Giant Punch charge randomization |

**Auto Reset** starts counting as soon as the CPU can act again, so Reset Delay
means frames after the CPU is free to act. Being hit again cancels a pending
reset. Entering recovery counts as combo over, and a 120 frame settle limit
backstops anything that will not resolve.

**Escape Option** writes into the real CPU counter options, so everything stays
editable in `CPU Options` afterwards. `Attack` picks a move that suits the CPU's
character, using the per-character table from the Combo Training asm event —
Lab's counter action otherwise applies one global move to everyone:

| | grounded | aerial |
|---|---|---|
| Fox / Falco | Down B | Nair |
| DK / Bowser / Samus / G&W | Up B | Up B |
| Jigglypuff | Down B (rest) | Dair |
| Zelda | Down Smash | Bair |
| Marth | Jab | Fair |
| Falcon / Pikachu / Ganon | Jab | Uair |
| Ness / Mewtwo | Down Tilt | Nair |
| Kirby | Jab | Bair |
| Ice Climbers | Jab | Dair |

**Randomized setups.** Every piece is independent, so any combination works.
Position picks a spot by raycasting for ground, so it works on any stage; the
zone filter asks the collision data whether the line it landed on is a platform,
using the `is_drop` flag Melee sets on exactly the surfaces you can drop
through. The CPU is always placed just in front of you, the same as pressing
DPad down.

Facing and percent are separate toggles; turning around brings the CPU round to
the front with you rather than leaving it behind.

The zone filter started out as a height test against the main floor, which was
wrong twice over: a single ray at x=0 found Battlefield's *top platform* and
called it the floor, so everything passed as `On Stage`; and even with the floor
located correctly, height still misreads Fountain of Dreams, whose platforms
descend to within a few units of the stage. The collision flag has neither
problem.

**Goals.** A setup can require a number of hits or a kill, and `Goal Streak` sets
how many times in a row it must be cleared. Until then the same setup repeats,
so a missed attempt means another go at it rather than a new one. With no goal
set every attempt counts as cleared. Once a setup is cleared the new one is saved
over the reset state, so plain resets return to it.

**DK Options** randomize Giant Punch charge on each new setup:

| Option | |
|---|---|
| Randomize Punch Charge | give DK a random charge on every randomized reset |
| Charge Mode | Range / None or Full |
| Lowest Charge | bottom of the range, 0-10 windups |
| Highest Charge | top of the range |
| Show Charge | print the result on screen |

`Range` picks anywhere between the two limits. `None or Full` only ever gives 0
or a full punch — the two cases that change what DK actually threatens, with
nothing in between. `Show Charge` prints full, none, or `n/10`. The three rows
below `Randomize Punch Charge` grey out when it is off, and `Lowest`/`Highest`
grey out again in `None or Full` since the range is unused there.

**Survival DI Moves** is a checklist, one row per move. Whatever you are
currently attacking with is looked up in it, and only the ticked moves make the
CPU DI for survival — everything else keeps whatever `Trajectory DI` is set to.
That way the CPU DIs your kill move the way a real opponent would while still
taking your combo starters normally, so a string ends in a realistic kill
attempt rather than the CPU DIing everything or nothing.

Survival DI here is the same perpendicular-toward-centre DI as the
`Toward Center` trajectory option. A ticked move also wins over `Slide Off`.

`Preset` fills the checklist in:

| preset | ticks |
|---|---|
| None | nothing |
| DK Kill Moves | Forward Air, Up B, Neutral B |
| All | every move |

Editing any move by hand drops `Preset` back to `Custom`. Moves are matched by
the attacker's action state through the same lookup the `Knockdown Move` list
uses, so specials resolve to neutral/side/up/down B from the stick direction
held when B was pressed.

Survival DI is the highest priority DI decision. It is resolved first, and
nothing after it reads the DI setting again, so a ticked move beats `Slide Off`
and the percent profiles. The check runs in `CPUOnHit`, on the frame of the hit,
so the attacker is still in the attacking state. Throws are not on the list and
are left alone. `Show When Used` prints which move triggered it, to confirm it
is firing.

**Show Move Data** prints a move's real hitbox values the first time you throw
it out:

```
Forward Air  d16.0 a361 g100 b20 w0
```

damage, angle, knockback growth, base knockback, set knockback. These come off
the live hitbox rather than a frame data site, so they are what this build
actually uses. Turning the option on forgets every move already seen, so
everything reprints rather than staying silent. Angle 361 is Melee's Sakurai
angle sentinel.

It reuses the recorder behind `Knockdown Move`, which walks the player's active
hitboxes every frame and maps them to a move through the action state. Only the
first active hitbox of a move is recorded, so multi-hit moves report their first
hit.

**Show Success Rate** prints how often you are clearing the `Goal`, as
`Success: cleared/attempts (pct)`. This is the overall record, separate from
`Goal Streak` — the streak is about repeating one setup until it is clean,
this is every attempt you have made. Only attempts where you actually landed a
hit count, so idling does not dilute it, and the tally only clears when you
leave training mode.

**Set Switch to Knockdown %** solves melee's knockback formula for the move
picked in `Knockdown Move`, against the CPU's actual weight, and reports the
percent where knockback first reaches 80 — the point the victim is taken off its
feet. Computed from the real hitbox and the real matchup, so it works for any
move on any character rather than needing a table.

Melee only exposes a move's damage, knockback growth and base knockback while
its hitbox is live, so there is nothing to read from cold. Every move is instead
recorded the first time its hitboxes come out, whether or not it connects — so
throwing the move once in the air is enough, and normal practice fills the list
in on its own. Picking a move that has not been used yet says so.

Specials are character specific action states and cannot be identified by state
id, so they are matched by the direction held when B was pressed.

`Stale Level` is how many recent uses of the move to assume when working the
percent out. 0 is fresh; each step takes another slice off the damage using
melee's staling weights, so level 3 is the damage after three uses in a row.

Staling follows the 9 place queue: places 1 through 9 reduce damage by 0.09x
down to 0.01x, repeat appearances have their multipliers summed before being
applied, and the result is `base - (base * sum)`. Damage is kept fractional
throughout, since a 14 damage move at level 1 deals 12.74 and rounding it to 12
moves the answer.
That is usually the number you want, since a move that knocks down at 14% fresh
does not knock down there once it has been used a few times in a combo.

Set knockback moves report that they never knock down, since they ignore percent
by definition.

**Percent profiles** snapshot the `LabOptions_CPU` and `LabOptions_Tech` value
sets. Configure a low percent setup, save it, configure a kill percent one, save
that, set the switch percent.

The active set is only stamped over the options when the CPU crosses the switch
percent, not on every hit, so anything changed in the menu in between stays put.
Re-saving a profile takes effect at the next crossing.

The percent row and the move-CPU row are left out of both the snapshot and the
restore: the first is rewritten every frame from the CPU's actual damage and the
second is a menu action rather than a setting, so carrying either between
profiles only fights whatever else owns them.

### New Trajectory DI options

`Slight Random`, `Slight Towards` and `Down and Away`, from the Combo Training
asm event.

`Toward Center` takes whichever of the two perpendiculars to the knockback
carries the CPU back toward the middle of the stage rather than out toward a
blast zone. This is the "DI to center stage when you cannot slide off" answer,
and the same one for surviving a kill move.

`Slide Off` performs slideoff DI. ASDI down does the drop, so it forces the
C-stick down for that hit regardless of the ASDI option. The trajectory DI takes
whichever perpendicular to the knockback carries the CPU toward the edge — the
"DI away" that supplies the horizontal momentum to slide off with. It has to be a
real DI angle rather than a raw sideways stick, since DI shifts the knockback
trajectory rather than moving the CPU directly.

Sliding off edge cancels the knockdown and leaves the CPU actionable, which is
what makes it a reversal out of platform tech chases.

It only fires straight out of a tech roll or a getup roll from a missed tech,
which is when it comes up in play; only when the CPU is actually near the edge,
since rolling inward does not set it up; and only when the hit does not send the
CPU into tumble, because then there is no knockdown to edge cancel and it is
simply launched away. Works off the stage edge as well as platforms.
`Slide Off Else` names the DI to use the rest of the time.

The ground under the CPU is found by raycast rather than from its own ground
index, which is cleared as soon as knockback lifts it — that is, on exactly the
hits this cares about.

### New Smash DI direction: Toward Ground

Aims the CPU at ground it could actually reach: SDIs straight down if there is something directly below, or
diagonally toward the shorter drop if the ground is off to one side.

Range is `6 units x N`, where `N` is the lower of Smash DI Amount and the move's
hitlag. SDI only happens during hitlag, so the move caps how many inputs are
actually available however many the option asks for — a 4 frame hitlag move
cannot be SDIed 7 times.

Options that depend on another option — the two `Else` rows, the reset delay,
the percent range, the goal settings, the DK charge limits — are greyed out when
that option is not selected, so it is clear which ones are actually in play. This
updates live, from `Event_Update` rather than `Event_Think`, because the latter
does not run while the game is paused with the menu open.

`Toward Ground Else` sets the direction to use when nothing is in range,
offering every direction except Toward Ground itself. It resolves before the
main switch, so the fallback runs through the same code as picking that
direction outright.

## Banner

`opening.bnr` carries the name, maker and description shown alongside the game.
Those now read zekku.gg (the short name), TM Community Edition v1.4 - zekku.gg
Edition (the long one), and UnclePunch and Aitch.

The credits inside the banner picture are pixels in a 96x32 texture rather than
text: they are upstream's two lines, "UnclePunch and Aitch". `banner.png` is the
texture decoded.

## Building

```
DEVKITPPC="C:/devkitPro/devkitPPC" ./build.sh path/to/vanilla-melee.iso
```

`DEVKITPPC` is where devkitPro put devkitPPC (`C:/devkitPro` is its installer's
default on Windows); Git Bash does not set it the way devkitPro's own shell
does.

On this branch `build.sh` also takes Git Bash's `MINGW64` and Cygwin's `CYGWIN`
from `uname` as Windows, not only `MSYS`, and so picks the bundled Windows
binaries. On `personal` it still needs `MSYSTEM=MSYS` in front, or it runs the
Linux ones.

[#350]: https://github.com/AlexanderHarrison/TrainingMode-CommunityEdition/pull/350
[#351]: https://github.com/AlexanderHarrison/TrainingMode-CommunityEdition/pull/351
