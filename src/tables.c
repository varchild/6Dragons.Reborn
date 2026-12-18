 /***************************************************************************
 * - Chronicles Copyright 2001, 2002 by Brad Ensley (Orion Elder)          *
 * - SMAUG 1.4  Copyright 1994, 1995, 1996, 1998 by Derek Snider           *
 * - Merc  2.1  Copyright 1992, 1993 by Michael Chastain, Michael Quan,    *
 *   and Mitchell Tse.                                                     *
 * - DikuMud    Copyright 1990, 1991 by Sebastian Hammer, Michael Seifert, *
 *   Hans-Henrik Stærfeldt, Tom Madsen, and Katja Nyboe.                   *
 ***************************************************************************
 * - Table load/save module                                                *
 ***************************************************************************/

#include <limits.h>
#include <string.h>
#include "h/checked_numeric.h"
#include "h/definition_publication.h"
#include "h/skill_creation.h"
#include "h/social_limits.h"
#include "h/mud.h"
#include "h/files.h"
#include "h/languages.h"
#include "h/key.h"
#include "h/city.h"

/* global variables */
int                     top_sn;
int                     top_herb;

SKILLTYPE              *skill_table[MAX_SKILL];
SKILLTYPE              *herb_table[MAX_HERB];
SKILLTYPE              *disease_table[MAX_DISEASE];

LANG_DATA              *first_lang;
LANG_DATA              *last_lang;

const char             *const skill_tname[] = { "unknown", "Spell", "Skill", "Weapon", "Tongue", "Ability", "Unused", "Song" };

/* Function used by qsort to sort skills */
int skill_comp(SKILLTYPE ** sk1, SKILLTYPE ** sk2)
{
  SKILLTYPE              *skill1 = (*sk1);
  SKILLTYPE              *skill2 = (*sk2);

  if(!skill1 && !skill2)
    return 0;
  if(!skill1 && skill2)
    return 1;
  if(skill1 && !skill2)
    return -1;
  if(skill1->type < skill2->type)
    return -1;
  if(skill1->type > skill2->type)
    return 1;
  return strcmp(skill1->name, skill2->name);
}

/* Sort the skill table with qsort */
void sort_skill_table()
{
  log_string("Sorting skill table...");
  qsort(&skill_table[1], top_sn - 1, sizeof(SKILLTYPE *), (int (*)(const void *, const void *))skill_comp);
}

/* Remap slot numbers to sn values */
void remap_slot_numbers()
{
  SKILLTYPE              *skill;
  SMAUG_AFF              *aff;
  char                    tmp[32];
  int                     sn;

  log_string("Remapping slots to sns");
  for(sn = 0; sn < top_sn; sn++)
  {
    if((skill = skill_table[sn]) != NULL)
    {
      for(aff = skill->affects; aff; aff = aff->next)
        if(aff->location == APPLY_WEAPONSPELL || aff->location == APPLY_WEARSPELL || aff->location == APPLY_REMOVESPELL || aff->location == APPLY_STRIPSN || aff->location == APPLY_RECURRINGSPELL)
        {
          int slot;
          if(!aff->modifier || !checked_numeric::parse(aff->modifier, slot) || slot < -1 || slot > SHRT_MAX)
          {
            bug("Invalid affect slot on %s", skill->name);
            exit(EXIT_FAILURE);
          }
          snprintf(tmp, 32, "%d", slot_lookup(slot));
          STRFREE(aff->modifier);
          aff->modifier = STRALLOC(tmp);
        }
    }
  }
}

