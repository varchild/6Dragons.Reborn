//

#include <bitset>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include "h/checked_numeric.h"
#include "h/definition_publication.h"
#include "h/engine_checks.h"
#include "h/mud.h"
#include "h/files.h"
#include "h/languages.h"
#include "h/key.h"
#ifndef WIN32
#include <unistd.h>
#endif

int                     get_risflag(char *flag);

struct class_type      *class_table[MAX_CLASS];

bool valid_class_id(int id)
{
  return id >= 0 && id < MAX_CLASS && class_table[id]
      && VLD_STR(class_table[id]->who_name) && str_cmp(class_table[id]->who_name, "unused");
}

bool valid_race_id(int id)
{
  return id >= 0 && id < MAX_RACE && race_table[id]
      && VLD_STR(race_table[id]->race_name) && str_cmp(race_table[id]->race_name, "unused");
}

/* Kept outside calloc-allocated class_type: these members have constructors. */
struct NamedRestriction
{
  int list_mode = 0; // 0 legacy, 1 allow, 2 exclude
  std::string pending_names;
  std::bitset<MAX_BITS> members;
};
static NamedRestriction named_rules[MAX_CLASS][2]; // races, class combinations
static bool named_rules_ready;

static const char *restriction_identity(int family, int id)
{
  if(family == 0) return valid_race_id(id) ? race_table[id]->race_name : NULL;
  return valid_class_id(id) ? class_table[id]->who_name : NULL;
}

bool registry_name_available(bool race, int id, const char *name)
{
  if(!VLD_STR(name) || !str_cmp(name, "unused") || strpbrk(name, "~/\\\r\n") || (race && strlen(name) >= 16)) return false;
  const int family = race ? 0 : 1;
  if(id < 0 || id >= (race ? MAX_RACE : MAX_CLASS)) return false;
  for(int cl = 0; cl < MAX_CLASS; ++cl)
    if(named_rules[cl][family].list_mode && (!named_rules_ready || named_rules[cl][family].members.test(id))) return false;
  for(int i = 0; i < (race ? MAX_RACE : MAX_CLASS); ++i)
  {
    const char *existing = restriction_identity(family, i);
    if(existing && !str_cmp(name, existing)) return false;
  }
  return true;
}

bool resolve_named_restrictions()
{
  named_rules_ready = false;
  std::bitset<MAX_BITS> staged[MAX_CLASS][2];
  for(int cl = 0; cl < MAX_CLASS; ++cl)
    for(int family = 0; family < 2; ++family)
    {
      NamedRestriction &rule = named_rules[cl][family];
      if(!rule.list_mode) continue;
      if(!valid_class_id(cl)) return false;
      std::istringstream input(rule.pending_names);
      std::string token;
      while(input >> std::ws && !input.eof())
      {
        if(!(input >> std::quoted(token))) return false;
        int found = -1;
        for(int id = 0; id < (family ? MAX_CLASS : MAX_RACE); ++id)
        {
          const char *name = restriction_identity(family, id);
          if(name && !str_cmp(token.c_str(), name))
          {
            if(found != -1) return false;
            found = id;
          }
        }
        if(found < 0 || staged[cl][family].test(found))
        {
          bug("Unknown or duplicate restriction name '%s' for class %d", token.c_str(), cl);
          return false;
        }
        staged[cl][family].set(found);
      }
    }
  for(int cl = 0; cl < MAX_CLASS; ++cl)
    for(int family = 0; family < 2; ++family)
      named_rules[cl][family].members = staged[cl][family];
  named_rules_ready = true;
  return true;
}

static std::string named_rule_line(int cl, int family)
{
  const NamedRestriction &rule = named_rules[cl][family];
  std::ostringstream text;
  text << (rule.list_mode == 1 ? "Allowed" : "Excluded") << (family ? "Classes" : "Races");
  for(int id = 0; id < (family ? MAX_CLASS : MAX_RACE); ++id)
    if(rule.members.test(id))
    {
      const char *name = restriction_identity(family, id);
      if(!name) return {};
      text << ' ' << std::quoted(name);
    }
  return text.str();
}

bool class_restricts_race(int class_id, int race_id)
{
  if(!valid_class_id(class_id) || race_id < 0 || race_id >= MAX_RACE)
    return TRUE;
  const NamedRestriction &rule = named_rules[class_id][0];
  if(rule.list_mode) return engine_checks::named_denial(named_rules_ready, valid_race_id(race_id), rule.list_mode == 1, rule.members, race_id);
  if(race_id < 64 && IS_SET(class_table[class_id]->race_restriction, BIT64(race_id)))
    return TRUE;
  return xIS_SET(class_table[class_id]->race_restrictions, race_id);
}

bool class_restricts_combo(int class_id, int other_class_id)
{
  if(!valid_class_id(class_id) || other_class_id < 0 || other_class_id >= MAX_CLASS)
    return TRUE;
  const NamedRestriction &rule = named_rules[class_id][1];
  if(rule.list_mode) return engine_checks::named_denial(named_rules_ready, valid_class_id(other_class_id), rule.list_mode == 1, rule.members, other_class_id);
  if(other_class_id < 64 && IS_SET(class_table[class_id]->combo_restriction, BIT64(other_class_id)))
    return TRUE;
  return xIS_SET(class_table[class_id]->combo_restrictions, other_class_id);
}

