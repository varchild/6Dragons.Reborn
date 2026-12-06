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
#include "h/mud.h"
#include "h/files.h"
#include "h/polymorph.h"

extern bool             doubleexp;

// BS function I have to write, because of teacher code
bool IS_UNDERTWENTY(CHAR_DATA *ch, int sn)
{
  if(sn < 0 || sn >= top_sn || !IS_VALID_SN(sn))
  {
    bug("%s: invalid sn [%d]", __FUNCTION__, sn);
    return FALSE;
  }

  if(IS_THIRDCLASS(ch))
  {
    if(skill_table[sn]->skill_level[ch->thirdclass] < 21 || skill_table[sn]->skill_level[ch->secondclass] < 21 || skill_table[sn]->skill_level[ch->Class] < 21)
      return TRUE;
  }
  else if(IS_SECONDCLASS(ch))
  {
    if(skill_table[sn]->skill_level[ch->secondclass] < 21 || skill_table[sn]->skill_level[ch->Class] < 21)
      return TRUE;
  }
  else if(IS_SINGLECLASS(ch))
  {
    if(skill_table[sn]->skill_level[ch->Class] < 21)
      return TRUE;
  }
  else
  {
    return FALSE;
  }

  return FALSE;
}

/*
 * CanLearnNow: TRUE = see if they can access it now, FALSE = see if they can ever access it.
 */
bool CAN_LEARN(CHAR_DATA *ch, int sn, bool canlearnnow)
{
  return has_skill_acquisition_access(ch, sn) && meets_skill_learning_requirements(ch, sn, canlearnnow);
}

bool meets_skill_learning_requirements(CHAR_DATA *ch, int sn, bool canlearnnow)
{
  if(sn < 0 || sn >= top_sn || !IS_VALID_SN(sn))
  {
    bug("%s: invalid sn [%d]", __FUNCTION__, sn);
    return FALSE;
  }

  if(!IS_NPC(ch))
  {

    if(ch->pcdata->tradeclass == 20 && (sn == gsn_mine || sn == gsn_forge))
    {
      return TRUE;
    }
    if(ch->pcdata->tradeclass == 21 && (sn == gsn_gather || sn == gsn_bake || sn == gsn_mix))
    {
      return TRUE;
    }
    if(ch->pcdata->tradeclass == 22 && (sn == gsn_hunt || sn == gsn_tan))
    {
      return TRUE;
    }
    if(ch->pcdata->tradeclass == 24 && (sn == gsn_mine || sn == gsn_jewelry))
    {
      return TRUE;
    }
    if(ch->pcdata->tradeclass == 25 && (sn == gsn_mill || sn == gsn_fell))
    {
      return TRUE;
    }
    if(ch->pcdata->tradeclass == 26 && (sn == gsn_unearth || sn == gsn_produce))
    {
      return TRUE;
    }

  }

  if(IS_THIRDCLASS(ch) && ch->race != RACE_ANIMAL)
  {
    if(ch->thirdlevel >= skill_table[sn]->skill_level[ch->thirdclass])
      return TRUE;

    if(!canlearnnow && skill_table[sn]->skill_level[ch->thirdclass] < 101 && skill_table[sn]->skill_level[ch->thirdclass] > 0)
      return TRUE;
  }

  if(IS_SECONDCLASS(ch) && ch->race != RACE_ANIMAL)
  {
    if(ch->secondlevel >= skill_table[sn]->skill_level[ch->secondclass])
      return TRUE;

    if(!canlearnnow && skill_table[sn]->skill_level[ch->secondclass] < 101 && skill_table[sn]->skill_level[ch->secondclass] > 0)
      return TRUE;

    if(ch->firstlevel >= skill_table[sn]->skill_level[ch->Class])
      return TRUE;
  }
  else if(ch->level >= skill_table[sn]->skill_level[ch->Class])
    return TRUE;

  if(!canlearnnow && skill_table[sn]->skill_level[ch->Class] < 101 && skill_table[sn]->skill_level[ch->Class] > 0)
    return TRUE;

  if(ch->race >= 0 && ch->race < MAX_RACE && skill_table[sn]->race_level[ch->race] < LEVEL_IMMORTAL)
  {
    if(ch->level >= skill_table[sn]->race_level[ch->race])
      return TRUE;

    if(!canlearnnow)
      return TRUE;
  }

  return FALSE;
}

/*
 * Normal ability eligibility, shared by direct use and engine-triggered abilities.
 * Considers: permanent race grants, permanent class grants, legitimate animal forms,
 *            explicit temporary morph grants, and explicit morph no_skills restrictions.
 * Does NOT: initialize learned proficiency, permanently grant abilities,
 *           consume practice sessions, modify player save data,
 *           or change ordinary skill or spell acquisition.
 */
