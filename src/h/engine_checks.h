#ifndef REBORN_ENGINE_CHECKS_H
#define REBORN_ENGINE_CHECKS_H

#include <sstream>

namespace engine_checks
{
inline bool progression(const char *line, int &value)
{
  std::istringstream input(line);
  int parsed;
  char extra;
  if(!(input >> parsed) || input >> extra || parsed < 0 || parsed > 100) return false;
  value = parsed;
  return true;
}

constexpr int merge_initial(int prior, int requested, int cap)
{
  const int candidate = requested < cap ? requested : cap;
  return prior > candidate ? prior : candidate;
}

constexpr bool combined_ability(int automatic, bool ability)
{
  return ability && (automatic == -1 || automatic == 2);
}

template<class Bits>
bool named_denial(bool ready, bool registered, bool allow, const Bits &members, int id)
{
  return !ready || !registered || id < 0 || static_cast<unsigned>(id) >= members.size() || members.test(id) != allow;
}
constexpr bool common(int index, int count, bool tongue, bool exact, bool accessible)
{
  return index > 0 && index < count && tongue && exact && accessible;
}

constexpr bool awaiting_name(bool player, bool connected, bool online, bool pending)
{
  return player && connected && online && pending;
}
}
#endif
