 /***************************************************************************
 * - Chronicles Copyright 2001, 2002 by Brad Ensley (Orion Elder)          *
 * - SMAUG 1.4  Copyright 1994, 1995, 1996, 1998 by Derek Snider           *
 * - Merc  2.1  Copyright 1992, 1993 by Michael Chastain, Michael Quan,    *
 *   and Mitchell Tse.                                                     *
 * - DikuMud    Copyright 1990, 1991 by Sebastian Hammer, Michael Seifert, *
 *   Hans-Henrik Stærfeldt, Tom Madsen, and Katja Nyboe.                   *
 ***************************************************************************
 * - Character loading and saving module                                   *
 ***************************************************************************/

#include <ctype.h>
#include <limits.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifndef WIN32
#include <dirent.h>
#include <unistd.h>
#endif
#include <set>
#include <string>
#include <vector>
#include "h/checked_numeric.h"
#include "h/affect_identity.h"
#include "h/mud.h"
#include "h/files.h"
#include "h/hometowns.h"
#include "h/city.h"
#include "h/clans.h"
#include "h/channels.h"
#include "h/languages.h"
#include "h/polymorph.h"
#include "h/key.h"

void                    link_chquest(CHAR_DATA *ch, CHQUEST_DATA * chquest);
MUD_CHANNEL            *find_channel(const char *name);
PKILLED_DATA           *new_pkill(void);
PKILLED_DATA           *has_pkilled(CHAR_DATA *ch, char *name);
void                    combine_affects(OBJ_DATA *obj);


/*
 * Increment with every major format change.
 * Upped to 5 for addition of new Age Setup. -Kayle
 * Upped to 6 for Companion persistence corrections (CoVersion/CoSkill dispatch, validation, independent emission).
 * Upped to 8 for Companion resource backup isolation (CoMaxHit/CoMaxMana/CoMaxMove).
 */
#define SAVEVERSION 8

/*
 * Array to keep track of equipment temporarily.  -Thoric
 */
OBJ_DATA               *save_equipment[MAX_WEAR][MAX_LAYERS];
CHAR_DATA              *quitting_char, *loading_char, *saving_char;

int                     file_ver;

/*
 * Externals
 */
extern FILE            *fpArea;
extern char             strArea[MIL];
extern int              falling;
void                    fwrite_variables(CHAR_DATA *ch, FILE * fp);
void                    fread_variable(CHAR_DATA *ch, FILE * fp);

/*
 * Array of containers read for proper re-nesting of objects.
 */
static OBJ_DATA        *rgObjNest[MAX_NEST];

void reset_object_nesting()
{
  for(auto &item : rgObjNest) item = NULL;
}

/*
 * Local functions.
 */
static bool fwrite_char(CHAR_DATA *ch, FILE *fp, ROOM_INDEX_DATA *room);
static bool fread_char(CHAR_DATA *ch, FILE *fp, bool preload, bool copyover);
void write_corpses      args((CHAR_DATA *ch, char *name, OBJ_DATA *objrem));
void                    removename(char **list, const char *name);

/* Alias code definition */
ALIAS_DATA             *pal;

#ifdef WIN32  /* NJG */
UINT                    timer_code = 0; /* needed to kill the timer */

/* Note: need to include: WINMM.LIB to link to timer functions */
void                    caught_alarm();
void CALLBACK alarm_handler(UINT IDEvent, /* identifies timer event */
                            UINT uReserved, /* not used */
                            DWORD dwUser, /* application-defined instance data */
                            DWORD dwReserved1,  /* not used */
                            DWORD dwReserved2)
{ /* not used */
  caught_alarm();
}

void kill_timer()
{
  if(timer_code)
    timeKillEvent(timer_code);
  timer_code = 0;
}

#endif

/*
 * Un-equip character before saving to ensure proper  -Thoric
 * stats are saved in case of changes to or removal of EQ
 */
void de_equip_char(CHAR_DATA *ch)
{
  OBJ_DATA               *obj;
  int                     x, y;

  for(x = 0; x < MAX_WEAR; x++)
    for(y = 0; y < MAX_LAYERS; y++)
      save_equipment[x][y] = NULL;
  for(obj = ch->first_carrying; obj; obj = obj->next_content)
    if(obj->wear_loc > -1 && obj->wear_loc < MAX_WEAR)
    {
      if(get_trust(ch) >= obj->level || obj->item_type == ITEM_PROJECTILE)
      {
        for(x = 0; x < MAX_LAYERS; x++)
          if(!save_equipment[obj->wear_loc][x])
          {
            save_equipment[obj->wear_loc][x] = obj;
            break;
          }
        if(x == MAX_LAYERS)
        {
          bug("%s had on more than %d layers of clothing in one location (%d): %s", ch->name, MAX_LAYERS, obj->wear_loc, obj->name);
        }
      }
      else
      {
        bug("%s had on %s:  ch->level = %d  obj->level = %d", ch->name, obj->name, ch->level, obj->level);
      }
      unequip_char(ch, obj);
    }
}

/*
 * Re-equip character     -Thoric
 */
void re_equip_char(CHAR_DATA *ch)
{
  int                     x, y;

  for(x = 0; x < MAX_WEAR; x++)
    for(y = 0; y < MAX_LAYERS; y++)
      if(save_equipment[x][y] != NULL)
      {
        if(quitting_char != ch)
          equip_char(ch, save_equipment[x][y], x);
        save_equipment[x][y] = NULL;
      }
      else
        break;
}

short find_old_age(CHAR_DATA *ch)
{
  short                   age;

  if(IS_NPC(ch))
    return -1;

  age = ch->played / 86400; /* Calculate realtime number of days played */

  age = age / 7;  /* Calculates rough estimate on number of mud years played */

  age += 17;  /* Add 17 years, new characters begin at 17. */

  ch->pcdata->day = (number_range(1, sysdata.dayspermonth) - 1);  /* Assign random day of 
                                                                   * birth */
  ch->pcdata->month = (number_range(1, sysdata.monthsperyear) - 1); /* Assign random
                                                                     * month of birth */
  ch->pcdata->year = time_info.year - age;  /* Assign birth year based on calculations
                                             * above */

  return age;
}

/*
 * Save a character and inventory.
 * Would be cool to save NPC's too for quest purposes,
 *   some of the infrastructure is provided.
 */
