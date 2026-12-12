/* Volk! 
 * I was getting confused at all the different functions etc we have for 
 * multiclassed players, so I thought i'd just make a new file and put
 * everything in here. */

/* Players that reach a level where they get access to two of the same
 *  * spells/skills from different classes, will want to take the HIGHEST
 *   * adept % from those classes.
 *    * Revamped so if availabletochar is false, it will just return the
 *     * highest adept % from all classes. If TRUE, it will return the highest
 *      * within the player's level range. */
#include <time.h>
#include "h/engine_checks.h"
#include "h/mud.h"
#include "h/files.h"
#include "h/polymorph.h"

extern bool             doubleexp;

static bool valid_proficiency_class(int cl)
{
  return valid_class_id(cl);
}

static bool valid_proficiency_race(int race)
{
  return valid_race_id(race);
}


static bool trade_supplies_skill(const CHAR_DATA *ch, int sn)
{
  if(IS_NPC(ch) || !ch->pcdata)
    return false;
  switch(ch->pcdata->tradeclass)
  {
    case 20: return sn == gsn_mine || sn == gsn_forge;
    case 21: return sn == gsn_gather || sn == gsn_bake || sn == gsn_mix;
    case 22: return sn == gsn_tan || sn == gsn_hunt;
    case 24: return sn == gsn_mine || sn == gsn_jewelry;
    case 25: return sn == gsn_mill || sn == gsn_fell;
    case 26: return sn == gsn_unearth || sn == gsn_produce;
    default: return false;
  }
}

// BS function I have to write, because of teacher code
bool IS_UNDERTWENTY(CHAR_DATA *ch, int sn)
{
  if(!ch || sn >= top_sn || !IS_VALID_SN(sn))
    return FALSE;

  return (valid_proficiency_class(ch->Class) && skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->Class).level < 21)
      || (valid_proficiency_class(ch->secondclass) && skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->secondclass).level < 21)
      || (valid_proficiency_class(ch->thirdclass) && skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->thirdclass).level < 21);
}

/*
 * CanLearnNow: TRUE = see if they can access it now, FALSE = see if they can ever access it.
 */
bool CAN_LEARN(CHAR_DATA *ch, int sn, bool canlearnnow)
{
  return has_skill_acquisition_access(ch, sn) && meets_skill_learning_requirements(ch, sn, canlearnnow);
}

bool skill_learning_source(const CHAR_DATA *ch, int sn, SkillLearningPosition position, SkillLearningSource &source)
{
  if(!ch || sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
    return false;
  const bool use_second = valid_proficiency_class(ch->secondclass) && ch->race != RACE_ANIMAL;
  int owner, level;
  switch(position)
  {
    case LEARNING_PRIMARY:
      owner = ch->Class;
      level = use_second ? ch->firstlevel : ch->level;
      break;
    case LEARNING_SECONDARY:
      if(!use_second) return false;
      owner = ch->secondclass;
      level = ch->secondlevel;
      break;
    case LEARNING_TERTIARY:
      if(ch->race == RACE_ANIMAL) return false;
      owner = ch->thirdclass;
      level = ch->thirdlevel;
      break;
    case LEARNING_RACE:
      if(!valid_proficiency_race(ch->race)) return false;
      source = {ch->race, ch->level, skill_assignment(skill_table[sn], ASSIGN_RACE, ch->race)};
      return true;
    default:
      return false;
  }
  if(!valid_proficiency_class(owner))
    return false;
  source = {owner, level, skill_assignment(skill_table[sn], ASSIGN_CLASS, owner)};
  return true;
}

bool skill_source_is_eligible(const SkillLearningSource &source, SkillLearningPosition position)
{
  if(!source.assignment.present)
    return false;
  if(position == LEARNING_RACE)
    return source.assignment.level < LEVEL_IMMORTAL && source.character_level >= source.assignment.level;
  return source.character_level >= source.assignment.level;
}

int skill_source_adept_cap(const SkillLearningSource &source, SkillLearningPosition position)
{
  if(!skill_source_is_eligible(source, position))
    return 0;
  switch(position)
  {
    case LEARNING_PRIMARY: return URANGE(0, source.assignment.adept, sysdata.class1maxadept);
    case LEARNING_SECONDARY: return URANGE(0, source.assignment.adept, sysdata.class2maxadept);
    case LEARNING_TERTIARY: return URANGE(0, source.assignment.adept, sysdata.class3maxadept);
    case LEARNING_RACE: return URANGE(0, source.assignment.adept, 100);
    default: return 0;
  }
}

TrainerLimits ordinary_trainer_limits(CHAR_DATA *ch, int sn)
{
  if(!ch || IS_NPC(ch) || !CAN_LEARN(ch, sn, TRUE) || skill_table[sn]->type == SKILL_ABILITY
     || skill_table[sn]->type == SKILL_TONGUE) return {0, 0};
  bool explicit_practice = false;
  int trainer_adept = 0;
  const SkillLearningPosition positions[] = {LEARNING_PRIMARY, LEARNING_SECONDARY, LEARNING_TERTIARY, LEARNING_RACE};
  for(SkillLearningPosition pos : positions)
  {
    SkillLearningSource source;
    if(!skill_learning_source(ch, sn, pos, source) || !skill_source_is_eligible(source, pos)) continue;
    if(source.assignment.grant.practice != -1) explicit_practice = true;
    if(source.assignment.grant.practice != 0)
      trainer_adept = UMAX(trainer_adept, skill_source_adept_cap(source, pos));
  }
  if(!explicit_practice)
    trainer_adept = skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->Class).adept;
  /* Historically an attempt at adept-6 is legal; its gain may pass that threshold. */
  return {UMIN(50, trainer_adept - 5), explicit_practice ? UMIN(50, trainer_adept) : 50};
}

