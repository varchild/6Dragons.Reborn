#include "h/progression_snapshot.h"
#include "h/mud.h"
/* companion code - attempt to allow players to
group with one another no matter what the level range,
also allow pkillers to pkill in any level range */

/* known bugs that would need fixing.  Like life command
occassionally hp, mana, move will go to all zeros instead
of their former, could be with crashes or copyovers, not
sure yet. */
void                    remove_all_equipment(CHAR_DATA *ch);

bool has_pending_companion(const CHAR_DATA *ch)
{
  if(xIS_SET(ch->act, PLR_LIFE))
    return true;

  const PC_DATA *pc = ch->pcdata;
  if(!pc)
    return false;
  if(pc->cove_version != 0 || pc->co_blood_present || pc->colevel || pc->cotrust || pc->comax_blood
     || pc->comax_hit || pc->comax_mana || pc->comax_move)
    return true;
  for(int sn = 0; sn < MAX_SKILL; ++sn)
    if(pc->colearned[sn] != 0)
      return true;
  return false;
}

bool companion_uses_blood_backup(const CHAR_DATA *ch)
{
  /* Companion cannot be entered or reverted in animal form. A save can
   * still occur in that form, so use the class to which it will revert. */
  if(!is_animal_form(ch))
    return IS_BLOODCLASS(ch);
  const int cl = ch->pcdata->tmpclass;
  return cl == CLASS_VAMPIRE || cl == CLASS_HELLSPAWN || cl == CLASS_BALROG || cl == CLASS_BAT;
}

bool valid_companion_original_status(int level, int trust)
{
  /* Regression requires a buddy of at least level 2, no higher than the
   * original player, and the original player must not be IS_IMMORTAL. */
  return level >= 2 && level <= MAX_LEVEL && trust >= 0
    && (trust ? trust : level) < LEVEL_IMMORTAL;
}

static bool valid_companion_proficiencies(const short *proficiencies, int first, int end)
{
  for(int sn = first; sn < end; ++sn)
    if(proficiencies[sn] != 0
       && (sn == 0 || sn >= top_sn || !IS_VALID_SN(sn)
           || proficiencies[sn] < 0 || proficiencies[sn] > 100))
      return false;
  return true;
}

bool has_valid_companion_backup(const CHAR_DATA *ch)
{
  const PC_DATA *pc = ch->pcdata;
  return pc && pc->cove_version == 1 && xIS_SET(ch->act, PLR_LIFE)
    && valid_companion_original_status(pc->colevel, pc->cotrust) && pc->colevel >= ch->level
    && pc->comax_hit >= 0 && pc->comax_hit <= 100000 && pc->comax_mana >= 0 && pc->comax_move >= 0
    && (!pc->co_blood_present || pc->comax_blood >= 0)
    && (!companion_uses_blood_backup(ch) || pc->co_blood_present)
    && valid_companion_proficiencies(pc->colearned, 0, MAX_SKILL);
}