static PlayerSaveResult publish_player_file(CHAR_DATA *ch, const char *name, bool create_only, ROOM_INDEX_DATA *room)
{
  char directory[MIL], temporary[MIL];
  snprintf(directory, sizeof(directory), "%s%c", PLAYER_DIR, tolower(name[0]));
  snprintf(temporary, sizeof(temporary), "%s%c/.player.XXXXXX", PLAYER_DIR, tolower(name[0]));
  const int dir = open(directory, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if(dir < 0)
    return PLAYER_SAVE_FAILED;
  const int fd = mkostemp(temporary, O_CLOEXEC);
  if(fd < 0)
  {
    close(dir);
    return PLAYER_SAVE_FAILED;
  }
  const char *temp_name = strrchr(temporary, '/') + 1;
  // FileClose implicitly publishes its own temporary file and discards close
  // status. Keep publication for the primary player file here instead.
  FILE *fp = fdopen(fd, "w");
  if(!fp)
  {
    close(fd);
    unlinkat(dir, temp_name, 0);
    close(dir);
    return PLAYER_SAVE_FAILED;
  }

  if(!fwrite_char(ch, fp, room))
  {
    (fclose)(fp);
    unlinkat(dir, temp_name, 0);
    close(dir);
    return PLAYER_SAVE_FAILED;
  }
  if(ch->morph)
    fwrite_morph_data(ch, fp);
  if(ch->first_carrying)
    fwrite_obj(ch, ch->last_carrying, fp, 0, OS_CARRY, ch->pcdata->copyover);
  if(sysdata.save_pets && ch->pcdata->pet)
    fwrite_mobile(fp, ch->pcdata->pet);
  if(ch->variables)
    fwrite_variables(ch, fp);
  fputs("#END\n", fp);

  const bool written = !ferror(fp);
  const bool flushed = fflush(fp) == 0;
  const bool synced = flushed && fsync(fd) == 0;
  const bool closed = (fclose)(fp) == 0;
  PlayerSaveResult result = player_publication::commit(written, flushed, synced, closed, [&]() {
    const int status = create_only ? linkat(dir, temp_name, dir, name, 0) : renameat(dir, temp_name, dir, name);
    if(status == 0) return PLAYER_SAVE_OK;
    return create_only && errno == EEXIST ? PLAYER_SAVE_EXISTS : PLAYER_SAVE_FAILED;
  });
  if((create_only || result != PLAYER_SAVE_OK) && unlinkat(dir, temp_name, 0) != 0)
  {
    if(result == PLAYER_SAVE_OK)
      result = PLAYER_SAVE_UNCERTAIN;
    else
      bug("%s: could not remove player temporary file", __FUNCTION__);
  }
  if((result == PLAYER_SAVE_OK || result == PLAYER_SAVE_UNCERTAIN) && fsync(dir) != 0)
    result = PLAYER_SAVE_UNCERTAIN;
  return player_publication::finish(result, close(dir) == 0);
}

PlayerSaveResult save_char_obj_rename_checked(CHAR_DATA *ch)
{
  return save_char_obj_checked(ch, TRUE, (ROOM_INDEX_DATA *)-1);
}

PlayerSaveResult save_before_shutdown()
{
  for(CHAR_DATA *player = first_char; player; player = player->next)
  {
    if(IS_NPC(player)) continue;
    const PlayerSaveResult result = save_char_obj_checked(player, FALSE);
    if(result != PLAYER_SAVE_OK)
    {
      bug("%s: shutdown refused: %s", __FUNCTION__, player_publication::description(result));
      return result;
    }
  }
  return PLAYER_SAVE_OK;
}

PlayerSaveResult save_changed_character(CHAR_DATA *ch)
{
  ch->pcdata->progression_pending = TRUE;
  const PlayerSaveResult result = save_char_obj_checked(ch, FALSE);
  if(char_died(ch)) return result;
  ch->pcdata->progression_pending = result != PLAYER_SAVE_OK;
  if(result != PLAYER_SAVE_OK)
    ch_printf(ch, "Change applied in memory only or unconfirmed: %s. Please save again before leaving.\r\n",
              player_publication::description(result));
  return result;
}

void save_char_obj(CHAR_DATA *ch)
{
  save_char_obj_checked(ch, FALSE);
}

PlayerSaveResult save_char_obj_checked(CHAR_DATA *ch, bool create_only, ROOM_INDEX_DATA *creation_room)
{
  // save_equipment is shared. A callback must not overwrite the outer snapshot.
  static bool publishing = false;
  if(publishing) return PLAYER_SAVE_SKIPPED;
  const bool rename_publication = creation_room == (ROOM_INDEX_DATA *)-1;
  char                    strsave[MIL];
  char                    strback[MIL];
  FILE                   *fp;

  if(!ch)
  {
    bug("%s: null ch!", __FUNCTION__);
    return PLAYER_SAVE_SKIPPED;
  }

  if(IS_NPC(ch) || ch->level < 1)
    return PLAYER_SAVE_SKIPPED;

  if(!create_only && ch->level < 2 && (!ch->desc || ch->desc->connected != CON_PLAYING)
      && (!ch->pcdata || ch->pcdata->login_ownership.state != LOGIN_OWNERSHIP_COMPLETE))
    return PLAYER_SAVE_SKIPPED;

  CHAR_DATA *owner = ch->desc && ch->desc->original ? ch->desc->original : ch;
  if(owner->pcdata && owner->pcdata->rename_pending)
    return PLAYER_SAVE_FAILED;
  if(owner->pcdata && owner->pcdata->login_ownership.state != LOGIN_UNASSOCIATED
      && owner->pcdata->login_ownership.state != LOGIN_OWNERSHIP_COMPLETE)
  {
    bug("%s: refusing to overwrite player file with unresolved login ownership", __FUNCTION__);
    send_to_char("Your character could not be saved. Please contact staff.\r\n", owner);
    return PLAYER_SAVE_FAILED;
  }

  char canonical[13];
  ROOM_INDEX_DATA *room = rename_publication ? owner->in_room : (create_only && creation_room ? creation_room : owner->in_room);
  if(!owner->pcdata || !room || !canonical_login_character(owner->pcdata->filename, canonical))
    return PLAYER_SAVE_FAILED;
  const LoginOwnership &ownership = owner->pcdata->login_ownership;
  if((create_only || ownership.state == LOGIN_OWNERSHIP_COMPLETE) && !complete_login_ownership(ownership))
    return PLAYER_SAVE_FAILED;
  if(create_only && !rename_publication && (ch != owner || owner->level != 1 || !owner->name || str_cmp(owner->name, canonical)
      || ownership.state != LOGIN_OWNERSHIP_COMPLETE || !ownership.name_seen || !ownership.link_seen
      || ownership.link > ACCOUNT_KEY_MASK))
    return PLAYER_SAVE_FAILED;

  publishing = true;
  if(!create_only)
  {
    update_roster(ch);
    update_rollcall(ch);
  }

  saving_char = owner;
  ch = owner;
  de_equip_char(ch);

  ch->save_time = current_time;
  snprintf(strsave, MIL, "%s%c/%s", PLAYER_DIR, tolower(canonical[0]), canonical);

  /*
   * Save immortal stats, level & vnums for wizlist  -Thoric
   * and do_vnums command
   *
   * Also save the player flags so we the wizlist builder can see
   * who is a guest and who is retired.
   */
  if(!create_only && ch->level >= LEVEL_IMMORTAL)
  {
    snprintf(strback, MIL, "%s%s", STAFF_DIR, canonical);

    if((fp = FileOpen(strback, "w")) == NULL)
    {
      perror(strsave);
      bug("%s: cant open %s", __FUNCTION__, strback);
    }
    else
    {
      fprintf(fp, "Level        %d\n", ch->level);
      fprintf(fp, "Pcflags      %d\n", ch->pcdata->flags);

      if(ch->pcdata->alt1)
        fprintf(fp, "Alt1       %s~\n", ch->pcdata->alt1);
      if(ch->pcdata->alt2)
        fprintf(fp, "Alt2       %s~\n", ch->pcdata->alt2);
      if(ch->pcdata->alt3)
        fprintf(fp, "Alt3       %s~\n", ch->pcdata->alt3);
      if(ch->pcdata->alt4)
        fprintf(fp, "Alt4       %s~\n", ch->pcdata->alt4);
      if(ch->pcdata->alt5)
        fprintf(fp, "Alt5       %s~\n", ch->pcdata->alt5);
      if(ch->pcdata->alt6)
        fprintf(fp, "Alt6       %s~\n", ch->pcdata->alt6);
      if(ch->pcdata->alt7)
        fprintf(fp, "Alt7       %s~\n", ch->pcdata->alt7);
      if(ch->pcdata->alt8)
        fprintf(fp, "Alt8       %s~\n", ch->pcdata->alt8);
      if(ch->pcdata->alt9)
        fprintf(fp, "Alt9       %s~\n", ch->pcdata->alt9);
      if(ch->pcdata->alt10)
        fprintf(fp, "Alt10       %s~\n", ch->pcdata->alt10);
      if(ch->pcdata->alt11)
        fprintf(fp, "Alt11       %s~\n", ch->pcdata->alt11);
      if(ch->pcdata->alt12)
        fprintf(fp, "Alt12       %s~\n", ch->pcdata->alt12);

      if(ch->pcdata->rand)
        fprintf(fp, "Rand       %s~\n", ch->pcdata->rand);
      if(ch->pcdata->lair > 0)
        fprintf(fp, "LAIR         %d\n", ch->pcdata->lair);
      if(ch->pcdata->palace > 0)
        fprintf(fp, "Palace         %d\n", ch->pcdata->palace);
      if(ch->pcdata->extlevel > 0)
        fprintf(fp, "extlevel         %d\n", ch->pcdata->extlevel);
      if(ch->pcdata->tmpsecond >= 0)
        fprintf(fp, "tmpsecond         %d\n", ch->pcdata->tmpsecond);
      if(ch->pcdata->tmpthird >= 0)
        fprintf(fp, "tmpthird         %d\n", ch->pcdata->tmpthird);

      if(ch->pcdata->tmplevel > 0)
        fprintf(fp, "tmplevel         %d\n", ch->pcdata->tmplevel);
      if(ch->pcdata->tmparmor > 0)
        fprintf(fp, "tmparmor         %d\n", ch->pcdata->tmparmor);

      if(ch->pcdata->tmpmax_hit > 0)
        fprintf(fp, "tmpmax_hit         %d\n", ch->pcdata->tmpmax_hit);
      if(ch->pcdata->tmpmax_move > 0)
        fprintf(fp, "tmpmax_move         %d\n", ch->pcdata->tmpmax_move);
      if(ch->pcdata->tmpmax_mana > 0)
        fprintf(fp, "tmpmax_mana         %d\n", ch->pcdata->tmpmax_mana);
      if(ch->pcdata->tmpmax_blood > 0)
        fprintf(fp, "tmpmax_blood         %d\n", ch->pcdata->tmpmax_blood);
      if(ch->pcdata->homepage && ch->pcdata->homepage[0] != '\0')
        fprintf(fp, "Homepage    %s~\n", ch->pcdata->homepage);
      if(ch->pcdata->r_range_lo && ch->pcdata->r_range_hi)
        fprintf(fp, "RoomRange    %d %d\n", ch->pcdata->r_range_lo, ch->pcdata->r_range_hi);
      if(ch->pcdata->o_range_lo && ch->pcdata->o_range_hi)
        fprintf(fp, "ObjRange     %d %d\n", ch->pcdata->o_range_lo, ch->pcdata->o_range_hi);
      if(ch->pcdata->m_range_lo && ch->pcdata->m_range_hi)
        fprintf(fp, "MobRange     %d %d\n", ch->pcdata->m_range_lo, ch->pcdata->m_range_hi);
      if(ch->pcdata->email && ch->pcdata->email[0] != '\0')
        fprintf(fp, "Email        %s~\n", ch->pcdata->email);
      if(ch->pcdata->lastip && ch->pcdata->lastip[0] != '\0')
        fprintf(fp, "Lastip        %s~\n", ch->pcdata->lastip);
      fprintf(fp, "RECAST          %d\n", ch->pcdata->recast);
      if(ch->pcdata->invite > 0)
        fprintf(fp, "Invite       %d\n", ch->pcdata->invite);
      if(ch->pcdata->clanpoints > 0)
        fprintf(fp, "Clanpoints          %d\n", ch->pcdata->clanpoints);
      if(ch->pcdata->tradelevel > 0)
        fprintf(fp, "Tradelevel          %d\n", ch->pcdata->tradelevel);
      if(ch->pcdata->tradeclass > 0)
        fprintf(fp, "Tradeclass          %d\n", ch->pcdata->tradeclass);
      if(ch->pcdata->craftpoints > 0)
        fprintf(fp, "Craftpoints          %d\n", ch->pcdata->craftpoints);
      if(ch->pcdata->banish > 0)
        fprintf(fp, "Banish          %d\n", ch->pcdata->banish);
      if(ch->pcdata->rprate > 0)
        fprintf(fp, "Rprate          %d\n", ch->pcdata->rprate);
      if(ch->pcdata->lastrated)
        fprintf(fp, "Lastrated       %ld\n", ch->pcdata->lastrated);
      if(ch->fightingip)
        fprintf(fp, "Fightingip        %s~\n", ch->fightingip);
      if(ch->pcdata->boatvnum)
        fprintf(fp, "Boatvnum       %d\n", ch->pcdata->boatvnum);
      if(ch->pcdata->watervnum)
        fprintf(fp, "Watervnum       %d\n", ch->pcdata->watervnum);
      if(ch->pcdata->ship)
        fprintf(fp, "Ship            %d\n", ch->pcdata->ship);
      if(ch->pcdata->direction)
        fprintf(fp, "Direction       %d\n", ch->pcdata->direction);
      if(ch->pcdata->cansail)
        fprintf(fp, "Cansail         %d\n", ch->pcdata->cansail);
      if(ch->pcdata->hull)
        fprintf(fp, "Hull            %d\n", ch->pcdata->hull);
      if(ch->pcdata->choice)  // for animalform skill
        fprintf(fp, "Choice          %d\n", ch->pcdata->choice);
// beast master stuff
      if(ch->pcdata->petlevel)
        fprintf(fp, "Petlevel            %d\n", ch->pcdata->petlevel);
      if(ch->pcdata->petexp)
        fprintf(fp, "Petexp            %d\n", ch->pcdata->petexp);
      if(ch->pcdata->pethungry)
        fprintf(fp, "Pethungry            %d\n", ch->pcdata->pethungry);
      if(ch->pcdata->petthirsty)
        fprintf(fp, "Petthirsty            %d\n", ch->pcdata->petthirsty);
      if(ch->pcdata->petaffection)
        fprintf(fp, "Petaffection            %d\n", ch->pcdata->petaffection);
      if(ch->pcdata->pethp)
        fprintf(fp, "Pethp                   %d\n", ch->pcdata->pethp);
      if(ch->pcdata->tmp_resist)
        fprintf(fp, "TmpResist            %d\n", ch->pcdata->tmp_resist);
      if(ch->pcdata->ac_penalty)
        fprintf(fp, "ACPenalty            %d\n", ch->pcdata->ac_penalty);
      if(ch->pcdata->monkblood)
        fprintf(fp, "MonkBlood            %d\n", ch->pcdata->monkblood);
      if(ch->pcdata->mb)
        fprintf(fp, "MB           %d\n", ch->pcdata->mb);
      if(ch->pcdata->failsafe)
        fprintf(fp, "Failsafe     %d\n", ch->pcdata->failsafe);
      if(ch->pcdata->combo1 && ch->pcdata->combo1[0] != '\0')
        fprintf(fp, "Combo1        %s~\n", ch->pcdata->combo1);
      if(ch->pcdata->combo2 && ch->pcdata->combo2[0] != '\0')
        fprintf(fp, "Combo2        %s~\n", ch->pcdata->combo2);
      if(ch->pcdata->combo3 && ch->pcdata->combo3[0] != '\0')
        fprintf(fp, "Combo3        %s~\n", ch->pcdata->combo3);
      if(ch->pcdata->coal1 && ch->pcdata->coal1[0] != '\0')
       	fprintf(fp, "Coal1        %s~\n", ch->pcdata->coal1);
      if(ch->pcdata->coal2 && ch->pcdata->coal2[0] != '\0')
        fprintf(fp, "Coal2        %s~\n", ch->pcdata->coal2);
      if(ch->pcdata->coal3 && ch->pcdata->coal3[0] != '\0')
        fprintf(fp, "Coal3        %s~\n", ch->pcdata->coal3);

      if(ch->pcdata->account && ch->pcdata->account[0] != '\0')
        fprintf(fp, "Account        %s~\n", ch->pcdata->account);

      fprintf(fp, "End\n");
      FileClose(fp);
    }
  }

  PlayerSaveResult result = publish_player_file(ch, canonical, create_only || rename_publication, room);
  if(result == PLAYER_SAVE_FAILED || result == PLAYER_SAVE_UNCERTAIN)
    bug("%s: player file publication for %s %s", __FUNCTION__, canonical,
        result == PLAYER_SAVE_FAILED ? "failed before publication" : "was published but durability is uncertain");

  re_equip_char(ch);

  quitting_char = NULL;
  saving_char = NULL;
  publishing = false;
  return result;
}

/* Write the char. */
static bool character_slot_modifier(int location)
{
  return location == APPLY_WEAPONSPELL || location == APPLY_WEARSPELL || location == APPLY_REMOVESPELL
      || location == APPLY_STRIPSN || location == APPLY_RECURRINGSPELL;
}

static bool fwrite_char(CHAR_DATA *ch, FILE *fp, ROOM_INDEX_DATA *room)
{
  AFFECT_DATA            *paf;
  SKILLTYPE              *skill = NULL;
  int                     sn, count;
  short                   pos;
  bool                    mounted = FALSE;

  fprintf(fp, "#PLAYER\n");
  fprintf(fp, "Version      %d\n", SAVEVERSION);
  if(ch->pcdata->cove_version != 0)
    fprintf(fp, "CoVersion     %d\n", has_valid_companion_backup(ch) ? 1 : -1);
  fprintf(fp, "Name         %s~\n", ch->name);
  write_login_ownership(fp, ch->pcdata->login_ownership);
  if(VLD_STR(ch->description))
    fprintf(fp, "Description  %s~\n", strip_cr(ch->description));
  fprintf(fp, "Sex          %d\n", ch->sex);
  fprintf(fp, "Class        %d\n", ch->Class);
  fprintf(fp, "Secondclass  %d\n", ch->secondclass);
  fprintf(fp, "Thirdclass   %d\n", ch->thirdclass);
  fprintf(fp, "Race         %d\n", ch->race);
  fprintf(fp, "Age          %d %d %d %d\n", ch->pcdata->age_bonus, ch->pcdata->day, ch->pcdata->month, ch->pcdata->year);
  fprintf(fp, "Languages    %d %d\n", ch->speaks, ch->speaking);
  fprintf(fp, "Level        %d\n", ch->level);
  fprintf(fp, "Firstlevel   %d\n", ch->firstlevel);
  fprintf(fp, "Secondlevel  %d\n", ch->secondlevel);
  fprintf(fp, "Thirdlevel   %d\n", ch->thirdlevel);
  fprintf(fp, "Played       %d\n", ch->played + (int)(current_time - ch->logon));
  fprintf(fp, "Room         %d\n", (room == get_room_index(ROOM_VNUM_LIMBO) && ch->was_in_room) ? ch->was_in_room->vnum : room->vnum);
  fprintf(fp, "HpManaMove   %d %d %d %d %d %d\n", ch->hit, ch->max_hit, ch->mana, ch->max_mana, ch->move, ch->max_move);
  fprintf(fp, "BaseHp       %d \n", ch->temp_base_hit);
  fprintf(fp, "Blood        %d %d\n", ch->blood, ch->max_blood);
  fprintf(fp, "Money        ");
  for(count = 0; count < MAX_CURR_TYPE; count++)
    fprintf(fp, " %d", GET_MONEY(ch, count));
  fprintf(fp, " -1\n");
  fprintf(fp, "Exp           %d\n", ch->exp);
  fprintf(fp, "Firstexp      %d\n", ch->firstexp);
  fprintf(fp, "Secondexp     %d\n", ch->secondexp);
  fprintf(fp, "Thirdexp      %d\n", ch->thirdexp);
  fprintf(fp, "Height        %d\n", ch->height);
  fprintf(fp, "Weight        %d\n", ch->weight);

  if(ch->pcdata && ch->pcdata->bank)
    fprintf(fp, "Bank          %s~\n", ch->pcdata->bank->name);

  if(!xIS_EMPTY(ch->act))
  {
    if(xIS_SET(ch->act, ACT_MOUNTED))
    {
      mounted = TRUE;
      xREMOVE_BIT(ch->act, ACT_MOUNTED);
    }
    fprintf(fp, "Act           %s\n", print_bitvector(&ch->act));
    if(mounted)
      xSET_BIT(ch->act, ACT_MOUNTED);
  }
  if(!xIS_EMPTY(ch->affected_by))
    fprintf(fp, "AffectedBy    %s\n", print_bitvector(&ch->affected_by));
  if(!xIS_EMPTY(ch->no_affected_by))
    fprintf(fp, "NoAffectedBy  %s\n", print_bitvector(&ch->no_affected_by));
  if(ch->pcdata->chan_listen)
    fprintf(fp, "Channels      %s~\n", ch->pcdata->chan_listen);
  if(ch->desc && ch->desc->speed > 0)
    fprintf(fp, "Speed         %d\n", ch->desc->speed);
  pos = ch->position;
  if(pos == POS_BERSERK || pos == POS_AGGRESSIVE || pos == POS_FIGHTING || pos == POS_DEFENSIVE || pos == POS_EVASIVE || pos == POS_MOUNTED)
    pos = POS_STANDING;
  pos += 100;
  fprintf(fp, "Position      %d\n", pos);
  fprintf(fp, "Style         %d\n", ch->style);
  fprintf(fp, "Practice      %d\n", ch->practice);
  fprintf(fp, "SavingThrows  %d %d %d %d %d\n", ch->saving_poison_death, ch->saving_wand, ch->saving_para_petri, ch->saving_breath, ch->saving_spell_staff);
  fprintf(fp, "Alignment     %d\n", ch->alignment);
  fprintf(fp, "AppBlood      %d\n", ch->pcdata->apply_blood);
  fprintf(fp, "Hitroll       %d\n", ch->hitroll);
  fprintf(fp, "Damroll       %d\n", ch->damroll);
  fprintf(fp, "Armor         %d\n", ch->armor);
  if(ch->wimpy)
    fprintf(fp, "Wimpy         %d\n", ch->wimpy);
  if(!xIS_EMPTY(ch->deaf))
    fprintf(fp, "Deaf          %s\n", print_bitvector(&ch->deaf));
  if(ch->resistant)
    fprintf(fp, "Resistant     %d\n", ch->resistant);
  if(ch->no_resistant)
    fprintf(fp, "NoResistant   %d\n", ch->no_resistant);
  if(ch->immune)
    fprintf(fp, "Immune        %d\n", ch->immune);
  if(ch->no_immune)
    fprintf(fp, "NoImmune      %d\n", ch->no_immune);
  if(ch->susceptible)
    fprintf(fp, "Susceptible   %d\n", ch->susceptible);
  if(ch->no_susceptible)
    fprintf(fp, "NoSusceptible %d\n", ch->no_susceptible);
  if(ch->pcdata && ch->pcdata->nuisance)
    fprintf(fp, "NuisanceNew   %ld %ld %d %d\n", ch->pcdata->nuisance->time, ch->pcdata->nuisance->max_time, ch->pcdata->nuisance->flags, ch->pcdata->nuisance->power);
  if(ch->mental_state != -10)
    fprintf(fp, "Mentalstate   %d\n", ch->mental_state);
  fprintf(fp, "Password      %s~\n", ch->pcdata->pwd);
  if(VLD_STR(ch->pcdata->rank))
    fprintf(fp, "Rank          %s~\n", ch->pcdata->rank);
  if(VLD_STR(ch->pcdata->bestowments))
    fprintf(fp, "Bestowments   %s~\n", ch->pcdata->bestowments);
  fprintf(fp, "Title         %s~\n", ch->pcdata->title);
  if(VLD_STR(ch->pcdata->homepage))
    fprintf(fp, "Homepage      %s~\n", ch->pcdata->homepage);
  if(ch->pcdata->lair > 0)
    fprintf(fp, "LAIR          %d\n", ch->pcdata->lair);
  if(ch->pcdata->palace > 0)
    fprintf(fp, "Palace          %d\n", ch->pcdata->palace);
  if(VLD_STR(ch->pcdata->email))
    fprintf(fp, "Email         %s~\n", ch->pcdata->email);
  if(VLD_STR(ch->pcdata->lastip))
    fprintf(fp, "Lastip         %s~\n", ch->pcdata->lastip);
  fprintf(fp, "RECAST          %d\n", ch->pcdata->recast);
  if(ch->pcdata->invite > 0)
    fprintf(fp, "Invite       %d\n", ch->pcdata->invite);
  if(ch->pcdata->clanpoints > 0)  /* Samson 1-4-99 */
    fprintf(fp, "Clanpoints          %d\n", ch->pcdata->clanpoints);
  if(ch->pcdata->tradelevel > 0)
    fprintf(fp, "Tradelevel          %d\n", ch->pcdata->tradelevel);
  if(ch->pcdata->tradeclass > 0)
    fprintf(fp, "Tradeclass          %d\n", ch->pcdata->tradeclass);
  if(ch->pcdata->craftpoints > 0)
    fprintf(fp, "Craftpoints          %d\n", ch->pcdata->craftpoints);
  if(ch->pcdata->banish > 0)
    fprintf(fp, "Banish          %d\n", ch->pcdata->banish);
  if(ch->pcdata->rprate > 0)
    fprintf(fp, "Rprate          %d\n", ch->pcdata->rprate);
  if(ch->pcdata->lastrated)
    fprintf(fp, "Lastrated       %ld\n", ch->pcdata->lastrated);
  if(ch->pcdata->boatvnum)
    fprintf(fp, "Boatvnum       %d\n", ch->pcdata->boatvnum);
  if(ch->pcdata->watervnum)
    fprintf(fp, "Watervnum       %d\n", ch->pcdata->watervnum);
  if(ch->pcdata->ship)
    fprintf(fp, "Ship            %d\n", ch->pcdata->ship);
  if(ch->pcdata->direction)
    fprintf(fp, "Direction       %d\n", ch->pcdata->direction);
  if(ch->pcdata->cansail)
    fprintf(fp, "Cansail         %d\n", ch->pcdata->cansail);
  if(ch->pcdata->hull)
    fprintf(fp, "Hull            %d\n", ch->pcdata->hull);
  if(ch->pcdata->choice)  // animalform skill
    fprintf(fp, "Choice          %d\n", ch->pcdata->choice);
// beast master stuff
  if(ch->pcdata->petlevel)
    fprintf(fp, "Petlevel            %d\n", ch->pcdata->petlevel);
  if(ch->pcdata->petexp)
    fprintf(fp, "Petexp            %d\n", ch->pcdata->petexp);
  if(ch->pcdata->pethungry)
    fprintf(fp, "Pethungry            %d\n", ch->pcdata->pethungry);
  if(ch->pcdata->petthirsty)
    fprintf(fp, "Petthirsty            %d\n", ch->pcdata->petthirsty);
  if(ch->pcdata->petaffection)
    fprintf(fp, "Petaffection            %d\n", ch->pcdata->petaffection);
  if(ch->pcdata->pethp)
    fprintf(fp, "Pethp                   %d\n", ch->pcdata->pethp);
  if(ch->pcdata->tmp_resist)
    fprintf(fp, "TmpResist            %d\n", ch->pcdata->tmp_resist);
  if(ch->pcdata->ac_penalty)
    fprintf(fp, "ACPenalty            %d\n", ch->pcdata->ac_penalty);
  if(ch->pcdata->monkblood)
    fprintf(fp, "MonkBlood            %d\n", ch->pcdata->monkblood);
  if(ch->pcdata->mb)
    fprintf(fp, "MB           %d\n", ch->pcdata->mb);
  if(ch->pcdata->failsafe)
    fprintf(fp, "Failsafe     %d\n", ch->pcdata->failsafe);
  if(VLD_STR(ch->pcdata->combo1))
    fprintf(fp, "Combo1         %s~\n", ch->pcdata->combo1);
  if(VLD_STR(ch->pcdata->combo2))
    fprintf(fp, "Combo2         %s~\n", ch->pcdata->combo2);
  if(VLD_STR(ch->pcdata->combo3))
    fprintf(fp, "Combo3         %s~\n", ch->pcdata->combo3);
  if(VLD_STR(ch->pcdata->coal1))
    fprintf(fp, "Coal1         %s~\n", ch->pcdata->coal1);
  if(VLD_STR(ch->pcdata->coal2))
    fprintf(fp, "Coal2         %s~\n", ch->pcdata->coal2);
  if(VLD_STR(ch->pcdata->coal3))
    fprintf(fp, "Coal3         %s~\n", ch->pcdata->coal3);

  if(VLD_STR(ch->pcdata->account))
    fprintf(fp, "Account         %s~\n", ch->pcdata->account);
  if(ch->fightingip)
    fprintf(fp, "Fightingip         %s~\n", ch->fightingip);
  if(VLD_STR(ch->pcdata->bio))
    fprintf(fp, "Bio          %s~\n", strip_cr(ch->pcdata->bio));
  if(VLD_STR(ch->pcdata->authed_by))
    fprintf(fp, "AuthedBy     %s~\n", ch->pcdata->authed_by);
  if(ch->pcdata->min_snoop)
    fprintf(fp, "Minsnoop     %d\n", ch->pcdata->min_snoop);
  if(VLD_STR(ch->pcdata->prompt))
    fprintf(fp, "Prompt       %s~\n", ch->pcdata->prompt);
  if(VLD_STR(ch->pcdata->fprompt))
    fprintf(fp, "FPrompt       %s~\n", ch->pcdata->fprompt);
  if(ch->pcdata->pagerlen != 24)
    fprintf(fp, "Pagerlen     %d\n", ch->pcdata->pagerlen);
  if( ch->pcdata->kltime )
      fprintf( fp, "KeepAlive      %d\n", ch->pcdata->kltime );
  if(ch->pcdata->getsdoubleexp == TRUE)
    fprintf(fp, "GetsDExp     %d\n", 1);
  else
    fprintf(fp, "GetsDExp     %d\n", 0);
  if(ch->pcdata->double_exp_timer != 0)
    fprintf(fp, "DExpTimer    %d\n", ch->pcdata->double_exp_timer);
  if(ch->pcdata->last_dexpupdate)
    fprintf(fp, "LDExpUpdate  %ld\n", ch->pcdata->last_dexpupdate);
  if(ch->pcdata && ch->pcdata->preglory_hit)
    fprintf(fp, "Preglory_hit %d\n", ch->pcdata->preglory_hit);
  if(ch->pcdata && ch->pcdata->preglory_mana)
    fprintf(fp, "Preglory_mana %d\n", ch->pcdata->preglory_mana);
  if(ch->pcdata && ch->pcdata->preglory_move)
    fprintf(fp, "Preglory_move %d\n", ch->pcdata->preglory_move);
  if(ch->pcdata && ch->pcdata->tmpheight)
    fprintf(fp, "tmpheight %d\n", ch->pcdata->tmpheight);
  if(ch->pcdata && ch->pcdata->tmpcrawl)
    fprintf(fp, "tmpcrawl %d\n", ch->pcdata->tmpcrawl);
  if(ch->pcdata && ch->pcdata->tmpweight)
    fprintf(fp, "tmpweight %d\n", ch->pcdata->tmpweight);
  if(ch->pcdata && ch->pcdata->extlevel)
    fprintf(fp, "extlevel %d\n", ch->pcdata->extlevel);
  if(ch->pcdata && ch->pcdata->tmpsecond)
    fprintf(fp, "tmpsecond %d\n", ch->pcdata->tmpsecond);
  if(ch->pcdata && ch->pcdata->tmpthird)
    fprintf(fp, "tmpthird %d\n", ch->pcdata->tmpthird);
  if(ch->pcdata && ch->pcdata->tmplevel)
    fprintf(fp, "tmplevel %d\n", ch->pcdata->tmplevel);
  if(ch->pcdata && ch->pcdata->tmparmor)
    fprintf(fp, "tmparmor %d\n", ch->pcdata->tmparmor);

  if(ch->pcdata && ch->pcdata->tmpmax_hit)
    fprintf(fp, "tmpmax_hit %d\n", ch->pcdata->tmpmax_hit);
  if(ch->pcdata && ch->pcdata->tmpmax_mana)
    fprintf(fp, "tmpmax_mana %d\n", ch->pcdata->tmpmax_mana);
  if(ch->pcdata && ch->pcdata->tmpmax_move)
    fprintf(fp, "tmpmax_move %d\n", ch->pcdata->tmpmax_move);
  if(ch->pcdata && ch->pcdata->tmpmax_blood)
    fprintf(fp, "tmpmax_blood %d\n", ch->pcdata->tmpmax_blood);
  if(ch->pcdata && ch->pcdata->tmprace)
    fprintf(fp, "tmprace %d\n", ch->pcdata->tmprace);
  if(ch->pcdata && ch->pcdata->tmpclass)
    fprintf(fp, "tmpclass %d\n", ch->pcdata->tmpclass);
  if(ch->pcdata && ch->pcdata->tmproom)
    fprintf(fp, "tmproom %d\n", ch->pcdata->tmproom);
  if(ch->pcdata && ch->pcdata->timezone)
    fprintf(fp, "timezone %d\n", ch->pcdata->timezone);
  for(pal = ch->pcdata->first_alias; pal; pal = pal->next)
  {
    if(!pal->name || !pal->cmd || !*pal->name || !*pal->cmd)
      continue;
    fprintf(fp, "Alias        %s~ %s~\n", pal->name, pal->cmd);
  }
  if(ch->pcdata->textspeed)
    fprintf(fp, "Textspeed          %d\n", ch->pcdata->textspeed);
  else
    fprintf(fp, "Textspeed          5\n");

  fprintf(fp, "PotionTimer        %d %d %d\n", ch->pcdata->potionsoob, ch->pcdata->potionspve, ch->pcdata->potionspvp);

  fprintf(fp, "FirstExpR          %d\n", ch->firstexpratio);
  fprintf(fp, "SecondExpR         %d\n", ch->secondexpratio);
  fprintf(fp, "ThirdExpR          %d\n", ch->thirdexpratio);
  fprintf(fp, "MartialArts        %d\n", ch->martialarts);  // Taon
  fprintf(fp, "UsedTrade          %d\n", ch->used_trade); // Taon
  fprintf(fp, "Faith              %d\n", ch->faith);  // Taon
  fprintf(fp, "ChanInvite         %d\n", ch->chan_invite);  // Taon
  fprintf(fp, "QuestCurr          %d\n", ch->quest_curr); // Taon
  fprintf(fp, "QuestAccum         %d\n", ch->quest_accum);  // Taon
  fprintf(fp, "MobCount           %d\n", ch->arena_mob_count);  // Taon
  fprintf(fp, "ObjCount           %d\n", ch->arena_obj_count);  // Taon
  fprintf(fp, "ArenaWins          %d\n", ch->arena_wins); // Taon
  fprintf(fp, "ArenaLoss          %d\n", ch->arena_loss); // Taon
  fprintf(fp, "MapToggle          %d\n", ch->map_toggle); // Taon
  fprintf(fp, "MapSize            %d\n", ch->map_size); // Taon
  fprintf(fp, "MapDescToggle      %d\n", ch->map_desc_toggle);  // Taon
  fprintf(fp, "MapNameToggle      %d\n", ch->map_name_toggle);  // Taon
  fprintf(fp, "MapType            %d\n", ch->map_type); // Taon

  /*
   * If ch is ignoring players then store those players 
   */
  {
    IGNORE_DATA            *temp;

    for(temp = ch->pcdata->first_ignored; temp; temp = temp->next)
      fprintf(fp, "Ignored      %s~\n", temp->name);
  }

  {
    FOUND_AREA             *found;

    for(found = ch->pcdata->first_area; found; found = found->next)
      if(found && found->area_name)
        fprintf(fp, "FoundArea       %s~\n", found->area_name);
  }

  if(ch->pcdata && ch->pcdata->heaven_time)
    fprintf(fp, "Heaven_time %ld\n", ch->pcdata->heaven_time);
  if(ch->trust)
    fprintf(fp, "Trust        %d\n", ch->trust);

  if(IS_IMMORTAL(ch) || WAS_IMMORTAL(ch))
  {
    if(VLD_STR(ch->pcdata->bamfin))
      fprintf(fp, "Bamfin       %s~\n", ch->pcdata->bamfin);
    if(VLD_STR(ch->pcdata->bamfout))
      fprintf(fp, "Bamfout      %s~\n", ch->pcdata->bamfout);
    if(ch->pcdata && ch->pcdata->restore_time)
      fprintf(fp, "Restore_time %ld\n", ch->pcdata->restore_time);
    fprintf(fp, "WizInvis     %d\n", ch->pcdata->wizinvis);

    if(ch->pcdata->alt1)
      fprintf(fp, "Alt1       %s~\n", ch->pcdata->alt1);
    if(ch->pcdata->alt2)
      fprintf(fp, "Alt2       %s~\n", ch->pcdata->alt2);
    if(ch->pcdata->alt3)
      fprintf(fp, "Alt3       %s~\n", ch->pcdata->alt3);
    if(ch->pcdata->alt4)
      fprintf(fp, "Alt4       %s~\n", ch->pcdata->alt4);
    if(ch->pcdata->alt5)
      fprintf(fp, "Alt5       %s~\n", ch->pcdata->alt5);
    if(ch->pcdata->alt6)
      fprintf(fp, "Alt6       %s~\n", ch->pcdata->alt6);
    if(ch->pcdata->alt7)
      fprintf(fp, "Alt7       %s~\n", ch->pcdata->alt7);
    if(ch->pcdata->alt8)
      fprintf(fp, "Alt8       %s~\n", ch->pcdata->alt8);
    if(ch->pcdata->alt9)
      fprintf(fp, "Alt9       %s~\n", ch->pcdata->alt9);
    if(ch->pcdata->alt10)
      fprintf(fp, "Alt10       %s~\n", ch->pcdata->alt10);
    if(ch->pcdata->alt11)
      fprintf(fp, "Alt11       %s~\n", ch->pcdata->alt11);
    if(ch->pcdata->alt12)
      fprintf(fp, "Alt12       %s~\n", ch->pcdata->alt12);

    if(ch->pcdata->rand)
      fprintf(fp, "Rand       %s~\n", ch->pcdata->rand);
    if(ch->pcdata->r_range_lo && ch->pcdata->r_range_hi)
      fprintf(fp, "RoomRange    %d %d\n", ch->pcdata->r_range_lo, ch->pcdata->r_range_hi);
    if(ch->pcdata->o_range_lo && ch->pcdata->o_range_hi)
      fprintf(fp, "ObjRange     %d %d\n", ch->pcdata->o_range_lo, ch->pcdata->o_range_hi);
    if(ch->pcdata->m_range_lo && ch->pcdata->m_range_hi)
      fprintf(fp, "MobRange     %d %d\n", ch->pcdata->m_range_lo, ch->pcdata->m_range_hi);
    if(ch->pcdata && ch->pcdata->tmptrust)
      fprintf(fp, "tmptrust %d\n", ch->pcdata->tmptrust);
  }
  if(ch->pcdata->council)
    fprintf(fp, "Council      %s~\n", VLD_STR(ch->pcdata->council_name) ? ch->pcdata->council_name : "");
  if(ch->pcdata->htown)
    fprintf(fp, "Htown      %s~\n", VLD_STR(ch->pcdata->htown_name) ? ch->pcdata->htown_name : "");
  if(ch->pcdata->city)
    fprintf(fp, "City      %s~\n", VLD_STR(ch->pcdata->city_name) ? ch->pcdata->city_name : "");
  if(ch->pcdata->clan_name && ch->pcdata->clan_name[0] != '\0')
    fprintf(fp, "Clan         %s~\n", ch->pcdata->clan_name);
  if(ch->pcdata->clan_timer > 0)
    fprintf(fp, "ClanTimer    %d\n", ch->pcdata->clan_timer);
  fprintf(fp, "Flags        %d\n", ch->pcdata->flags);
  if(ch->pcdata->release_date)
    fprintf(fp, "Helled       %d %s~\n", (int)ch->pcdata->release_date, ch->pcdata->helled_by);
  if(ch->pcdata->next_siege)
    fprintf(fp, "Siege        %d\n", (int)ch->pcdata->next_siege);
  fprintf(fp, "Bardtimer    %d\n", ch->pcdata->bard);
  fprintf(fp, "Bardsn       %d\n", ch->pcdata->bardsn);
  fprintf(fp, "PKills       %d\n", ch->pcdata->pkills);
  fprintf(fp, "PDeaths      %d\n", ch->pcdata->pdeaths);
  if(get_timer(ch, TIMER_PKILLED) && (get_timer(ch, TIMER_PKILLED) > 0))
    fprintf(fp, "PTimer       %d\n", get_timer(ch, TIMER_PKILLED));
  fprintf(fp, "MKills       %d\n", ch->pcdata->mkills);
  fprintf(fp, "MDeaths      %d\n", ch->pcdata->mdeaths);
  fprintf(fp, "IllegalPK    %d\n", ch->pcdata->illegal_pk);
  fprintf(fp, "AttrPerm     %d %d %d %d %d %d %d\n", ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck);
  fprintf(fp, "AttrMod      %d %d %d %d %d %d %d\n", ch->mod_str, ch->mod_int, ch->mod_wis, ch->mod_dex, ch->mod_con, ch->mod_cha, ch->mod_lck);
  fprintf(fp, "Condition    %d %d %d %d\n", ch->pcdata->condition[0], ch->pcdata->condition[1], ch->pcdata->condition[2], ch->pcdata->condition[3]);
  if(ch->desc && ch->desc->host)
    fprintf(fp, "Site         %s\n", ch->desc->host);
  else
    fprintf(fp, "Site         (Link-Dead)\n");
  fprintf(fp, "LastNews     %ld\n", ch->pcdata->last_read_news);
  fprintf(fp, "Holdbreath %d\n", ch->pcdata->holdbreath);
  fprintf(fp, "Frostbite %d\n", ch->pcdata->frostbite);
  fprintf(fp, "Adjust %d\n", ch->pcdata->adjust);
  if(top_sn < 1 || top_sn > MAX_SKILL) return false;
  for(sn = 1; sn < top_sn; sn++)
  {
    const short active = ch->pcdata->learned[sn], inactive = ch->pcdata->dlearned[sn];
    if(active < 0 || active > 100 || inactive < 0 || inactive > 100) return false;
    if(active || inactive)
    {
      if(!IS_VALID_SN(sn) || !VLD_STR(skill_table[sn]->name) || strpbrk(skill_table[sn]->name, "'\r\n")
         || ch->pcdata->dshowlearned[sn] > 1 || ch->pcdata->dshowdlearned[sn] > 1) return false;
      switch (skill_table[sn]->type)
      {
        default:
          fprintf(fp, "NNSkill       %d %d '%s' %d %d\n", ch->pcdata->learned[sn], ch->pcdata->dlearned[sn], skill_table[sn]->name, ch->pcdata->dshowlearned[sn], ch->pcdata->dshowdlearned[sn]);
          break;
        case SKILL_SPELL:
          fprintf(fp, "NNSpell       %d %d '%s' %d %d\n", ch->pcdata->learned[sn], ch->pcdata->dlearned[sn], skill_table[sn]->name, ch->pcdata->dshowlearned[sn], ch->pcdata->dshowdlearned[sn]);
          break;
        case SKILL_WEAPON:
          fprintf(fp, "NNWeapon      %d %d '%s' %d %d\n", ch->pcdata->learned[sn], ch->pcdata->dlearned[sn], skill_table[sn]->name, ch->pcdata->dshowlearned[sn], ch->pcdata->dshowdlearned[sn]);
          break;
        case SKILL_TONGUE:
          fprintf(fp, "NNTongue      %d %d '%s' %d %d\n", ch->pcdata->learned[sn], ch->pcdata->dlearned[sn], skill_table[sn]->name, ch->pcdata->dshowlearned[sn], ch->pcdata->dshowdlearned[sn]);
          break;
        case SKILL_SONG:
          fprintf(fp, "NNSong        %d %d '%s' %d %d\n", ch->pcdata->learned[sn], ch->pcdata->dlearned[sn], skill_table[sn]->name, ch->pcdata->dshowlearned[sn], ch->pcdata->dshowdlearned[sn]);
          break;
      }
    }
  }

  /* Emit Companion proficiency records independently, only if backup is valid. */
  if(ch->pcdata->cove_version == 1)
  {
    int co_count = 0;
    for(sn = 1; sn < UMIN(top_sn, MAX_SKILL); sn++)
    {
      if(!IS_VALID_SN(sn))
        continue;

      if(ch->pcdata->colearned[sn] > 0 && ch->pcdata->colearned[sn] <= 100)
        co_count++;
    }

    fprintf(fp, "CoCount       %d\n", co_count);

    for(sn = 1; sn < UMIN(top_sn, MAX_SKILL); sn++)
    {
      if(!IS_VALID_SN(sn))
        continue;

      if(ch->pcdata->colearned[sn] > 0 && ch->pcdata->colearned[sn] <= 100)
      {
        const char *name = skill_table[sn]->name;
        char quote = strchr(name, '\'') ? '"' : '\'';
        fprintf(fp, "CoSkill       %d %c%s%c\n", ch->pcdata->colearned[sn], quote, name, quote);
      }
    }

    /* Emit the independent Companion resource backups, exactly one record each. */
    fprintf(fp, "CoLevel       %d\n", ch->pcdata->colevel);
    fprintf(fp, "CoTrust       %d\n", ch->pcdata->cotrust);
    if(ch->pcdata->co_blood_present)
      fprintf(fp, "CoMaxBlood    %d\n", ch->pcdata->comax_blood);
    fprintf(fp, "CoMaxHit      %d\n", ch->pcdata->comax_hit);
    fprintf(fp, "CoMaxMana     %d\n", ch->pcdata->comax_mana);
    fprintf(fp, "CoMaxMove     %d\n", ch->pcdata->comax_move);
  }

  /*
   * Volk: AffectData and Affect have L on the end now, because I want spell levels to
   * save 
   */
  for(paf = ch->first_affect; paf; paf = paf->next)
  {
    if(paf->type >= 0 && (skill = get_skilltype(paf->type)) == NULL)
    {
      // Preserve the existing exclusion of transient attack/personal effects.
      if(paf->type >= TYPE_HIT && (paf->type < TYPE_HERB || paf->type >= TYPE_PERSONAL)) continue;
      bug("fwrite_char: missing affect identity %d; retaining existing file", paf->type);
      send_to_char("Character not saved: missing affect identity. Please notify staff.\r\n", ch);
      return false;
    }
    int modifier = paf->modifier;
    if(character_slot_modifier(paf->location))
    {
      modifier = affect_identity::unique_slot(skill_table, UMIN(top_sn, MAX_SKILL), paf->modifier);
      if(modifier <= 0)
      {
        bug("fwrite_char: missing or ambiguous affect slot for skill %d; retaining existing file", paf->modifier);
        send_to_char("Character not saved: an affect cannot be represented safely. Please notify staff.\r\n", ch);
        return false;
      }
    }
    if(paf->type >= 0 && paf->type < TYPE_HIT)
      fprintf(fp, "AffectDataL   '%s' %3d %3d %3d %3d %s\n", skill->name, paf->level, paf->duration, modifier, paf->location, print_bitvector(&paf->bitvector));
    else
      fprintf(fp, "AffectL       %3d %3d %3d %3d %3d %s\n", paf->type, paf->level, paf->duration, modifier, paf->location, print_bitvector(&paf->bitvector));
  }

  // track = URANGE(2, ((ch->level + 3) * MAX_KILLTRACK) / LEVEL_DEMIGOD,
  // MAX_KILLTRACK);
  for(sn = 0; sn < MAX_KILLTRACK; sn++)
  {
    if(ch->pcdata->killed[sn].vnum == 0)
      break;
    fprintf(fp, "Killed       %d\n", ch->pcdata->killed[sn].vnum);
  }

  {
    PKILLED_DATA           *pkill;

    /*
     * Lets go ahead and make it update the killed list (Will remove ones not needed) 
     */
    has_pkilled(ch, (char *)"Thoric");

    for(pkill = ch->pcdata->first_pkill; pkill; pkill = pkill->next)
      fprintf(fp, "PKilled      %ld %s~\n", pkill->timekilled, pkill->name);
  }

  {
    CHQUEST_DATA           *chquest;

    for(chquest = ch->pcdata->first_quest; chquest; chquest = chquest->next)
    {
      fprintf(fp, "THYQuestN %d %d %d %d %d %d\n", chquest->questnum, chquest->progress, chquest->questlimit, chquest->chaplimit, chquest->times, chquest->kamount);
    }
  }

  /*
   * Save color values - Samson 9-29-98 
   */
  {
    int                     x;

    fprintf(fp, "MaxColors    %d\n", MAX_COLORS);
    fprintf(fp, "Colors       ");
    for(x = 0; x < MAX_COLORS; x++)
      fprintf(fp, "%d ", ch->colors[x]);
    fprintf(fp, "\n");
  }
#ifdef I3
  i3_save_char(ch, fp);
#endif

  if(VLD_STR(ch->pcdata->vamp_status))
    fprintf(fp, "Vamp_status         %s~\n", ch->pcdata->vamp_status);
  fprintf(fp, "Portalstonelag     %d\n", ch->pcdata->portalstone);

  fprintf(fp, "End\n\n");
  return true;
}

/*
 * Write an object and its contents.
 */
void fwrite_obj(CHAR_DATA *ch, OBJ_DATA *obj, FILE * fp, int iNest, short os_type, bool copyover)
{
  EXTRA_DESCR_DATA       *ed;
  AFFECT_DATA            *paf;
  short                   wear, wear_loc, x;
  bool                    pkdisarmed = FALSE;

  if(iNest >= MAX_NEST)
  {
    bug("%s: iNest hit MAX_NEST %d", __FUNCTION__, iNest);
    return;
  }

  /*
   * Slick recursion to write lists backwards,
   *   so loading them will load in forwards order.
   */
  if(obj->prev_content && os_type != OS_CORPSE)
  {
    if(os_type == OS_CARRY)
      fwrite_obj(ch, obj->prev_content, fp, iNest, OS_CARRY, copyover);
  }

  /*
   * Castrate storage characters.
   * Catch deleted objects                                    -Thoric
   * Do NOT save prototype items!     -Thoric
   */
  if(!copyover)
  {
    if(obj_extracted(obj) || IS_OBJ_STAT(obj, ITEM_PROTOTYPE))
      return;
  }

  /*
   * Munch the ITEM_PKDISARMED flag, if it is set, as it should NOT be saved.
   */
  if(IS_OBJ_STAT(obj, ITEM_PKDISARMED))
  {
    xREMOVE_BIT(obj->extra_flags, ITEM_PKDISARMED);
    if(obj->item_type == ITEM_WEAPON)
      pkdisarmed = TRUE;
  }

  /*
   * DO NOT save corpses lying on the ground as a copyover item, they already saved 
   * elsewhere! - Samson
   */
  if(copyover && obj->item_type == ITEM_CORPSE_PC)
    return;

  /*
   * Corpse saving. -- Altrag 
   */

  fprintf(fp, (os_type == OS_CORPSE ? "#CORPSE\n" : "#OBJECT\n"));

  if(iNest)
    fprintf(fp, "Nest         %d\n", iNest);
  if(obj->count > 1)
    fprintf(fp, "Count        %d\n", obj->count);
  if(obj->owner)
    fprintf(fp, "Owner        %s~\n", obj->owner);
  if(obj->whichcity)
    fprintf(fp, "City        %s~\n", obj->whichcity);
  if(VLD_STR(obj->name) && VLD_STR(obj->pIndexData->name) && str_cmp(obj->name, obj->pIndexData->name))
    fprintf(fp, "Name         %s~\n", obj->name);
  if(VLD_STR(obj->short_descr) && VLD_STR(obj->short_descr) && str_cmp(obj->short_descr, obj->pIndexData->short_descr))
    fprintf(fp, "ShortDescr   %s~\n", obj->short_descr);
  if(VLD_STR(obj->description) && VLD_STR(obj->pIndexData->description) && str_cmp(obj->description, obj->pIndexData->description))
    fprintf(fp, "Description  %s~\n", obj->description);
  if(VLD_STR(obj->action_desc) && VLD_STR(obj->pIndexData->action_desc) && str_cmp(obj->action_desc, obj->pIndexData->action_desc))
    fprintf(fp, "ActionDesc   %s~\n", obj->action_desc);
  fprintf(fp, "Vnum         %d\n", obj->pIndexData->vnum);
  if((os_type == OS_CORPSE || copyover) && obj->in_room)
  {
    fprintf(fp, "Room         %d\n", obj->in_room->vnum);
    fprintf(fp, "Rvnum     %d\n", obj->room_vnum);
  }
  if(!xSAME_BITS(obj->extra_flags, obj->pIndexData->extra_flags))
    fprintf(fp, "ExtraFlags   %s\n", print_bitvector(&obj->extra_flags));
  if(obj->wear_flags != obj->pIndexData->wear_flags)
    fprintf(fp, "WearFlags    %d\n", obj->wear_flags);
  wear_loc = -1;
  for(wear = 0; wear < MAX_WEAR; wear++)
    for(x = 0; x < MAX_LAYERS; x++)
      if(obj == save_equipment[wear][x])
      {
        wear_loc = wear;
        break;
      }
      else if(!save_equipment[wear][x])
        break;
  if(wear_loc != -1)
    fprintf(fp, "WearLoc      %d\n", wear_loc);
  if(obj->item_type != obj->pIndexData->item_type)
    fprintf(fp, "ItemType     %d\n", obj->item_type);
  if(obj->weight != obj->pIndexData->weight)
    fprintf(fp, "Weight       %d\n", obj->weight);
  if(obj->level)
    fprintf(fp, "Level        %d\n", obj->level);
  if(obj->glory > 0)
    fprintf(fp, "Glory        %d\n", obj->glory);
  if(obj->timer)
    fprintf(fp, "Timer        %d\n", obj->timer);
  if(obj->cost != obj->pIndexData->cost)
    fprintf(fp, "Cost         %d\n", obj->cost);
/*    Thought might fix the problem with object currtypes, apparantly not yet */
  if(obj->currtype)
    fprintf(fp, "Currtype     %d\n", obj->currtype);
  if(obj->color)
    fprintf(fp, "Color        %d\n", obj->color);

  // Add some more crap for objects as always seem to need one - Vladaar
  if(obj->extra != obj->pIndexData->extra)
    fprintf(fp, "Extra       %d\n", obj->extra);
  if(obj->extra2 != obj->pIndexData->extra2)
    fprintf(fp, "Extra2       %d\n", obj->extra2);
  if(obj->extra3 != obj->pIndexData->extra3)
    fprintf(fp, "Extra3       %d\n", obj->extra3);
  if(obj->extra4 != obj->pIndexData->extra4)
    fprintf(fp, "Extra4       %d\n", obj->extra4);

  if(obj->pIndexData->vnum == 16243 || obj->pIndexData->vnum == 16244
     || obj->pIndexData->vnum == 16245 || obj->pIndexData->vnum == 11247
     || obj->pIndexData->vnum == 11248 || obj->pIndexData->vnum == 11249 || obj->pIndexData->vnum == 11250 || obj->pIndexData->vnum == 16246 || obj->pIndexData->vnum == 35548)
  {
    if(obj->craft1 != obj->pIndexData->craft1)
      fprintf(fp, "Craft1       %d\n", obj->craft1);
    if(obj->craft2 != obj->pIndexData->craft2)
      fprintf(fp, "Craft2       %d\n", obj->craft2);
    if(obj->craft3 != obj->pIndexData->craft3)
      fprintf(fp, "Craft3       %d\n", obj->craft3);
    if(obj->craft4 != obj->pIndexData->craft4)
      fprintf(fp, "Craft4       %d\n", obj->craft4);
    if(obj->craft5 != obj->pIndexData->craft5)
      fprintf(fp, "Craft5       %d\n", obj->craft5);
    if(obj->craft6 != obj->pIndexData->craft6)
      fprintf(fp, "Craft6       %d\n", obj->craft6);
    if(obj->craft7 != obj->pIndexData->craft7)
      fprintf(fp, "Craft7       %d\n", obj->craft7);
    if(obj->craft8 != obj->pIndexData->craft8)
      fprintf(fp, "Craft8       %d\n", obj->craft8);
    if(obj->craft9 != obj->pIndexData->craft9)
      fprintf(fp, "Craft9       %d\n", obj->craft9);
    if(obj->craft10 != obj->pIndexData->craft10)
      fprintf(fp, "Craft10       %d\n", obj->craft10);
    if(obj->craft11 != obj->pIndexData->craft11)
      fprintf(fp, "Craft11       %d\n", obj->craft11);
    if(obj->craft12 != obj->pIndexData->craft12)
      fprintf(fp, "Craft12       %d\n", obj->craft12);
    if(obj->craft13 != obj->pIndexData->craft13)
      fprintf(fp, "Craft13       %d\n", obj->craft13);
    if(obj->craft14 != obj->pIndexData->craft14)
      fprintf(fp, "Craft14       %d\n", obj->craft14);
    if(obj->craft15 != obj->pIndexData->craft15)
      fprintf(fp, "Craft15       %d\n", obj->craft15);
    if(obj->craft16 != obj->pIndexData->craft16)
      fprintf(fp, "Craft16       %d\n", obj->craft16);
    if(obj->craft17 != obj->pIndexData->craft17)
      fprintf(fp, "Craft17       %d\n", obj->craft17);
    if(obj->craft18 != obj->pIndexData->craft18)
      fprintf(fp, "Craft18       %d\n", obj->craft18);
    if(obj->craft19 != obj->pIndexData->craft19)
      fprintf(fp, "Craft19       %d\n", obj->craft19);
    if(obj->craft20 != obj->pIndexData->craft20)
      fprintf(fp, "Craft20       %d\n", obj->craft20);
  }

  fprintf(fp, "Size   %d\n", obj->size);

  if(obj->value[0] || obj->value[1] || obj->value[2] || obj->value[3] || obj->value[4] || obj->value[5] || obj->value[6])
    fprintf(fp, "Values       %d %d %d %d %d %d %d\n", obj->value[0], obj->value[1], obj->value[2], obj->value[3], obj->value[4], obj->value[5], obj->value[6]);

  switch (obj->item_type)
  {
    case ITEM_PILL:  /* was down there with staff and * * wand, wrongly - Scryn */
    case ITEM_POTION:
    case ITEM_SCROLL:
      if(IS_VALID_SN(obj->value[1]))
        fprintf(fp, "Spell 1      '%s'\n", skill_table[obj->value[1]]->name);

      if(IS_VALID_SN(obj->value[2]))
        fprintf(fp, "Spell 2      '%s'\n", skill_table[obj->value[2]]->name);

      if(IS_VALID_SN(obj->value[3]))
        fprintf(fp, "Spell 3      '%s'\n", skill_table[obj->value[3]]->name);

      break;

    case ITEM_STAFF:
    case ITEM_WAND:
      if(IS_VALID_SN(obj->value[3]))
        fprintf(fp, "Spell 3      '%s'\n", skill_table[obj->value[3]]->name);

      break;
    case ITEM_SALVE:
      if(IS_VALID_SN(obj->value[4]))
        fprintf(fp, "Spell 4      '%s'\n", skill_table[obj->value[4]]->name);

      if(IS_VALID_SN(obj->value[6]))
        fprintf(fp, "Spell 6      '%s'\n", skill_table[obj->value[6]]->name);
      break;
  }

  for(paf = obj->first_affect; paf; paf = paf->next)
  {
    /*
     * Save extra object affects     -Thoric
     */

    if(paf->type < 0 || paf->type >= top_sn)
    {
      fprintf(fp, "Affect       %d %d %d %d %s\n",
              paf->type,
              paf->duration,
              ((paf->location == APPLY_WEAPONSPELL
                || paf->location == APPLY_WEARSPELL
                || paf->location == APPLY_REMOVESPELL
                || paf->location == APPLY_STRIPSN
                || paf->location == APPLY_RECURRINGSPELL) && IS_VALID_SN(paf->modifier)) ? skill_table[paf->modifier]->slot : paf->modifier, paf->location, print_bitvector(&paf->bitvector));
    }
    else
      fprintf(fp, "AffectData   '%s' %d %d %d %s\n",
              skill_table[paf->type]->name,
              paf->duration,
              ((paf->location == APPLY_WEAPONSPELL
                || paf->location == APPLY_WEARSPELL
                || paf->location == APPLY_REMOVESPELL
                || paf->location == APPLY_STRIPSN
                || paf->location == APPLY_RECURRINGSPELL) && IS_VALID_SN(paf->modifier)) ? skill_table[paf->modifier]->slot : paf->modifier, paf->location, print_bitvector(&paf->bitvector));
  }

  for(ed = obj->first_extradesc; ed; ed = ed->next)
    fprintf(fp, "ExtraDescr   %s~ %s~\n", ed->keyword, ed->description);

  fprintf(fp, "End\n\n");

  if(obj->first_content)
    fwrite_obj(ch, obj->last_content, fp, iNest + 1, OS_CARRY, copyover);

  /*
   * Re-add the flag, if it should be there.
   */
  if(pkdisarmed == TRUE)
    xSET_BIT(obj->extra_flags, ITEM_PKDISARMED);

  return;
}

/* Load a char and inventory into a new ch structure. */
bool load_char_obj(DESCRIPTOR_DATA *d, char *name, bool preload, bool copyover, bool quiet, PlayerLoadMode mode)
{
  char                    strsave[MIL];
  CHAR_DATA              *ch;
  FILE                   *fp;
  bool                    found;
  bool                    identity_valid = true;
  struct stat             fst;
  int                     i, x;
  char                    buf[MIL];

  if(mode != PLAYER_LOAD_NORMAL)
  {
    char canonical[13];
    if(!d->login_account_session || d->character || !canonical_login_character(name, canonical) || strcmp(name, canonical))
      return FALSE;
    snprintf(strsave, MIL, "%s%c/%s", PLAYER_DIR, tolower(canonical[0]), canonical);
    if(mode == PLAYER_LOAD_NEW)
    {
      if(lstat(strsave, &fst) != -1 || errno != ENOENT)
        return FALSE;
    }
    // Authenticated copyover needs a full account load, not the legacy preload.
    else if(preload || !login_character_creation_clear(canonical)
        || refresh_login_account_session(d->login_account_session) != ACCOUNT_OK
        || !login_account_has_member(d->login_account_session, canonical)
        || lstat(strsave, &fst) != 0 || !S_ISREG(fst.st_mode))
      return FALSE;
  }

  CREATE(ch, CHAR_DATA, 1);

  if(!ch)
  {
    bug("%s: couldn't create ch.", __FUNCTION__);
    return FALSE;
  }

  for(x = 0; x < MAX_WEAR; x++)
    for(i = 0; i < MAX_LAYERS; i++)
      save_equipment[x][i] = NULL;
  clear_char(ch);
  loading_char = ch;
  CREATE(ch->pcdata, PC_DATA, 1);

  if(!ch->pcdata)
  {
    bug("%s: couldn't create ch->pcdata.", __FUNCTION__);
    return FALSE;
  }

  d->character = ch;
  ch->desc = d;
  ch->pcdata->filename = STRALLOC(name);
  ch->name = NULL;
  ch->act = multimeb(PLR_BLANK, PLR_COMBINE, PLR_PROMPT, -1);
  ch->perm_str = 13;
  ch->perm_int = 13;
  ch->perm_wis = 13;
  ch->perm_dex = 13;
  ch->perm_con = 13;
  ch->perm_cha = 13;
  ch->perm_lck = 13;
  ch->hate_level = 0; /* Default for hate_level */
  ch->ward_dam = 0;
  ch->degree = 1;
  ch->kinetic_dam = 0;
  ch->no_resistant = 0;
  ch->no_susceptible = 0;
  ch->no_immune = 0;
  ch->was_in_room = NULL;

  xCLEAR_BITS(ch->no_affected_by);
  ch->pcdata->condition[COND_THIRST] = STATED;
  ch->pcdata->condition[COND_FULL] = STATED;
  ch->blood = 10;
  ch->pcdata->onboard = 1;
  ch->pcdata->nuisance = NULL;
  ch->pcdata->wizinvis = 0;
  ch->pcdata->charmies = 0;
  ch->pcdata->first_area = ch->pcdata->last_area = NULL;
  ch->pcdata->tmptrust = 0;
  ch->pcdata->extlevel = 0;
  ch->pcdata->tmplevel = 0;
  ch->pcdata->tmpsecond = -1;
  ch->pcdata->tmpthird = -1;
  ch->pcdata->tmparmor = 0;
/*
if ( ch->race != RACE_ANIMAL && ch->Class != CLASS_DRAGONLORD )
{
    ch->pcdata->tmpmax_mana = 0;
    ch->pcdata->tmpmax_move = 0;
    ch->pcdata->tmpmax_hit = 0;
    ch->pcdata->tmpmax_blood = 0;
    ch->pcdata->preglory_hit = 0;
    ch->pcdata->preglory_mana = 0;
    ch->pcdata->preglory_move = 0;
    ch->pcdata->tmpheight = 0;
    ch->pcdata->tmpcrawl = 0;
    ch->pcdata->tmpweight = 0;
    ch->pcdata->tmpclass = 0;
    ch->pcdata->tmprace = 0;  
 }
*/
  ch->pcdata->tmproom = 0;
  if(ch->pcdata->timezone)
    ch->pcdata->timezone = 0;
  ch->mental_state = -10;
  ch->mobinvis = 0;
  for(i = 0; i < MAX_SKILL; i++)
  {
    ch->pcdata->learned[i] = 0;
    ch->pcdata->dlearned[i] = 0;
    ch->pcdata->dshowlearned[i] = FALSE;
    ch->pcdata->dshowdlearned[i] = FALSE;
  }
  ch->pcdata->release_date = 0;
  ch->pcdata->next_siege = 0;
  ch->pcdata->helled_by = NULL;
  ch->pcdata->apply_blood = 0;
  ch->saving_poison_death = 0;
  ch->saving_wand = 0;
  ch->saving_para_petri = 0;
  ch->saving_breath = 0;
  ch->saving_spell_staff = 0;
  ch->style = STYLE_FIGHTING;
  ch->pcdata->pagerlen = 24;
  ch->pcdata->kltime = 5;
  ch->pcdata->first_ignored = NULL; /* Ignore list */
  ch->pcdata->last_ignored = NULL;
  ch->pcdata->clan = NULL;
  ch->morph = NULL;
  ch->pcdata->afkbuf = NULL;  /* Initialize AFK reason buffer - Samson 9-2-98 */
  ch->pcdata->email = NULL; /* Initialize email address - */
  ch->pcdata->lastip = NULL;
  ch->pcdata->homepage = NULL;  /* Initialize homepage - Samson */
  ch->fightingip = NULL;
  ch->pcdata->recast = 0; /* Initalize recast - Samson 1-4-99 */
  ch->pcdata->invite = 0;
  ch->pcdata->adjust = 0;
  ch->pcdata->clanpoints = 0;
  ch->pcdata->tradelevel = 0;
  ch->pcdata->tradeclass = 0;
  ch->pcdata->craftpoints = 0;
  ch->pcdata->banish = 0;
  ch->pcdata->rprate = 0;
  ch->pcdata->boatvnum = 0;
  ch->pcdata->watervnum = 0;
  ch->pcdata->ship = 0;
  ch->pcdata->direction = 0;
  ch->pcdata->cansail = 0;
  ch->pcdata->hull = 0;
  ch->pcdata->monkblood = 0;
  ch->pcdata->mb = 0;
  ch->pcdata->failsafe = 0;
  ch->pcdata->combo1 = NULL;
  ch->pcdata->combo2 = NULL;
  ch->pcdata->combo3 = NULL;
  ch->pcdata->coal1 = NULL;
  ch->pcdata->coal2 = NULL;
  ch->pcdata->coal3 = NULL;
  ch->pcdata->account = NULL;
  ch->pcdata->choice = 0;
// beast master stuff
  ch->pcdata->petlevel = 0;
  ch->pcdata->petexp = 0;
  ch->pcdata->pethungry = 0;
  ch->pcdata->petthirsty = 0;
  ch->pcdata->petaffection = 0;
  ch->pcdata->pethp = 0;
// need check to see if affected by crafted food/drink?
  ch->pcdata->tmp_resist = 0;
  ch->pcdata->lair = 0;
  ch->pcdata->palace = 0;
  ch->pcdata->copyover = FALSE; /* Never changed except when PC is saved during copyover
                                 * save */
  ch->pcdata->vamp_status = NULL;
  ch->pcdata->portalstone = 0;

  ch->pcdata->tag_flags = 0;
  ch->pcdata->bank = NULL;
#ifdef I3
  i3_init_char(ch);
#endif

  found = FALSE;
  snprintf(strsave, MIL, "%s%c/%s", PLAYER_DIR, tolower(name[0]), capitalize(name));
  if(mode != PLAYER_LOAD_NEW && stat(strsave, &fst) != -1)
  {
    if(d->connected != CON_PLOADED && !quiet)
    {
      if(preload)
        snprintf(buf, MIL, "Preloading player data for: %s", ch->pcdata->filename);
      else
        snprintf(buf, MIL, "Loading player data for %s (%dK)", ch->pcdata->filename, (int)fst.st_size / 1024);
      log_string_plus(buf, LOG_COMM, LEVEL_AJ_CPL);
    }
  }
  else
  { /* No player file */

    ch->name = STRALLOC(name);
    ch->short_descr = STRALLOC("");
    ch->long_descr = STRALLOC("");
    ch->description = STRALLOC("");
    ch->editor = NULL;
    ch->pcdata->clan_name = STRALLOC("");
    ch->pcdata->clan = NULL;
    ch->pcdata->council_name = STRALLOC("");
    ch->pcdata->council = NULL;
    ch->pcdata->pet = NULL;
    ch->pcdata->pwd = STRALLOC("");
    ch->pcdata->bamfin = STRALLOC("");
    ch->pcdata->bamfout = STRALLOC("");
    ch->pcdata->rank = STRALLOC("");
    ch->pcdata->bestowments = STRALLOC("");
    ch->pcdata->title = STRALLOC("");
    ch->pcdata->homepage = STRALLOC("");
    ch->pcdata->bio = STRALLOC("");
    ch->pcdata->authed_by = STRALLOC("");
    ch->pcdata->prompt = STRALLOC("");
    ch->pcdata->fprompt = STRALLOC("");
    ch->pcdata->r_range_lo = 0;
    ch->pcdata->r_range_hi = 0;
    ch->pcdata->m_range_lo = 0;
    ch->pcdata->m_range_hi = 0;
    ch->pcdata->o_range_lo = 0;
    ch->pcdata->o_range_hi = 0;
    ch->pcdata->wizinvis = 0;
    update_aris(ch);
    loading_char = NULL;
    return found;
  }

  ch->pcdata->login_ownership.state = LOGIN_OWNERSHIP_UNCHECKED;
  if((fp = FileOpen(strsave, "r")) != NULL)
  {
    int                     iNest;
    bool player_seen = false;
    bool file_end = false;

    for(iNest = 0; iNest < MAX_NEST; iNest++)
      rgObjNest[iNest] = NULL;
    found = TRUE;
    /*
     * Cheat so that bug will show line #'s -- Altrag 
     */
    fpArea = fp;
    mudstrlcpy(strArea, strsave, MIL);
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
        bug("%s: # not found for %s.", __FUNCTION__, name);
        break;
      }
      word = fread_word(fp);
      if(mode == PLAYER_LOAD_ACCOUNT && !player_seen && strcmp(word, "PLAYER"))
        break;
      if(!strcmp(word, "PLAYER"))
      {
        if(player_seen)
        {
          ch->pcdata->login_ownership.state = LOGIN_OWNERSHIP_INVALID;
          if(mode == PLAYER_LOAD_ACCOUNT)
            break;
        }
        player_seen = true;
        identity_valid = fread_char(ch, fp, preload, copyover);
        if(!identity_valid || preload || (mode == PLAYER_LOAD_ACCOUNT && (!ch->name || str_cmp(ch->name, name)
            || !login_account_character_access(d->login_account_session, name, ch->pcdata->login_ownership))))
          break;
      }
      else if(!str_cmp(word, "OBJECT")) /* Objects */
      {
        if(!fread_obj(ch, NULL, fp, OS_CARRY))
        {
          identity_valid = false;
          break;
        }
      }
      else if(!str_cmp(word, "MorphData"))  /* Morphs */
      {
        if(!player_seen || ch->morph)
        {
          identity_valid = false;
          break;
        }
        fread_morph_data(ch, fp);
        if(!ch->morph) /* Never publish transformed stats without the resolved template. */
        {
          identity_valid = false;
          break;
        }
      }
      else if(!strcmp(word, "MOBILE"))
      {
        CHAR_DATA              *mob;

        if((mob = fread_mobile(fp)))
        {
          ch->pcdata->pet = mob;
          mob->master = ch;
          xSET_BIT(mob->affected_by, AFF_CHARM);
        }
        else
        {
          bug("%s: invalid saved mobile", __FUNCTION__);
          identity_valid = false;
          break;
        }
      }
      else if(!str_cmp(word, "VARIABLE")) // Quest Flags
        fread_variable(ch, fp);

      else if(!strcmp(word, "END")) /* Done */
      {
        file_end = !feof(fp) && !ferror(fp);
        break;
      }
      else
      {
        bug("%s: bad section in %s.", __FUNCTION__, name);
        break;
      }
    }
    if(ch->pcdata->login_ownership.state == LOGIN_OWNERSHIP_COMPLETE
        && (!ch->name || str_cmp(ch->name, name)))
      ch->pcdata->login_ownership.state = LOGIN_OWNERSHIP_INVALID;
    if(!preload && (!player_seen || !file_end)) identity_valid = false;
    if(!player_seen || !file_end || preload)
      finish_login_ownership(ch->pcdata->login_ownership, false);
    FileClose(fp);
    fpArea = NULL;
    mudstrlcpy(strArea, "$", MIL);
  }

  if(!identity_valid || (mode == PLAYER_LOAD_ACCOUNT
      && (!found || ch->pcdata->login_ownership.state != LOGIN_OWNERSHIP_COMPLETE)))
  {
    for(x = 0; x < MAX_WEAR; ++x)
      for(i = 0; i < MAX_LAYERS; ++i)
        save_equipment[x][i] = NULL;
    loading_char = NULL;
    return FALSE;
  }

  if(!ch->name)
    ch->name = STRALLOC(name);
  if(!ch->pcdata->clan_name)
  {
    ch->pcdata->clan_name = STRALLOC("");
    ch->pcdata->clan = NULL;
  }
  if(!ch->pcdata->council_name)
  {
    ch->pcdata->council_name = STRALLOC("");
    ch->pcdata->council = NULL;
  }
  if(!ch->pcdata->bio)
    ch->pcdata->bio = STRALLOC("");

  if(!ch->pcdata->authed_by)
    ch->pcdata->authed_by = STRALLOC("");

  if(IS_IMMORTAL(ch))
  {
    if(ch->pcdata->wizinvis < 2)
      ch->pcdata->wizinvis = ch->level;
    assign_area(ch, TRUE);
  }
  if(xIS_SET(ch->act, PLR_FLEE))
    xREMOVE_BIT(ch->act, PLR_FLEE);
  if(file_ver > 1)
  {
    for(i = 0; i < MAX_WEAR; i++)
    {
      for(x = 0; x < MAX_LAYERS; x++)
      {
        if(save_equipment[i][x])
        {
          equip_char(ch, save_equipment[i][x], i);
          save_equipment[i][x] = NULL;
        }
        else
          break;
      }
    }
  }

  /*
   * Rebuild affected_by and RIS to catch errors - FB 
   */
  update_aris(ch);
  loading_char = NULL;
  return found;
}

