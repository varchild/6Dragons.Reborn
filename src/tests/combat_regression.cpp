// Keep the engine's legacy macros out of the portable regression translation unit.
#include <cassert>
#include "../h/mud.h"

void combat_regression()
{
  CHAR_DATA actor{};
  assert(ris_damage(&actor, 100, RIS_FIRE) == 100);
  xSET_BIT(actor.affected_by, AFF_UNSEARING_SKIN);
  assert(ris_damage(&actor, 100, RIS_COLD) == 100);
  assert(ris_damage(&actor, 100, RIS_FIRE) == 80);
  assert(ris_damage(&actor, 4, RIS_FIRE) == 4);
  actor.resistant = RIS_FIRE;
  assert(ris_damage(&actor, 100, RIS_FIRE) == 72);
  actor.susceptible = RIS_FIRE;
  assert(ris_damage(&actor, 100, RIS_FIRE) == 80);
  actor.resistant = 0;
  assert(ris_damage(&actor, 100, RIS_FIRE) == 88);
  actor.immune = RIS_FIRE;
  assert(ris_damage(&actor, 100, RIS_FIRE) == -1);
}