/* 
void fwrite_skill( FILE * fpout, SKILLTYPE * skill )
{
    SMAUG_AFF              *aff;
    int                     modifier;

    fprintf( fpout, "Name         %s~\n", skill->name );
    fprintf( fpout, "Type         %s\n", skill_tname[skill->type] );
    fprintf( fpout, "Info         %d\n", skill->info );
    fprintf( fpout, "Flags        %s\n", print_bitvector( &skill->flags ) );
    if ( skill->target )
        fprintf( fpout, "Target       %d\n", skill->target );
    if ( skill->minimum_position )
        fprintf( fpout, "Minpos       %d\n", skill->minimum_position + 100 );
    if ( skill->min_dist )
        fprintf( fpout, "Min_dist     %d\n", skill->min_dist );
    if ( skill->max_dist )
        fprintf( fpout, "Max_dist     %d\n", skill->max_dist );
    if ( skill->spell_sector )
        fprintf( fpout, "Ssector      %d\n", skill->spell_sector );
    if ( skill->saves )
        fprintf( fpout, "Saves        %d\n", skill->saves );
    if ( skill->slot )
        fprintf( fpout, "Slot         %d\n", skill->slot );
    if ( skill->min_mana )
        fprintf( fpout, "Mana         %d\n", skill->min_mana );
    if ( skill->beats )
        fprintf( fpout, "Rounds       %d\n", skill->beats );
    if ( skill->range )
        fprintf( fpout, "Range        %d\n", skill->range );
    if ( skill->skill_fun )
        fprintf( fpout, "Code         %s\n", skill_name( skill->skill_fun ) );
    else if ( skill->spell_fun )
        fprintf( fpout, "Code         %s\n", spell_name( skill->spell_fun ) );
    if ( VLD_STR( skill->noun_damage ) )
        fprintf( fpout, "Dammsg       %s~\n", skill->noun_damage );
    if ( VLD_STR( skill->msg_off ) )
        fprintf( fpout, "Wearoff      %s~\n", skill->msg_off );
    if ( VLD_STR( skill->hit_char ) )
        fprintf( fpout, "Hitchar      %s~\n", skill->hit_char );
    if ( VLD_STR( skill->hit_vict ) )
        fprintf( fpout, "Hitvict      %s~\n", skill->hit_vict );
    if ( VLD_STR( skill->hit_room ) )
        fprintf( fpout, "Hitroom      %s~\n", skill->hit_room );
    if ( VLD_STR( skill->hit_dest ) )
        fprintf( fpout, "Hitdest      %s~\n", skill->hit_dest );
    if ( VLD_STR( skill->miss_char ) )
        fprintf( fpout, "Misschar     %s~\n", skill->miss_char );
    if ( VLD_STR( skill->miss_vict ) )
        fprintf( fpout, "Missvict     %s~\n", skill->miss_vict );
    if ( VLD_STR( skill->miss_room ) )
        fprintf( fpout, "Missroom     %s~\n", skill->miss_room );
    if ( VLD_STR( skill->die_char ) )
        fprintf( fpout, "Diechar      %s~\n", skill->die_char );
    if ( VLD_STR( skill->die_vict ) )
        fprintf( fpout, "Dievict      %s~\n", skill->die_vict );
    if ( VLD_STR( skill->die_room ) )
        fprintf( fpout, "Dieroom      %s~\n", skill->die_room );
    if ( VLD_STR( skill->imm_char ) )
        fprintf( fpout, "Immchar      %s~\n", skill->imm_char );
    if ( VLD_STR( skill->imm_vict ) )
        fprintf( fpout, "Immvict      %s~\n", skill->imm_vict );
    if ( VLD_STR( skill->imm_room ) )
        fprintf( fpout, "Immroom      %s~\n", skill->imm_room );
    if ( VLD_STR( skill->dice ) )
        fprintf( fpout, "Dice         %s~\n", skill->dice );
    if ( skill->value )
        fprintf( fpout, "Value        %d\n", skill->value );
    if ( skill->difficulty )
        fprintf( fpout, "Difficulty   %d\n", skill->difficulty );
    if ( skill->participants )
        fprintf( fpout, "Participants %d\n", skill->participants );
    if ( VLD_STR( skill->components ) )
        fprintf( fpout, "Components   %s~\n", skill->components );
    if ( VLD_STR( skill->teachers ) )
        fprintf( fpout, "Teachers     %s~\n", skill->teachers );
    if ( skill->verbal )
        fprintf( fpout, "Verbal       %d\n", skill->verbal );
    if ( skill->somatic )
        fprintf( fpout, "Somatic      %d\n", skill->somatic );
    for ( aff = skill->affects; aff; aff = aff->next ) {
        fprintf( fpout, "Affect       '%s' %d ", aff->duration, aff->location );
             if ( aff->modifier ) {
           modifier = atoi( aff->modifier );  
        if ( ( aff->location == APPLY_WEAPONSPELL || aff->location == APPLY_WEARSPELL
               || aff->location == APPLY_REMOVESPELL || aff->location == APPLY_STRIPSN
               || aff->location == APPLY_RECURRINGSPELL ) && IS_VALID_SN( modifier ) )
            fprintf( fpout, "'%d' ", skill_table[modifier]->slot );
        else
            fprintf( fpout, "'%s' ", aff->modifier );
        fprintf( fpout, "%d\n", aff->bitvector );
         }  
         else
          fprintf( fpout, "%s", "'' " );
        fprintf( fpout, "%d\n", aff->bitvector );
              // END OF AURIN FIX
    }
    int                     y;
    int                     min = 1000;

    for ( y = 0; y < MAX_CLASS; y++ )
        if ( skill->skill_level[y] < min )
            min = skill->skill_level[y];
    fprintf( fpout, "Minlevel     %d\n", min );
    min = 1000;
    for ( y = 0; y < MAX_RACE; y++ )
        if ( skill->race_level[y] < min )
            min = skill->race_level[y];
    fprintf( fpout, "End\n\n" );
}
*/

/* Write skill data to a file */
static bool fwrite_skill(FILE * fpout, SKILLTYPE * skill, bool is_herb)
{
  SMAUG_AFF              *aff;
  int                     modifier;

  fprintf(fpout, "Name         %s~\n", skill->name);
  fprintf(fpout, "Type         %s\n", skill_tname[skill->type]);
  fprintf(fpout, "Info         %d\n", skill->info);
  fprintf(fpout, "Flags        %s\n", print_bitvector(&skill->flags));
  if(skill->target)
    fprintf(fpout, "Target       %d\n", skill->target);
  if(skill->minimum_position)
    fprintf(fpout, "Minpos       %d\n", skill->minimum_position + 100);
  if(skill->min_dist)
    fprintf(fpout, "Min_dist     %d\n", skill->min_dist);
  if(skill->max_dist)
    fprintf(fpout, "Max_dist     %d\n", skill->max_dist);
  if(skill->spell_sector)
    fprintf(fpout, "Ssector      %d\n", skill->spell_sector);
  if(skill->saves)
    fprintf(fpout, "Saves        %d\n", skill->saves);
  if(skill->slot)
    fprintf(fpout, "Slot         %d\n", skill->slot);
  if(skill->min_mana)
    fprintf(fpout, "Mana         %d\n", skill->min_mana);
  if(skill->beats)
    fprintf(fpout, "Rounds       %d\n", skill->beats);
  if(skill->range)
    fprintf(fpout, "Range        %d\n", skill->range);
  if(skill->skill_fun)
    fprintf(fpout, "Code         %s\n", skill_name(skill->skill_fun));
  else if(skill->spell_fun)
    fprintf(fpout, "Code         %s\n", spell_name(skill->spell_fun));
  if(VLD_STR(skill->noun_damage))
    fprintf(fpout, "Dammsg       %s~\n", skill->noun_damage);
  if(VLD_STR(skill->msg_off))
    fprintf(fpout, "Wearoff      %s~\n", skill->msg_off);
  if(VLD_STR(skill->hit_char))
    fprintf(fpout, "Hitchar      %s~\n", skill->hit_char);
  if(VLD_STR(skill->hit_vict))
    fprintf(fpout, "Hitvict      %s~\n", skill->hit_vict);
  if(VLD_STR(skill->hit_room))
    fprintf(fpout, "Hitroom      %s~\n", skill->hit_room);
  if(VLD_STR(skill->hit_dest))
    fprintf(fpout, "Hitdest      %s~\n", skill->hit_dest);
  if(VLD_STR(skill->miss_char))
    fprintf(fpout, "Misschar     %s~\n", skill->miss_char);
  if(VLD_STR(skill->miss_vict))
    fprintf(fpout, "Missvict     %s~\n", skill->miss_vict);
  if(VLD_STR(skill->miss_room))
    fprintf(fpout, "Missroom     %s~\n", skill->miss_room);
  if(VLD_STR(skill->die_char))
    fprintf(fpout, "Diechar      %s~\n", skill->die_char);
  if(VLD_STR(skill->die_vict))
    fprintf(fpout, "Dievict      %s~\n", skill->die_vict);
  if(VLD_STR(skill->die_room))
    fprintf(fpout, "Dieroom      %s~\n", skill->die_room);
  if(VLD_STR(skill->imm_char))
    fprintf(fpout, "Immchar      %s~\n", skill->imm_char);
  if(VLD_STR(skill->imm_vict))
    fprintf(fpout, "Immvict      %s~\n", skill->imm_vict);
  if(VLD_STR(skill->imm_room))
    fprintf(fpout, "Immroom      %s~\n", skill->imm_room);
  if(VLD_STR(skill->dice))
    fprintf(fpout, "Dice         %s~\n", skill->dice);
  if(skill->value)
    fprintf(fpout, "Value        %d\n", skill->value);
  if(skill->difficulty)
    fprintf(fpout, "Difficulty   %d\n", skill->difficulty);
  if(skill->participants)
    fprintf(fpout, "Participants %d\n", skill->participants);
  if(VLD_STR(skill->components))
    fprintf(fpout, "Components   %s~\n", skill->components);
  if(VLD_STR(skill->teachers))
    fprintf(fpout, "Teachers     %s~\n", skill->teachers);
  if(skill->verbal)
    fprintf(fpout, "Verbal       %d\n", skill->verbal);
  if(skill->somatic)
    fprintf(fpout, "Somatic      %d\n", skill->somatic);
  for(aff = skill->affects; aff; aff = aff->next)
  {
    fprintf(fpout, "Affect       '%s' %d ", aff->duration, aff->location);
    if(aff->modifier)
    {
      if(!is_herb && (aff->location == APPLY_WEAPONSPELL || aff->location == APPLY_WEARSPELL
          || aff->location == APPLY_REMOVESPELL || aff->location == APPLY_STRIPSN || aff->location == APPLY_RECURRINGSPELL))
      {
        if(!checked_numeric::parse(aff->modifier, modifier) || modifier < -1 || modifier >= top_sn
           || (modifier >= 0 && (!IS_VALID_SN(modifier) || skill_table[modifier]->slot <= 0)))
        {
          bug("Unserializable affect reference on %s", skill->name);
          return false;
        }
        fprintf(fpout, "'%d' ", modifier < 0 ? -1 : skill_table[modifier]->slot);
      }
      else
        fprintf(fpout, "'%s' ", aff->modifier);
    }
    else
      fprintf(fpout, "%s", "'' ");
    fprintf(fpout, "%d\n", aff->bitvector);
  }
  if(is_herb)
  {
    int                     y;
    int                     min = 1000;

    for(y = 0; y < MAX_CLASS; y++)
      if(skill_assignment(skill, ASSIGN_CLASS, y).level < min)
        min = skill_assignment(skill, ASSIGN_CLASS, y).level;
    fprintf(fpout, "Minlevel     %d\n", min);
  }
  else
  {
    fprintf(fpout, "Minlevel     %d\n", skill->min_level);
    fprintf(fpout, "AdminOnly    %d\n", skill->admin_only ? 1 : 0);
  }
  fprintf(fpout, "End\n\n");
  return !ferror(fpout);
}