/* Consume only this record's payload, even if it is malformed or too long. */
static bool fread_companion_line(FILE *fp, char *line, size_t size)
{
  size_t len = 0;
  bool valid = true;
  int c;

  while((c = getc(fp)) != EOF && c != '\n' && c != '\r')
  {
    if(c == '\0' || len == size - 1)
      valid = false;
    else
      line[len++] = c;
  }
  line[len] = '\0';
  return valid && c != EOF;
}

/* Read bounded unsigned decimal; leave the cursor at the next field. */
static int companion_record_value(char *&field, int maximum)
{
  if(*field != ' ' && *field != '\t')
    return -1;
  field += strspn(field, " \t");
  if(*field < '0' || *field > '9')
    return -1;

  int value = 0;
  do
  {
    int digit = *field++ - '0';
    if(value > maximum / 10 || (value == maximum / 10 && digit > maximum % 10))
      return -1;
    value = value * 10 + digit;
  }
  while(*field >= '0' && *field <= '9');

  return (*field == '\0' || *field == ' ' || *field == '\t') ? value : -1;
}

/* Read in a char. */
// Validate the full-width token before storing it in a short or using it
// as an index. This parser is for player records, not NPC definitions.
static bool read_player_registry_id(FILE *fp, short &id, bool race, bool optional, const char *field)
{
  char line[64];
  const bool complete = fread_companion_line(fp, line, sizeof(line));
  const char *word = line + strspn(line, " \t");
  char *end;
  errno = 0;
  const long value = strtol(word, &end, 10);
  const int limit = race ? MAX_RACE : MAX_CLASS;
  if(!complete || errno || end == word || end[strspn(end, " \t")]
     || value < (optional ? -1 : 0) || value >= limit
     || (value != -1 && !(race ? valid_race_id(static_cast<int>(value)) : valid_class_id(static_cast<int>(value)))))
  {
    bug("fread_char: invalid player %s identity", field);
    return false;
  }
  id = static_cast<short>(value);
  return true;
}

