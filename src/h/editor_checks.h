#ifndef REBORN_EDITOR_CHECKS_H
#define REBORN_EDITOR_CHECKS_H
#include <string_view>
#include "checked_numeric.h"
namespace editor_checks
{
constexpr bool overlaps(int lo, int hi, int first, int last)
{
  return first <= last && lo <= last && first <= hi;
}
inline bool range(std::string_view a, std::string_view b, int minimum, int maximum, int &lo, int &hi)
{
  int low, high;
  if(!checked_numeric::parse(a, low) || !checked_numeric::parse(b, high)
      || low < minimum || high > maximum || low > high) return false;
  lo = low;
  hi = high;
  return true;
}
// Unlike get_dir(), never turn an unknown selector into north or 10 into east.
inline int direction(std::string_view key)
{
  int number;
  if(checked_numeric::parse(key, number)) return number >= 0 && number < 12 ? number : -1;
  constexpr std::string_view names[] = {"north", "east", "south", "west", "up", "down",
                                        "northeast", "northwest", "southeast", "southwest", "somewhere", "explore"};
  constexpr std::string_view aliases[] = {"n", "e", "s", "w", "u", "d", "ne", "nw", "se", "sw", "?", "ex"};
  for(int i = 0; i < 12; ++i)
    if(key == names[i] || key == aliases[i]) return i;
  return -1;
}
inline bool command_key(std::string_view name)
{
  if(name.empty()) return false;
  for(unsigned char c : name) if(c <= 32 || c >= 127 || c == '~') return false;
  return true;
}
}
#endif