SkillAdvancementPolicy skill_advancement_policy(CHAR_DATA *ch, int sn)
{
  if(!ch || IS_NPC(ch) || !ch->pcdata || sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn)
     || !has_skill_acquisition_access(ch, sn))
    return {false, false, 0};

  /* Administrative mastery and trade progression retain their established rules;
   * neither is supplied by a class/race assignment policy. */
  if(IS_IMMORTAL(ch) || trade_supplies_skill(ch, sn))
  {
    const int maximum = get_maxadept(ch, sn, TRUE);
    return {maximum > 0, false, maximum};
  }

  const SkillLearningPosition order[] = {LEARNING_PRIMARY, LEARNING_SECONDARY, LEARNING_TERTIARY, LEARNING_RACE};
  bool explicit_policy = false;
  int maximum = 0;
  for(SkillLearningPosition position : order)
  {
    SkillLearningSource source;
    if(!skill_learning_source(ch, sn, position, source) || !skill_source_is_eligible(source, position))
      continue;
    if(source.assignment.grant.advancement != -1)
      explicit_policy = true;
    if(source.assignment.grant.advancement != 0)
      maximum = UMAX(maximum, skill_source_adept_cap(source, position));
  }

  /* With no applicable explicit policy, preserve the exact legacy combined cap,
   * including established exceptional calculations in get_maxadept(). */
  if(!explicit_policy)
    maximum = get_maxadept(ch, sn, TRUE);
  return {maximum > 0, explicit_policy, maximum};
}

bool meets_skill_learning_requirements(CHAR_DATA *ch, int sn, bool canlearnnow)
{
  if(!ch || (!IS_NPC(ch) && !ch->pcdata) || sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
  {
    bug("%s: invalid sn [%d]", __FUNCTION__, sn);
    return FALSE;
  }

  if(trade_supplies_skill(ch, sn))
    return TRUE;

  const SkillLearningPosition order[] = {LEARNING_TERTIARY, LEARNING_SECONDARY, LEARNING_PRIMARY, LEARNING_RACE};
  for(SkillLearningPosition position : order)
  {
    SkillLearningSource source;
    if(!skill_learning_source(ch, sn, position, source))
      continue;
    if(!source.assignment.present)
      continue;
    const int required = source.assignment.level;
    if(position == LEARNING_RACE)
    {
      if(required < LEVEL_IMMORTAL && (source.character_level >= required || !canlearnnow))
        return TRUE;
    }
    else if(source.character_level >= required || (!canlearnnow && required < 101 && required > 0))
      return TRUE;
  }

  return FALSE;
}

/* One decision for eligibility, probability and effective search range. */
int natural_ability_proficiency(CHAR_DATA *ch, int sn, bool *exclusive_threshold)
{
  if(exclusive_threshold)
    *exclusive_threshold = FALSE;
  if(!ch || sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn) || skill_table[sn]->type != SKILL_ABILITY)
    return 0;

  MORPH_DATA *morph = ch->morph ? ch->morph->morph : NULL;
  if(morph && VLD_STR(morph->no_skills) && is_name(skill_table[sn]->name, morph->no_skills))
    return 0;

  BodyCapabilityState anatomy = BODY_CAP_UNKNOWN;
  if(sn == gsn_claw) anatomy = current_body_capability(ch, RACE_CAP_NATURAL_CLAWS);
  else if(sn == gsn_bite) anatomy = current_body_capability(ch, RACE_CAP_NATURAL_BITE);
  else if(sn == gsn_wings) anatomy = current_body_capability(ch, RACE_CAP_FUNCTIONAL_WINGS);
  else if(sn == gsn_smell) anatomy = current_body_capability(ch, RACE_CAP_ENHANCED_SMELL);
  if(anatomy == BODY_CAP_ABSENT)
    return 0;

  if(IS_NPC(ch))
  {
    if(exclusive_threshold)
      *exclusive_threshold = TRUE;
    return 85;
  }
  if(!ch->pcdata)
    return 0;

  if(ch->pcdata->learned[sn] > 0 && meets_skill_learning_requirements(ch, sn, TRUE))
    return UMAX(0, UMIN(ch->pcdata->learned[sn], get_maxadept(ch, sn, TRUE)));

  if(morph && VLD_STR(morph->skills) && is_name(skill_table[sn]->name, morph->skills))
  {
    if(exclusive_threshold)
      *exclusive_threshold = TRUE;
    return 85;
  }
  /* Ephemeral use only. Preserve a defined source's acquisition level and cap;
   * never write the temporary start into either form's proficiency bank. */
  if(anatomy == BODY_CAP_PRESENT && has_skill_admin_access(ch, sn))
  {
    if(meets_skill_learning_requirements(ch, sn, TRUE))
      return UMAX(0, UMIN(3, get_maxadept(ch, sn, TRUE)));
    if(!meets_skill_learning_requirements(ch, sn, FALSE))
      return 3;
  }
  return 0;
}