static int saved_proficiency_index(const char *name)
{
  if(!VLD_STR(name)) return -1;
  int found = -1;
  for(int sn = 1; sn < top_sn && sn < MAX_SKILL; ++sn)
    if(IS_VALID_SN(sn) && !str_cmp(name, skill_table[sn]->name))
    {
      if(found != -1) return -1;
      found = sn;
    }
  return found;
}

static bool read_proficiency_pair(FILE *fp, short &active, short &inactive, char *&name, bool &show, bool &alternate)
{
  if(!checked_numeric::proficiency(fp, active) || !checked_numeric::proficiency(fp, inactive)) return false;
  name = fread_word(fp);
  return VLD_STR(name) && checked_numeric::read(fp, show, 0, 1) && checked_numeric::read(fp, alternate, 0, 1);
}

static bool fread_char(CHAR_DATA *ch, FILE *fp, bool preload, bool copyover)
{
  bool class_seen = false, race_seen = false, level_seen = false, version_seen = false;
  char                    buf[MSL];
  const char             *word;
  int                     x1, x2;
  short                   killcnt;
  bool                    fMatch;
  int                     max_colors = 0; /* Color code */
  BANK_DATA              *bank = NULL;
  int                     tmpi[MAX_CURR_TYPE];
  int                     currtime = time(0);

  for(x1 = 0; x1 < MAX_CURR_TYPE; x1++)
    tmpi[x1] = 0;

  file_ver = 0;
  killcnt = 0;
  /*
   * Setup color values in case player has none set - Samson 
   */
  memcpy(&ch->colors, &default_set, sizeof(default_set));

  memset(ch->pcdata->colearned, 0, sizeof(ch->pcdata->colearned));
  ch->pcdata->cove_version = 0;
  ch->pcdata->colevel = 0;
  ch->pcdata->cotrust = 0;
  ch->pcdata->comax_blood = 0;
  ch->pcdata->co_blood_present = false;
  ch->pcdata->comax_hit = 0;
  ch->pcdata->comax_mana = 0;
  ch->pcdata->comax_move = 0;
  bool co_seen[MAX_SKILL] = {};
  bool co_version_seen = false;
  bool co_invalid = false;
  int co_count = -1;
  int co_loaded = 0;
  int co_max_hit = 0;
  int co_max_mana = 0;
  int co_max_move = 0;
  bool co_max_hit_seen = false;
  bool co_max_mana_seen = false;
  bool co_max_move_seen = false;
  int co_level = -1;
  int co_trust = -1;
  int co_blood = -1;
  const int co_top = UMIN(top_sn, MAX_SKILL);
  bool numeric_error = false;
  auto stored_number = [&](auto existing) {
    if(!checked_numeric::read(fp, existing)) numeric_error = true;
    return existing;
  };

  for(;;)
  {
    /* Keep the ordinary word reader, but check raw ownership/Companion keys and End. */
    int first;
    do
      first = getc(fp);
    while(first != EOF && isspace(first));
    if(first != EOF)
      ungetc(first, fp);
    long key_start = first == 'C' || first == 'E' || first == 'A' || first == 'a' || first == 'L' || first == 'l' ? ftell(fp) : -1;
    word = first == EOF ? "End" : fread_word(fp);
    bool whole_key = key_start >= 0 && !feof(fp) && !ferror(fp)
                     && ftell(fp) - key_start == (long)strlen(word);
    bool clean_end = whole_key && !strcmp(word, "End");
    if(!str_cmp(word, "LoginAccount") || !str_cmp(word, "AccountLink"))
    {
      read_login_ownership_record(fp, ch->pcdata->login_ownership, !str_cmp(word, "LoginAccount"), whole_key);
      continue;
    }
    if(word[0] == '\0')
    {
      bug("%s: EOF encountered reading file!", __FUNCTION__);
      word = "End";
    }
    fMatch = FALSE;

    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;
      case 'A':
        KEY("Account", ch->pcdata->account, fread_string(fp));
        KEY("Act", ch->act, fread_bitvector(fp));
        KEY("ACPenalty", ch->pcdata->ac_penalty, stored_number(ch->pcdata->ac_penalty));
        KEY("AffectedBy", ch->affected_by, fread_bitvector(fp));

        if(file_ver < 5)
          find_old_age(ch);
        else
        {
          if(!str_cmp(word, "Age"))
          {
            if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
                ch->pcdata->age_bonus, ch->pcdata->day, ch->pcdata->month, ch->pcdata->year)) return false;
            fMatch = TRUE;
            break;
          }
        }
        KEY("Alignment", ch->alignment, stored_number(ch->alignment));
        KEY("AppBlood", ch->pcdata->apply_blood, fread_number(fp));
        KEY("ArenaWins", ch->arena_wins, fread_number(fp));
        KEY("ArenaLoss", ch->arena_loss, fread_number(fp));
        KEY("Armor", ch->armor, stored_number(ch->armor));
        if(!strcmp(word, "Affect") || !strcmp(word, "AffectData"))
        {
          AFFECT_DATA            *paf;

          if(preload)
          {
            fMatch = TRUE;
            fread_to_eol(fp);
            break;
          }
          CREATE(paf, AFFECT_DATA, 1);

          if(!strcmp(word, "Affect"))
          {
            if(!checked_numeric::read(fp, paf->type))
            {
              DISPOSE(paf);
              return false;
            }
          }
          else
          {
            int                     sn;
            char                   *sname = fread_word(fp);

            if((sn = skill_lookup(sname)) < 0)
            {
              if((sn = herb_lookup(sname)) < 0)
                bug("%s: unknown skill (%s).", __FUNCTION__, sname);
            }
            paf->type = sn;
          }
          if(!checked_numeric::read(fp, paf->duration) || !checked_numeric::read(fp, paf->modifier)
             || !checked_numeric::read(fp, paf->location, 0) || paf->location % REVERSE_APPLY >= MAX_APPLY_TYPE)
          {
            DISPOSE(paf);
            return false;
          }
          if(paf->location == APPLY_WEAPONSPELL || paf->location == APPLY_WEARSPELL || paf->location == APPLY_REMOVESPELL || paf->location == APPLY_STRIPSN || paf->location == APPLY_RECURRINGSPELL)
            paf->modifier = slot_lookup(paf->modifier);
          paf->bitvector = fread_bitvector(fp);
          LINK(paf, ch->first_affect, ch->last_affect, next, prev);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "AffectL") || !strcmp(word, "AffectDataL"))
        {
          AFFECT_DATA            *paf;

          if(preload)
          {
            fMatch = TRUE;
            fread_to_eol(fp);
            break;
          }
          CREATE(paf, AFFECT_DATA, 1);

          if(!strcmp(word, "AffectL"))
          {
            if(!affect_identity::numeric_type(fread_word(fp), paf->type))
            {
              bug("fread_char: invalid numeric AffectL identity");
              DISPOSE(paf);
              return false;
            }
          }
          else
          {
            const char *sname = fread_word(fp);
            int sn = skill_lookup(sname);
            if(!IS_VALID_SN(sn) || str_cmp(sname, skill_table[sn]->name))
            {
              const int herb = herb_lookup(sname);
              if(!IS_VALID_HERB(herb) || str_cmp(sname, herb_table[herb]->name))
              {
                bug("fread_char: unresolved AffectDataL identity");
                DISPOSE(paf);
                return false;
              }
              sn = TYPE_HERB + herb;
            }
            paf->type = static_cast<short>(sn);
          }
          int location;
          if(!checked_numeric::read(fp, paf->level) || !checked_numeric::read(fp, paf->duration)
             || !checked_numeric::read(fp, paf->modifier) || !checked_numeric::read(fp, location, 0, SHRT_MAX)
             || location % REVERSE_APPLY >= MAX_APPLY_TYPE)
          {
            DISPOSE(paf);
            return false;
          }
          paf->location = static_cast<short>(location);
          if(character_slot_modifier(location))
          {
            // Existing numeric records have no provenance tag. Never guess an SN fallback.
            const int resolved = affect_identity::unique_index(skill_table, UMIN(top_sn, MAX_SKILL), paf->modifier);
            if(resolved <= 0)
            {
              bug("fread_char: unresolved or ambiguous character affect slot %d", paf->modifier);
              DISPOSE(paf);
              return false;
            }
            paf->modifier = resolved;
          }
          paf->bitvector = fread_bitvector(fp);
          LINK(paf, ch->first_affect, ch->last_affect, next, prev);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Alias"))
        {

          if(preload)
          {
            fMatch = TRUE;
            fread_to_eol(fp);
            break;
          }
          CREATE(pal, ALIAS_DATA, 1);
          pal->name = fread_string(fp);
          pal->cmd = fread_string(fp);
          LINK(pal, ch->pcdata->first_alias, ch->pcdata->last_alias, next, prev);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt1"))
        {
          ch->pcdata->alt1 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt2"))
        {
          ch->pcdata->alt2 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt3"))
        {
          ch->pcdata->alt3 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt4"))
        {
          ch->pcdata->alt4 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt5"))
        {
          ch->pcdata->alt5 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt6"))
        {
          ch->pcdata->alt6 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt7"))
        {
          ch->pcdata->alt7 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt8"))
        {
          ch->pcdata->alt8 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt9"))
        {
          ch->pcdata->alt9 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt10"))
        {
          ch->pcdata->alt10 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt11"))
        {
          ch->pcdata->alt11 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Alt12"))
        {
          ch->pcdata->alt12 = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Rand"))
        {
          ch->pcdata->rand = fread_string(fp);
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "AttrMod"))
        {
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              ch->mod_str, ch->mod_int, ch->mod_wis, ch->mod_dex, ch->mod_con, ch->mod_cha, ch->mod_lck)) return false;
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "AttrPerm"))
        {
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("AuthedBy", ch->pcdata->authed_by, fread_string(fp));
        KEY("Adjust", ch->pcdata->adjust, fread_number(fp));
        break;
      case 'B':
        KEY("Balance", x1, fread_number(fp)); /* Just stopping the bug messages */
        KEY("Banish", ch->pcdata->banish, fread_number(fp));
        KEY("Bardtimer", ch->pcdata->bard, fread_number(fp));
        KEY("Bardsn", ch->pcdata->bardsn, fread_number(fp));
        KEY("Bamfin", ch->pcdata->bamfin, fread_string(fp));
        KEY("Bamfout", ch->pcdata->bamfout, fread_string(fp));
        if(!str_cmp(word, "BankMoney"))
        {
          x1 = x2 = 0;
          while((x1 = fread_number(fp)) >= 0 && x2 < MAX_CURR_TYPE)
            tmpi[x2++] = x1;
          fread_to_eol(fp);
          fMatch = TRUE;
          if(!preload && !(bank = find_bank(ch->name)) && (tmpi[CURR_GOLD] > 0 || tmpi[CURR_SILVER] > 0 || tmpi[CURR_COPPER] > 0 || tmpi[CURR_BRONZE] > 0))
          {
            CREATE(bank, BANK_DATA, 1);
            bank->name = STRALLOC(ch->name);
            bank->password = NULL;
            bank->bronze = 0;
            bank->copper = 0;
            bank->gold = 0;
            bank->silver = 0;
            for(x1 = 0; x1 < MAX_CURR_TYPE; x1++)
            {
              if(x1 == CURR_GOLD)
                bank->gold += tmpi[x1];
              else if(x1 == CURR_SILVER)
                bank->silver += tmpi[x1];
              else if(x1 == CURR_COPPER)
                bank->copper += tmpi[x1];
              else if(x1 == CURR_BRONZE)
                bank->bronze += tmpi[x1];
            }
            ch->pcdata->lastaccountcreated = currtime;
            ch->pcdata->bank = bank;
          }
          break;
        }
        KEY("BaseHp", ch->temp_base_hit, fread_number(fp));
        KEY("Bestowments", ch->pcdata->bestowments, fread_string(fp));
        if(!strcmp(word, "Blood"))
        {
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              ch->blood, ch->max_blood)) return false;
          if(ch->max_blood < 20 && ch->max_mana > 80)
            ch->max_blood = ch->max_mana / 4;
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Bank"))
        {
          char                   *bname = fread_flagstring(fp);
          BANK_DATA              *bank = find_bank(bname);

          if(!bank)
          {
            if(!preload)
              ch_printf(ch, "Account %s no longer exist.\r\n", bname);
          }
          else
            ch->pcdata->bank = bank;

          fMatch = TRUE;
          break;
        }
        KEY("Bio", ch->pcdata->bio, fread_string(fp));
        KEY("Boatvnum", ch->pcdata->boatvnum, fread_number(fp));
        break;
      case 'C':
        KEY("Cansail", ch->pcdata->cansail, fread_number(fp));
        KEY("Channels", ch->pcdata->chan_listen, fread_string(fp));
        if(!strcmp(word, "Clan"))
        {
          ch->pcdata->clan_name = fread_string(fp);
          if(!preload && VLD_STR(ch->pcdata->clan_name) && (ch->pcdata->clan = get_clan(ch->pcdata->clan_name)) == NULL)
          {
            ch_printf(ch, "Warning: the organization %s no longer exists, and therefore you no longer\r\nbelong to that organization.\r\n", ch->pcdata->clan_name);
            if(VLD_STR(ch->pcdata->clan_name))
              STRFREE(ch->pcdata->clan_name);
          }
          fMatch = TRUE;
          break;
        }
        KEY("ChanInvite", ch->chan_invite, fread_number(fp));
        KEY("Choice", ch->pcdata->choice, fread_number(fp));

        if(!strcmp(word, "City"))
        {
          ch->pcdata->city_name = fread_string(fp);
          if(!preload && VLD_STR(ch->pcdata->city_name) && (ch->pcdata->city = get_city(ch->pcdata->city_name)) == NULL)
          {
            ch_printf(ch, "Warning: the city %s no longer exists, and herefore you no longer\r\nbelong to a city.\r\n", ch->pcdata->city_name);
            if(VLD_STR(ch->pcdata->city_name))
              STRFREE(ch->pcdata->city_name);
          }
          fMatch = TRUE;
          break;
        }

        KEY("Clanpoints", ch->pcdata->clanpoints, fread_number(fp));
        KEY("ClanTimer", ch->pcdata->clan_timer, fread_number(fp));
        if(!str_cmp(word, "Class"))
        {
          if(class_seen || !read_player_registry_id(fp, ch->Class, false, false, "Class")) return false;
          class_seen = fMatch = TRUE;
          break;
        }
        KEY("Coal1", ch->pcdata->coal1, fread_string(fp));
        KEY("Coal2", ch->pcdata->coal2, fread_string(fp));
        KEY("Coal3", ch->pcdata->coal3, fread_string(fp));

        KEY("Combo1", ch->pcdata->combo1, fread_string(fp));
        KEY("Combo2", ch->pcdata->combo2, fread_string(fp));
        KEY("Combo3", ch->pcdata->combo3, fread_string(fp));
        /*
         * Load color values - Samson 9-29-98 
         */
        {
          int                     x;

          if(!str_cmp(word, "Colors"))
          {
            for(x = 0; x < max_colors; x++)
              if(!checked_numeric::read(fp, ch->colors[x])) return false;
            fMatch = TRUE;
            break;
          }
        }
        if(!str_cmp(word, "Condition"))
        {
          auto &conditions = ch->pcdata->condition;
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              conditions[0], conditions[1], conditions[2], conditions[3])) return false;
          fMatch = TRUE;
          break;
        }
        KEY("Craftpoints", ch->pcdata->craftpoints, fread_number(fp));

        if(!strcmp(word, "CoCount") || !strcmp(word, "CoVersion"))
        {
          bool is_count = !strcmp(word, "CoCount");
          char *field = buf;
          int value = fread_companion_line(fp, buf, sizeof(buf))
                        && whole_key
                        ? companion_record_value(field, is_count ? UMAX(0, co_top - 1) : 1) : -1;

          if(value < 0 || field[strspn(field, " \t")] != '\0'
             || (is_count ? co_count >= 0 : co_version_seen || value != 1))
          {
            bug("%s: invalid or duplicate %s.", __FUNCTION__, word);
            co_invalid = true;
          }
          else if(is_count)
            co_count = value;
          else
            co_version_seen = true;
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "CoSkill"))
        {
          char *field = buf;
          int value = fread_companion_line(fp, buf, sizeof(buf))
                        && whole_key
                        ? companion_record_value(field, 100) : -1;

          if(!preload)
          {
            char *name = field + strspn(field, " \t");
            bool quoted = *name == '\'' || *name == '"';
            char *end;
            if(quoted)
            {
              char quote = *name++;
              end = strchr(name, quote);
            }
            else
              end = name + strcspn(name, " \t'\"");

            const char *tail = end ? end + (quoted ? 1 : 0) : NULL;
            if(value <= 0 || !tail || end == name || tail[strspn(tail, " \t")] != '\0')
            {
              bug("%s: malformed CoSkill record.", __FUNCTION__);
              co_invalid = true;
            }
            else
            {
              *end = '\0';
              int sn = -1;
              for(int i = 1; i < co_top; i++)
              {
                if(!IS_VALID_SN(i) || str_cmp(name, skill_table[i]->name))
                  continue;
                if(sn != -1)
                {
                  sn = -1; /* Ambiguous: more than one exact match. */
                  break;
                }
                sn = i;
              }

              if(sn < 0 || co_seen[sn])
              {
                bug("%s: unknown, ambiguous or duplicate CoSkill '%s'.", __FUNCTION__, name);
                co_invalid = true;
              }
              else
              {
                ch->pcdata->colearned[sn] = static_cast<short>(value); // companion_record_value limits this to 100
                co_seen[sn] = true;
                co_loaded++;
              }
            }
          }
          fMatch = TRUE;
          break;
        }

        /* Use Companion-only records; the legacy tmp* fields have other users. */
        if(!strcmp(word, "CoLevel") || !strcmp(word, "CoTrust") || !strcmp(word, "CoMaxBlood"))
        {
          const bool is_blood = !strcmp(word, "CoMaxBlood");
          int &stored = is_blood ? co_blood : !strcmp(word, "CoLevel") ? co_level : co_trust;
          char *field = buf;
          const int value = fread_companion_line(fp, buf, sizeof(buf)) && whole_key
            ? companion_record_value(field, is_blood ? INT_MAX : MAX_LEVEL) : -1;
          if(value < 0 || field[strspn(field, " \t")] != '\0' || stored >= 0)
          {
            bug("%s: invalid or duplicate %s.", __FUNCTION__, word);
            co_invalid = true;
          }
          else
            stored = value;
          fMatch = TRUE;
          break;
        }

        /* Companion maximum-resource backup records: exactly one valid record each is required. */
        if(!strcmp(word, "CoMaxHit") || !strcmp(word, "CoMaxMana") || !strcmp(word, "CoMaxMove"))
        {
          char *field = buf;
          /* Match do_companion's HP restoration safeguard; mana and move have no such cap. */
          int maximum = !strcmp(word, "CoMaxHit") ? 100000 : INT_MAX;
          int value = fread_companion_line(fp, buf, sizeof(buf))
                      && whole_key ? companion_record_value(field, maximum) : -1;

          if(value < 0 || field[strspn(field, " \t")] != '\0')
          {
            bug("%s: invalid or out-of-range %s record.", __FUNCTION__, word);
            co_invalid = true;
          }
          else if(!strcmp(word, "CoMaxHit"))
          {
            if(co_max_hit_seen)
            {
              bug("%s: duplicate %s record.", __FUNCTION__, word);
              co_invalid = true;
            }
            else
            {
              co_max_hit_seen = true;
              co_max_hit = value;
            }
          }
          else if(!strcmp(word, "CoMaxMana"))
          {
            if(co_max_mana_seen)
            {
              bug("%s: duplicate %s record.", __FUNCTION__, word);
              co_invalid = true;
            }
            else
            {
              co_max_mana_seen = true;
              co_max_mana = value;
            }
          }
          else
          {
            if(co_max_move_seen)
            {
              bug("%s: duplicate %s record.", __FUNCTION__, word);
              co_invalid = true;
            }
            else
            {
              co_max_move_seen = true;
              co_max_move = value;
            }
          }
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "Council"))
        {
          ch->pcdata->council_name = fread_string(fp);
          if(!preload && VLD_STR(ch->pcdata->council_name) && (ch->pcdata->council = get_council(ch->pcdata->council_name)) == NULL)
          {
            ch_printf(ch, "Warning: the council %s no longer exists, and herefore you no longer\r\nbelong to a council.\r\n", ch->pcdata->council_name);
            if(VLD_STR(ch->pcdata->council_name))
              STRFREE(ch->pcdata->council_name);
          }
          fMatch = TRUE;
          break;
        }
        break;
      case 'D':
        KEY("DExpTimer", ch->pcdata->double_exp_timer, fread_number(fp));
        KEY("Damroll", ch->damroll, stored_number(ch->damroll));
        KEY("Deaf", ch->deaf, fread_bitvector(fp));
        KEY("Deeds", ch->deeds, fread_number(fp));
        KEY("Description", ch->description, fread_string(fp));
        if(!str_cmp(word, "Direction"))
        {
          if(!checked_numeric::read(fp, ch->pcdata->direction, 0, 4)) return false;
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "Dragonform"))
        {
          int                     sn;
          short value;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;

            sn = saved_proficiency_index(fread_word(fp));

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown dragonform skill/spell.");
              return false;
            }
            else
              ch->pcdata->dlearned[sn] = value;
            fMatch = TRUE;
          }
          break;
        }

        break;
        /*
         * 'E' was moved to after 'S' 
         */
      case 'F':
        if(!strcmp(word, "Firstlevel"))
        {
          if(!checked_numeric::level(fp, ch->firstlevel, MAX_LEVEL, true)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("FirstExpR", ch->firstexpratio, fread_number(fp));
        if(!strcmp(word, "Filename"))
        {
          fread_to_eol(fp);
          fMatch = TRUE;
          break;
        }
        KEY("Firstexp", ch->firstexp, fread_number(fp));
        KEY("Fightingip", ch->fightingip, fread_string(fp));
        KEY("Faith", ch->faith, fread_number(fp));
        KEY("Flags", ch->pcdata->flags, fread_number(fp));
        if(!strcmp(word, "FoundArea"))
        {
          FOUND_AREA             *area;

          CREATE(area, FOUND_AREA, 1);
          area->area_name = fread_string(fp);
          if(area->area_name)
            LINK(area, ch->pcdata->first_area, ch->pcdata->last_area, next, prev);
          else
            DISPOSE(area);
          fMatch = TRUE;
          break;
        }
        KEY("Failsafe", ch->pcdata->failsafe, fread_number(fp));
        KEY("FPrompt", ch->pcdata->fprompt, fread_string(fp));
        KEY("Frostbite", ch->pcdata->frostbite, fread_number(fp));
        break;
      case 'G':
        if(!strcmp(word, "GetsDExp"))
        {
          int                     num = fread_number(fp);

          if(num == 1)  /* DEXP WAS ON WHEN THEY QUIT */
            ch->pcdata->getsdoubleexp = TRUE;
          else
            ch->pcdata->getsdoubleexp = FALSE;
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Glory"))
        {
          fread_number(fp);
          fMatch = TRUE;
          break;
        }
        break;

      case 'H':
        KEY("Heaven_time", ch->pcdata->heaven_time, fread_number(fp));
        KEY("Height", ch->height, stored_number(ch->height));
        if(!strcmp(word, "Helled"))
        {
          ch->pcdata->release_date = fread_number(fp);
          ch->pcdata->helled_by = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        KEY("Hitroll", ch->hitroll, stored_number(ch->hitroll));
        KEY("Holdbreath", ch->pcdata->holdbreath, fread_number(fp));
        KEY("Homepage", ch->pcdata->homepage, fread_string(fp));
        if(!strcmp(word, "HpBloodMove"))
        {
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              ch->hit, ch->max_hit, ch->blood, ch->max_blood, ch->move, ch->max_move)) return false;
          fMatch = TRUE;
          break;
        }
        else if(!strcmp(word, "HpManaMove"))
        {
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              ch->hit, ch->max_hit, ch->mana, ch->max_mana, ch->move, ch->max_move)) return false;
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Htown"))
        {
          ch->pcdata->htown_name = fread_string(fp);
          if(!preload && VLD_STR(ch->pcdata->htown_name) && (ch->pcdata->htown = get_htown(ch->pcdata->htown_name)) == NULL)
          {
            ch_printf(ch, "Warning: the htown %s no longer exists, and herefore you no longer\r\nbelong to a htown.\r\n", ch->pcdata->htown_name);
            if(VLD_STR(ch->pcdata->htown_name))
              STRFREE(ch->pcdata->htown_name);
          }
          fMatch = TRUE;
          break;

        }
        KEY("Hull", ch->pcdata->hull, fread_number(fp));
        break;
      case 'I':
        KEY("Invite", ch->pcdata->invite, fread_number(fp));
        if(!strcmp(word, "Ignored"))
        {
          char                   *temp;
          char                    fname[1024];
          struct stat             fst;
          int                     ign;
          IGNORE_DATA            *inode;

          /*
           * Get the name 
           */
          temp = fread_string(fp);

          snprintf(fname, 1024, "%s%c/%s", PLAYER_DIR, tolower(temp[0]), capitalize(temp));

          /*
           * If there isn't a pfile for the name 
           */
          /*
           * then don't add it to the list       
           */
          if(stat(fname, &fst) == -1)
          {
            if(temp)
              STRFREE(temp);
            fMatch = TRUE;
            break;
          }

          /*
           * Count the number of names already ignored 
           */
          for(ign = 0, inode = ch->pcdata->first_ignored; inode; inode = inode->next)
          {
            ign++;
          }

          /*
           * Add the name unless the limit has been reached 
           */
          if(ign >= MAX_IGN)
            bug("%s", "fread_char: too many ignored names");
          else
          {
            /*
             * Add the name to the list 
             */
            CREATE(inode, IGNORE_DATA, 1);
            inode->name = STRALLOC(temp);
            inode->next = NULL;
            inode->prev = NULL;

            LINK(inode, ch->pcdata->first_ignored, ch->pcdata->last_ignored, next, prev);
          }
          if(temp)
            STRFREE(temp);

          fMatch = TRUE;
          break;
        }
        KEY("IllegalPK", ch->pcdata->illegal_pk, fread_number(fp));
        KEY("Immune", ch->immune, fread_number(fp));
#ifdef I3
        if((fMatch = i3_load_char(ch, fp, word)))
          break;
#endif
        break;

      case 'K':
           KEY( "KeepAlive", ch->pcdata->kltime, fread_number( fp ) );
        if(!strcmp(word, "Killed"))
        {
          fMatch = TRUE;
          if(killcnt >= MAX_KILLTRACK || !checked_numeric::read(fp, ch->pcdata->killed[killcnt].vnum)) return false;
          ++killcnt;
        }
        break;

      case 'L':
        if(!str_cmp(word, "LDExpUpdate"))
        {
          int                     dexp = fread_number(fp);

          if(ch->pcdata->getsdoubleexp == TRUE)
          { /* DExp on when player quit.. */
            if((current_time - 3600) > dexp)
            { /* .. but has since run out */
              ch->pcdata->getsdoubleexp = FALSE;
              ch->pcdata->last_dexpupdate = current_time; /* Half hour til next solve */
            }
            else
              ch->pcdata->last_dexpupdate = dexp; /* Dexp is still on! gogogo */
          }
          else  /* DExp was off before, can still * * * * * * * * * start solving * in *
                 * * * half * * * hour */
            ch->pcdata->last_dexpupdate = current_time;
          fMatch = TRUE;
          break;
        }
        KEY("LAIR", ch->pcdata->lair, fread_number(fp));
        KEY("Lastip", ch->pcdata->lastip, fread_string(fp));
        KEY("LastNews", ch->pcdata->last_read_news, fread_number(fp));
        KEY("Lastrated", ch->pcdata->lastrated, fread_number(fp));

        if(!strcmp(word, "Level"))
        {
          if(level_seen || !checked_numeric::level(fp, ch->level, MAX_LEVEL, false)) return false;
          level_seen = fMatch = TRUE;
        }

        KEY("LongDescr", ch->long_descr, fread_string(fp));
        if(!strcmp(word, "Languages"))
        {
          ch->speaks = fread_number(fp);
          ch->speaking = fread_number(fp);
          fMatch = TRUE;
        }
        break;
      case 'M':
        KEY("MapToggle", ch->map_toggle, fread_number(fp));
        KEY("MapSize", ch->map_size, fread_number(fp));
        KEY("MapDescToggle", ch->map_desc_toggle, fread_number(fp));
        KEY("MapNameToggle", ch->map_name_toggle, fread_number(fp));
        KEY("MartialArts", ch->martialarts, fread_number(fp));
        KEY("MapType", ch->map_type, fread_number(fp));
        if(!str_cmp(word, "MaxColors"))
        {
          if(!checked_numeric::read(fp, max_colors, 0, MAX_COLORS)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("MDeaths", ch->pcdata->mdeaths, fread_number(fp));
        KEY("Mentalstate", ch->mental_state, stored_number(ch->mental_state));
        if(!strcmp(word, "MGlory"))
        {
          int                     nul = fread_number(fp);

          nul = 0;
          fMatch = TRUE;
          break;
        }
        KEY("Minsnoop", ch->pcdata->min_snoop, fread_number(fp));
        KEY("MKills", ch->pcdata->mkills, fread_number(fp));
        KEY("Mobinvis", ch->mobinvis, fread_number(fp));
        if(!strcmp(word, "MobRange"))
        {
          ch->pcdata->m_range_lo = fread_number(fp);
          ch->pcdata->m_range_hi = fread_number(fp);
          fMatch = TRUE;
        }
        if(!str_cmp(word, "Money"))
        {
          x1 = x2 = 0;
          while((x1 = fread_number(fp)) >= 0 && x2 < MAX_CURR_TYPE)
            GET_MONEY(ch, x2++) = x1;
          GET_MONEY(ch, CURR_NONE) = 0;
          fread_to_eol(fp);
          fMatch = TRUE;
          break;
        }
        KEY("MobCount", ch->arena_mob_count, fread_number(fp));
        KEY("MonkBlood", ch->pcdata->monkblood, fread_number(fp));
        KEY("MB", ch->pcdata->mb, fread_number(fp));
        break;
      case 'N':
        if(!strcmp(word, "NSong"))
        {
          int sn;
          short value;
          bool                    dshow;

          if(!checked_numeric::proficiency(fp, value)) return false;
          sn = bsearch_skill_exact(fread_word(fp), gsn_first_song, gsn_top_sn - 1);
          if(!checked_numeric::read(fp, dshow, 0, 1)) return false;

          if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
          {
            bug("%s", "Fread_char: unknown song.");
            return false;
          }
          else
          {
            ch->pcdata->learned[sn] = value;
            ch->pcdata->dshowlearned[sn] = dshow;
          }
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "NNSong"))
        {
          short value, dvalue;
          bool dshow, ddshow;
          char *skilltest;
          if(!read_proficiency_pair(fp, value, dvalue, skilltest, dshow, ddshow)) return false;
          const int sn = bsearch_skill_exact(skilltest, gsn_first_song, gsn_top_sn - 1);

          if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
          {
            bug("%s", "Fread_char: unknown song.");
            return false;
          }
          else
          {
            ch->pcdata->learned[sn] = value;
            ch->pcdata->dlearned[sn] = dvalue;
            ch->pcdata->dshowlearned[sn] = dshow;
            ch->pcdata->dshowdlearned[sn] = ddshow;
          }
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "NSkill"))
        {
          char                   *skilltest;
          int sn;
          short value;
          bool                    dshow;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;
            skilltest = fread_word(fp);
            if(!checked_numeric::read(fp, dshow, 0, 1)) return false;

            sn = bsearch_skill_exact(skilltest, gsn_first_skill, gsn_first_spell - 1);

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              sn = saved_proficiency_index(skilltest);
              if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
              {
                bug("%s: unknown skill (%s).", __FUNCTION__, skilltest);
                return false;
              }
              else
              {
                ch->pcdata->learned[sn] = value;
                ch->pcdata->dshowlearned[sn] = dshow;
              }
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dshowlearned[sn] = dshow;
            }
            fMatch = TRUE;
            break;
          }
        }

        if(!strcmp(word, "NNSkill"))
        {
          char *skilltest;
          int sn;
          short value, dvalue;
          bool                    dshow, ddshow;

          if(preload)
            word = "End";
          else
          {
            if(!read_proficiency_pair(fp, value, dvalue, skilltest, dshow, ddshow)) return false;
            sn = bsearch_skill_exact(skilltest, gsn_first_skill, gsn_first_spell - 1);

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              sn = saved_proficiency_index(skilltest);
              if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
              {
                bug("%s: unknown skill (%s).", __FUNCTION__, skilltest);
                return false;
              }
              else
              {
                ch->pcdata->learned[sn] = value;
                ch->pcdata->dlearned[sn] = dvalue;
                ch->pcdata->dshowlearned[sn] = dshow;
                ch->pcdata->dshowdlearned[sn] = ddshow;
              }
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dlearned[sn] = dvalue;
              ch->pcdata->dshowlearned[sn] = dshow;
              ch->pcdata->dshowdlearned[sn] = ddshow;
            }
            fMatch = TRUE;
            break;
          }
        }

        if(!strcmp(word, "NSpell"))
        {
          char                   *skilltest;
          int sn;
          short value;
          bool                    dshow;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;
            skilltest = fread_word(fp);
            if(!checked_numeric::read(fp, dshow, 0, 1)) return false;

            sn = saved_proficiency_index(skilltest);
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s: unknown spell (%s).", __FUNCTION__, skilltest);
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dshowlearned[sn] = dshow;
            }
            fMatch = TRUE;
            break;
          }
        }

        if(!strcmp(word, "NNSpell"))
        {
          char *skilltest;
          int sn;
          short value, dvalue;
          bool                    dshow, ddshow;

          if(preload)
            word = "End";
          else
          {
            if(!read_proficiency_pair(fp, value, dvalue, skilltest, dshow, ddshow)) return false;
            sn = saved_proficiency_index(skilltest);
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s: unknown spell (%s).", __FUNCTION__, skilltest);
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dlearned[sn] = dvalue;
              ch->pcdata->dshowlearned[sn] = dshow;
              ch->pcdata->dshowdlearned[sn] = ddshow;
            }
            fMatch = TRUE;
            break;
          }
        }

        if(!strcmp(word, "NTongue"))
        {
          int sn;
          short value;
          bool                    dshow;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;
            sn = saved_proficiency_index(fread_word(fp));
            if(!checked_numeric::read(fp, dshow, 0, 1)) return false;

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown tongue.");
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dshowlearned[sn] = dshow;
            }
            fMatch = TRUE;
          }
          break;
        }

        if(!strcmp(word, "NNTongue"))
        {
          short value, dvalue;
          bool                    dshow, ddshow;

          if(preload)
            word = "End";
          else
          {
            char *skilltest;
            if(!read_proficiency_pair(fp, value, dvalue, skilltest, dshow, ddshow)) return false;
            const int sn = saved_proficiency_index(skilltest);
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown tongue.");
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dlearned[sn] = dvalue;
              ch->pcdata->dshowlearned[sn] = dshow;
              ch->pcdata->dshowdlearned[sn] = ddshow;
            }
            fMatch = TRUE;
          }
          break;
        }

        if(!strcmp(word, "NWeapon"))
        {
          int sn;
          short value;
          bool                    dshow;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;
            sn = saved_proficiency_index(fread_word(fp));
            if(!checked_numeric::read(fp, dshow, 0, 1)) return false;

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown weapon.");
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dshowlearned[sn] = dshow;
            }
            fMatch = TRUE;
          }
          break;
        }

        if(!strcmp(word, "NNWeapon"))
        {
          short value, dvalue;
          bool                    dshow, ddshow;

          if(preload)
            word = "End";
          else
          {
            char *skilltest;
            if(!read_proficiency_pair(fp, value, dvalue, skilltest, dshow, ddshow)) return false;
            const int sn = saved_proficiency_index(skilltest);
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown weapon.");
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
              ch->pcdata->dlearned[sn] = dvalue;
              ch->pcdata->dshowlearned[sn] = dshow;
              ch->pcdata->dshowdlearned[sn] = ddshow;
            }
            fMatch = TRUE;
          }
          break;
        }

        if(!strcmp(word, "NDragonform"))
        {
          int sn;
          short value;
          bool                    dshow;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;
            sn = saved_proficiency_index(fread_word(fp));
            if(!checked_numeric::read(fp, dshow, 0, 1)) return false;

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown dragonform skill/spell.");
              return false;
            }
            else
            {
              ch->pcdata->dlearned[sn] = value;
              ch->pcdata->dshowdlearned[sn] = dshow;
            }
            fMatch = TRUE;
          }
          break;
        }

        KEY("Name", ch->name, fread_string(fp));
        KEY("NoAffectedBy", ch->no_affected_by, fread_bitvector(fp));
        KEY("NoImmune", ch->no_immune, fread_number(fp));
        KEY("NoResistant", ch->no_resistant, fread_number(fp));
        KEY("NoSusceptible", ch->no_susceptible, fread_number(fp));
        if(!strcmp("Nuisance", word))
        {
          fMatch = TRUE;
          CREATE(ch->pcdata->nuisance, NUISANCE_DATA, 1);
          ch->pcdata->nuisance->time = fread_number(fp);
          ch->pcdata->nuisance->max_time = fread_number(fp);
          ch->pcdata->nuisance->flags = fread_number(fp);
          ch->pcdata->nuisance->power = 1;
        }
        if(!strcmp("NuisanceNew", word))
        {
          fMatch = TRUE;
          CREATE(ch->pcdata->nuisance, NUISANCE_DATA, 1);
          ch->pcdata->nuisance->time = fread_number(fp);
          ch->pcdata->nuisance->max_time = fread_number(fp);
          ch->pcdata->nuisance->flags = fread_number(fp);
          ch->pcdata->nuisance->power = fread_number(fp);
        }
        break;
      case 'O':
        if(!strcmp(word, "ObjRange"))
        {
          ch->pcdata->o_range_lo = fread_number(fp);
          ch->pcdata->o_range_hi = fread_number(fp);
          fMatch = TRUE;
        }
        KEY("ObjCount", ch->arena_obj_count, fread_number(fp));
        break;
      case 'P':
        KEY("Pagerlen", ch->pcdata->pagerlen, stored_number(ch->pcdata->pagerlen));
        KEY("Palace", ch->pcdata->palace, fread_number(fp));
        KEY("Password", ch->pcdata->pwd, fread_string(fp));
        KEY("PDeaths", ch->pcdata->pdeaths, fread_number(fp));
