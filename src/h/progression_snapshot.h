#ifndef REBORN_PROGRESSION_SNAPSHOT_H
#define REBORN_PROGRESSION_SNAPSHOT_H
#include <tuple>
#include <cstring>
#include "save_publication.h"

namespace progression_snapshot
{
constexpr bool rollback(PlayerSaveResult result)
{
  return result == PLAYER_SAVE_FAILED || result == PLAYER_SAVE_SKIPPED || result == PLAYER_SAVE_EXISTS;
}

// A save can run equipment callbacks. Only undo a charge on the same live,
// still-carried stack, with neither side of the transaction changed again.
template<class Character, class Item>
Item *charged_item(Character &c, Item *original, int serial, int count, int balance, int spent)
{
  if(c.quest_curr != balance) return nullptr;
  for(auto *live = c.first_carrying; live; live = live->next_content)
    if(live == original && live->serial == serial && live->count == count && live->glory == spent)
      return live;
  return nullptr;
}

template<class Character>
auto glory_fields(Character &c)
{
  auto &p = *c.pcdata;
  return std::tie(c.quest_curr, c.practice, c.hit, c.max_hit, c.mana, c.max_mana, c.move, c.max_move,
                  p.preglory_hit, p.preglory_mana, p.preglory_move,
                  c.perm_str, c.perm_lck, c.perm_int, c.perm_wis, c.perm_con, c.perm_dex, c.perm_cha);
}

template<class Character>
auto companion_fields(Character &c)
{
  auto &p = *c.pcdata;
  return std::tie(c.level, c.trust, c.position, c.hit, c.max_hit, c.mana, c.max_mana,
                  c.move, c.max_move, c.blood, c.max_blood, p.cove_version, p.colevel, p.cotrust,
                  p.comax_hit, p.comax_mana, p.comax_move, p.co_blood_present, p.comax_blood);
}

template<class... Fields>
auto values(std::tuple<Fields &...> fields)
{
  return std::apply([](const auto &...field) { return std::make_tuple(field...); }, fields);
}

// Copy only numeric banks owned by Companion, never pointers, equipment or dlearned.
template<class PC>
struct CompanionBanks
{
  decltype(PC::learned) active;
  decltype(PC::colearned) backup;
  decltype(PC::condition) conditions;
  explicit CompanionBanks(const PC &p)
  {
    std::memcpy(active, p.learned, sizeof(active));
    std::memcpy(backup, p.colearned, sizeof(backup));
    std::memcpy(conditions, p.condition, sizeof(conditions));
  }
  void restore(PC &p) const
  {
    std::memcpy(p.learned, active, sizeof(active));
    std::memcpy(p.colearned, backup, sizeof(backup));
    std::memcpy(p.condition, conditions, sizeof(conditions));
  }
};
}
#endif
