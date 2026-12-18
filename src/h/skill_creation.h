#ifndef REBORN_SKILL_CREATION_H
#define REBORN_SKILL_CREATION_H
#include <cctype>
#include <cstddef>
#include <climits>
#include <string_view>
#include "checked_numeric.h"

namespace skill_creation
{
// Names are both tilde strings and single-quoted assignment keys.
inline bool valid_name(std::string_view text)
{
  if(text.empty() || text.front() == ' ' || text.back() == ' ') return false;
  for(unsigned char c : text)
    if(c < 32 || c == 127 || c == '~' || c == '\'') return false;
  return true;
}

// Two existing quoted Psionic assignments include a final space. Preserve the
// stored key, but never let an administrator create another padded spelling.
inline bool historical_key(std::string_view key)
{
  return key == "kinetic barrier " || key == "whip of murazor ";
}

template<class Entry>
bool available(Entry *const *table, int count, const char *name, const Entry *self = nullptr, bool stored_catalog = false)
{
  if(!name || (!valid_name(name) && !(stored_catalog && historical_key(name)))) return false;
  for(int i = 0; i < count; ++i)
  {
    if(table[i] == self || !table[i] || !table[i]->name) continue;
    const char *a = name, *b = table[i]->name;
    while(*a && *b && std::tolower(static_cast<unsigned char>(*a)) == std::tolower(static_cast<unsigned char>(*b)))
    { ++a; ++b; }
    while(*a == ' ') ++a;
    while(*b == ' ') ++b;
    if(!*a && !*b) return false;
  }
  return true;
}

template<class Entry, std::size_t Size>
bool append(Entry *(&table)[Size], int &count, Entry *entry, bool herb)
{
  static_assert(Size <= INT_MAX);
  if(!entry || !entry->name || !*entry->name || count < 0 || count >= static_cast<int>(Size) || table[count])
    return false;
  // Match load_herb_table's default slot; ordinary slots remain unassigned.
  if(!available<Entry>(table, count, entry->name, nullptr, !herb)) return false;
  if(herb && !entry->slot && !checked_numeric::assign(entry->slot, count)) return false;
  table[count++] = entry;
  return true;
}
}
#endif