// beast master stuff
        KEY("Petlevel", ch->pcdata->petlevel, stored_number(ch->pcdata->petlevel));
        KEY("Petexp", ch->pcdata->petexp, fread_number(fp));
        KEY("Pethungry", ch->pcdata->pethungry, fread_number(fp));
        KEY("Petthirsty", ch->pcdata->petthirsty, fread_number(fp));
        KEY("Petaffection", ch->pcdata->petaffection, fread_number(fp));
        KEY("Pethp", ch->pcdata->pethp, fread_number(fp));
        KEY("PKills", ch->pcdata->pkills, fread_number(fp));
        KEY("Played", ch->played, fread_number(fp));
        if(!strcmp(word, "PKilled"))
        {
          PKILLED_DATA           *pkill;

          pkill = new_pkill();
          pkill->timekilled = fread_number(fp);
          pkill->name = fread_string(fp);
          LINK(pkill, ch->pcdata->first_pkill, ch->pcdata->last_pkill, next, prev);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Portalstonelag"))
        {
          ch->pcdata->portalstone = fread_number(fp);
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "PotionTimer"))
        {
          ch->pcdata->potionsoob = fread_number(fp);
          ch->pcdata->potionspve = fread_number(fp);
          ch->pcdata->potionspvp = fread_number(fp);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Position"))
        {
          if(!checked_numeric::read(fp, ch->position, 0, 100 + POS_DRAG)
             || (ch->position > POS_DRAG && ch->position < 100)) return false;
          if(ch->position < 100)
          {
            switch (ch->position)
            {
              default:
              case 0:
              case 1:
              case 2:
              case 3:
              case 4:
                break;
              case 5:
                ch->position = 6;
                break;
              case 6:
                ch->position = 8;
                break;
              case 7:
                ch->position = 9;
                break;
              case 8:
                ch->position = 12;
                break;
              case 9:
                ch->position = 13;
                break;
              case 10:
                ch->position = 14;
                break;
              case 11:
                ch->position = 15;
                break;
            }
            fMatch = TRUE;
          }
          else
          {
            ch->position -= 100;
            fMatch = TRUE;
          }
          break;
        }
        if(!str_cmp(word, "Practice"))
        {
          if(!checked_numeric::read(fp, ch->practice)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("Preglory_hit", ch->pcdata->preglory_hit, stored_number(ch->pcdata->preglory_hit));
        KEY("Preglory_mana", ch->pcdata->preglory_mana, stored_number(ch->pcdata->preglory_mana));
        KEY("Preglory_move", ch->pcdata->preglory_move, stored_number(ch->pcdata->preglory_move));
        KEY("Prompt", ch->pcdata->prompt, fread_string(fp));
        if(!strcmp(word, "PTimer"))
        {
          add_timer(ch, TIMER_PKILLED, fread_number(fp), NULL, 0);
          fMatch = TRUE;
          break;
        }
        break;
      case 'Q':
        KEY("QuestCurr", ch->quest_curr, stored_number(ch->quest_curr));
        /*
         * Volk - should have checked bug/typo/idea code .. 
         */
        if(!str_cmp(word, "QuestAccum"))
        {
          int                     accum = fread_number(fp);

          if(accum < ch->quest_curr)
            ch->quest_accum = ch->quest_curr;
          else
            ch->quest_accum = accum;
          fMatch = TRUE;
        }
        break;
      case 'R':
        if(!str_cmp(word, "Race"))
        {
          short race;
          if(race_seen || !read_player_registry_id(fp, race, true, false, "Race")) return false;
          race_seen = TRUE;

          /*
           * IF player is a dragon, make them a dragon! 
           */
          if(ch->Class == CLASS_BLACK || ch->Class == CLASS_RED || ch->Class == CLASS_GOLD || ch->Class == CLASS_SILVER || ch->Class == CLASS_BLUE)
            ch->race = RACE_DRAGON;

          /*
           * IF player is a vampire, make them a vampire - same with celestials 
           */
          if(ch->Class == CLASS_ANGEL)
            ch->race = RACE_CELESTIAL;

          if(ch->Class == CLASS_HELLSPAWN)
            ch->race = RACE_DEMON;

          else if(ch->Class == CLASS_VAMPIRE)
            ch->race = RACE_VAMPIRE;

          else
            ch->race = race;

          fMatch = TRUE;
          break;
        }
        KEY("Rank", ch->pcdata->rank, fread_string(fp));
        KEY("RECAST", ch->pcdata->recast, fread_number(fp));
        KEY("Resistant", ch->resistant, fread_number(fp));
        KEY("Restore_time", ch->pcdata->restore_time, fread_number(fp));
        if(!strcmp(word, "Room"))
        {
          int room_vnum;
          if(!checked_numeric::read(fp, room_vnum)) return false;
          ch->in_room = get_room_index(room_vnum);
          if(!ch->in_room)
            ch->in_room = get_room_index(ROOM_VNUM_LIMBO);
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "RoomRange"))
        {
          ch->pcdata->r_range_lo = fread_number(fp);
          ch->pcdata->r_range_hi = fread_number(fp);
          fMatch = TRUE;
        }
        KEY("Rprate", ch->pcdata->rprate, fread_number(fp));
        break;
      case 'S':
        if(!str_cmp(word, "Secondclass"))
        {
          if(!read_player_registry_id(fp, ch->secondclass, false, true, "Secondclass")) return false;
          fMatch = TRUE;
          break;
        }
        KEY("Secondexp", ch->secondexp, fread_number(fp));
        KEY("SecondExpR", ch->secondexpratio, fread_number(fp));

        if(!strcmp(word, "Secondlevel"))
        {
          if(!checked_numeric::level(fp, ch->secondlevel, MAX_LEVEL, true)) return false;
          fMatch = TRUE;
        }
        KEY("Siege", ch->pcdata->next_siege, fread_number(fp));
        if(!str_cmp(word, "Sex"))
        {
          if(!checked_numeric::read(fp, ch->sex, SEX_NEUTRAL, SEX_FEMALE)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("Ship", ch->pcdata->ship, fread_number(fp));
        KEY("ShortDescr", ch->short_descr, fread_string(fp));
        if(!strcmp(word, "Speed"))
        {
          short                   speed;

          fMatch = TRUE;
          if(!checked_numeric::read(fp, speed)) return false;
          if(!ch->desc)
            break;
          ch->desc->speed = speed;
          break;
        }
        if(!str_cmp(word, "Style"))
        {
          if(!checked_numeric::read(fp, ch->style, STYLE_BERSERK, STYLE_EVASIVE)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("Susceptible", ch->susceptible, fread_number(fp));
        if(!strcmp(word, "SavingThrows"))
        {
          if(!fread_companion_line(fp, buf, sizeof(buf)) || !checked_numeric::fields(buf,
              ch->saving_poison_death, ch->saving_wand, ch->saving_para_petri,
              ch->saving_breath, ch->saving_spell_staff)) return false;
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "Site"))
        {
          if(!preload && !copyover)
            ch_printf(ch, "Last connected from: %s", fread_word(fp));
          else
            fread_to_eol(fp);
          fMatch = TRUE;
          if(preload)
            word = "End";
          else
            break;
        }
        if(!strcmp(word, "Song"))
        {
          int                     sn;
          short value;

          if(!checked_numeric::proficiency(fp, value)) return false;

          sn = bsearch_skill_exact(fread_word(fp), gsn_first_song, gsn_top_sn - 1);
          if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
          {
            bug("%s", "Fread_char: unknown song.");
            return false;
          }
          else
            ch->pcdata->learned[sn] = value;
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "Skill"))
        {
          int                     sn;
          short value;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;
            char                   *skilltest = fread_word(fp);

            sn = bsearch_skill_exact(skilltest, gsn_first_skill, gsn_first_spell - 1);

            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              sn = saved_proficiency_index(skilltest);
              if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
              {
                bug("%s: unknown skill (%s).", __FUNCTION__, skilltest);
                return false;
              }
              else
                ch->pcdata->learned[sn] = value;
            }
            else
              ch->pcdata->learned[sn] = value;
            fMatch = TRUE;
            break;
          }
        }
        if(!strcmp(word, "Spell"))
        {
          int                     sn;
          short value;
          char                   *skilltest;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;

//            sn = bsearch_skill_exact(fread_word(fp), gsn_first_spell, gsn_first_skill - 1);
            skilltest = fread_word(fp);
            sn = saved_proficiency_index(skilltest);
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s: unknown spell (%s).", __FUNCTION__, skilltest);
              return false;
            }
            else
              ch->pcdata->learned[sn] = value;
            fMatch = TRUE;
            break;
          }
        }
        if(strcmp(word, "End"))
          break;
      case 'E':
        if(!strcmp(word, "End"))
        {
          /*
           * Now the char is fully loaded, check for advanced classes here 
           */
          if(!class_seen || !race_seen || !valid_race_id(ch->race)
             || (version_seen && file_ver == SAVEVERSION && !level_seen))
          {
            bug("fread_char: missing or invalid player class, race or level");
            return false;
          }
          if(ch->race == RACE_CELESTIAL)
            ch->Class = CLASS_ANGEL;

          if(ch->race == RACE_DEMON && ch->Class != CLASS_BALROG)
            ch->Class = CLASS_HELLSPAWN;
          else if(ch->race == RACE_DEMON && ch->Class == CLASS_BALROG)
            ch->Class = CLASS_BALROG;

          if(xIS_SET(race_table[ch->race]->flags, RACE_ADVANCED))
          {
            ch->secondclass = -1;
            ch->thirdclass = -1;
          }
          /*
           * Some other checks in here for multiclasses.. 
           */
          if(ch->exp < 0)
            ch->exp = 0;
          if(ch->firstexp < 0)
            ch->firstexp = 0;
          if(ch->secondexp < 0)
            ch->secondexp = 0;
          if(ch->thirdexp < 0)
            ch->thirdexp = 0;
          int                     level = 0;

          /* Reduced trust does not make an actual staff-level character a mortal. */
          const bool normalize_multiclass = ch->level < LEVEL_IMMORTAL && !IS_IMMORTAL(ch);
          if(normalize_multiclass && IS_THIRDCLASS(ch))
          {

            if(ch->level > ((ch->firstlevel + ch->secondlevel + ch->thirdlevel) / 3) + 1)
            { /* Need to be fixed */
              level = ch->level + ch->firstlevel + ch->secondlevel + ch->thirdlevel;
              level /= 4; /* We'll make this their new level */
              ch->level = level;
              ch->firstlevel = level;
              ch->secondlevel = level;
              ch->thirdlevel = level;
              ch->exp = 0;
              ch->firstexp = 0;
              ch->secondexp = 0;
              ch->thirdexp = 0;
            }
          }
          else if(normalize_multiclass && IS_SECONDCLASS(ch))
          {
            if(ch->level > ((ch->firstlevel + ch->secondlevel) / 2) + 1)
            {
              level = ch->level + ch->firstlevel + ch->secondlevel;
              level /= 3; /* We'll make this their new level */
              ch->level = level;
              ch->firstlevel = level;
              ch->secondlevel = level;
              ch->exp = 0;
              ch->firstexp = 0;
              ch->secondexp = 0;
            }
          }

          if(ch->pcdata->chan_listen != NULL)
          {
            MUD_CHANNEL            *channel = NULL;
            char                   *channels = ch->pcdata->chan_listen;
            char                    arg[MIL];

            while(channels[0] != '\0')
            {
              channels = one_argument(channels, arg);

              if(!(channel = find_channel(arg)))
                removename(&ch->pcdata->chan_listen, arg);
            }
          }
          /*
           * Provide at least the one channel - eh, give them ooc too! (Volk)
           */
          else
          {
            ch->pcdata->chan_listen = STRALLOC("chat");
            ch->pcdata->chan_listen = STRALLOC("ooc");
          }
          ch->pcdata->editor = NULL;

          /*
           * no good for newbies at all 
           */
          if(!IS_IMMORTAL(ch) && !ch->speaking)
            ch->speaking = LANG_COMMON;

          if(IS_IMMORTAL(ch))
          {
            ch->speaks = ~0;
            if(ch->speaking == 0)
              ch->speaking = ~0;
          }
          /*
           * this disallows chars from being 6', 180lbs, but easier than a flag 
           */
          if(ch->height == 72)
            ch->height = number_range((int)(race_table[ch->race]->height * .9), (int)(race_table[ch->race]->height * 1.1));
          if(ch->weight == 180)
            ch->weight = number_range((int)(race_table[ch->race]->weight * .9), (int)(race_table[ch->race]->weight * 1.1));

          finish_login_ownership(ch->pcdata->login_ownership, !preload && clean_end);
          /* Only the real player End can certify a complete Companion snapshot. */
          if(!preload && clean_end && xIS_SET(ch->act, PLR_LIFE) && !co_invalid && co_version_seen
             && co_count >= 0 && co_loaded == co_count
             && valid_companion_original_status(co_level, co_trust) && co_level >= ch->level
             && (!companion_uses_blood_backup(ch) || co_blood >= 0)
             && co_max_hit_seen && co_max_mana_seen && co_max_move_seen
             && fread_companion_line(fp, buf, sizeof(buf)) && buf[strspn(buf, " \t")] == '\0')
          {
            ch->pcdata->comax_hit = co_max_hit;
            ch->pcdata->comax_mana = co_max_mana;
            ch->pcdata->comax_move = co_max_move;
            ch->pcdata->colevel = co_level;
            ch->pcdata->cotrust = co_trust;
            ch->pcdata->co_blood_present = co_blood >= 0;
            ch->pcdata->comax_blood = UMAX(0, co_blood);
            ch->pcdata->cove_version = 1;
          }
          else
          {
            if(!preload && (co_invalid || co_version_seen || co_count >= 0 || co_loaded > 0
                 || co_max_hit_seen || co_max_mana_seen || co_max_move_seen
                 || co_level >= 0 || co_trust >= 0 || co_blood >= 0))
            {
              bug("%s: invalid Companion backup (expected %d CoSkill records, accepted %d).",
                  __FUNCTION__, co_count, co_loaded);
              ch->pcdata->cove_version = -1;
            }
            memset(ch->pcdata->colearned, 0, sizeof(ch->pcdata->colearned));
            ch->pcdata->comax_hit = 0;
            ch->pcdata->comax_mana = 0;
            ch->pcdata->comax_move = 0;
          }

          return true;
        }
        KEY("Email", ch->pcdata->email, fread_string(fp));
        KEY("Exp", ch->exp, fread_number(fp));
        KEY("extlevel", ch->pcdata->extlevel, stored_number(ch->pcdata->extlevel));
        break;
      case 'T':
        KEY("Textspeed", ch->pcdata->textspeed, fread_number(fp));
        if(!str_cmp(word, "Thirdclass"))
        {
          if(!read_player_registry_id(fp, ch->thirdclass, false, true, "Thirdclass")) return false;
          fMatch = TRUE;
          break;
        }
        KEY("Thirdexp", ch->thirdexp, fread_number(fp));
        KEY("ThirdExpR", ch->thirdexpratio, fread_number(fp));

        if(!strcmp(word, "Thirdlevel"))
        {
          if(!checked_numeric::level(fp, ch->thirdlevel, MAX_LEVEL, true)) return false;
          fMatch = TRUE;
        }
        KEY("timezone", ch->pcdata->timezone, fread_number(fp));
        if(!str_cmp(word, "Tradelevel") || !str_cmp(word, "Tradeclass"))
        {
          short &field = !str_cmp(word, "Tradelevel") ? ch->pcdata->tradelevel : ch->pcdata->tradeclass;
          if(!checked_numeric::read(fp, field)) return false;
          fMatch = TRUE;
          break;
        }
        if(!strcmp(word, "THYQuestN"))
        {
          int                     number = fread_number(fp);
          int                     progress = fread_number(fp);
          int                     qtimer = fread_number(fp);
          int                     ctimer = fread_number(fp);
          int                     times = fread_number(fp);
          int                     kamount = fread_number(fp);

          QUEST_DATA             *quest = get_quest_from_number(number);

          if(!quest)
            bug("Fread_char: No such quest - %d", number);
          else
          {
            CHQUEST_DATA           *chquest;

            CREATE(chquest, CHQUEST_DATA, 1);
            chquest->progress = progress;
            chquest->questnum = number;
            chquest->questlimit = qtimer;
            chquest->times = times;
            chquest->chaplimit = ctimer;
            chquest->kamount = kamount;
            link_chquest(ch, chquest);
          }
          fMatch = TRUE;
          break;
        }

        /*
         * if(!strcmp(word, "Trade")) { int sn; int value;
         * 
         * if(preload) word = "End"; else { value = fread_number(fp);
         * 
         * // sn = bsearch_skill_exact(fread_word(fp), gsn_first_trade,
         * gsn_first_song - 1); sn = skill_lookup(fread_word(fp)); if(sn < 0)
         * bug("%s", "Fread_char: unknown trade."); else ch->pcdata->learned[sn]
         * = value; fMatch = TRUE; } break; } 
         */
        if(!strcmp(word, "Tongue"))
        {
          int                     sn;
          short value;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;

//            sn = bsearch_skill_exact(fread_word(fp), gsn_first_tongue, gsn_top_sn - 1);
//          sn = bsearch_skill_exact(fread_word(fp), gsn_first_tongue, gsn_first_trade - 1);
            sn = saved_proficiency_index(fread_word(fp));
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown tongue.");
              return false;
            }
            else
            {
              ch->pcdata->learned[sn] = value;
            }
            fMatch = TRUE;
          }
          break;
        }
        if(!str_cmp(word, "Trust"))
        {
          if(!checked_numeric::read(fp, ch->trust, 0, MAX_LEVEL)) return false;
          fMatch = TRUE;
          break;
        }
        /*
         * Let no character be trusted higher than one below maxlevel -- Narn 
         */
        ch->trust = UMIN(ch->trust, MAX_LEVEL - 1);
        if(!strcmp(word, "Title"))
        {
          ch->pcdata->title = fread_string(fp);
          if(isalpha(ch->pcdata->title[0]) || isdigit(ch->pcdata->title[0]))
          {
            snprintf(buf, MSL, " %s", ch->pcdata->title);
            if(ch->pcdata->title)
              STRFREE(ch->pcdata->title);
            ch->pcdata->title = STRALLOC(buf);
          }
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "tmparmor") || !str_cmp(word, "tmptrust") || !str_cmp(word, "tmplevel"))
        {
          short &field = !str_cmp(word, "tmparmor") ? ch->pcdata->tmparmor
              : !str_cmp(word, "tmptrust") ? ch->pcdata->tmptrust : ch->pcdata->tmplevel;
          if(!checked_numeric::read(fp, field)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("TmpResist", ch->pcdata->tmp_resist, fread_number(fp));
        if(!str_cmp(word, "tmpsecond") || !str_cmp(word, "tmpthird"))
        {
          short &id = !str_cmp(word, "tmpsecond") ? ch->pcdata->tmpsecond : ch->pcdata->tmpthird;
          if(!read_player_registry_id(fp, id, false, true, word)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("tmpmax_blood", ch->pcdata->tmpmax_blood, stored_number(ch->pcdata->tmpmax_blood));
        KEY("tmpmax_hit", ch->pcdata->tmpmax_hit, stored_number(ch->pcdata->tmpmax_hit));
        KEY("tmpmax_mana", ch->pcdata->tmpmax_mana, stored_number(ch->pcdata->tmpmax_mana));
        KEY("tmpmax_move", ch->pcdata->tmpmax_move, stored_number(ch->pcdata->tmpmax_move));
        if(!str_cmp(word, "tmpheight") || !str_cmp(word, "tmpcrawl") || !str_cmp(word, "tmpweight"))
        {
          short &field = !str_cmp(word, "tmpheight") ? ch->pcdata->tmpheight
              : !str_cmp(word, "tmpcrawl") ? ch->pcdata->tmpcrawl : ch->pcdata->tmpweight;
          if(!checked_numeric::read(fp, field)) return false;
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "tmpclass") || !str_cmp(word, "tmprace"))
        {
          const bool race = !str_cmp(word, "tmprace");
          short &id = race ? ch->pcdata->tmprace : ch->pcdata->tmpclass;
          if(!read_player_registry_id(fp, id, race, false, word)) return false;
          fMatch = TRUE;
          break;
        }
        KEY("tmproom", ch->pcdata->tmproom, fread_number(fp));
        break;
      case 'U':
        KEY("UsedTrade", ch->used_trade, fread_number(fp));
        break;
      case 'V':
        KEY("Vamp_status", ch->pcdata->vamp_status, fread_string(fp));
        if(!strcmp(word, "Vnum"))
        {
          int vnum;
          if(!checked_numeric::read(fp, vnum, 1)) return false;
          ch->pIndexData = get_mob_index(vnum);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Version"))
        {
          if(version_seen || !checked_numeric::read(fp, file_ver, 0, SAVEVERSION)
             || !checked_numeric::assign(ch->pcdata->version, file_ver)) return false;
          version_seen = fMatch = TRUE;
          break;
        }
        break;
      case 'W':
        KEY("Watervnum", ch->pcdata->watervnum, fread_number(fp));
        KEY("Weight", ch->weight, stored_number(ch->weight));
        if(!strcmp(word, "Weapon"))
        {

          int                     sn;
          short value;

          if(preload)
            word = "End";
          else
          {
            if(!checked_numeric::proficiency(fp, value)) return false;

            sn = saved_proficiency_index(fread_word(fp));
            if(sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn))
            {
              bug("%s", "Fread_char: unknown weapon.");
              return false;
            }
            else
              ch->pcdata->learned[sn] = value;
            fMatch = TRUE;
          }
          break;
        }
        KEY("Wimpy", ch->wimpy, fread_number(fp));
        KEY("WizInvis", ch->pcdata->wizinvis, stored_number(ch->pcdata->wizinvis));
        break;
    }
    if(numeric_error)
    {
      bug("Fread_char: invalid numeric field %s", word);
      return false;
    }
    if(!fMatch)
    {
      bug("Fread_char: no match: %s", word);
      fread_to_eol(fp);
    }
  }
}