bool named_race_denied(int cl, int race)
{
  return valid_class_id(cl) && named_rules[cl][0].list_mode && class_restricts_race(cl, race);
}

bool named_combo_denied(int first, int second)
{
  if(!valid_class_id(first) || !valid_class_id(second) || first == second) return false;
  return (named_rules[first][1].list_mode && class_restricts_combo(first, second))
      || (named_rules[second][1].list_mode && class_restricts_combo(second, first));
}

const char             *const npc_class[MAX_NPC_CLASS] = {
  "shaman", "druid", "mage", "bat", "warrior", "crusader",
  "thief", "dragon lord", "black", "gold", "silver", "red", "blue", "hellspawn",
  "angel", "vampire", "monk", "bard", "shadowknight", "psionic", "hero",
  "twoheaded", "balrog", "sorcerer", "rogue", "wolf", "owl", "fish", "bear",
  "gryphon", "treant", "beastmaster"
};

void free_all_classes(void)
{
  int                     hash;

  for(hash = 0; hash < MAX_CLASS; hash++)
  {
    if(!class_table[hash])
      continue;
    if(class_table[hash]->who_name)
      STRFREE(class_table[hash]->who_name);
    if(class_table[hash]->filename)
      STRFREE(class_table[hash]->filename);
    DISPOSE(class_table[hash]);
  }
  return;
}

/* Create a new class online. -Shaddai */
bool create_new_class(int Class, char *argument)
{
  int                     i;

  if(!registry_name_available(false, Class, argument) || !class_table[Class] || valid_class_id(Class))
    return FALSE;

  if(class_table[Class]->who_name)
    STRFREE(class_table[Class]->who_name);
  if(class_table[Class]->filename)
    STRFREE(class_table[Class]->filename);
  if(argument[0] != '\0')
    argument[0] = UPPER(argument[0]);
  class_table[Class]->who_name = STRALLOC(argument);
  class_table[Class]->filename = STRALLOC(argument);
  xCLEAR_BITS(class_table[Class]->affected);
  class_table[Class]->attr_prime = 0;
  class_table[Class]->attr_second = 0;
  class_table[Class]->attr_deficient = 0;
  class_table[Class]->race_restriction = 0;
  class_table[Class]->combo_restriction = 0;
  xCLEAR_BITS(class_table[Class]->race_restrictions);
  xCLEAR_BITS(class_table[Class]->combo_restrictions);
  class_table[Class]->resist = 0;
  class_table[Class]->suscept = 0;
  class_table[Class]->skill_adept = 0;
  class_table[Class]->thac0_00 = 0;
  class_table[Class]->thac0_32 = 0;
  class_table[Class]->hp_min = 0;
  class_table[Class]->hp_max = 0;
  class_table[Class]->mana_min = 0;
  class_table[Class]->mana_max = 0;
  class_table[Class]->move_min = 0;
  class_table[Class]->move_max = 0;
  class_table[Class]->starting = FALSE; /* Default to not a starting class */
  class_table[Class]->exp_base = 0;
  class_table[Class]->craft_base = 0;
  return TRUE;
}

static bool write_class_list(void)
{
  char                    classlist[256];
  FILE                   *fpList;
  int                     i;

  snprintf(classlist, 256, "%s%s", CLASSDIR, CLASS_LIST);

  definition_publication::Output output(classlist);
  if((fpList = output.get()) == NULL)
  {
    bug("Can't open %s %s Class list for writing.", __FUNCTION__, CLASS_LIST);
    perror(CLASS_LIST);
    return false;
  }
  for(i = 0; i < MAX_PC_CLASS; i++)
  {
    if(!class_table[i] || !VLD_STR(class_table[i]->filename))
      continue;
//    fprintf(fpList, "%s%s.class\n", CLASSDIR, class_table[i]->filename);  Volk - bugging the file LOLOL
    fprintf(fpList, "%s.class\n", class_table[i]->filename);
  }
  fprintf(fpList, "$\n");
  return output.finish();
}