bool meets_ability_use_requirements(CHAR_DATA *ch, int sn)
{
  return natural_ability_proficiency(ch, sn, NULL) > 0;
}

bool can_use_ability(CHAR_DATA *ch, int sn)
{
  return has_skill_admin_access(ch, sn) && meets_ability_use_requirements(ch, sn);
}

int get_effective_proficiency(CHAR_DATA *ch, int sn)
{
  bool exclusive;
  const int proficiency = natural_ability_proficiency(ch, sn, &exclusive);
  if(proficiency > 0 && IS_NPC(ch))
    return 80;
  return exclusive ? 0 : proficiency;
}

int get_smell_search_proficiency(CHAR_DATA *ch, int sn)
{
  if(!has_skill_admin_access(ch, sn))
    return 0;
  const int proficiency = natural_ability_proficiency(ch, sn, NULL);
  return proficiency > 0 && IS_NPC(ch) ? 100 : proficiency;
}

int get_maxadept(CHAR_DATA *ch, int sn, bool availabletochar)
{
  int                     class1 = 0, class2 = 0, class3 = 0, racial = 0, result = 0;

  if(!ch || sn >= top_sn || !IS_VALID_SN(sn))
    return 0;

  if(IS_NPC(ch))
    return 80;

  if(!ch->pcdata)
    return 0;

  if(skill_table[sn]->admin_only)
    return has_skill_acquisition_access(ch, sn) ? 100 : 0;

  if(IS_IMMORTAL(ch))
    return 100;

  if(trade_supplies_skill(ch, sn))
    return 95;
  if(valid_proficiency_class(ch->thirdclass) && ch->race != RACE_ANIMAL)
  {
    const SkillAssignment tertiary = skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->thirdclass);
    if(tertiary.level < 101)
    {
      class3 = tertiary.adept;
      if(availabletochar)
        if(tertiary.level > ch->thirdlevel)
          class3 = 0; /* Means they can't use it yet, so 0% adept there. */
    }
  }

  if(valid_proficiency_class(ch->secondclass) && ch->race != RACE_ANIMAL)
  {
    const SkillAssignment secondary = skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->secondclass);
    if(secondary.level < 101)
    {
      class2 = secondary.adept;
      if(availabletochar)
        if(secondary.level > ch->secondlevel)
          class2 = 0; /* Can't use it yet. */
    }
  }

  if(valid_proficiency_class(ch->Class))
  {
    const SkillAssignment primary = skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->Class);
    if(primary.level < 101)
      class1 = primary.adept;
    if(availabletochar && primary.level > (valid_proficiency_class(ch->secondclass) ? ch->firstlevel : ch->level))
      class1 = 0;
  }

  class3 = URANGE(0, class3, sysdata.class3maxadept);
  class2 = URANGE(0, class2, sysdata.class2maxadept);
  class1 = URANGE(0, class1, sysdata.class1maxadept);

  if(valid_proficiency_race(ch->race))
  {
    const SkillAssignment race = skill_assignment(skill_table[sn], ASSIGN_RACE, ch->race);
    if(race.level < LEVEL_IMMORTAL && (!availabletochar || race.level <= ch->level))
      racial = URANGE(0, race.adept, 100);
  }

  result = class1;
  if(class2 > result)
    result = class2;
  if(class3 > result)
    result = class3;
  if(racial > result)
    result = racial;

  return result;
}