bool meets_ability_use_requirements(CHAR_DATA *ch, int sn)
{
  if(!ch || sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
    return FALSE;

  /* Handle NPCs safely - they don't have player data */
  if(IS_NPC(ch))
    return TRUE;  /* NPCs were previously exempt from player eligibility checks */

  /* Ensure player data exists */
  if(!ch->pcdata)
    return FALSE;

  /* Step B — Explicit morph restrictions (take precedence) */
  if(ch->morph && ch->morph->morph && ch->morph->morph->no_skills
     && ch->morph->morph->no_skills[0] != '\0')
  {
    if(is_name(skill_table[sn]->name, ch->morph->morph->no_skills))
      return FALSE;
  }

  /* Step C — Permanent eligibility (current level requirements) */
  if(meets_skill_learning_requirements(ch, sn, TRUE) && ch->pcdata->learned[sn] > 0)
    return TRUE;

  /* Step D — Temporary morph eligibility */
  if(ch->morph && ch->morph->morph && ch->morph->morph->skills
     && ch->morph->morph->skills[0] != '\0')
  {
    /* Check if this skill is in the morph's skills list */
    if(is_name(skill_table[sn]->name, ch->morph->morph->skills))
    {
      /* Temporary morph grants don't require positive permanently learned proficiency */
      return TRUE;
    }
  }

  /* Step E — Animal forms (inspect actual implementation) */
  /* Animal forms are implemented via race/class changes, which are covered by CAN_LEARN above */
  /* If a character is in animal form (RACE_ANIMAL with animal class), CAN_LEARN handles it */

  return FALSE;
}

bool can_use_ability(CHAR_DATA *ch, int sn)
{
  return has_skill_admin_access(ch, sn) && meets_ability_use_requirements(ch, sn);
}

/*
 * Helper: get_effective_proficiency - calculates the effective proficiency for an ability
 * considering the current permanent maximum. Stored proficiency is preserved.
 */
int get_effective_proficiency(CHAR_DATA *ch, int sn)
{
  /* Validate references */
  if(!ch || sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
    return 0;

  if(!skill_table[sn])
    return 0;

  /* Handle NPCs */
  if(IS_NPC(ch))
    return 80;

  /* Ensure player data exists */
  if(!ch->pcdata)
    return 0;

  /* For eligible permanent abilities: effective = min(stored, current_max) */
  if(meets_skill_learning_requirements(ch, sn, TRUE))
  {
    int stored = LEARNED(ch, sn);
    int max_permanent = get_maxadept(ch, sn, TRUE);

    if(max_permanent <= 0)
      return 0;

    int effective = UMIN(stored, max_permanent);
    return (effective < 0) ? 0 : effective;
  }

  /* For temporary morph grants, preserve existing morph-specific probability */
  /* Return 0 to indicate no permanent proficiency, morph fallback will handle it */
  return 0;
}

/*
 * Helper: get_smell_search_proficiency - calculates the proficiency for Smell search distance.
 * For permanent abilities: uses effective permanent proficiency (min of stored and current max).
 * For temporary morph grants: uses the morph success probability threshold (85).
 * This ensures temporary morph-only Smell users get a usable search budget.
 */
int get_smell_search_proficiency(CHAR_DATA *ch, int sn)
{
  if(!has_skill_admin_access(ch, sn))
    return 0;

  /* Handle NPCs */
  if(IS_NPC(ch))
    return 80;

  /* Ensure player data exists */
  if(!ch->pcdata)
    return 0;

  /* Check explicit morph prohibitions first (take precedence) */
  if(ch->morph && ch->morph->morph && ch->morph->morph->no_skills
     && ch->morph->morph->no_skills[0] != '\0')
  {
    if(is_name(skill_table[sn]->name, ch->morph->morph->no_skills))
      return 0;
  }

  /* Calculate effective permanent proficiency using existing helper */
  int effective_perm = get_effective_proficiency(ch, sn);
  if(effective_perm > 0)
    return effective_perm;

  /* Evaluate legitimate temporary morph grants */
  if(ch->morph && ch->morph->morph && ch->morph->morph->skills
     && ch->morph->morph->skills[0] != '\0')
  {
    if(is_name(skill_table[sn]->name, ch->morph->morph->skills))
    {
      /* Return morph success probability threshold for search budget */
      return 85;
    }
  }

  return 0;
}

int get_maxadept(CHAR_DATA *ch, int sn, bool availabletochar)
{
  int                     class1 = 0, class2 = 0, class3 = 0, racial = 0, result = 0;

  if(IS_NPC(ch))
    return 80;

  if(IS_IMMORTAL(ch))
    return 100;

  if(sn < 0)
  {
    // this bug has to do with the w_index in fight.c
    // bug( "player %s %s: 'sn is less than 0.", ch->name, __FUNCTION__ );
    return 100;
  }
  if(ch->pcdata->tradeclass == 20 && (sn == gsn_mine || sn == gsn_forge))
  {
    return 95;
  }
  if(ch->pcdata->tradeclass == 21 && (sn == gsn_gather || sn == gsn_bake || sn == gsn_mix))
  {
    return 95;
  }
  if(ch->pcdata->tradeclass == 22 && (sn == gsn_tan || sn == gsn_hunt))
  {
    return 95;
  }
  if(ch->pcdata->tradeclass == 24 && (sn == gsn_mine || sn == gsn_jewelry))
  {
    return 95;
  }
  if(ch->pcdata->tradeclass == 25 && (sn == gsn_mill || sn == gsn_fell))
  {
    return 95;
  }
  if(ch->pcdata->tradeclass == 26 && (sn == gsn_unearth || sn == gsn_produce))
  {
    return 95;
  }
  if(IS_THIRDCLASS(ch) && ch->race != RACE_ANIMAL)
  {
    if(skill_table[sn]->skill_level[ch->thirdclass] < 101)
    {
      class3 = skill_table[sn]->skill_adept[ch->thirdclass];
      if(availabletochar)
        if(skill_table[sn]->skill_level[ch->thirdclass] > ch->thirdlevel)
          class3 = 0; /* Means they can't use it yet, so 0% adept there. */
    }
  }

  if(IS_SECONDCLASS(ch) && ch->race != RACE_ANIMAL)
  {
    if(skill_table[sn]->skill_level[ch->secondclass] < 101)
    {
      class2 = skill_table[sn]->skill_adept[ch->secondclass];
      if(availabletochar)
        if(skill_table[sn]->skill_level[ch->secondclass] > ch->secondlevel)
          class2 = 0; /* Can't use it yet. */
    }
  }

  if(skill_table[sn]->skill_level[ch->Class] < 101)
    class1 = skill_table[sn]->skill_adept[ch->Class];

  if(availabletochar)
  {
    if(IS_SECONDCLASS(ch))
    {
      if(skill_table[sn]->skill_level[ch->Class] > ch->firstlevel)
        class1 = 0;
    }
    else
    {
      if(skill_table[sn]->skill_level[ch->Class] > ch->level)
        class1 = 0;
    }
  }

  class3 = URANGE(0, class3, sysdata.class3maxadept);
  class2 = URANGE(0, class2, sysdata.class2maxadept);
  class1 = URANGE(0, class1, sysdata.class1maxadept);

  if(ch->race >= 0 && ch->race < MAX_RACE && skill_table[sn]->race_level[ch->race] < LEVEL_IMMORTAL)
  {
    if(!availabletochar || skill_table[sn]->race_level[ch->race] <= ch->level)
      racial = URANGE(0, skill_table[sn]->race_adept[ch->race], 100);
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
  int                     sklvl1 = skill_table[sn]->skill_level[ch->Class];
  int                     sklvl2 = skill_table[sn]->skill_level[ch->secondclass];
  int                     sklvl3 = skill_table[sn]->skill_level[ch->thirdclass];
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
    if(sklvl3 <= ch->thirdlevel)
      three = TRUE;
    if(sklvl2 <= ch->secondlevel)
      two = TRUE;
    if(IS_SECONDCLASS(ch))
    {
      if(sklvl1 <= ch->firstlevel)
        one = TRUE;
    }
    else
    {
      if(sklvl1 <= ch->Class)
        one = TRUE;
    }
  }
  else
  {
    three = TRUE;
    two = TRUE;
    one = TRUE;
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
    result = UMAX(sklvl2, sklvl1);
  else
    result = sklvl1;

  if(ch->race >= 0 && ch->race < MAX_RACE && skill_table[sn]->race_level[ch->race] < LEVEL_IMMORTAL)
  {
    int racelvl = skill_table[sn]->race_level[ch->race];

    if(!availabletochar || racelvl <= ch->level)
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

void grant_abilities(CHAR_DATA *ch, bool silent)
{
  int                     sn;

  if(!ch || IS_NPC(ch) || !ch->pcdata || ch->race < 0 || ch->race >= MAX_RACE)
    return;

  for(sn = 0; sn < top_sn; sn++)
  {
    if(!skill_table[sn] || !skill_table[sn]->name)
      continue;

    if(skill_table[sn]->type != SKILL_ABILITY)
      continue;

    if(CAN_LEARN(ch, sn, TRUE)
       && ch->pcdata->learned[sn] <= 0)
    {
      int                     adept = get_maxadept(ch, sn, TRUE);
      const int initial_ability_proficiency = 3;

      if(adept <= 0)
        continue;

      ch->pcdata->learned[sn] = UMIN(initial_ability_proficiency, adept);
      if(!silent)
        ch_printf(ch, "&CYour natural instincts awaken: you now know %s!&D\r\n", skill_table[sn]->name);
    }
  }
}
