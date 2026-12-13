#ifndef REBORN_WAIT_STATE_H
#define REBORN_WAIT_STATE_H
#include <climits>
#include <cstdint>

namespace delay
{
// The caller supplies int pulse counts. Sum before narrowing, including loaded nuisance values.
constexpr short calculate(short current, int pulses, bool npc, bool immortal, int flags, int power)
{
  std::int64_t requested = pulses;
  if(!npc && flags > 4)
    requested += static_cast<std::int64_t>(flags) - 4 + power;
  else if(!npc && immortal)
    requested = 0;
  if(requested < current) requested = current;
  if(requested <= 0) return 0;
  if(requested > SHRT_MAX) return SHRT_MAX;
  return static_cast<short>(requested);
}
}
#endif