/* This will find the MAX AVAILABLE SKILL LEVEL for their classes. For example,
 *  * if player gets second attack at level 10 with one class and second
 *   * attack at level 20 with another class, and they are higher than level 20, it
 *    * will return 20. Else if higher than 10, it'll return 10. Else returns 0.
 *     * */
/* Okay, have reworked this now. Use TRUE if you want to check if it's available
 *  * to the player at their current level. Use FALSE if you just want to see what
 *   * level is the highest. :) */
// Volk: Well it should. Seems broken.

int get_maxskill(CHAR_DATA *ch, int sn, bool availabletochar)
{
  if(!ch || sn >= top_sn || !IS_VALID_SN(sn))
    return 0;

  const bool primary = valid_proficiency_class(ch->Class);
  const bool secondary = valid_proficiency_class(ch->secondclass);
  const bool tertiary = valid_proficiency_class(ch->thirdclass);
  int                     sklvl1 = primary ? skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->Class).level : 0;
  int                     sklvl2 = secondary ? skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->secondclass).level : 0;
  int                     sklvl3 = tertiary ? skill_assignment(skill_table[sn], ASSIGN_CLASS, ch->thirdclass).level : 0;
  int                     result = 0;
  bool                    one = FALSE, two = FALSE, three = FALSE;

  if(sklvl1 == 0)
    sklvl1 = 101;
  if(sklvl2 == 0)
    sklvl2 = 101;
  if(sklvl3 == 0)
    sklvl3 = 101;

/* Means players have access to said sn */
  if(availabletochar)
  {
    if(tertiary && sklvl3 <= ch->thirdlevel)
      three = TRUE;
    if(secondary && sklvl2 <= ch->secondlevel)
      two = TRUE;
    if(secondary)
    {
      if(primary && sklvl1 <= ch->firstlevel)
        one = TRUE;
    }
    else
    {
      if(primary && sklvl1 <= ch->Class)
        one = TRUE;
    }
  }
  else
  {
    three = tertiary;
    two = secondary;
    one = primary;
  }

  if(three)
  {
    if(two)
    {
      if(one)
      {
        /*
         * All three are valid!! 
         */
        result = sklvl3 > sklvl2 ? UMAX(sklvl3, sklvl1) : UMAX(sklvl2, sklvl1);
      }
      else  /* Only three and two! */
        result = UMAX(sklvl3, sklvl2);
    }
    if(one) /* Might still be three and one */
      result = UMAX(sklvl3, sklvl1);
  }
  else if(two)
    result = primary ? UMAX(sklvl2, sklvl1) : sklvl2;
  else if(primary)
    result = sklvl1;

  if(three && !two && !one && !primary)
    result = sklvl3;

  if(valid_proficiency_race(ch->race))
  {
    int racelvl = skill_assignment(skill_table[sn], ASSIGN_RACE, ch->race).level;

    if(racelvl < LEVEL_IMMORTAL && (!availabletochar || racelvl <= ch->level))
    {
      if(result == 0 || result >= LEVEL_IMMORTAL)
        result = racelvl;
      else
        result = UMAX(result, racelvl);
    }
  }

  return result;
}