struct CorpseRoot { OBJ_DATA *object; ROOM_INDEX_DATA *room; };
static std::set<std::string> rejected_corpse_files;

static bool fread_obj(CHAR_DATA *ch, NOTE_DATA *pnote, FILE *fp, short os_type,
                      std::vector<CorpseRoot> *roots)
{
  OBJ_DATA               *obj = NULL;
  const char             *word;
  int                     iNest;
  bool                    fMatch;
  bool                    fNest;
  bool                    fVnum;
  ROOM_INDEX_DATA        *room = NULL;

  if(ch)
    room = ch->in_room;
  CREATE(obj, OBJ_DATA, 1);

  if(!obj)
    bug("%s: failed to CREATE obj.", __FUNCTION__);

  obj->guid = ++GUID;
  obj->count = 1;
  obj->wear_loc = -1;
  obj->weight = 1;

  fNest = TRUE; /* Requiring a Nest 0 is a waste */
  fVnum = FALSE;
  iNest = 0;

  for(;;)
  {
    if(roots)
    {
      int first;
      do first = getc(fp); while(first != EOF && isspace(first));
      if(first == EOF || ungetc(first, fp) == EOF) goto invalid_object;
    }
    word = fread_word(fp);
    if(feof(fp) || ferror(fp)) goto invalid_object;
    fMatch = FALSE;

    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;

      case 'A':
        KEY("ActionDesc", obj->action_desc, fread_string(fp));

// failure with crafted objects? 

        if(!strcmp(word, "Affect") || !strcmp(word, "AffectData"))
        {
          AFFECT_DATA            *paf;
          int                     pafmod;

          CREATE(paf, AFFECT_DATA, 1);

          if(!strcmp(word, "Affect"))
          {
            if(!checked_numeric::read(fp, paf->type))
            {
              DISPOSE(paf);
              goto invalid_object;
            }
          }
          else
          {
            int                     sn;
            char                   *skilltest;

            skilltest = fread_word(fp);
            sn = skill_lookup(skilltest);
            if(sn < -1)
              bug("%s: unknown skill (%s).", __FUNCTION__, skilltest);
            else if(sn < 1)
// Volk: Don't really need a paf->type in here anyway. But could put one.
              ;
            else
              paf->type = sn;
          }
          if(!checked_numeric::read(fp, paf->duration) || !checked_numeric::read(fp, pafmod)
             || !checked_numeric::read(fp, paf->location, 0) || paf->location % REVERSE_APPLY >= MAX_APPLY_TYPE)
          {
            DISPOSE(paf);
            goto invalid_object;
          }
          paf->bitvector = fread_bitvector(fp);
          if(paf->location == APPLY_WEAPONSPELL || paf->location == APPLY_WEARSPELL || paf->location == APPLY_STRIPSN || paf->location == APPLY_REMOVESPELL || paf->location == APPLY_RECURRINGSPELL)
            paf->modifier = slot_lookup(pafmod);
          else
            paf->modifier = pafmod;
          if(strcmp(a_types[paf->location % REVERSE_APPLY], "unused"))
            LINK(paf, obj->first_affect, obj->last_affect, next, prev);
          else
            DISPOSE(paf);
          fMatch = TRUE;
          break;
        }
        break;

      case 'C':
        KEY("City", obj->whichcity, fread_string(fp));
        if(!str_cmp(word, "Color")) { fMatch = checked_numeric::read(fp, obj->color); break; }
        if(!str_cmp(word, "Cost")) { fMatch = checked_numeric::read(fp, obj->cost); break; }
        if(!str_cmp(word, "Count"))
        {
          if(!checked_numeric::read(fp, obj->count, 1)) goto invalid_object;
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Currtype"))
        {
          if(!checked_numeric::read(fp, obj->currtype, 0, MAX_CURR_TYPE - 1)) goto invalid_object;
          fMatch = TRUE;
          break;
        }
        if(!obj->pIndexData) goto invalid_object;
        if(obj->pIndexData->vnum == 16243 || obj->pIndexData->vnum == 16244
           || obj->pIndexData->vnum == 16245 || obj->pIndexData->vnum == 11247
           || obj->pIndexData->vnum == 11248 || obj->pIndexData->vnum == 11249 || obj->pIndexData->vnum == 11250 || obj->pIndexData->vnum == 16246 || obj->pIndexData->vnum == 35548)
        {
          short *const craft[] = { &obj->craft1, &obj->craft2, &obj->craft3, &obj->craft4, &obj->craft5,
            &obj->craft6, &obj->craft7, &obj->craft8, &obj->craft9, &obj->craft10, &obj->craft11, &obj->craft12,
            &obj->craft13, &obj->craft14, &obj->craft15, &obj->craft16, &obj->craft17, &obj->craft18,
            &obj->craft19, &obj->craft20 };
          unsigned slot;
          if(str_prefix("Craft", word) || !checked_numeric::parse(word + 5, slot) || slot < 1 || slot > 20
             || !checked_numeric::read(fp, *craft[slot - 1])) goto invalid_object;
          fMatch = TRUE;
        }
        break;

      case 'D':
        KEY("Description", obj->description, fread_string(fp));
        break;

      case 'E':
        KEY("ExtraFlags", obj->extra_flags, fread_bitvector(fp));
        if(!str_cmp(word, "Extra")) { fMatch = checked_numeric::read(fp, obj->extra); break; }
        if(!str_cmp(word, "Extra2")) { fMatch = checked_numeric::read(fp, obj->extra2); break; }
        if(!str_cmp(word, "Extra3")) { fMatch = checked_numeric::read(fp, obj->extra3); break; }
        if(!str_cmp(word, "Extra4")) { fMatch = checked_numeric::read(fp, obj->extra4); break; }

        if(!strcmp(word, "ExtraDescr"))
        {
          EXTRA_DESCR_DATA       *ed;

          CREATE(ed, EXTRA_DESCR_DATA, 1);

          ed->keyword = fread_string(fp);
          ed->description = fread_string(fp);
          LINK(ed, obj->first_extradesc, obj->last_extradesc, next, prev);
          fMatch = TRUE;
        }

        if(!strcmp(word, "End"))
        {
          if(os_type == OS_CORPSE && !room) room = get_room_index(ROOM_VNUM_LIMBO);
          if((os_type == OS_CORPSE && (!room || iNest != 0 || !roots || !obj->pIndexData
                                      || obj->pIndexData->vnum != OBJ_VNUM_CORPSE_PC))
             || (roots && iNest == 1 && rgObjNest[0] && rgObjNest[0]->count != 1)
             || (os_type == OS_CARRY && !iNest && !ch)
             || (os_type == OS_AUCTION && (!pnote || (iNest == 0) == (pnote->obj != NULL)))
             || !fNest || !fVnum || !obj->pIndexData || (iNest && !rgObjNest[iNest - 1])
             || obj->pIndexData->count > SHRT_MAX - obj->count || numobjsloaded > INT_MAX - obj->count
             || physicalobjects == INT_MAX) goto invalid_object;
          {
            short                   wear_loc = obj->wear_loc;

            if(!obj->name)
              obj->name = QUICKLINK(obj->pIndexData->name);
            if(!obj->description)
              obj->description = QUICKLINK(obj->pIndexData->description);
            if(!obj->short_descr)
              obj->short_descr = QUICKLINK(obj->pIndexData->short_descr);
            if(!obj->action_desc)
              obj->action_desc = QUICKLINK(obj->pIndexData->action_desc);
            // Corpse consumers take the owner at short_descr + 14.
            if(obj->pIndexData->vnum == OBJ_VNUM_CORPSE_PC &&
               (!obj->short_descr || strlen(obj->short_descr) <= 14)) goto invalid_object;
            LINK(obj, first_object, last_object, next, prev);
            obj->pIndexData->count += obj->count;
            if(!obj->serial)
            {
              cur_obj_serial = UMAX((cur_obj_serial + 1) & (BV30 - 1), 1);
              obj->serial = obj->pIndexData->serial = cur_obj_serial;
            }
            if(fNest)
              rgObjNest[iNest] = obj;
            numobjsloaded += obj->count;
            ++physicalobjects;
            if(file_ver > 1 || obj->wear_loc < -1 || obj->wear_loc >= MAX_WEAR)
              obj->wear_loc = -1;
            /*
             * Corpse saving. -- Altrag 
             */
            if(os_type == OS_CORPSE)
            {
              /*
               * Give the corpse a timer if there isn't one 
               */

              if(obj->timer < 1)
                obj->timer = 40;
              // Children follow the root; decide Hall preservation only at commit.
              // No room grouping, fall callbacks or corpse writes before the file terminator.
              roots->push_back({obj, room});
            }
            else if(os_type == OS_AUCTION)
            {
              if(!iNest) pnote->obj = obj;
              else
              {
                separate_obj(rgObjNest[iNest - 1]);
                obj = obj_to_obj(obj, rgObjNest[iNest - 1]);
              }
            }
            else if(iNest == 0 || rgObjNest[iNest] == NULL)
            {
              int                     slot = -1;
              bool                    reslot = FALSE;

              // Never queue a pet's inventory in the player's re-equip array.
              if(ch && !IS_NPC(ch) && file_ver > 1 && wear_loc > -1 && wear_loc < MAX_WEAR)
              {
                int                     x;

                for(x = 0; x < MAX_LAYERS; x++)
                  if(!save_equipment[wear_loc][x])
                  {
                    save_equipment[wear_loc][x] = obj;
                    slot = x;
                    reslot = TRUE;
                    break;
                  }
                if(x == MAX_LAYERS)
                  bug("Fread_obj: too many layers %d", wear_loc);
              }
              obj = obj_to_char(obj, ch);
              if(reslot && slot != -1)
                save_equipment[wear_loc][slot] = obj;
            }
            else
            {
              if(rgObjNest[iNest - 1])
              {
                separate_obj(rgObjNest[iNest - 1]);
                obj = obj_to_obj(obj, rgObjNest[iNest - 1]);
              }
              else
                bug("Fread_obj: nest layer missing %d", iNest - 1);
            }
            if(fNest)
              rgObjNest[iNest] = obj;
            for(int deeper = iNest + 1; deeper < MAX_NEST; ++deeper) rgObjNest[deeper] = NULL;
            return true;
          }
        }
        break;

      case 'G':
        if(!str_cmp(word, "Glory")) fMatch = checked_numeric::read(fp, obj->glory);
        break;

      case 'I':
        if(!str_cmp(word, "ItemType"))
        {
          if(!checked_numeric::read(fp, obj->item_type, 0, MAX_ITEM_TYPE - 1)) goto invalid_object;
          fMatch = TRUE;
        }
        break;

      case 'L':
        if(!str_cmp(word, "Level"))
        {
          if(!checked_numeric::read(fp, obj->level)) goto invalid_object;
          fMatch = TRUE;
        }
        break;

      case 'N':
        KEY("Name", obj->name, fread_string(fp));

        if(!strcmp(word, "Nest"))
        {
          if(!checked_numeric::read(fp, iNest)) goto invalid_object;
          if(iNest < 0 || iNest >= MAX_NEST)
          {
            bug("Fread_obj: bad nest %d.", iNest);
            iNest = 0;
            fNest = FALSE;
          }
          fMatch = TRUE;
        }
        break;

      case 'O':
        KEY("Owner", obj->owner, fread_string(fp));
        break;

      case 'R':
        if(!str_cmp(word, "Room"))
        {
          int vnum;
          if(!checked_numeric::read(fp, vnum)) goto invalid_object;
          room = get_room_index(vnum);
          fMatch = TRUE;
        }
        else if(!str_cmp(word, "Rvnum")) fMatch = checked_numeric::read(fp, obj->room_vnum);
        break;

      case 'S':
        KEY("ShortDescr", obj->short_descr, fread_string(fp));
        if(!str_cmp(word, "Size"))
        {
          // build.c also accepts the special equipment size 77.
          if(!checked_numeric::read(fp, obj->size, 0) || (obj->size > 7 && obj->size != 77)) goto invalid_object;
          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "Spell"))
        {
          int                     iValue;
          int                     sn;
          char                   *skilltest;

          if(!checked_numeric::read(fp, iValue, 0, 6)) goto invalid_object;
          skilltest = fread_word(fp);
          sn = skill_lookup(skilltest);
          if(iValue < 0 || iValue > 6)
            bug("Fread_obj: bad iValue %d.", iValue);
          else if(sn < -1)
            bug("%s: unknown skill (%s).", __FUNCTION__, skilltest);
          else if(sn < 1) // Volk: Leaving room for -1
            // (nothing) and 0 (reserved) - I
            // know, dirty hack but it's fast.
            ;
          else
            obj->value[iValue] = sn;
          fMatch = TRUE;
          break;
        }

        break;

      case 'T':
        if(!str_cmp(word, "Timer"))
        {
          if(!checked_numeric::read(fp, obj->timer)) goto invalid_object;
          fMatch = TRUE;
        }
        break;

      case 'V':
        if(!strcmp(word, "Values"))
        {
          char values[MSL];
          auto &v = obj->value;
          if(!fread_companion_line(fp, values, sizeof(values))
             || !checked_numeric::fields(values, v[0], v[1], v[2], v[3], v[4], v[5], v[6])) goto invalid_object;

          /*
           * Volk - let's make sure we don't get any bugged sharp blunt weapons hahah! 
           */
          if((obj->item_type == ITEM_WEAPON || obj->item_type == ITEM_PROJECTILE) && !CAN_SHARPEN(obj))
            obj->value[6] = 0;

          fMatch = TRUE;
          break;
        }

        if(!strcmp(word, "Vnum"))
        {
          int                     vnum;

          if(!checked_numeric::read(fp, vnum, 1)) goto invalid_object;
          if((obj->pIndexData = get_obj_index(vnum)) == NULL)
          {
            bug("%s: no object for vnum %d.", __FUNCTION__, vnum);
            fVnum = FALSE;
          }
          else
          {
            fVnum = TRUE;
            obj->cost = obj->pIndexData->cost;
            obj->currtype = obj->pIndexData->currtype;
            obj->color = obj->pIndexData->color;
            if(AREA_VERSION_WRITE >= 10)
            {
              obj->extra = obj->pIndexData->extra;
              obj->extra2 = obj->pIndexData->extra2;
              obj->extra3 = obj->pIndexData->extra3;
              obj->extra4 = obj->pIndexData->extra4;
            }

            if(AREA_VERSION_WRITE >= 8
               && (obj->pIndexData->vnum == 16243 || obj->pIndexData->vnum == 16244
                   || obj->pIndexData->vnum == 16245
                   || obj->pIndexData->vnum == 11247
                   || obj->pIndexData->vnum == 11248 || obj->pIndexData->vnum == 11249 || obj->pIndexData->vnum == 11250 || obj->pIndexData->vnum == 16246 || obj->pIndexData->vnum == 35548))
            {
              obj->craft1 = obj->pIndexData->craft1;
              obj->craft2 = obj->pIndexData->craft2;
              obj->craft3 = obj->pIndexData->craft3;
              obj->craft4 = obj->pIndexData->craft4;
              obj->craft5 = obj->pIndexData->craft5;
              obj->craft6 = obj->pIndexData->craft6;
              obj->craft7 = obj->pIndexData->craft7;
              obj->craft8 = obj->pIndexData->craft8;
              obj->craft9 = obj->pIndexData->craft9;
              obj->craft10 = obj->pIndexData->craft10;
              obj->craft11 = obj->pIndexData->craft11;
              obj->craft12 = obj->pIndexData->craft12;
              obj->craft13 = obj->pIndexData->craft13;
              obj->craft14 = obj->pIndexData->craft14;
              obj->craft15 = obj->pIndexData->craft15;
              obj->craft16 = obj->pIndexData->craft16;
              obj->craft17 = obj->pIndexData->craft17;
              obj->craft18 = obj->pIndexData->craft18;
              obj->craft19 = obj->pIndexData->craft19;
              obj->craft20 = obj->pIndexData->craft20;
            }
            obj->weight = obj->pIndexData->weight;
            obj->item_type = obj->pIndexData->item_type;
            obj->wear_flags = obj->pIndexData->wear_flags;
            obj->extra_flags = obj->pIndexData->extra_flags;
          }
          fMatch = TRUE;
          break;
        }
        break;

      case 'W':
        if(!str_cmp(word, "WearFlags")) fMatch = checked_numeric::read(fp, obj->wear_flags);
        else if(!str_cmp(word, "WearLoc")) fMatch = checked_numeric::read(fp, obj->wear_loc, -1, MAX_WEAR - 1);
        else if(!str_cmp(word, "Weight")) fMatch = checked_numeric::read(fp, obj->weight);
        break;

    }

    if(fMatch) continue;
invalid_object:
    {
      EXTRA_DESCR_DATA       *ed;
      AFFECT_DATA            *paf;

      reset_object_nesting();
      bug("Fread_obj: invalid or incomplete object record");
      if(obj->whichcity) STRFREE(obj->whichcity);
      if(obj->owner) STRFREE(obj->owner);
      if(obj->action_desc) STRFREE(obj->action_desc);
      if(obj->name)
        STRFREE(obj->name);
      if(obj->description)
        STRFREE(obj->description);
      if(obj->short_descr)
        STRFREE(obj->short_descr);
      while((ed = obj->first_extradesc) != NULL)
      {
        if(VLD_STR(ed->keyword))
          STRFREE(ed->keyword);
        if(VLD_STR(ed->description))
          STRFREE(ed->description);

        UNLINK(ed, obj->first_extradesc, obj->last_extradesc, next, prev);
        DISPOSE(ed);
      }
      while((paf = obj->first_affect) != NULL)
      {
        UNLINK(paf, obj->first_affect, obj->last_affect, next, prev);
        DISPOSE(paf);
      }
      DISPOSE(obj);
      return false;
    }
  }
}