/* Save the skill table to disk */
bool save_skill_table()
{
  int                     x;
  FILE                   *fpout;

  definition_publication::Output output(SKILL_FILE);
  if((fpout = output.get()) == NULL)
  {
    perror(SKILL_FILE);
    bug("%s Cannot open %s for writting", __FUNCTION__, SKILL_FILE);
    return false;
  }
  for(x = 0; x < top_sn; x++)
  {
    if(!skill_table[x] || !skill_creation::available<SKILLTYPE>(skill_table, x, skill_table[x]->name, nullptr, true)) return false;
    fprintf(fpout, "#SKILL\n");
    if(!fwrite_skill(fpout, skill_table[x], FALSE)) return false;
  }
  fprintf(fpout, "#END\n");
  return output.finish();
}

/* Save the herb table to disk */
bool save_herb_table()
{
  int                     x;
  FILE                   *fpout;

  definition_publication::Output output(HERB_FILE);
  if((fpout = output.get()) == NULL)
  {
    bug("%s Cannot open %s for writting", __FUNCTION__, HERB_FILE);
    perror(HERB_FILE);
    return false;
  }
  for(x = 0; x < top_herb; x++)
  {
    if(!herb_table[x] || !skill_creation::available(herb_table, x, herb_table[x]->name)) return false;
    fprintf(fpout, "#HERB\n");
    if(!fwrite_skill(fpout, herb_table[x], TRUE)) return false;
  }
  fprintf(fpout, "#END\n");
  return output.finish();
}

/* Save the socials to disk */
static constexpr const char *xsocial_file = SYSTEM_DIR "xsocials.dat";
static bool xsocial_load_failed;

bool valid_ordinary_social_name(const char *name)
{
  if(!VLD_STR(name) || strlen(name) >= MIL || !social_text::safe_bytes(name)
     || strpbrk(name, " \t\r\n$~") || find_xsocial(name)) return false;
  for(auto *head : command_hash)
    for(auto *cmd = head; cmd; cmd = cmd->next)
      if(!str_cmp(name, cmd->name) && !(!str_cmp(name, "beckon") && cmd->do_fun == do_beckon)
         && !(!str_cmp(name, "gratz") && cmd->do_fun == do_gratz)) return false;
  return true;
}

static bool complete_social(const SOCIALTYPE *entry, bool extended)
{
  if(!(extended ? valid_xsocial_name(entry->name) : valid_ordinary_social_name(entry->name))) return false;
  return social_text::complete_messages(*entry, extended);
}