void advance_class_level(CHAR_DATA *ch)
{ /* ONLY called for multiclasses */
  int                     level = 0;

  if(ch->firstexp >= exp_class_level(ch, ch->firstlevel + 1, ch->Class))
  { /* Levelled */
    ch_printf(ch, "\r\n&WYou have now obtained %s level %d!&D\r\n", class_table[ch->Class]->who_name, ++ch->firstlevel);
    ch->firstexp = URANGE(0, (ch->firstexp - exp_class_level(ch, ch->firstlevel, ch->Class)), ch->firstexp);
    advance_level(ch);
  }

  if(IS_SECONDCLASS(ch) && ch->secondexp >= exp_class_level(ch, ch->secondlevel + 1, ch->secondclass))
  { /* Again */
    ch_printf(ch, "\r\n&WYou have now obtained %s level %d!&D\r\n", class_table[ch->secondclass]->who_name, ++ch->secondlevel);
    ch->secondexp = URANGE(0, (ch->secondexp - exp_class_level(ch, ch->secondlevel, ch->secondclass)), ch->secondexp);
    advance_level(ch);
  }

  if(IS_THIRDCLASS(ch) && ch->thirdexp >= exp_class_level(ch, ch->thirdlevel + 1, ch->thirdclass))
  { /* Made a level! */
    ch_printf(ch, "\r\n&WYou have now obtained %s level %d!&D\r\n", class_table[ch->thirdclass]->who_name, ++ch->thirdlevel);
    ch->thirdexp = URANGE(0, (ch->thirdexp - exp_class_level(ch, ch->thirdlevel, ch->thirdclass)), ch->thirdexp);
    advance_level(ch);
  }

  if(IS_THIRDCLASS(ch))
    level = ((ch->firstlevel + 1 + ch->secondlevel + ch->thirdlevel) / 3);
  else if(IS_SECONDCLASS(ch))
    level = ((ch->firstlevel + 1 + ch->secondlevel) / 2);
  else
    level = (ch->firstlevel + 1);

  if(level > ch->level)
  { /* Should have gained! */
    char                    buf[MSL];

    if(xIS_SET(ch->act, PLR_EXTREME))
    {
      ch_printf(ch, "&GPlaying 6D EXTREME you gain 5 glory!&D\r\n");
      ch->quest_curr += 5;
    }

    ch_printf(ch, "\r\n&WYou have now obtained an overall experience level %d!&D\r\n", ++ch->level);
    grant_abilities(ch, FALSE);
    restore_char(ch);
    send_to_char_color("&YYou have gained insight in the realms, and have been restored!\r\n", ch);
    snprintf(buf, MSL, "The realms rejoice as %s has just achieved level %d!&D", ch->name, ch->level);
    announce(buf);
    snprintf(buf, MSL, "%24.24s: %s obtained level %d!%s%s&D", ctime(&current_time), ch->name, ch->level, (doubleexp ? " (Double)" : ""), (happyhouron ? " (HappyHour)" : ""));
    append_to_file(PLEVEL_FILE, buf);
  }
}

void grant_abilities(CHAR_DATA *ch, bool silent, bool allow_admin)
{
  if(!ch || IS_NPC(ch) || !ch->pcdata || !valid_proficiency_race(ch->race))
    return;

  const SkillLearningPosition order[] = {LEARNING_PRIMARY, LEARNING_SECONDARY, LEARNING_TERTIARY, LEARNING_RACE};
  for(int sn = 1; sn < top_sn && sn < MAX_SKILL; ++sn)
  {
    if(!skill_table[sn] || !skill_table[sn]->name || (!allow_admin && skill_table[sn]->admin_only)
       || ch->pcdata->learned[sn] > 0 || !has_skill_acquisition_access(ch, sn))
      continue;

    int explicit_start = -1;
    bool legacy_ability_source = false;
    for(SkillLearningPosition position : order)
    {
      SkillLearningSource source;
      if(!skill_learning_source(ch, sn, position, source) || !skill_source_is_eligible(source, position))
        continue;
      const SkillGrant &grant = source.assignment.grant;
      /* Permanent advanced primary identity supplies a separate progression grant.
       * The assignment itself remains nonautomatic for all other sources/forms. */
      if(position == LEARNING_PRIMARY && valid_class_id(ch->Class) && class_table[ch->Class]->progression_grant > 0
         && !ch->morph && !is_animal_form(ch) && !is_dragon_human_form(ch)
         && (skill_table[sn]->type == SKILL_SKILL || skill_table[sn]->type == SKILL_SPELL)
         && !skill_table[sn]->admin_only && !SPELL_FLAG(skill_table[sn], SF_SECRETSKILL))
        explicit_start = engine_checks::merge_initial(explicit_start, class_table[ch->Class]->progression_grant, skill_source_adept_cap(source, position));
      if(grant.automatic == 1)
      {
        const int requested = grant.starting >= 0 ? grant.starting
                            : skill_table[sn]->type == SKILL_ABILITY ? 3 : 0;
        explicit_start = engine_checks::merge_initial(explicit_start, requested, skill_source_adept_cap(source, position));
      }
      else if(engine_checks::combined_ability(grant.automatic, skill_table[sn]->type == SKILL_ABILITY))
        legacy_ability_source = true;
    }

    int initial = explicit_start;
    if(legacy_ability_source)
      initial = engine_checks::merge_initial(initial, 3, get_maxadept(ch, sn, TRUE));
    if(initial <= 0)
      continue; /* Explicit zero is represented, but learned[] has no acquired-zero state. */

    ch->pcdata->learned[sn] = initial;
    if(!silent)
      ch_printf(ch, skill_table[sn]->type == SKILL_ABILITY
                    ? "&CYour natural instincts awaken: you now know %s!&D\r\n"
                    : "&CYou have gained knowledge of %s!&D\r\n",
                skill_table[sn]->name);
  }
}