bool fread_obj(CHAR_DATA *ch, NOTE_DATA *pnote, FILE *fp, short os_type)
{
  return fread_obj(ch, pnote, fp, os_type, nullptr);
}

void set_alarm(long seconds)
{
#ifdef WIN32
  kill_timer(); /* kill old timer */
  timer_code = timeSetEvent(seconds * 1000L, 1000, alarm_handler, 0, TIME_PERIODIC);
#else
  alarm(seconds);
#endif
}

bool check_parse_name   args((char *name, bool newchar));

void do_last(CHAR_DATA *ch, char *argument)
{
  char                    buf[MSL], arg[MIL], name[MIL];
  int                     max = -1, cnt = 0, days = 0, tcount = 0, lcount = 0, tmsize = 0, lmsize = 0, tksize = 0, lksize = 0, tsize = 0, lsize = 0;
  DIR                    *dp, *edp;
  struct dirent          *de, *ep;
  struct stat             fst;

  one_argument(argument, arg);
  if(arg == NULL || arg[0] == '\0' || is_number(arg))
  {
    if(get_trust(ch) < LEVEL_AJ_SGT)
    {
      send_to_char("Usage: last <player name>\r\n", ch);
      return;
    }
    if(arg != NULL && is_number(arg))
      max = atoi(arg);
    if(!(dp = opendir(PLAYER_DIR)))
    {
      bug("%s: can't open %s", __FUNCTION__, PLAYER_DIR);
      perror(PLAYER_DIR);
      return;
    }
    while((de = readdir(dp)))
    {
      if(de->d_name[0] == '.')
        continue;
      snprintf(buf, sizeof(buf), "%s%s", PLAYER_DIR, de->d_name);
      if(!(edp = opendir(buf)))
      {
        bug("%s: can't open %s", __FUNCTION__, buf);
        perror(buf);
        closedir(dp);
        dp = NULL;
        return;
      }
      while((ep = readdir(edp)))
      {
        if(ep->d_name[0] == '.')
          continue;

        snprintf(buf, sizeof(buf), "%s%s/%s", PLAYER_DIR, de->d_name, ep->d_name);
        if(stat(buf, &fst) == -1)
          continue;
        tcount++;
        tsize += (int)fst.st_size;
        while(tsize > 1024)
        {
          tksize++;
          tsize -= 1024;
        }
        while(tksize > 1024)
        {
          tmsize++;
          tksize -= 1024;
        }
        days = ((current_time - fst.st_mtime) / 86400);
        snprintf(buf, sizeof(buf), "%12s(%dK)(%dD)", ep->d_name, (int)fst.st_size / 1024, days);
        ch_printf(ch, "%24s", buf);
        if(++cnt == 3 || tcount == max)
        {
          cnt = 0;
          send_to_char("\r\n", ch);
        }
        if(tcount == max)
          break;
      }
      closedir(edp);
      edp = NULL;
      if(tcount == max)
        break;
    }
    if(cnt != 0 && tcount != max)
      send_to_char("\r\n", ch);
    closedir(dp);
    dp = NULL;

    ch_printf(ch, "\r\nPFiles: %d", tcount);
    if(tmsize > 0)
      ch_printf(ch, "(%dMB)", tmsize);
    else if(tksize > 0)
      ch_printf(ch, "(%dKB)", tksize);
    else
      ch_printf(ch, "(%dB)", tsize);
    ch_printf(ch, " Lua Files: %d", lcount);
    if(lmsize > 0)
      ch_printf(ch, "(%dMB)", lmsize);
    else if(lksize > 0)
      ch_printf(ch, "(%dKB)", lksize);
    else
      ch_printf(ch, "(%dB)", lsize);
    send_to_char("\r\n", ch);

    return;
  }
  mudstrlcpy(name, capitalize(arg), sizeof(name));
  snprintf(buf, sizeof(buf), "%s%c/%s", PLAYER_DIR, tolower(arg[0]), name);
  if(stat(buf, &fst) != -1 && check_parse_name(capitalize(name), FALSE))
    ch_printf(ch, "%s(%dK) was last on: %s\r\n", name, (int)fst.st_size / 1024, ctime(&fst.st_mtime));
  else
    ch_printf(ch, "%s was not found.\r\n", name);
}