bool save_socials(bool extended)
{
  if(extended && xsocial_load_failed) return false;
  auto **buckets = extended ? xsocial_index : social_index;
  const char *path = extended ? xsocial_file : SOCIAL_FILE;
  for(int i = 0; i < 27; ++i)
    for(auto *entry = buckets[i]; entry; entry = entry->next)
      if(!complete_social(entry, extended)) return false;
  definition_publication::Output output(path);
  FILE                   *fpout;
  SOCIALTYPE             *social;
  int                     x;

  if((fpout = output.get()) == NULL)
  {
    bug("Cannot open %s for writing", path);
    perror(path);
    return false;
  }
  for(x = 0; x < 27; x++)
  {
    for(social = buckets[x]; social; social = social->next)
    {
      if(!VLD_STR(social->name))
      {
        bug("Save_socials: blank social in hash bucket %d", x);
        continue;
      }
      fprintf(fpout, "#SOCIAL\n");
      fprintf(fpout, "Name        %s~\n", social->name);
      if(VLD_STR(social->char_no_arg))
        fprintf(fpout, "CharNoArg   %s~\n", social->char_no_arg);
      if(VLD_STR(social->others_no_arg))
        fprintf(fpout, "OthersNoArg %s~\n", social->others_no_arg);
      if(VLD_STR(social->char_found))
        fprintf(fpout, "CharFound   %s~\n", social->char_found);
      if(VLD_STR(social->others_found))
        fprintf(fpout, "OthersFound %s~\n", social->others_found);
      if(VLD_STR(social->vict_found))
        fprintf(fpout, "VictFound   %s~\n", social->vict_found);
      if(VLD_STR(social->char_auto))
        fprintf(fpout, "CharAuto    %s~\n", social->char_auto);
      if(VLD_STR(social->others_auto))
        fprintf(fpout, "OthersAuto  %s~\n", social->others_auto);
      fprintf(fpout, "End\n\n");
    }
  }
  fprintf(fpout, "#END\n");
  return output.finish();
}

int get_skill(char *skilltype)
{
  if(!str_cmp(skilltype, "Spell"))
    return SKILL_SPELL;
  if(!str_cmp(skilltype, "Skill"))
    return SKILL_SKILL;
  if(!str_cmp(skilltype, "Weapon"))
    return SKILL_WEAPON;
  if(!str_cmp(skilltype, "Tongue"))
    return SKILL_TONGUE;
  if(!str_cmp(skilltype, "Ability"))
    return SKILL_ABILITY;
  if(!str_cmp(skilltype, "Racial"))
    return SKILL_ABILITY;
  if(!str_cmp(skilltype, "Song"))
    return SKILL_SONG;

  return SKILL_UNKNOWN;
}

/* Save the commands to disk
 * Added flags Aug 25, 1997 --Shaddai
 */
bool save_commands()
{
  FILE                   *fpout;
  CMDTYPE                *command;
  int                     x;

  definition_publication::Output output(COMMAND_FILE);
  if((fpout = output.get()) == NULL)
  {
    bug("Cannot open %s for writing", COMMAND_FILE);
    perror(COMMAND_FILE);
    return false;
  }
  for(x = 0; x < 126; x++)
  {
    for(command = command_hash[x]; command; command = command->next)
    {
      if(!VLD_STR(command->name))
      {
        bug("Save_commands: blank command in hash bucket %d", x);
        return false;
      }
      fprintf(fpout, "#COMMAND\n");
      fprintf(fpout, "Name        %s~\n", command->name);
      fprintf(fpout, "Code        %s\n", skill_name(command->do_fun));
      if(command->position < 100)
        fprintf(fpout, "Position    %d\n", command->position + 100);
      else
        fprintf(fpout, "Position    %d\n", command->position);
      fprintf(fpout, "Level       %d\n", command->level);
      fprintf(fpout, "CShow       %d\n", command->cshow);
      fprintf(fpout, "Log         %d\n", command->log);
      if(command->flags)
        fprintf(fpout, "Flags       %d\n", command->flags);
      fprintf(fpout, "End\n\n");
    }
  }
  fprintf(fpout, "#END\n");
  return output.finish();
}


// Boot must not install a definition after a rejected narrowing conversion.
template<class T>
static T definition_number(FILE *fp, const char *key, int low = INT_MIN, int high = INT_MAX)
{
  T value{};
  if(!checked_numeric::read(fp, value, low, high))
  {
    bug("%s: invalid numeric definition field %s", __FUNCTION__, key);
    exit(1);
  }
  return value;
}

