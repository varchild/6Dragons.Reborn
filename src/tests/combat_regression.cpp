// Keep the engine's legacy macros out of the portable regression translation unit.
#include <cassert>
#include <climits>
#include "../h/checked_numeric.h"
#include "../h/skill_creation.h"
#include "../h/progression_snapshot.h"
#include "../h/mud.h"

void combat_regression()
{
  {
    SKILLTYPE ordinary{}, plant{}, second{}, invalid{};
    char shared[] = "sample";
    ordinary.name = plant.name = shared;
    char alternate[] = "second plant";
    second.name = alternate;
    SKILLTYPE *catalog[1]{}, *herbs[2]{};
    int skills = 0, plants = 0;
    assert(!skill_creation::append(herbs, plants, &invalid, true) && plants == 0);
    assert(skill_creation::append(catalog, skills, &ordinary, false) && skills == 1 && plants == 0);
    assert(!skill_creation::append(catalog, skills, &plant, false) && skills == 1);
    assert(skill_creation::append(herbs, plants, &plant, true) && herbs[0] == &plant);
    assert(!skill_creation::available(herbs, plants, "SAMPLE"));
    assert(skill_creation::available(herbs, plants, "sample", &plant));
    assert(!skill_creation::append(herbs, plants, &ordinary, true) && plants == 1);
    assert(skill_creation::append(herbs, plants, &second, true) && second.slot == 1);
    assert(!skill_creation::append(herbs, plants, &ordinary, true) && plants == 2);
    assert(catalog[0] == &ordinary && ordinary.slot == 0 && skills == 1);
    int selector = 7;
    assert(!checked_numeric::parse("2147483648", selector) && selector == 7);
    assert(!checked_numeric::parse("2x", selector) && selector == 7);
  }
  CHAR_DATA actor{};
  PC_DATA player{};
  actor.pcdata = &player;
  LoginOwnership ownership{};
  assert(!complete_login_ownership(ownership));
  ownership.name[0] = 'A';
  ownership.state = LOGIN_OWNERSHIP_COMPLETE;
  ownership.name_seen = 1;
  assert(!complete_login_ownership(ownership));
  ownership.link_seen = 1;
  assert(complete_login_ownership(ownership));
  ownership.link = ACCOUNT_KEY_MASK + 1;
  assert(!complete_login_ownership(ownership));
  using namespace progression_snapshot;
  assert(rollback(PLAYER_SAVE_FAILED) && rollback(PLAYER_SAVE_SKIPPED) && rollback(PLAYER_SAVE_EXISTS));
  assert(!rollback(PLAYER_SAVE_UNCERTAIN) && !rollback(PLAYER_SAVE_OK));
  OBJ_DATA item{};
  item.serial = 9;
  item.count = 1;
  item.glory = 50;
  actor.first_carrying = &item;
  actor.quest_curr = 75;
  assert(charged_item(actor, &item, 9, 1, 75, 50) == &item);
  assert(!charged_item(actor, &item, 8, 1, 75, 50));
  assert(!charged_item(actor, &item, 9, 2, 75, 50));
  assert(!charged_item(actor, &item, 9, 1, 76, 50));
  actor.first_carrying = nullptr;
  assert(!charged_item(actor, &item, 9, 1, 75, 50));
  short boundary = 0;
  assert(checked_numeric::assign(boundary, SHRT_MAX));
  assert(!checked_numeric::assign(boundary, SHRT_MAX + 1) && boundary == SHRT_MAX);
  assert(!checked_numeric::assign(boundary, SHRT_MIN - 1) && boundary == SHRT_MAX);
  actor.quest_curr = 125;
  actor.perm_str = 12;
  const auto original = values(glory_fields(actor));
  actor.quest_curr -= 125;
  ++actor.perm_str;
  if(rollback(PLAYER_SAVE_FAILED)) glory_fields(actor) = original;
  assert(actor.quest_curr == 125 && actor.perm_str == 12);
  player.learned[1] = 95;
  player.dlearned[1] = 71;
  actor.level = 50;
  const CompanionBanks<PC_DATA> banks(player);
  const auto status = values(companion_fields(actor));
  player.colearned[1] = 95;
  player.learned[1] = 3;
  player.cove_version = 1;
  actor.level = 8;
  companion_fields(actor) = status;
  banks.restore(player);
  assert(actor.level == 50 && player.cove_version == 0 && player.colearned[1] == 0);
  assert(player.learned[1] == 95 && player.dlearned[1] == 71);
  static_assert(checked_numeric::bounded_int(std::int64_t(INT_MAX) + 1) == INT_MAX);
  static_assert(checked_numeric::bounded_int(std::int64_t(INT_MIN) - 1) == INT_MIN);
  int keeper = 0;
  short type = 0, price = 1;
  assert(!checked_numeric::fields("55303 26 32768", keeper, type, price));
  assert(keeper == 0 && type == 0 && price == 1);
  assert(checked_numeric::fields("55303 26 205", keeper, type, price));
  assert(keeper == 55303 && type == 26 && price == 205);
  assert(ris_damage(&actor, 40000, RIS_FIRE) == 40000);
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
  assert(ris_damage(&actor, 40000, RIS_FIRE) == 35200);
  actor.immune = RIS_FIRE;
  assert(ris_damage(&actor, 100, RIS_FIRE) == -1);
}