/*
 * Added support for removeing so we could take out the write_corpses
 * so we could take it out of the save_char_obj function. --Shaddai
 */

void write_corpses(CHAR_DATA *ch, char *name, OBJ_DATA *objrem)
{
  OBJ_DATA               *corpse;
  FILE                   *fp = NULL;

  /*
   * Name and ch support so that we dont have to have a char to save their
   * corpses.. (ie: decayed corpses while offline) 
   */
  if(ch && IS_NPC(ch))
  {
    bug("%s", "Write_corpses: writing NPC corpse.");
    return;
  }
  if(ch)
    name = ch->name;
  /*
   * Go by vnum, less chance of screwups. -- Altrag 
   */
  if(!VLD_STR(name) || rejected_corpse_files.count(capitalize(name))) return;
  for(corpse = first_object; corpse; corpse = corpse->next)
    if(corpse->pIndexData->vnum == OBJ_VNUM_CORPSE_PC && corpse->in_room != NULL && corpse->short_descr
       && strlen(corpse->short_descr) > 14 && !str_cmp(corpse->short_descr + 14, name) && objrem != corpse)
    {
      if(!fp)
      {
        char                    buf[127];

        snprintf(buf, 127, "%s%s", CORPSE_DIR, capitalize(name));
        if(!(fp = FileOpen(buf, "w")))
        {
          bug("%s", "Write_corpses: Cannot open file.");
          perror(buf);
          return;
        }
      }
      fwrite_obj(ch, corpse, fp, 0, OS_CORPSE, FALSE);
    }
  if(fp)
  {
    fprintf(fp, "#END\n\n");
    FileClose(fp);
  }
  else
  {
    char                    buf[127];

    snprintf(buf, 127, "%s%s", CORPSE_DIR, capitalize(name));
    remove(buf);
  }
  return;
}

void load_corpses(void)
{
  DIR                    *dp;
  struct dirent          *de;

  if(!(dp = opendir(CORPSE_DIR)))
  {
    bug("%s", "Load_corpses: can't open CORPSE_DIR");
    perror(CORPSE_DIR);
    return;
  }

  const auto previous_falling = falling;
  falling = 1;  /* Suppress corpse writes while loading and unwinding. */
  while((de = readdir(dp)) != NULL)
  {
    if(de->d_name[0] != '.')
    {
      const std::string key = capitalize(de->d_name);
      const int length = snprintf(strArea, MIL, "%s%s", CORPSE_DIR, de->d_name);
      if(length < 0 || length >= MIL || !(fpArea = FileOpen(strArea, "r")))
      {
        rejected_corpse_files.insert(key);
        bug("%s: unreadable corpse file; automatic writes blocked", __FUNCTION__);
        continue;
      }
      reset_object_nesting();
      std::vector<CorpseRoot> roots;
      bool complete = FALSE;
      char section[32];
      while(fscanf(fpArea, "%31s", section) == 1)
      {
        if(section[0] == '*') { fread_to_eol(fpArea); continue; }
        if(!strcmp(section, "#CORPSE"))
        {
          reset_object_nesting();
          if(!fread_obj(NULL, NULL, fpArea, OS_CORPSE, &roots)) break;
        }
        else if(!strcmp(section, "#OBJECT"))
        {
          if(roots.empty() || !fread_obj(NULL, NULL, fpArea, OS_CARRY, &roots)) break;
        }
        else
        {
          complete = !strcmp(section, "#END") && fscanf(fpArea, "%31s", section) == EOF && !ferror(fpArea);
          break;
        }
      }
      FileClose(fpArea);
      fpArea = NULL;
      reset_object_nesting();
      if(!complete)
      {
        rejected_corpse_files.insert(key);
        bug("%s: rejected corpse file; automatic writes blocked", __FUNCTION__);
      }
      for(const auto &root : roots)
      {
        if(complete)
        {
          if(root.room->vnum == ROOM_VNUM_HALLOFFALLEN && root.object->first_content)
            root.object->timer = -1;
          obj_to_room(root.object, root.room);
        }
        else extract_obj(root.object); // Also removes children and reverses object counts.
      }
    }
  }
  fpArea = NULL;
  mudstrlcpy(strArea, "$", MIL);
  closedir(dp);
  falling = previous_falling;
  return;
}

/* This will write one mobile structure pointed to be fp --Shaddai */
void fwrite_mobile(FILE * fp, CHAR_DATA *mob)
{
  bool                    mounted = FALSE;

  if(!IS_NPC(mob) || !fp)
    return;
  fprintf(fp, "#MOBILE\n");
  fprintf(fp, "Vnum        %d\n", mob->pIndexData->vnum);
  if(mob->in_room)
  {
    fprintf(fp, "Room        %d\n", (mob->in_room == get_room_index(ROOM_VNUM_LIMBO) && mob->was_in_room) ? mob->was_in_room->vnum : mob->in_room->vnum);
  }
  if(VLD_STR(mob->name) && VLD_STR(mob->pIndexData->player_name) && str_cmp(mob->name, mob->pIndexData->player_name))
    fprintf(fp, "Name         %s~\n", mob->name);
  if(VLD_STR(mob->short_descr) && VLD_STR(mob->pIndexData->short_descr) && str_cmp(mob->short_descr, mob->pIndexData->short_descr))
    fprintf(fp, "Short        %s~\n", mob->short_descr);
  if(VLD_STR(mob->long_descr) && VLD_STR(mob->pIndexData->long_descr) && str_cmp(mob->long_descr, mob->pIndexData->long_descr))
    fprintf(fp, "Long         %s~\n", mob->long_descr);
  if(VLD_STR(mob->description) && VLD_STR(mob->pIndexData->description) && str_cmp(mob->description, mob->pIndexData->description))
    fprintf(fp, "Description  %s~\n", mob->description);

  fprintf(fp, "Level         %d\n", mob->level);
  fprintf(fp, "Hitpoints     %d %d\n", mob->hit, mob->max_hit);
  fprintf(fp, "Mana          %d %d\n", mob->mana, mob->max_mana);
  fprintf(fp, "Move          %d %d\n", mob->move, mob->max_move);
  fprintf(fp, "Hitroll       %d\n", mob->hitroll);
  fprintf(fp, "Damroll       %d\n", mob->damroll);
  fprintf(fp, "Armor         %d\n", mob->armor);

  if(mob->color)
    fprintf(fp, "Color        %d\n", mob->color);
  if(area_version > 5)
  {
    if(VLD_STR(mob->clanname) && VLD_STR(mob->pIndexData->clanname) && str_cmp(mob->clanname, mob->pIndexData->clanname))
      fprintf(fp, "Clanname         %s~\n", mob->clanname);
    if(mob->influence != mob->pIndexData->influence)
      fprintf(fp, "Influence        %d\n", mob->influence);
  }

  fprintf(fp, "Position    %d\n", mob->position);

  if(xIS_SET(mob->act, ACT_MOUNTED))
  {
    xREMOVE_BIT(mob->act, ACT_MOUNTED);
    mounted = TRUE;
  }

  fprintf(fp, "Flags       %s\n", print_bitvector(&mob->act));
  if(mounted)
    xSET_BIT(mob->act, ACT_MOUNTED);

/* Might need these later --Shaddai
  de_equip_char(mob);
  re_equip_char(mob);
*/
  if(mob->first_carrying)
    fwrite_obj(mob, mob->last_carrying, fp, 0, OS_CARRY, FALSE);
  fprintf(fp, "EndMobile\n");
  return;
}

/*
 * This will read one mobile structure pointer to by fp --Shaddai
 */
CHAR_DATA              *fread_mobile(FILE * fp)
{
  CHAR_DATA              *mob = NULL;
  const char             *word;
  bool                    fMatch;
  int                     inroom = 0;
  ROOM_INDEX_DATA        *pRoomIndex = NULL;

  reset_object_nesting();
  word = feof(fp) || ferror(fp) ? "EndMobile" : fread_word(fp);
  if(!strcmp(word, "Vnum"))
  {
    int                     vnum;

    if(!checked_numeric::read(fp, vnum, 1)) return NULL;
    MOB_INDEX_DATA *prototype = get_mob_index(vnum);
    if(prototype) mob = create_mobile(prototype);
    if(!mob)
    {
      while(!feof(fp) && !ferror(fp))
      {
        word = fread_word(fp);
        /*
         * So we don't get so many bug messages when something messes up
         * * --Shaddai 
         */
        if(!strcmp(word, "EndMobile"))
          break;
      }
      bug("Fread_mobile: No index data for vnum %d", vnum);
      return NULL;
    }
  }
  else
  {
    while(!feof(fp) && !ferror(fp))
    {
      word = fread_word(fp);
      /*
       * So we don't get so many bug messages when something messes up
       * * --Shaddai 
       */
      if(!strcmp(word, "EndMobile"))
        break;
    }
    bug("%s", "Fread_mobile: Vnum not found");
    return NULL;
  }
  for(;;)
  {
    word = fread_word(fp);
    if(feof(fp) || ferror(fp)) break;
    fMatch = FALSE;
    switch (UPPER(word[0]))
    {
      case '*':
        fMatch = TRUE;
        fread_to_eol(fp);
        break;

      case '#':
        if(!strcmp(word, "#OBJECT"))
        {
          fMatch = fread_obj(mob, NULL, fp, OS_CARRY);
          break;
        }
        break;

      case 'A':
        if(!str_cmp(word, "Armor")) fMatch = checked_numeric::read(fp, mob->armor);
        break;

      case 'C':
        if(!strcmp(word, "Clanname"))
        {
          if(VLD_STR(mob->clanname))
            STRFREE(mob->clanname);
          mob->clanname = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Color")) fMatch = checked_numeric::read(fp, mob->color);
        break;

      case 'D':
        if(!strcmp(word, "Description"))
        {
          if(VLD_STR(mob->description))
            STRFREE(mob->description);
          mob->description = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Damroll")) fMatch = checked_numeric::read(fp, mob->damroll);
        break;

      case 'H':
        if(!str_cmp(word, "Hitroll")) fMatch = checked_numeric::read(fp, mob->hitroll);
        if(!strcmp(word, "Hitpoints"))
        {
          fMatch = checked_numeric::read(fp, mob->hit) && checked_numeric::read(fp, mob->max_hit);
          break;
        }
        break;

      case 'E':
        if(!strcmp(word, "EndMobile"))
        {
          if(inroom == 0)
            inroom = ROOM_VNUM_TEMPLE;
          pRoomIndex = get_room_index(inroom);
          if(!pRoomIndex)
            pRoomIndex = get_room_index(ROOM_VNUM_TEMPLE);
          if(!pRoomIndex) break;
          reset_object_nesting();
          char_to_room(mob, pRoomIndex);
          return mob;
        }
        break;

      case 'F':
        KEY("Flags", mob->act, fread_bitvector(fp));
        break;

      case 'I':
        if(!str_cmp(word, "Influence")) fMatch = checked_numeric::read(fp, mob->influence);
        break;

      case 'L':
        if(!strcmp(word, "Long"))
        {
          if(VLD_STR(mob->long_descr))
            STRFREE(mob->long_descr);
          mob->long_descr = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        if(!str_cmp(word, "Level")) fMatch = checked_numeric::read(fp, mob->level, 0);
        break;

      case 'M':
        if(!strcmp(word, "Mana"))
        {
          fMatch = checked_numeric::read(fp, mob->mana) && checked_numeric::read(fp, mob->max_mana);
          break;
        }
        if(!strcmp(word, "Move"))
        {
          fMatch = checked_numeric::read(fp, mob->move) && checked_numeric::read(fp, mob->max_move);
          break;
        }
        break;

      case 'N':
        if(!strcmp(word, "Name"))
        {
          if(VLD_STR(mob->name))
            STRFREE(mob->name);
          mob->name = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        break;

      case 'P':
        if(!str_cmp(word, "Position")) fMatch = checked_numeric::read(fp, mob->position, POS_DEAD, POS_DRAG);
        break;

      case 'R':
        if(!str_cmp(word, "Room")) fMatch = checked_numeric::read(fp, inroom);
        break;

      case 'S':
        if(!strcmp(word, "Short"))
        {
          if(VLD_STR(mob->short_descr))
            STRFREE(mob->short_descr);
          mob->short_descr = fread_string(fp);
          fMatch = TRUE;
          break;
        }
        break;
    }
    if(!fMatch) break;
  }
  // create_mobile linked this instance, but extract_char requires a room.
  bug("%s: invalid or incomplete saved mobile", __FUNCTION__);
  UNLINK(mob, first_char, last_char, next, prev);
  --mob->pIndexData->count;
  --nummobsloaded;
  reset_object_nesting();
  free_char(mob);
  return NULL;
}

/*
 * This will write in the saved mobile for a char --Shaddai
 */
void write_char_mobile(CHAR_DATA *ch, char *argument)
{
  FILE                   *fp;
  CHAR_DATA              *mob;

  if(IS_NPC(ch) || !ch->pcdata->pet)
    return;

  if((fp = FileOpen(argument, "w")) == NULL)
  {
    bug("Write_char_mobile: couldn't open %s for writing!\r\n", argument);
    return;
  }
  mob = ch->pcdata->pet;
  xSET_BIT(mob->affected_by, AFF_CHARM);
  fwrite_mobile(fp, mob);
  FileClose(fp);
}

/* This will read in the saved mobile for a char --Shaddai */
void read_char_mobile(char *argument)
{
  FILE                   *fp;

  if((fp = FileOpen(argument, "r")) == NULL)
  {
    bug("Read_char_mobile: couldn't open %s for reading!\r\n", argument);
    return;
  }
  if(!fread_mobile(fp)) bug("%s", "Read_char_mobile: rejected saved mobile");
  FileClose(fp);
}