void do_companion(CHAR_DATA *ch, char *argument)
{
  CHAR_DATA              *buddy;
  char                    arg[MIL];
  char                    buf[MIL];
  int                     sn;

  if(IS_NPC(ch) || !ch->pcdata || top_sn < 1 || top_sn > MAX_SKILL) return;
  if(ch->pcdata->progression_pending)
  {
    send_to_char("Confirm your previous change with save before using Companion again.\r\n", ch);
    return;
  }
  auto confirm_transition = [&](const auto &prior, const progression_snapshot::CompanionBanks<PC_DATA> &banks, bool reverting) {
    ch->pcdata->progression_pending = TRUE;
    const auto result = save_char_obj_checked(ch, FALSE);
    if(char_died(ch)) return false;
    ch->pcdata->progression_pending = result == PLAYER_SAVE_UNCERTAIN;
    if(progression_snapshot::rollback(result))
    {
      progression_snapshot::companion_fields(*ch) = prior;
      banks.restore(*ch->pcdata);
      if(reverting) xSET_BIT(ch->act, PLR_LIFE);
      else xREMOVE_BIT(ch->act, PLR_LIFE);
      send_to_char("Companion change failed; previous status restored. Check your equipment.\r\n", ch);
      return false;
    }
    if(result == PLAYER_SAVE_UNCERTAIN)
      send_to_char("Companion change published but durability uncertain. Use save; do not repeat.\r\n", ch);
    return true;
  };

  set_char_color(AT_IMMORT, ch);
  argument = one_argument(argument, arg);

  if(IS_IMMORTAL(ch))
    return;

  if(ch->race == RACE_ANIMAL || xIS_SET(ch->act, ACT_BEASTMELD) || ch->Class == CLASS_DRAGONLORD)
  {
    send_to_char("You cannot companion from that form.\r\n", ch);
    return;
  }

  if((arg[0] == '\0'))
  {
    send_to_char("&cSyntax: Companion <&Cbuddy&c>\r\n", ch);
    send_to_char("        Companion revert\r\n", ch);
    return;
  }

  if(!xIS_SET(ch->act, PLR_LIFE) && ch->hit != ch->max_hit)
  {
    send_to_char("You must be fully healed to use companion command.\r\n", ch);
    return;
  }

  if(has_pending_companion(ch) && str_cmp(arg, "revert"))
  {
    send_to_char("You are already in companion mode, use companion revert.\r\n", ch);
    return;
  }

  if(!str_cmp(arg, "revert"))
  {
    if(!xIS_SET(ch->act, PLR_LIFE) || ch->position == POS_FIGHTING)
    {
      send_to_char("You can't revert, if you did not companion.\r\n", ch);
      return;
    }

    /* Check the certificate and its values before mutating the character. */
    if(!has_valid_companion_backup(ch))
    {
      send_to_char("&RThis character has invalid or unavailable Companion backup data.\r\n", ch);
      send_to_char("&RCompanion restoration cannot proceed automatically.\r\n", ch);
      return;
    }

    remove_all_equipment(ch);
    if(char_died(ch) || !ch->pcdata || !ch->in_room || !xIS_SET(ch->act, PLR_LIFE)
       || !has_valid_companion_backup(ch)) return;
    const auto prior = progression_snapshot::values(progression_snapshot::companion_fields(*ch));
    const progression_snapshot::CompanionBanks<PC_DATA> banks(*ch->pcdata);
    for(sn = 1; sn < top_sn; sn++)
    {
      /* The form guard above limits restoration to the original form.
       * Keep earned ability gains without applying the current effective cap. */
      if(IS_VALID_SN(sn) && skill_table[sn]->type == SKILL_ABILITY)
        ch->pcdata->learned[sn] = UMAX(ch->pcdata->learned[sn], ch->pcdata->colearned[sn]);
      else
        ch->pcdata->learned[sn] = ch->pcdata->colearned[sn];
    }

    /* Clear Companion backup after successful restoration to prevent re-restoration. */
    for(sn = 1; sn < top_sn; sn++)
      ch->pcdata->colearned[sn] = 0;
    ch->pcdata->cove_version = 0;

    ch->level = ch->pcdata->colevel;
    ch->trust = ch->pcdata->cotrust;
    ch->max_hit = ch->pcdata->comax_hit;
    ch->max_move = ch->pcdata->comax_move;
    if(IS_BLOODCLASS(ch))
    {
      ch->max_blood = ch->pcdata->comax_blood;
    }
    else
    {
      ch->max_mana = ch->pcdata->comax_mana;
    }
    ch->pcdata->co_blood_present = false;
    ch->pcdata->comax_blood = 0;
    ch->pcdata->comax_hit = 0;
    ch->pcdata->comax_mana = 0;
    ch->pcdata->comax_move = 0;
    ch->pcdata->colevel = 0;
    ch->pcdata->cotrust = 0;
    if(xIS_SET(ch->act, PLR_LIFE))
      xREMOVE_BIT(ch->act, PLR_LIFE);
    if(ch->max_hit > 100000 || ch->max_hit < 0)
    {
      ch->max_hit = 30000;
    }
    restore_char(ch);
    if(!confirm_transition(prior, banks, TRUE)) return;
    if(!ch->pcdata->progression_pending)
    {
      act(AT_MAGIC, "$n reverts back to former status.", ch, NULL, NULL, TO_ROOM);
      act(AT_MAGIC, "You revert back to your former status.", ch, NULL, NULL, TO_CHAR);
      snprintf(buf, MIL, "%s has reverted back to their former status with the companion command.", ch->name);
      echo_to_all(AT_MAGIC, buf, ECHOTAR_ALL);
    }
// Adding fix for reverted characters remaining in group out of their 
// level range - Aurin 12/9/2010
    if(ch->leader != NULL)
    {
      do_follow(ch, (char *)"self");
    }
    else
    {
      do_group(ch, (char *)"disband");
    }
    return;
  }

  if((buddy = get_char_world(ch, arg)) == NULL)
  {
    send_to_char("No such person in the game.\r\n", ch);
    return;
  }

  if(buddy)
  {
    short                   level;
    short                   num;

    num = 1;
    level = buddy->level;
    if(level > ch->level || level < 2)
    {
      send_to_char("Invalid Level.\r\n", ch);
      return;
    }

    const int hit_before_unequip = ch->hit;
    remove_all_equipment(ch);
    if(char_died(ch) || !ch->in_room || !ch->pcdata || ch->position == POS_DEAD)
      return;

    if(IS_NPC(ch) || IS_IMMORTAL(ch) || ch->changing_form || ch->race == RACE_ANIMAL
       || xIS_SET(ch->act, ACT_BEASTMELD) || ch->Class == CLASS_DRAGONLORD || has_pending_companion(ch)
       || char_died(buddy) || (level = buddy->level) > ch->level || level < 2)
    {
      send_to_char("Companion regression failed after removing equipment. You may need to re-equip your items.\r\n", ch);
      return;
    }

    if(ch->max_hit < 0 || ch->max_hit > 100000 || ch->max_mana < 0 || ch->max_move < 0)
    {
      bug("%s: %s has out-of-range unequipped Companion resources (hit %d, mana %d, move %d).",
          __FUNCTION__, ch->name, ch->max_hit, ch->max_mana, ch->max_move);
      send_to_char("Companion regression failed: your unequipped resource limits are invalid. You may need to re-equip your items.\r\n", ch);
      return;
    }

    /* Unequipping can change max_hit alone; don't mistake that for damage. */
    if(ch->hit != hit_before_unequip && ch->hit != ch->max_hit)
    {
      send_to_char("Companion regression failed: you are no longer fully healed. You may need to re-equip your items.\r\n", ch);
      return;
    }

    if(!valid_companion_original_status(ch->level, ch->trust)
       || (IS_BLOODCLASS(ch) && ch->max_blood < 0)
       || !valid_companion_proficiencies(ch->pcdata->learned, 1, UMIN(top_sn, MAX_SKILL)))
    {
      send_to_char("Companion regression failed: the original character state cannot be backed up. You may need to re-equip your items.\r\n", ch);
      return;
    }

    const auto prior = progression_snapshot::values(progression_snapshot::companion_fields(*ch));
    const progression_snapshot::CompanionBanks<PC_DATA> banks(*ch->pcdata);
    ch->pcdata->colevel = ch->level;
    ch->pcdata->cotrust = ch->trust;
    for(sn = 1; sn < top_sn; sn++)
      ch->pcdata->colearned[sn] = ch->pcdata->learned[sn];

    ch->pcdata->comax_hit = ch->max_hit;
    ch->pcdata->comax_mana = ch->max_mana;
    ch->pcdata->comax_move = ch->max_move;
    ch->pcdata->co_blood_present = IS_BLOODCLASS(ch);
    if(ch->pcdata->co_blood_present)
      ch->pcdata->comax_blood = ch->max_blood;

    ch->pcdata->cove_version = 1;
    ch->level = level;
    ch->trust = 0;
    ch->max_hit = 10;
    ch->hit = 10;
    ch->max_move = 10;
    ch->move = 10;

    if(!xIS_SET(ch->act, PLR_LIFE))
      xSET_BIT(ch->act, PLR_LIFE);

    while(num <= level)
    {
      advance_level(ch);
      num++;
    }
    restore_char(ch);
    if(!confirm_transition(prior, banks, FALSE) || ch->pcdata->progression_pending) return;
    snprintf(buf, MIL, "%s has used the companion command to regress to a lower status.", ch->name);
    echo_to_all(AT_MAGIC, buf, ECHOTAR_ALL);
    act(AT_MAGIC, "$n has transended back to their former status.", ch, NULL, NULL, TO_ROOM);
    act(AT_MAGIC, "You transend back to your former status.", ch, NULL, NULL, TO_CHAR);
    return;
  }
  return;
}
