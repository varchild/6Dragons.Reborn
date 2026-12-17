#ifndef REBORN_SKILL_CREATION_H
#define REBORN_SKILL_CREATION_H
#include <cstddef>
#include <climits>
#include "checked_numeric.h"

namespace skill_creation
{
template<class Entry, std::size_t Size>
bool append(Entry *(&table)[Size], int &count, Entry *entry, bool herb)
{
  static_assert(Size <= INT_MAX);
  if(!entry || !entry->name || !*entry->name || count < 0 || count >= static_cast<int>(Size) || table[count])
    return false;
  // Match load_herb_table's default slot; ordinary slots remain unassigned.
  if(!checked_numeric::assign(entry->slot, herb ? count : 0)) return false;
  table[count++] = entry;
  return true;
}
}
#endif