/* Edit class information -Thoric */
void do_setclass(CHAR_DATA *ch, char *argument)
{
  char                    arg1[MIL];
  char                    arg2[MIL];
  struct class_type      *Class;
  int                     cl, value, i;

  set_char_color(AT_PLAIN, ch);
  smash_tilde(argument);
  argument = one_argument(argument, arg1);
  argument = one_argument(argument, arg2);
  if(!VLD_STR(arg1))
  {
    send_to_char("Syntax: setclass <class> <field> <value>\r\n", ch);
    send_to_char("Syntax: setclass <class> create\r\n", ch);
    send_to_char("\r\nField being one of:\r\n", ch);
    send_to_char("  name filename prime thac0 thac32 nocombo\r\n", ch);
    send_to_char("  hpmin hpmax manamin manamax expbase\r\n", ch);
    send_to_char("  second, deficient affected resist suscept\r\n", ch);
    send_to_char("  race starting reclass1 reclass2 reclass3\r\n", ch);
    return;
  }
  if(is_number(arg1))
  {
    if(!checked_numeric::parse(arg1, cl) || cl >= MAX_PC_CLASS || !valid_class_id(cl))
    {
      send_to_char("Invalid class ID.\r\n", ch);
      return;
    }
    Class = class_table[cl];
  }
  else
  {
    Class = NULL;
    for(cl = 0; cl < MAX_PC_CLASS; cl++)
    {
      if(!valid_class_id(cl))
        continue;
      if(!str_cmp(class_table[cl]->who_name, arg1))
      {
        Class = class_table[cl];
        break;
      }
    }
  }
  if(!valid_class_id(cl)) Class = NULL;
  if(!str_cmp(arg2, "create") && Class)
  {
    send_to_char("That class already exists!\r\n", ch);
    return;
  }
  if(!Class && str_cmp(arg2, "create"))
  {
    send_to_char("No such class.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "save"))
  {
    DESCRIPTOR_DATA        *d;

    if(!write_class_file(cl))
    {
      send_to_char("Class publication unconfirmed; inspect logs.\r\n", ch);
      return;
    }
    send_to_char("&CUpdating class for all players now.\r\n", ch);
    for(d = first_descriptor; d; d = d->next)
    {
      if(d->character)
        update_aris(d->character);
    }
    return;
  }
  if(!str_cmp(arg2, "create"))
  {
    if(MAX_PC_CLASS >= MAX_CLASS)
    {
      send_to_char("You need to up MAX_CLASS in mud and make clean.\r\n", ch);
      return;
    }
    if(strpbrk(arg1, " \t") || !create_new_class(MAX_PC_CLASS, arg1))
    {
      send_to_char("Couldn't create a new class.\r\n", ch);
      return;
    }
    if(!write_class_file(MAX_PC_CLASS))
    {
      send_to_char("Class registration stopped; inspect files before retrying.\r\n", ch);
      return;
    }
    MAX_PC_CLASS++;
    send_to_char(write_class_list() ? "Done.\r\n" : "Class exists but list unconfirmed; reconcile offline.\r\n", ch);
    return;
  }

  if(!argument)
  {
    send_to_char("You must specify an argument.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "name"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Can't set a class name to nothing.\r\n", ch);
      return;
    }
    if(!registry_name_available(false, cl, argument))
    {
      send_to_char("Invalid, duplicate or referenced identity. Update definitions offline.\r\n", ch);
      return;
    }
    if(VLD_STR(Class->who_name))
      STRFREE(Class->who_name);
    Class->who_name = STRALLOC((argument));
    send_to_char("Class name is set.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "filename"))
  {
    send_to_char("Change the class filename and registration together offline.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "starting"))
  {
    if(Class->progression_grant)
    {
      send_to_char("Remove the progression grant first.\r\n", ch);
      return;
    }
    Class->starting = !Class->starting;

    ch_printf(ch, "That class is now a %s class.\r\n", Class->starting ? "starting" : "non-starting");
    return;
  }

  // Start of the nocombo aurgument! -Taon

  if(!str_cmp(arg2, "nocombo"))
  {
    if(named_rules[cl][1].list_mode)
    {
      send_to_char("Edit the named class list in the definition instead.\r\n", ch);
      return;
    }
    for(i = 0; i < MAX_PC_CLASS; i++)
    {
      if(class_table[i] && VLD_STR(class_table[i]->who_name))
      {
        if(!str_cmp(argument, class_table[i]->who_name))
        {
          xTOGGLE_BIT(Class->combo_restrictions, i);
          if(i < 64) TOGGLE_BIT(Class->combo_restriction, BIT64(i));
          send_to_char("Done!\r\n", ch);
          send_to_char("Note this still isnt complete, as far as the nanny function is concerned!\r\n", ch);
          return;
        }
      }
    }
    return;
  }
  if(!str_cmp(arg2, "race"))
  {
    if(named_rules[cl][0].list_mode)
    {
      send_to_char("Edit the named race list in the definition instead.\r\n", ch);
      return;
    }
    for(i = 0; i < MAX_RACE; i++)
    {
      if(valid_race_id(i) && !str_cmp(argument, race_table[i]->race_name))
      {
        xTOGGLE_BIT(Class->race_restrictions, i);
        if(i < 64) TOGGLE_BIT(Class->race_restriction, BIT64(i));
        send_to_char("Done.\r\n", ch);
        return;
      }
    }
    send_to_char("No such race.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "reclass1"))
  {
    Class->reclass1 = 0;
    for(i = 0; i < MAX_PC_CLASS; i++)
    {
      if(class_table[i] && VLD_STR(class_table[i]->who_name))
      {
        if(!str_cmp(argument, class_table[i]->who_name))
        {
          Class->reclass1 = i;
          send_to_char("Done.\r\n", ch);
          return;
        }
      }
    }
    send_to_char("No such class. Reclass1 cleared.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "reclass2"))
  {
    Class->reclass2 = 0;
    for(i = 0; i < MAX_PC_CLASS; i++)
    {
      if(class_table[i] && VLD_STR(class_table[i]->who_name))
      {
        if(!str_cmp(argument, class_table[i]->who_name))
        {
          Class->reclass2 = i;
          send_to_char("Done.\r\n", ch);
          return;
        }
      }
    }
    send_to_char("No such class. Reclass2 cleared.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "reclass3"))
  {
    Class->reclass3 = 0;
    for(i = 0; i < MAX_PC_CLASS; i++)
    {
      if(class_table[i] && VLD_STR(class_table[i]->who_name))
      {
        if(!str_cmp(argument, class_table[i]->who_name))
        {
          Class->reclass3 = i;
          send_to_char("Done.\r\n", ch);
          return;
        }
      }
    }
    send_to_char("No such class. Reclass3 cleared.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "second"))
  {
    int                     x = get_atype(argument);

    if(x < APPLY_STR || (x > APPLY_CON && x != APPLY_LCK && x != APPLY_CHA))
      send_to_char("Invalid second attribute!\r\n", ch);
    else
    {
      Class->attr_second = x;
      send_to_char("Done.\r\n", ch);
    }
    return;
  }

  if(!str_cmp(arg2, "affected"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setclass <class> affected <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg2);
      value = get_aflag(arg2);
      if(value < 0 || value >= MAX_BITS)
        ch_printf(ch, "Unknown flag: %s\r\n", arg2);
      else
        xTOGGLE_BIT(Class->affected, value);
    }
    send_to_char("Done.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "resist"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setclass <class> resist <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg2);
      value = get_risflag(arg2);
      if(value < 0 || value > 31)
        ch_printf(ch, "Unknown flag: %s\r\n", arg2);
      else
        TOGGLE_BIT(Class->resist, 1U << value);
    }
    send_to_char("Done.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "suscept"))
  {
    if(!VLD_STR(argument))
    {
      send_to_char("Usage: setclass <class> suscept <flag> [flag]...\r\n", ch);
      return;
    }
    while(VLD_STR(argument))
    {
      argument = one_argument(argument, arg2);
      value = get_risflag(arg2);
      if(value < 0 || value > 31)
        ch_printf(ch, "Unknown flag: %s\r\n", arg2);
      else
        TOGGLE_BIT(Class->suscept, 1U << value);
    }
    send_to_char("Done.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "deficient"))
  {
    int                     x = get_atype(argument);

    if(x < APPLY_STR || (x > APPLY_CON && x != APPLY_LCK && x != APPLY_CHA))
      send_to_char("Invalid deficient attribute!\r\n", ch);
    else
    {
      Class->attr_deficient = x;
      send_to_char("Done.\r\n", ch);
    }
    return;
  }
  if(!str_cmp(arg2, "prime"))
  {
    int                     x = get_atype(argument);

    if(x < APPLY_STR || (x > APPLY_CON && x != APPLY_LCK && x != APPLY_CHA))
      send_to_char("Invalid prime attribute!\r\n", ch);
    else
    {
      Class->attr_prime = x;
      send_to_char("Done.\r\n", ch);
    }
    return;
  }
  auto set_stat = [&](short &field) {
    if(checked_numeric::parse(argument, field)) return true;
    send_to_char("Invalid or out-of-range class value.\r\n", ch);
    return false;
  };
  if(!str_cmp(arg2, "thac0"))
  {
    if(!set_stat(Class->thac0_00)) return;
    send_to_char("Done.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "thac32"))
  {
    if(!set_stat(Class->thac0_32)) return;
    send_to_char("Done.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "hpmin"))
  {
    if(!set_stat(Class->hp_min)) return;
    send_to_char("Hp min set.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "hpmax"))
  {
    if(!set_stat(Class->hp_max)) return;
    send_to_char("Hp max set.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "manamin"))
  {
    if(!set_stat(Class->mana_min)) return;
    send_to_char("Mana min set.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "manamax"))
  {
    if(!set_stat(Class->mana_max)) return;
    send_to_char("Mana max set.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "movemin"))
  {
    if(!set_stat(Class->move_min)) return;
    send_to_char("Move min set.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "movemax"))
  {
    if(!set_stat(Class->move_max)) return;
    send_to_char("Move max set.\r\n", ch);
    return;
  }

  if(!str_cmp(arg2, "expbase"))
  {
    if(!set_stat(Class->exp_base)) return;
    send_to_char("Done.\r\n", ch);
    return;
  }
  if(!str_cmp(arg2, "craftbase"))
  {
    if(!set_stat(Class->craft_base)) return;
    send_to_char("Craft base is now set.\r\n", ch);
    return;
  }

  do_setclass(ch, (char *)"");
  return;
}

/* Display class information -Thoric */
void do_showclass(CHAR_DATA *ch, char *argument)
{
  char                    arg1[MIL], arg2[MIL];
  struct class_type      *Class;
  int                     cl, low, hi, ct, i;

  set_pager_color(AT_PLAIN, ch);
  argument = one_argument(argument, arg1);
  argument = one_argument(argument, arg2);
  if(!VLD_STR(arg1))
  {
    do_classes(ch, (char *)"");
    send_to_char("Syntax: showclass <class> [level range]\r\n", ch);
    return;
  }
  if(checked_numeric::parse(arg1, cl) && cl < MAX_PC_CLASS && valid_class_id(cl))
    Class = class_table[cl];
  else
  {
    Class = NULL;
    for(cl = 0; cl < MAX_PC_CLASS; cl++)
      if(valid_class_id(cl) && !str_cmp(class_table[cl]->who_name, arg1))
      {
        Class = class_table[cl];
        break;
      }
  }
  if(!Class || !valid_class_id(cl))
  {
    send_to_char("No such class.\r\n", ch);
    return;
  }
  pager_printf(ch, "&wCLASS: &W%s\r\n&w", VLD_STR(Class->who_name) ? Class->who_name : "(Not set)");
  pager_printf(ch, "&wFilename: &W%s\r\n&w", VLD_STR(Class->filename) ? Class->filename : "(Not set)");
  pager_printf(ch, "&wPrime Attribute:     &W%-14s\r\n", a_types[Class->attr_prime]);
  pager_printf(ch, "&wSecond Attribute:    &W%-14s\r\n", a_types[Class->attr_second]);
  pager_printf(ch, "&wDeficient Attribute: &W%-14s\r\n", a_types[Class->attr_deficient]);
  ct = 0;
  send_to_pager("&wDisallowed Races:&W\r\n", ch);
  for(i = 0; i < MAX_RACE; i++)
  {
    if(valid_race_id(i) && class_restricts_race(cl, i))
    {
      ct++;
      pager_printf(ch, "%10s ", race_table[i]->race_name);
      if(ct % 6 == 0)
        send_to_pager("\r\n", ch);
    }
  }
  if((ct % 6 != 0) || (ct == 0))
    send_to_pager("\r\n", ch);
  ct = 0;
  send_to_pager("&wAllowed Races:&W\r\n", ch);
  for(i = 0; i < MAX_RACE; i++)
  {
    if(valid_race_id(i) && !class_restricts_race(cl, i))
    {
      ct++;
      pager_printf(ch, "%10s ", race_table[i]->race_name);
      if(ct % 6 == 0)
        send_to_pager("\r\n", ch);
    }
  }

  send_to_char("\r\n", ch);
  pager_printf(ch, "&wMax Skill Adept: &W%-3d             &wThac0 : &W%-5d     &wThac32: &W%d\r\n", Class->skill_adept, Class->thac0_00, Class->thac0_32);
  pager_printf(ch,
               "&wHp Min/Hp Max  : &W%-2d/%-2d     &wMana Min/Max: &W%-2d/%-2d &wMove Min/Max:  &W%-2d/%-2d &wExpBase: &W%d\r\n",
               Class->hp_min, Class->hp_max, Class->mana_min, Class->mana_max, Class->move_min, Class->move_max, Class->exp_base);
  pager_printf(ch, "&W%s &wClass\r\n", Class->starting ? "Starting" : "Non-Starting");
  pager_printf(ch, "&wAffected by:  &W%s\r\n", !xIS_EMPTY(Class->affected) ? ext_flag_string(&Class->affected, a_flags) : "Nothing");
  pager_printf(ch, "&wResistant to: &W%s\r\n", flag_string(Class->resist, ris_flags));
  pager_printf(ch, "&wSusceptible to: &W%s\r\n", flag_string(Class->suscept, ris_flags));
  pager_printf(ch, "&wCrafting Base: &W%d\r\n", Class->craft_base);

  /*
   * These are no longer in use. -Taon if(Class->reclass1 > 0) pager_printf(ch, "%s ",
   * class_table[class->reclass1]->who_name); if(Class->reclass2 > 0) pager_printf(ch,
   * "%s ", class_table[class->reclass2]->who_name); if(Class->reclass3 > 0)
   * pager_printf(ch, "%s ", class_table[class->reclass3]->who_name);
   * send_to_pager("\r\n", ch); 
   */

  if(arg2[0] != '\0')
  {
    int                     x, y, cnt;

    if(!checked_numeric::parse(arg2, low) || low < 0 || low > MAX_LEVEL
       || (*argument && !checked_numeric::parse(argument, hi)))
    {
      send_to_char("Invalid level range.\r\n", ch);
      return;
    }
    hi = *argument ? URANGE(low, hi, MAX_LEVEL) : low;
    for(x = low; x <= hi; x++)
    {
      cnt = 0;
      for(y = gsn_first_spell; y < gsn_top_sn; y++)
      {
        const SkillAssignment assignment = skill_assignment(skill_table[y], ASSIGN_CLASS, cl);
        if(assignment.level == x)
        {
          pager_printf(ch, "  &[skill]%-7s %-19s%3d     ", skill_tname[skill_table[y]->type], skill_table[y]->name, assignment.adept);
          if(++cnt % 2 == 0)
            send_to_pager("\r\n", ch);
        }
      }
      if(cnt % 2 != 0)
        send_to_pager("\r\n", ch);
      send_to_pager("\r\n", ch);
    }
  }

  return;
}

void do_classes(CHAR_DATA *ch, char *argument)
{
  int                     iClass = 0;
  int                     counter = 0;

  if(!IS_IMMORTAL(ch))
    counter = 1;
  send_to_pager("\r\n", ch);
  for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
  {
    if(!valid_class_id(iClass))
    {
      if(IS_IMMORTAL(ch))
        counter++;
      continue;
    }
    pager_printf(ch, "&c[&C%2d&c]&W %-15s", counter, class_table[iClass]->who_name);
    if(IS_IMMORTAL(ch))
      pager_printf(ch,
                   " &cStarting:&W%3s &cExpbase:&W %-5d &cHP: &W%3d-%-3d &cMana: &W%3d-%-3d &cMV: &W%3d-%-3d",
                   class_table[iClass]->starting ? "Yes" : "No",
                   class_table[iClass]->exp_base, class_table[iClass]->hp_min,
                   class_table[iClass]->hp_max, class_table[iClass]->mana_min, class_table[iClass]->mana_max, class_table[iClass]->move_min, class_table[iClass]->move_max);
    pager_printf(ch, "&D\r\n");
    counter++;
  }
  return;
}

static bool load_class_file(const char *fname)
{
  char                    buf[MSL];
  const char             *word;
  bool                    fMatch;
  struct class_type      *Class;
  int                     cl = -1, tlev = 0;
  FILE                   *fp;

  snprintf(buf, MSL, "%s%s", CLASSDIR, fname);
  if((fp = FileOpen(buf, "r")) == NULL)
  {
    perror(buf);
    return FALSE;
  }
  CREATE(Class, struct class_type, 1);
  /*
   * Setup defaults for additions to class structure
   */
  Class->starting = FALSE;
  Class->attr_second = 0;
  Class->attr_deficient = 0;
  xCLEAR_BITS(Class->affected);
  Class->resist = 0;
  Class->suscept = 0;
  std::vector<SkillAssignment> pending(static_cast<unsigned>(top_sn));
  bool invalid = false;
  auto read_stat = [&]() {
    short value = 0;
    if(!checked_numeric::read(fp, value)) invalid = true;
    return value;
  };
  NamedRestriction staged_rules[2];
  bool progression_seen = false;
  bool legacy_seen[2] = {};

  for(;;)
  {
    word = fread_word(fp);
    if(!*word || feof(fp) || ferror(fp))
    {
      invalid = true;
      word = "End";
    }
    fMatch = FALSE;
    if(!str_cmp(word, "ProgressionGrant"))
    {
      char line[MSL] = {};
      if(!read_definition_line(fp, line, sizeof(line)) || progression_seen) invalid = true;
      progression_seen = true;
      if(!engine_checks::progression(line, Class->progression_grant)) invalid = true;
      continue;
    }
    const bool named_races = !str_cmp(word, "AllowedRaces") || !str_cmp(word, "ExcludedRaces");
    if(named_races || !str_cmp(word, "AllowedClasses") || !str_cmp(word, "ExcludedClasses"))
    {
      char names[MSL] = {};
      NamedRestriction &rule = staged_rules[named_races ? 0 : 1];
      if(!read_definition_line(fp, names, sizeof(names)) || rule.list_mode) invalid = true;
      rule.list_mode = UPPER(word[0]) == 'A' ? 1 : 2;
      rule.pending_names = names;
      continue;
    }
    if(!str_cmp(word, "Races") || !str_cmp(word, "RaceRestrictions")) legacy_seen[0] = true;
    if(!str_cmp(word, "Nocombo") || !str_cmp(word, "ComboRestrictions")) legacy_seen[1] = true;
    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;
      case 'A':
        KEY("Affected", Class->affected, fread_bitvector(fp));
        KEY("AttrPrime", Class->attr_prime, read_stat());
        KEY("AttrSecond", Class->attr_second, read_stat());
        KEY("AttrDeficient", Class->attr_deficient, read_stat());
        break;
      case 'C':
        if(!str_cmp(word, "ComboRestrictions"))
        {
          Class->combo_restrictions = fread_bitvector(fp);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Class"))
        {
          int owner;
          if(!read_assignment_owner(fp, ASSIGN_CLASS, owner) || (cl >= 0 && owner != cl))
            invalid = true;
          else
            cl = owner;
          fMatch = TRUE;
          break;
        }
        KEY("Craftbase", Class->craft_base, read_stat());
        break;
      case 'E':
        if(!str_cmp(word, "End"))
          {
            FileClose(fp);
            if(Class->starting && Class->progression_grant) invalid = true;
            if((legacy_seen[0] && staged_rules[0].list_mode) || (legacy_seen[1] && staged_rules[1].list_mode)) invalid = true;
            if(invalid || cl < 0 || cl >= MAX_CLASS || !VLD_STR(Class->who_name) || !str_cmp(Class->who_name, "unused"))
            {
              bug("Load_class_file: Class (%s) bad/not found (%d)", Class->who_name ? Class->who_name : "name not found", cl);
              if(VLD_STR(Class->who_name))
                STRFREE(Class->who_name);
              if(VLD_STR(Class->filename))
                STRFREE(Class->filename);
              DISPOSE(Class);
              return FALSE;
            }
            if(!Class->filename)
              Class->filename = STRALLOC(Class->who_name);
            for(int existing = 0; existing < MAX_CLASS; ++existing)
              if(class_table[existing] && VLD_STR(class_table[existing]->who_name)
                 && !str_cmp(class_table[existing]->who_name, Class->who_name))
              {
                bug("Load_class_file: duplicate class name %s", Class->who_name);
                if(VLD_STR(Class->who_name)) STRFREE(Class->who_name);
                if(VLD_STR(Class->filename)) STRFREE(Class->filename);
                DISPOSE(Class);
                return FALSE;
              }
            if(class_table[cl] != NULL)
            {
              bug("Load_class_file: duplicate class ID %d for %s; rejecting %s", cl,
                  VLD_STR(class_table[cl]->who_name) ? class_table[cl]->who_name : "unknown", fname);
              if(VLD_STR(Class->who_name))
                STRFREE(Class->who_name);
              if(VLD_STR(Class->filename))
                STRFREE(Class->filename);
              DISPOSE(Class);
              return FALSE;
            }
            for(int sn = 0; sn < top_sn; ++sn)
              if(pending[sn].present && !set_skill_assignment(skill_table[sn], ASSIGN_CLASS, cl,
                                                             pending[sn].level, pending[sn].adept, &pending[sn].grant))
              {
                bug("Load_class_file: failed to publish skill assignments for %s", fname);
                for(int rollback = 0; rollback < sn; ++rollback)
                  if(pending[rollback].present)
                    remove_skill_assignment(skill_table[rollback], ASSIGN_CLASS, cl);
                if(VLD_STR(Class->who_name)) STRFREE(Class->who_name);
                if(VLD_STR(Class->filename)) STRFREE(Class->filename);
                DISPOSE(Class);
                return FALSE;
              }
            for(int id = 0; id < 64; ++id)
            {
              if(IS_SET(Class->race_restriction, BIT64(id))) xSET_BIT(Class->race_restrictions, id);
              if(IS_SET(Class->combo_restriction, BIT64(id))) xSET_BIT(Class->combo_restrictions, id);
            }
            named_rules[cl][0] = staged_rules[0];
            named_rules[cl][1] = staged_rules[1];
            class_table[cl] = Class;
            MAX_PC_CLASS = UMAX(MAX_PC_CLASS, cl + 1);
            return TRUE;
          }
        KEY("ExpBase", Class->exp_base, read_stat());
        break;
      case 'F':
        KEY("Filename", Class->filename, fread_string(fp));
      case 'H':
        KEY("HpMax", Class->hp_max, read_stat());
        KEY("HpMin", Class->hp_min, read_stat());
        break;
      case 'M':
        KEY("ManaMax", Class->mana_max, read_stat());
        KEY("ManaMin", Class->mana_min, read_stat());
        KEY("MoveMax", Class->move_max, read_stat());
        KEY("MoveMin", Class->move_min, read_stat());

        break;
      case 'N':
        KEY("Nocombo", Class->combo_restriction, fread_uint64(fp));
        KEY("Name", Class->who_name, fread_string(fp));
        break;
      case 'R':
        if(!str_cmp(word, "RaceRestrictions"))
        {
          Class->race_restrictions = fread_bitvector(fp);
          fMatch = TRUE;
          break;
        }
        KEY("Races", Class->race_restriction, fread_uint64(fp));
        if(!str_cmp(word, "Reclass"))
        {
          Class->reclass1 = fread_number(fp);
          Class->reclass2 = fread_number(fp);
          Class->reclass3 = fread_number(fp);
          fMatch = TRUE;
          break;
        }
        KEY("Resist", Class->resist, fread_number(fp));
        break;
      case 'S':
        if(!str_cmp(word, "Starting"))
        {
          if(!checked_numeric::read(fp, Class->starting, 0, 1)) invalid = true;
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Skill"))
        {
          char name[MIL];
          SkillAssignment assignment;
          if(!read_definition_assignment(fp, name, sizeof(name), assignment) || cl < 0)
            invalid = true;
          else
          {
            int sn = skill_lookup(name);
            if(!IS_VALID_SN(sn))
            {
              bug("load_class_file: Skill %s unknown", name);
              invalid = true;
            }
            else if(pending[sn].present && (has_explicit_skill_grant(pending[sn].grant) || has_explicit_skill_grant(assignment.grant)))
              invalid = true;
            else
              pending[sn] = assignment;
          }
          fMatch = TRUE;
          break;
        }
        KEY("Skilladept", Class->skill_adept, read_stat());
        KEY("Suscept", Class->suscept, fread_number(fp));
        break;
      case 'T':
        KEY("Thac0", Class->thac0_00, read_stat());
        KEY("Thac32", Class->thac0_32, read_stat());
        break;
    }
    if(!fMatch)
    {
      bug("load_class_file: no match: %s", word);
      fread_to_eol(fp);
    }
  }
  return FALSE;
}

/* Load in all the class files. */
void load_classes()
{
  FILE                   *fpList;
  const char             *filename;
  char                    classlist[256];
  int                     i;

  // Boot only: a live reload must stage registry and assignment replacements together.
  static bool started = false;
  if(started)
  {
    bug("%s: live class registry reload is unsupported", __FUNCTION__);
    return;
  }
  started = true;
  MAX_PC_CLASS = 0;
  named_rules_ready = false;
  for(auto &pair : named_rules)
    for(auto &rule : pair) rule = NamedRestriction{};

  /*
   * Pre-init the class_table with blank classes
   */
  for(i = 0; i < MAX_CLASS; ++i)
    class_table[i] = NULL;

  snprintf(classlist, 256, "%s%s", CLASSDIR, CLASS_LIST);
  if((fpList = FileOpen(classlist, "r")) == NULL)
  {
    bug("%s: Can't open %s for reading", __FUNCTION__, CLASS_LIST);
    perror(classlist);
    exit(1);
  }

  for(;;)
  {
    filename = feof(fpList) ? "$" : fread_word(fpList);
    if(filename[0] == '$')
      break;

    if(!load_class_file(filename))
    {
      bug("%s Cannot load class file: %s", __FUNCTION__, filename);
    }
    else
      ; /* load_class_file tracks highest loaded stable identifier plus one. */
  }
  FileClose(fpList);
  for(i = 0; i < MAX_CLASS; ++i)
  {
    if(class_table[i] == NULL)
    {
      CREATE(class_table[i], struct class_type, 1);

      create_new_class(i, (char *)"");
    }
  }
  return;
}

bool write_class_file(int cl)
{
  FILE                   *fpout;
  char                    filename[MIL];
  struct class_type      *Class;
  int                     x;

  if(cl < 0 || cl >= MAX_CLASS || !class_table[cl] || !VLD_STR(class_table[cl]->filename))
  {
    bug("%s: refusing to write invalid or blank class slot %d", __FUNCTION__, cl);
    return false;
  }
  Class = class_table[cl];
  if(!valid_class_id(cl) || !named_rules_ready || !resolve_named_restrictions())
  {
    bug("Cannot write class %d: unresolved registry references", cl);
    return false;
  }
  std::string lines[2];
  for(int family = 0; family < 2; ++family)
    if(named_rules[cl][family].list_mode)
    {
      lines[family] = named_rule_line(cl, family);
      if(lines[family].empty() || lines[family].size() >= MSL - 1)
      {
        bug("Cannot serialize restrictions for class %d", cl);
        return false;
      }
    }
  const int length = snprintf(filename, MIL, "%s%s.class", CLASSDIR, Class->filename);
  if(length < 0 || length >= MIL || strpbrk(Class->filename, "/\\\r\n~")) return false;
  definition_publication::Output output(filename);
  if((fpout = output.get()) == NULL)
  {
    bug("Cannot open: %s for writing", filename);
    return false;
  }
  if(VLD_STR(Class->who_name))
    fprintf(fpout, "Name           %s~\n", Class->who_name);
  if(VLD_STR(Class->filename))
    fprintf(fpout, "Filename       %s~\n", Class->filename);
  fprintf(fpout, "Class          %d\n", cl);
  fprintf(fpout, "Starting       %d\n", Class->starting);
  if(Class->progression_grant) fprintf(fpout, "ProgressionGrant %d\n", Class->progression_grant);
  fprintf(fpout, "AttrPrime      %d\n", Class->attr_prime);
  fprintf(fpout, "AttrSecond     %d\n", Class->attr_second);
  fprintf(fpout, "AttrDeficient  %d\n", Class->attr_deficient);
  if(named_rules[cl][0].list_mode) fprintf(fpout, "%s\n", lines[0].c_str());
  else
  {
    fprintf(fpout, "Races          %" PRIu64 "\n", Class->race_restriction);
    fprintf(fpout, "RaceRestrictions %s\n", print_bitvector(&Class->race_restrictions));
  }
  if(named_rules[cl][1].list_mode) fprintf(fpout, "%s\n", lines[1].c_str());
  else
  {
    fprintf(fpout, "Nocombo        %" PRIu64 "\n", Class->combo_restriction);
    fprintf(fpout, "ComboRestrictions %s\n", print_bitvector(&Class->combo_restrictions));
  }
  fprintf(fpout, "Reclass        %d %d %d\n", Class->reclass1, Class->reclass2, Class->reclass3);
  fprintf(fpout, "Skilladept     %d\n", Class->skill_adept);
  fprintf(fpout, "Thac0          %d\n", Class->thac0_00);
  fprintf(fpout, "Thac32         %d\n", Class->thac0_32);
  fprintf(fpout, "Hpmin          %d\n", Class->hp_min);
  fprintf(fpout, "Hpmax          %d\n", Class->hp_max);
  fprintf(fpout, "ManaMin        %d\n", Class->mana_min);
  fprintf(fpout, "ManaMax        %d\n", Class->mana_max);
  fprintf(fpout, "MoveMin        %d\n", Class->move_min);
  fprintf(fpout, "MoveMax        %d\n", Class->move_max);

  fprintf(fpout, "Expbase        %d\n", Class->exp_base);
  fprintf(fpout, "Craftbase        %d\n", Class->craft_base);
  if(!xIS_EMPTY(Class->affected))
    fprintf(fpout, "Affected       %s\n", print_bitvector(&Class->affected));
  fprintf(fpout, "Resist         %d\n", Class->resist);
  fprintf(fpout, "Suscept        %d\n", Class->suscept);
  for(x = next_skill_assignment(ASSIGN_CLASS, cl, -1); x >= 0; x = next_skill_assignment(ASSIGN_CLASS, cl, x))
  {
    const SkillAssignment assignment = skill_assignment(skill_table[x], ASSIGN_CLASS, cl);
    write_definition_assignment(fpout, skill_table[x]->name, assignment);
  }
  fprintf(fpout, "End\n");
  return output.finish();
}

bool save_classes()
{
  int                     x;

  for(x = 0; x < MAX_PC_CLASS; x++)
    if(class_table[x] && VLD_STR(class_table[x]->filename) && !write_class_file(x)) return false;
  return true;
}

void do_trades(CHAR_DATA *ch, char *argument)
{
  send_to_char("&c[&C20&c]&W Blacksmith\r\n&c[&C21&c]&W Baker\r\n&c[&C22&c]&W Tanner\r\n&c[&C24&c]&W Jeweler\r\n&c[&C25&c]&W Carpenter\r\n&c[&C26]&W Dragonic", ch);
  send_to_char("\r\nTo change a tradeclass, use mset victim tradeclass number.\r\nSee also help classes, and help races.\r\n", ch);

  return;
}