SKILLTYPE              *fread_skill(FILE * fp, bool is_herb)
{
  const char             *word;
  bool                    fMatch;
  bool                    got_info = FALSE;
  bool                    got_admin_only = FALSE;
  SKILLTYPE              *skill;
  int                     x;

  CREATE(skill, SKILLTYPE, 1);
  if(!is_herb)
  {
    skill->min_level = 101;
    skill->admin_only = FALSE;
  }
  skill->slot = 0;
  skill->min_mana = 0;
  skill->target = 0;
  skill->skill_fun = NULL;
  skill->spell_fun = NULL;
  skill->spell_sector = 0;

  for(;;)
  {
    word = feof(fp) ? "End" : fread_word(fp);
    fMatch = FALSE;

    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;
      case 'A':
        if(!is_herb && !str_cmp(word, "AdminOnly"))
        {
          const char             *name = skill->name ? skill->name : "(unnamed)";
          int                     c, value;

          if(got_admin_only)
          {
            bug("fread_skill(%s): duplicate AdminOnly record.", name);
            exit(1);
          }

          /* Read exactly one boolean on this line, without consuming the next field. */
          do
            value = getc(fp);
          while(value == ' ' || value == '\t');
          if(value != '0' && value != '1')
          {
            bug("fread_skill(%s): AdminOnly must be 0 or 1.", name);
            exit(1);
          }
          do
            c = getc(fp);
          while(c == ' ' || c == '\t');
          if(c != '\n' && c != '\r')
          {
            bug("fread_skill(%s): AdminOnly must be 0 or 1.", name);
            exit(1);
          }

          skill->admin_only = (value == '1');
          got_admin_only = TRUE;
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Affect"))
        {
          SMAUG_AFF              *aff;

          CREATE(aff, SMAUG_AFF, 1);
          aff->duration = STRALLOC(fread_word(fp));
          if(!checked_numeric::read(fp, aff->location, 0) || aff->location % REVERSE_APPLY >= MAX_APPLY_TYPE)
          {
            bug("%s: invalid skill affect location", __FUNCTION__);
            exit(1);
          }
          aff->modifier = STRALLOC(fread_word(fp));
          if(!checked_numeric::read(fp, aff->bitvector)
             || (got_info && (aff->bitvector < -1 || aff->bitvector >= MAX_AFFECTED_BY || aff->bitvector >= MAX_BITS)))
          {
            bug("%s: invalid skill affect bit", __FUNCTION__);
            exit(1);
          }
          if(!got_info)
          {
            for(x = 0; x < 32; x++)
            {
              if(IS_SET(aff->bitvector, 1U << x))
              {
                aff->bitvector = x;
                break;
              }
            }
            if(x == 32)
              aff->bitvector = -1;
          }
          aff->next = skill->affects;
          skill->affects = aff;
          fMatch = TRUE;
          break;
        }
        break;
      case 'C':
        if(!str_cmp(word, "Class"))
        {
          if(!read_inline_skill_assignment(fp, skill, ASSIGN_CLASS))
            bug("%s: invalid Class assignment", __FUNCTION__);
          fMatch = TRUE;
          break;
        }
        // Added in support for second and third classes here. -Taon
        if(!str_cmp(word, "Secondclass"))
        {
          if(!read_inline_skill_assignment(fp, skill, ASSIGN_CLASS))
            bug("%s: invalid Secondclass assignment", __FUNCTION__);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Thirdclass"))
        {
          if(!read_inline_skill_assignment(fp, skill, ASSIGN_CLASS))
            bug("%s: invalid Thirdclass assignment", __FUNCTION__);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Code"))
        {
          SPELL_FUN              *spellfun;
          DO_FUN                 *dofun;
          char                   *w = fread_word(fp);

          fMatch = TRUE;
          if((spellfun = spell_function(w)) != spell_notfound)
          {
            skill->spell_fun = spellfun;
            skill->skill_fun = NULL;
          }
          else if((dofun = skill_function(w)) != skill_notfound)
          {
            skill->skill_fun = dofun;
            skill->spell_fun = NULL;
          }
          else
          {
            bug("fread_skill: unknown skill/spell %s", w);
            skill->spell_fun = spell_null;
          }
          break;
        }
        KEY("Code", skill->spell_fun, spell_function(fread_word(fp)));
        KEY("Components", skill->components, fread_string(fp));
        break;
      case 'D':
        KEY("Dammsg", skill->noun_damage, fread_string(fp));
        KEY("Dice", skill->dice, fread_string(fp));
        KEY("Diechar", skill->die_char, fread_string(fp));
        KEY("Dieroom", skill->die_room, fread_string(fp));
        KEY("Dievict", skill->die_vict, fread_string(fp));
        KEY("Difficulty", skill->difficulty, definition_number<decltype(skill->difficulty)>(fp, word, 0, 127));
        break;
      case 'E':
        if(!str_cmp(word, "End"))
        {
          if(skill->saves != 0 && SPELL_SAVE(skill) == SE_NONE)
          {
            bug("fread_skill(%s):  Has saving throw (%d) with no saving effect.", skill->name, skill->saves);
            SET_SSAV(skill, SE_NEGATE);
          }
          return skill;
        }
        break;
      case 'F':
        if(!str_cmp(word, "Flags"))
        {
          skill->flags = fread_bitvector(fp);
          fMatch = TRUE;
          break;
        }
        break;
      case 'G':
        break;
      case 'H':
        KEY("Hitchar", skill->hit_char, fread_string(fp));
        KEY("Hitdest", skill->hit_dest, fread_string(fp));
        KEY("Hitroom", skill->hit_room, fread_string(fp));
        KEY("Hitvict", skill->hit_vict, fread_string(fp));
        break;
      case 'I':
        KEY("Immchar", skill->imm_char, fread_string(fp));
        KEY("Immroom", skill->imm_room, fread_string(fp));
        KEY("Immvict", skill->imm_vict, fread_string(fp));
        if(!str_cmp(word, "Info"))
        {
          skill->info = definition_number<decltype(skill->info)>(fp, word);
          got_info = TRUE;
          fMatch = TRUE;
          break;
        }
        break;
      case 'M':
        KEY("Mana", skill->min_mana, definition_number<decltype(skill->min_mana)>(fp, word, 0, SHRT_MAX));
        if(!str_cmp(word, "Minlevel"))
        {
          if(is_herb)
            fread_to_eol(fp);
          else
            skill->min_level = definition_number<decltype(skill->min_level)>(fp, word, 0, MAX_LEVEL);
          fMatch = TRUE;
          break;
        }

        if(!str_cmp(word, "Max_dist"))
        {
          skill->max_dist = definition_number<decltype(skill->max_dist)>(fp, word, 0, SHRT_MAX);
          fMatch = TRUE;
          break;
        }

        if(!str_cmp(word, "Min_dist"))
        {
          skill->min_dist = definition_number<decltype(skill->min_dist)>(fp, word, 0, SHRT_MAX);
          fMatch = TRUE;
          break;
        }

        if(!str_cmp(word, "Minpos"))
        {
          fMatch = TRUE;
          skill->minimum_position = definition_number<decltype(skill->minimum_position)>(fp, word, 0, 100 + POS_DRAG);
          if(skill->minimum_position < 100)
          {
            switch (skill->minimum_position)
            {
              default:
              case 0:
              case 1:
              case 2:
              case 3:
              case 4:
                break;
              case 5:
                skill->minimum_position = 6;
                break;
              case 6:
                skill->minimum_position = 8;
                break;
              case 7:
                skill->minimum_position = 9;
                break;
              case 8:
                skill->minimum_position = 12;
                break;
              case 9:
                skill->minimum_position = 13;
                break;
              case 10:
                skill->minimum_position = 14;
                break;
              case 11:
                skill->minimum_position = 15;
                break;
            }
          }
          else
            skill->minimum_position -= 100;
          break;
        }
        KEY("Misschar", skill->miss_char, fread_string(fp));
        KEY("Missroom", skill->miss_room, fread_string(fp));
        KEY("Missvict", skill->miss_vict, fread_string(fp));
        break;
      case 'N':
        if(!str_cmp(word, "Name") && skill->name)
        {
          bug("Duplicate Name field on %s", skill->name);
          exit(EXIT_FAILURE);
        }
        KEY("Name", skill->name, fread_string(fp));
        break;
      case 'P':
        KEY("Participants", skill->participants, definition_number<decltype(skill->participants)>(fp, word, 0, 127));
        break;
      case 'R':
        KEY("Range", skill->range, definition_number<decltype(skill->range)>(fp, word, 0, SHRT_MAX));
        KEY("Rounds", skill->beats, definition_number<decltype(skill->beats)>(fp, word, 0, SHRT_MAX));
        if(!str_cmp(word, "Race"))
        {
          if(!read_inline_skill_assignment(fp, skill, ASSIGN_RACE))
            bug("%s: invalid Race assignment", __FUNCTION__);
          fMatch = TRUE;
          break;
        }
        break;
      case 'S':
        KEY("Saves", skill->saves, definition_number<decltype(skill->saves)>(fp, word, 0, 127));
        KEY("Slot", skill->slot, definition_number<decltype(skill->slot)>(fp, word, 0, SHRT_MAX));
        KEY("Somatic", skill->somatic, definition_number<decltype(skill->somatic)>(fp, word, 0, 1));
        KEY("Ssector", skill->spell_sector, definition_number<decltype(skill->spell_sector)>(fp, word));
        break;
      case 'T':
        KEY("Target", skill->target, definition_number<decltype(skill->target)>(fp, word, 0, TAR_OBJ_INV));
        KEY("Teachers", skill->teachers, fread_string(fp));
        KEY("Type", skill->type, get_skill(fread_word(fp)));
        break;
      case 'V':
        KEY("Value", skill->value, definition_number<decltype(skill->value)>(fp, word));
        KEY("Verbal", skill->verbal, definition_number<decltype(skill->verbal)>(fp, word, 0, 1));
        break;
      case 'W':
        KEY("Wearoff", skill->msg_off, fread_string(fp));
        break;
    }
    if(!fMatch)
    {
      bug("%s: no match: %s", __FUNCTION__, word);
      fread_to_eol(fp);
    }
  }
}

void load_skill_table()
{
  FILE                   *fp;

  if((fp = FileOpen(SKILL_FILE, "r")) != NULL)
  {
    top_sn = 0;
    for(;;)
    {
      char                    letter;
      char                   *word;

      letter = fread_letter(fp);
      if(letter == '*')
      {
        fread_to_eol(fp);
        continue;
      }

      if(letter != '#')
      {
        bug("%s", "Load_skill_table: # not found.");
        break;
      }

      word = fread_word(fp);
      if(!str_cmp(word, "SKILL"))
      {
        if(top_sn >= MAX_SKILL)
        {
          bug("load_skill_table: more skills than MAX_SKILL %d", MAX_SKILL);
          exit(EXIT_FAILURE);
        }
        auto *skill = fread_skill(fp, FALSE);
        if(!skill_creation::append(skill_table, top_sn, skill, false))
        {
          bug("Invalid or duplicate skill at index %d", top_sn);
          exit(EXIT_FAILURE);
        }
        continue;
      }
      else if(!str_cmp(word, "END"))
        break;
      else
      {
        bug("%s", "Load_skill_table: bad section.");
        continue;
      }
    }
    FileClose(fp);
  }
  else
  {
    perror(SKILL_FILE);
    bug("%s", "Cannot open skills.dat");
    exit(0);
  }
}

void load_herb_table()
{
  FILE                   *fp;

  if((fp = FileOpen(HERB_FILE, "r")) != NULL)
  {
    top_herb = 0;
    for(;;)
    {
      char                    letter;
      char                   *word;

      letter = fread_letter(fp);
      if(letter == '*')
      {
        fread_to_eol(fp);
        continue;
      }

      if(letter != '#')
      {
        bug("%s", "Load_herb_table: # not found.");
        break;
      }

      word = fread_word(fp);
      if(!str_cmp(word, "HERB"))
      {
        if(top_herb >= MAX_HERB)
        {
          bug("load_herb_table: more herbs than MAX_HERB %d", MAX_HERB);
          exit(EXIT_FAILURE);
        }
        auto *skill = fread_skill(fp, TRUE);
        if(!skill_creation::append(herb_table, top_herb, skill, true))
        {
          bug("Invalid or duplicate herb at index %d", top_herb);
          exit(EXIT_FAILURE);
        }
        continue;
      }
      else if(!str_cmp(word, "END"))
        break;
      else
      {
        bug("%s", "Load_herb_table: bad section.");
        continue;
      }
    }
    FileClose(fp);
  }
  else
  {
    bug("%s", "Cannot open herbs.dat");
    exit(0);
  }
}

static bool fread_social(FILE *fp, bool extended)
{
  SOCIALTYPE *social;
  CREATE(social, SOCIALTYPE, 1);
  struct Field { const char *key; char **slot; };
  Field fields[] = {{"Name", &social->name}, {"CharNoArg", &social->char_no_arg},
                    {"OthersNoArg", &social->others_no_arg}, {"CharFound", &social->char_found},
                    {"OthersFound", &social->others_found}, {"VictFound", &social->vict_found},
                    {"CharAuto", &social->char_auto}, {"OthersAuto", &social->others_auto}};
  char key[32] = {};
  while(fscanf(fp, "%31s", key) == 1)
  {
    if(key[0] == '*') { fread_to_eol(fp); continue; }
    if(!str_cmp(key, "End"))
    {
      if(!VLD_STR(social->name) || !VLD_STR(social->char_no_arg)) break;
      if(!complete_social(social, extended)) break;
      auto **buckets = extended ? xsocial_index : social_index;
      for(int i = 0; i < 27; ++i)
        for(auto *entry = buckets[i]; entry; entry = entry->next)
          if(!str_cmp(entry->name, social->name))
          {
            bug("%s: duplicate social name", __FUNCTION__);
            free_social(social);
            return false;
          }
      add_social(social, extended);
      return true;
    }
    char **slot = nullptr;
    for(const auto &field : fields)
      if(!str_cmp(field.key, key)) slot = field.slot;
    std::string text;
    if(!slot || *slot || !social_text::field(fp, text, slot == &social->name ? MIL - 1 : MAX_SOCIAL_TEMPLATE_BYTES)
       || text.empty()) break;
    if(slot == &social->name)
    {
      if(!social_text::safe_bytes(text) || text.find_first_of(" \t\r\n") != std::string::npos) break;
    }
    else if(!social_text::valid_template(text, slot != &social->char_no_arg && slot != &social->others_no_arg)) break;
    *slot = STRALLOC(text.c_str());
  }
  bug("Rejected social %s at field %s; stopping social load", social->name ? social->name : "(unnamed)", key);
  free_social(social);
  return false;
}

static void load_xsocials()
{
  FILE *fp = FileOpen(xsocial_file, "r");
  if(!fp) { log_string("Optional xsocial registry unavailable; no private socials loaded."); return; }
  char section[32];
  bool complete = false;
  while(fscanf(fp, "%31s", section) == 1)
  {
    if(section[0] == '*') { fread_to_eol(fp); continue; }
    if(!str_cmp(section, "#END"))
    {
      complete = fscanf(fp, "%31s", section) == EOF && !ferror(fp);
      break;
    }
    if(str_cmp(section, "#SOCIAL") || !fread_social(fp, true)) break;
  }
  FileClose(fp);
  if(complete) return;
  xsocial_load_failed = true;
  bug("Invalid xsocial registry: disabled until corrected and reloaded");
  for(auto &head : xsocial_index)
    while(head)
    {
      auto *removed = head;
      head = removed->next;
      free_social(removed);
    }
}

void load_socials()
{
  FILE                   *fp;

  if((fp = FileOpen(SOCIAL_FILE, "r")) != NULL)
  {
    bool complete = false;
    for(;;)
    {
      char                    letter;
      char                   *word;

      letter = fread_letter(fp);
      if(letter == '*')
      {
        fread_to_eol(fp);
        continue;
      }

      if(letter != '#')
      {
        bug("%s", "Load_socials: # not found.");
        break;
      }

      word = fread_word(fp);
      if(!str_cmp(word, "SOCIAL"))
      {
        if(!fread_social(fp, false)) break;
        continue;
      }
      else if(!str_cmp(word, "END"))
      {
        char trailing[2];
        complete = fscanf(fp, "%1s", trailing) == EOF && !ferror(fp);
        break;
      }
      else
      {
        bug("%s", "Load_socials: bad section.");
        break;
      }
    }
    FileClose(fp);
    if(!complete)
    {
      bug("%s", "Refusing to publish an incomplete ordinary social registry");
      exit(1);
    }
  }
  else
  {
    bug("%s", "Cannot open socials.dat");
    exit(0);
  }
  load_xsocials();
}

/*
 *  Added the flags Aug 25, 1997 --Shaddai
 */

void fread_command(FILE * fp)
{
  const char             *word;
  bool                    fMatch;
  CMDTYPE                *command;

  CREATE(command, CMDTYPE, 1);
  command->lag_count = 0; /* can't have caused lag yet... FB */
  command->flags = 0; /* Default to no flags set */
  command->cshow = 1; /* Default to command shown - Zarius */

  for(;;)
  {
    word = feof(fp) ? "End" : fread_word(fp);
    fMatch = FALSE;

    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;

      case 'C':
        KEY("Code", command->do_fun, skill_function(fread_word(fp)));
        KEY("CShow", command->cshow, definition_number<decltype(command->cshow)>(fp, word, 0, 1));
        break;

      case 'E':
        if(!str_cmp(word, "End"))
        {
          if(!command->name)
          {
            bug("%s", "Fread_command: Name not found");
            free_command(command);
            return;
          }
          if(!command->do_fun)
          {
            bug("%s", "Fread_command: Function not found");
            free_command(command);
            return;
          }
          add_command(command);
          return;
        }
        break;

      case 'F':
        KEY("Flags", command->flags, definition_number<decltype(command->flags)>(fp, word));
        break;

      case 'L':
        KEY("Level", command->level, definition_number<decltype(command->level)>(fp, word, 0, MAX_LEVEL));
        KEY("Log", command->log, definition_number<decltype(command->log)>(fp, word));
        break;

      case 'N':
        KEY("Name", command->name, fread_string(fp));
        break;

      case 'P':
        /*
         * KEY("Position",  command->position,  fread_number(fp)); 
         */
        if(!str_cmp(word, "Position"))
        {
          fMatch = TRUE;
          command->position = definition_number<decltype(command->position)>(fp, word, 0, 100 + POS_DRAG);
          if(command->position < 100)
          {
            switch (command->position)
            {
              default:
              case 0:
              case 1:
              case 2:
              case 3:
              case 4:
                break;
              case 5:
                command->position = 6;
                break;
              case 6:
                command->position = 8;
                break;
              case 7:
                command->position = 9;
                break;
              case 8:
                command->position = 12;
                break;
              case 9:
                command->position = 13;
                break;
              case 10:
                command->position = 14;
                break;
              case 11:
                command->position = 15;
                break;
            }
          }
          else
            command->position -= 100;
          break;
        }
        break;

    }

    if(!fMatch)
    {
      bug("Fread_command: no match: %s", word);
    }
  }
}

void load_commands()
{
  FILE                   *fp;

  if((fp = FileOpen(COMMAND_FILE, "r")) != NULL)
  {
    for(;;)
    {
      char                    letter;
      char                   *word;

      letter = fread_letter(fp);
      if(letter == '*')
      {
        fread_to_eol(fp);
        continue;
      }

      if(letter != '#')
      {
        bug("%s", "Load_commands: # not found.");
        break;
      }

      word = fread_word(fp);
      if(!str_cmp(word, "COMMAND"))
      {
        fread_command(fp);
        continue;
      }
      else if(!str_cmp(word, "END"))
        break;
      else
      {
        bug("%s", "Load_commands: bad section.");
        continue;
      }
    }
    FileClose(fp);
  }
  else
  {
    bug("%s", "Cannot open commands.dat");
    exit(0);
  }

}

/*
 * Tongues / Languages loading/saving functions   -Altrag
 */
void fread_cnv(FILE * fp, LCNV_DATA ** first_cnv, LCNV_DATA ** last_cnv)
{
  LCNV_DATA              *cnv;
  char                    letter;

  for(;;)
  {
    letter = fread_letter(fp);
    if(letter == '~' || letter == EOF)
      break;
    ungetc(letter, fp);
    CREATE(cnv, LCNV_DATA, 1);

    cnv->old = STRALLOC(fread_word(fp));
    cnv->olen = strlen(cnv->old);
    cnv->lnew = STRALLOC(fread_word(fp));
    cnv->nlen = strlen(cnv->lnew);
    fread_to_eol(fp);
    LINK(cnv, *first_cnv, *last_cnv, next, prev);
  }
}

void load_tongues()
{
  FILE                   *fp;
  LANG_DATA              *lng;
  char                   *word;
  char                    letter;

  if(!(fp = FileOpen(TONGUE_FILE, "r")))
  {
    perror("Load_tongues");
    return;
  }
  for(;;)
  {
    letter = fread_letter(fp);
    if(letter == EOF)
      return;
    else if(letter == '*')
    {
      fread_to_eol(fp);
      continue;
    }
    else if(letter != '#')
    {
      bug("Letter '%c' not #.", letter);
      exit(0);
    }
    word = fread_word(fp);
    if(!str_cmp(word, "end"))
      break;
    fread_to_eol(fp);
    CREATE(lng, LANG_DATA, 1);
    if(VLD_STR(word))
      lng->name = STRALLOC(word);
    fread_cnv(fp, &lng->first_precnv, &lng->last_precnv);
    lng->alphabet = fread_string(fp);
    fread_cnv(fp, &lng->first_cnv, &lng->last_cnv);
    fread_to_eol(fp);
    LINK(lng, first_lang, last_lang, next, prev);
  }
  FileClose(fp);
  fp = NULL;
}

void fwrite_langs(void)
{
  FILE                   *fp;
  LANG_DATA              *lng;
  LCNV_DATA              *cnv;

  if(!(fp = FileOpen(TONGUE_FILE, "w")))
  {
    perror("fwrite_langs");
    return;
  }
  for(lng = first_lang; lng; lng = lng->next)
  {
    fprintf(fp, "#%s\n", lng->name);
    for(cnv = lng->first_precnv; cnv; cnv = cnv->next)
      fprintf(fp, "'%s' '%s'\n", cnv->old, cnv->lnew);
    fprintf(fp, "~\n%s~\n", lng->alphabet);
    for(cnv = lng->first_cnv; cnv; cnv = cnv->next)
      fprintf(fp, "'%s' '%s'\n", cnv->old, cnv->lnew);
    fprintf(fp, "\n");
  }
  fprintf(fp, "#end\n\n");
  FileClose(fp);
}

void fread_bank(FILE * fp)
{
  char                    buf[MAX_STRING_LENGTH];
  const char             *word;
  bool                    fMatch;
  BANK_DATA              *bank;

  CREATE(bank, BANK_DATA, 1);
  bank->copper = 0;
  bank->bronze = 0;
  bank->silver = 0;
  bank->gold = 0;
  bank->lastused = 0;
  for(;;)
  {
    word = feof(fp) ? "End" : fread_word(fp);
    fMatch = FALSE;

    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;

      case 'B':
        KEY("Bronze", bank->bronze, fread_number(fp));
        break;

      case 'C':
        KEY("Copper", bank->copper, fread_number(fp));
        break;

      case 'E':
        if(!str_cmp(word, "End"))
        {
          sysdata.scount += 1;

// Look through city files and see if city bank = bank->name in question to protect it from getting deleted - Vladaar

          CITY_DATA              *city;

          for(city = first_city; city; city = city->next)
          {
            if(!str_cmp(bank->name, city->bank))
              bank->lastused = current_time;
          }

          if(!bank->lastused)
            bank->lastused = current_time;
          if(!bank->name)
          {
            bug("Fread_bank: Name not found");
            free_bank(bank);
            return;
          }
          if ( str_cmp( bank->name, "dakar" ) && str_cmp( bank->name, "paleon" ) && str_cmp(bank->name, "forbidden"))
          {
          if((current_time - bank->lastused) / 31622400)
          { /* If not used for 366 days get * rid of it */
            bug("%s: Deleting bank %s because it hasn't been used in at least 366 days.", __FUNCTION__, bank->name);
            return;
          }
          }
          add_bank(bank);
          return;
        }
        break;

      case 'G':
        KEY("Gold", bank->gold, fread_number(fp));
        break;

      case 'L':
        KEY("LastUsed", bank->lastused, fread_time(fp));
        break;

      case 'N':
        KEY("Name", bank->name, fread_string(fp));
        break;

      case 'P':
        KEY("Password", bank->password, fread_string(fp));
        break;

      case 'S':
        KEY("Silver", bank->silver, fread_number(fp));
        break;
    }
    if(!fMatch)
    {
      bug("Fread_bank: no match: %s", word);
      fread_to_eol(fp);
    }
  }
}

