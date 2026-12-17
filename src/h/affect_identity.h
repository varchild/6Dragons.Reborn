#ifndef REBORN_AFFECT_IDENTITY_H
#define REBORN_AFFECT_IDENTITY_H
#include <climits>
#include <charconv>
#include <string_view>
#include <system_error>

namespace affect_identity
{
inline bool numeric_type(std::string_view token, short &type)
{
  if(token.empty()) return false;
  auto end = token.data() + token.size();
  int value;
  auto result = std::from_chars(token.data(), end, value);
  if(result.ec != std::errc{} || result.ptr != end || value < SHRT_MIN || value > SHRT_MAX) return false;
  type = static_cast<short>(value);
  return true;
}

// Unlike player affects, the public slot namespace includes reserved at index zero.
// Pass the loaded prefix at boot, or the whole table and the edited entry in sset.
template<class Entry>
const Entry *slot_conflict(Entry *const *table, int count, int slot, const Entry *self = nullptr)
{
  if(slot <= 0) return nullptr;
  for(int i = 0; i < count; ++i)
    if(table[i] && table[i] != self && table[i]->slot == slot)
      return table[i];
  return nullptr;
}

template<class Entry>
int unique_index(Entry *const *table, int count, int slot)
{
  if(!table || slot <= 0 || slot > SHRT_MAX) return -1;
  int match = -1;
  for(int i = 0; i < count; ++i)
    if(table[i] && table[i]->slot == slot)
    {
      if(!i || match != -1 || !table[i]->name || !*table[i]->name) return -1;
      match = i;
    }
  return match;
}

template<class Entry>
int unique_slot(Entry *const *table, int count, int index)
{
  if(!table || index <= 0 || index >= count || !table[index]) return -1;
  const int slot = table[index]->slot;
  return unique_index(table, count, slot) == index ? slot : -1;
}
}
#endif
