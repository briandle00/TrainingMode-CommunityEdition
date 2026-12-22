# To be inserted at 8006ad10

.include "Common.s"

# Fighter_Spaghetti_8006AD10, each fighter's input point, r3 = the fighter's
# gobj. A Trial that came with the game's random seeds puts the seed the
# replay recorded here back (lab.c Lab_SeedHook, RNGControl.seed_hook).

  load r12, EventVars_Ptr
  lwz r12, 0x0(r12)
  lwz r12, EventVars_RNGControl(r12)
  lwz r12, 0x8(r12)
  cmpwi r12, 0
  beq Exit

  backupall
  mtctr r12
  bctrl
  restoreall

Exit:
  # original line
  mflr r0