void load_bank()
{
  FILE                   *fp;

  if((fp = FileOpen(BANK_FILE, "r")) != NULL)
  {
    for(;;)
    {
      char                    letter;
      char                   *word;

      letter = fread_letter(fp);
      if(letter == '*')
      {
        fread_to_eol(fp);
        continue;
      }

      if(letter != '#')
      {
        bug("Load_bank: # not found.");
        break;
      }

      word = fread_word(fp);
      if(!str_cmp(word, "BANK"))
      {
        fread_bank(fp);
        continue;
      }
      else if(!str_cmp(word, "END"))
        break;
      else
      {
        bug("Load_bank:	bad section.");
        continue;
      }
    }
    FileClose(fp);
  }
  else
  {
    bug("Cannot open	bank.dat");
    exit(0);
  }
}

void save_bank(void)
{
  FILE                   *fpout;
  BANK_DATA              *bank;
  int                     x;

  if(!(fpout = FileOpen(BANK_FILE, "w")))
  {
    bug("Cannot open	bank.dat for writting");
    perror(BANK_FILE);
    return;
  }

  for(x = 0; x < 27; x++)
  {
    for(bank = bank_index[x]; bank; bank = bank->next)
    {
      if(!bank->name || bank->name[0] == '\0')
      {
        bug("Save_bank: blank bank in hash	bucket %d", x);
        continue;
      }
      fprintf(fpout, "#BANK\n");
      fprintf(fpout, "Name        %s~\n", bank->name);
      fprintf(fpout, "Password    %s~\n", bank->password);
      fprintf(fpout, "LastUsed    %ld\n", bank->lastused);
      if(bank->bronze)
        fprintf(fpout, "Bronze      %d\n", bank->bronze);
      if(bank->copper)
        fprintf(fpout, "Copper      %d\n", bank->copper);
      if(bank->gold)
        fprintf(fpout, "Gold        %d\n", bank->gold);
      if(bank->silver)
        fprintf(fpout, "Silver      %d\n", bank->silver);
      fprintf(fpout, "End\n\n");
    }
  }
  fprintf(fpout, "#END\n");
  FileClose(fpout);
}
