#include <ctype.h>
#include <errno.h>
#include <time.h>
#include <string.h>
#include <fcntl.h>
#include <signal.h>
#include <math.h>

#ifdef LINUX
#include <time.h>
#endif
#ifndef WIN32
#include <unistd.h>
#include <sys/wait.h>
#endif

#include "h/mud.h"
#include "h/account_menu.h"
#include "h/channels.h"
#include "h/auction.h"
#include "h/ban.h"
#include "h/files.h"
#include "h/polymorph.h"
#include "h/hometowns.h"
#include "h/new_auth.h"
#include "h/languages.h"
#include "h/clans.h"
#include "h/city.h"
#include "h/mssp.h"
#include "h/sha256.h"

const unsigned char     echo_off_str[] = { IAC, WILL, TELOPT_ECHO, '\0' };
const unsigned char     echo_on_str[] = { IAC, WONT, TELOPT_ECHO, '\0' };
void nanny_get_name( DESCRIPTOR_DATA * d, char *argument );

//Bools for tutorial rooms in use -Taon
bool                    first_tutorial_room = FALSE;
bool                    second_tutorial_room = FALSE;
bool                    third_tutorial_room = FALSE;
bool                    first_etutorial_room = FALSE;
bool                    second_etutorial_room = FALSE;
bool                    third_etutorial_room = FALSE;
bool                    first_dtutorial_room = FALSE;
bool                    second_dtutorial_room = FALSE;
bool                    third_dtutorial_room = FALSE;
void                    fix_city_order(CITY_DATA * city);
bool                    has_city_position(CITY_DATA * city, const char *name);
void                    get_curr_players(void);
bool check_parse_name   args((char *name, bool newchar));
void checkBuidty        args((CHAR_DATA *ch));

extern bool             doubleexp;
extern bool             happyhour;
bool                    check_reconnect(DESCRIPTOR_DATA *d, char *name, bool fConn);
bool                    check_playing(DESCRIPTOR_DATA *d, char *name, bool kick);
void                    addname(char **list, const char *name);

//int get_adv_class(int race);
bool                    quotes(CHAR_DATA *ch);

void genesis_menu(DESCRIPTOR_DATA *d)
{
  write_to_buffer(d, "\r\n\033[1;40;33m     Classic 6Dragons Tips include:\033[0;40;36m\r\n"
                  "    \r\n     It's a great way to add your input into the game development.\r\n"
                  "     Help support the game and generate more players by voting for us.  \r\n     http://6dragons.tk/bin/vote.html\r\n"
                  "     To see the latest game news, type \033[1;40;37mNEWS ALL\033[0;40;36m.\r\n" "\r\n     Thank you enjoy the game!\r\n", 0);
}

int get_adv_class(int race)
{
  if(race == RACE_CELESTIAL)
    return CLASS_ANGEL;
  if(race == RACE_DEMON)
    return CLASS_HELLSPAWN;
  if(race == RACE_VAMPIRE)
    return CLASS_VAMPIRE;
  if(race == RACE_MINDFLAYER)
    return CLASS_PSIONIC;

  return -1;
}

char                   *all_races(DESCRIPTOR_DATA *d)
{
  int                     iRace;
  char                   *buf;
  static char             thebuf[MSL];

  buf = thebuf;
  buf[0] = '\0';

  for(iRace = 0; iRace < MAX_PC_RACE; iRace++)
  {
    if(race_allows_ordinary_creation(iRace) && str_cmp(race_table[iRace]->race_name, "Animal"))
    {
      if(iRace > 0)
      {
        if(strlen(buf) + strlen(race_table[iRace]->race_name) > 77)
        {
          mudstrlcat(buf, "\r\n", MSL);
          write_to_buffer(d, buf, 0);
          buf[0] = '\0';
        }
        else
          mudstrlcat(buf, " ", MSL);
      }
      mudstrlcat(buf, race_table[iRace]->race_name, MSL);
    }
  }

  mudstrlcat(buf, "]\r\n: ", MSL);

  return buf;
}

char                   *all_classes(DESCRIPTOR_DATA *d)
{
  int                     iClass;
  char                   *buf;
  static char             thebuf[MSL];
  bool                    fclass = TRUE;

  buf = thebuf;
  buf[0] = '\0';

  if(d->character->race == RACE_DRAGON)
  {
    const int colors[] = {CLASS_RED, CLASS_BLACK, CLASS_BLUE, CLASS_SILVER, CLASS_GOLD};
    for(int cl : colors)
      if(valid_class_id(cl) && class_table[cl]->starting && !class_restricts_race(cl, RACE_DRAGON))
      {
        if(*buf) mudstrlcat(buf, " ", MSL);
        mudstrlcat(buf, class_table[cl]->who_name, MSL);
      }
    mudstrlcat(buf, "]\r\n: ", MSL);
    return buf;
  }

  for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
  {
    if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && !class_restricts_race(iClass, d->character->race) && class_table[iClass]->starting)
    {
      if(!fclass)
      {
        if(strlen(buf) + strlen(class_table[iClass]->who_name) > 77)
        {
          mudstrlcat(buf, "\r\n", MSL);
          write_to_buffer(d, buf, 0);
          buf[0] = '\0';
        }
        else
          mudstrlcat(buf, " ", MSL);
      }
      fclass = FALSE;
      mudstrlcat(buf, class_table[iClass]->who_name, MSL);
    }
  }
  mudstrlcat(buf, "]\r\n: ", MSL);

  return buf;
}

/* Check character to see if they can use the iClass with current classes */
bool can_use_class_multi(CHAR_DATA *ch, int iClass, bool silent)
{
  if(!ch || !valid_class_id(iClass)) return false;
  if(named_race_denied(iClass, ch->race) || named_combo_denied(ch->Class, iClass)
     || named_combo_denied(ch->secondclass, iClass))
  {
    if(!silent) send_to_char("Please select a compatible class.\r\n", ch);
    return FALSE;
  }
  if(iClass == CLASS_PRIEST && (ch->Class == CLASS_DRUID || ch->secondclass == CLASS_DRUID))
  {
    if(!silent)
      send_to_char("\r\nYou can't be a Priest.\r\nPlease select another class.\r\n", ch);
    return FALSE;
  }
  if(iClass == CLASS_DRUID && (ch->Class == CLASS_PRIEST || ch->secondclass == CLASS_PRIEST))
  {
    if(!silent)
      send_to_char("\r\nYou can't be a Druid.\r\nPlease select another class.\r\n", ch);
    return FALSE;
  }

  if(iClass == CLASS_SHADOWKNIGHT
     && (ch->Class == CLASS_CRUSADER || ch->secondclass == CLASS_CRUSADER
         || ch->Class == CLASS_MONK || ch->secondclass == CLASS_MONK || ch->Class == CLASS_WARRIOR || ch->secondclass == CLASS_WARRIOR))
  {
    if(!silent)
      send_to_char("\r\nYou can't be a Shadowknight.\r\nPlease select another class.\r\n", ch);
    return FALSE;
  }
  if(iClass == CLASS_CRUSADER
     && (ch->Class == CLASS_SHADOWKNIGHT || ch->secondclass == CLASS_SHADOWKNIGHT
         || ch->Class == CLASS_MONK || ch->secondclass == CLASS_MONK || ch->Class == CLASS_WARRIOR || ch->secondclass == CLASS_WARRIOR))
  {
    if(!silent)
      send_to_char("\r\nYou can't be a Crusader.\r\nPlease select another class.\r\n", ch);
    return FALSE;
  }
  if(iClass == CLASS_MONK
     && (ch->Class == CLASS_SHADOWKNIGHT || ch->secondclass == CLASS_SHADOWKNIGHT
         || ch->Class == CLASS_CRUSADER || ch->secondclass == CLASS_CRUSADER || ch->Class == CLASS_WARRIOR || ch->secondclass == CLASS_WARRIOR))
  {
    if(!silent)
      send_to_char("\r\nYou can't be a Monk.\r\nPlease select another class.\r\n", ch);
    return FALSE;
  }
  if(iClass == CLASS_WARRIOR
     && (ch->Class == CLASS_SHADOWKNIGHT || ch->secondclass == CLASS_SHADOWKNIGHT
         || ch->Class == CLASS_CRUSADER || ch->secondclass == CLASS_CRUSADER || ch->Class == CLASS_MONK || ch->secondclass == CLASS_MONK))
  {
    if(!silent)
      send_to_char("\r\nYou can't be a Warrior.\r\nPlease select another class.\r\n", ch);
    return FALSE;
  }
  return TRUE;
}

bool account_entry_allowed(CHAR_DATA *ch)
{
  if(!ch || !ch->pcdata || !ch->name || xIS_SET(ch->act, PLR_DENY) || (sysdata.wiz_lock && !IS_IMMORTAL(ch)))
    return FALSE;
  AUTH_LIST *auth = get_auth_name(ch->name);
  return (!auth || auth->state != AUTH_DENIED) && !check_bans(ch, BAN_SITE)
      && !check_bans(ch, BAN_CLASS) && !check_bans(ch, BAN_RACE);
}

static void equip_creation_item(CHAR_DATA *ch, OBJ_DATA *obj, int slot)
{
  // A detached character has nowhere to drop an alignment-restricted item.
  if((IS_OBJ_STAT(obj, ITEM_ANTI_EVIL) && IS_EVIL(ch)) || (IS_OBJ_STAT(obj, ITEM_ANTI_GOOD) && IS_GOOD(ch))
      || (IS_OBJ_STAT(obj, ITEM_ANTI_NEUTRAL) && IS_NEUTRAL(ch)))
    return;
  equip_char(ch, obj, slot);
}

static ROOM_INDEX_DATA *choose_tutorial_room(CHAR_DATA *ch, bool *&slot, int &priest)
{
  const bool evil = ch->race == RACE_OGRE || ch->race == RACE_ORC || ch->race == RACE_TROLL || ch->race == RACE_GOBLIN
      || ch->race == RACE_DEMON || ch->race == RACE_SHADE || ch->race == RACE_DROW || ch->race == RACE_VAMPIRE || ch->race == RACE_MINDFLAYER;
  bool *good_slots[] = {&first_tutorial_room, &second_tutorial_room, &third_tutorial_room};
  bool *evil_slots[] = {&first_etutorial_room, &second_etutorial_room, &third_etutorial_room};
  bool *dragon_slots[] = {&first_dtutorial_room, &second_dtutorial_room, &third_dtutorial_room};
  const int good_rooms[] = {ROOM_AUTH_START, ROOM_AUTH_START2, ROOM_AUTH_START3};
  const int evil_rooms[] = {ROOM_AUTH_START4, ROOM_AUTH_START5, ROOM_AUTH_START6};
  const int dragon_rooms[] = {ROOM_AUTH_START7, ROOM_AUTH_START8, ROOM_AUTH_START9};
  bool **slots = evil ? evil_slots : ch->race == RACE_DRAGON ? dragon_slots : good_slots;
  const int *rooms = evil ? evil_rooms : ch->race == RACE_DRAGON ? dragon_rooms : good_rooms;
  priest = 0;
  if(evil)
    priest = 33200;
  else if(ch->race == RACE_DRAGON)
    priest = 19007;
  else if(ch->race == RACE_HUMAN || ch->race == RACE_ELF || ch->race == RACE_DWARF || ch->race == RACE_HALFLING
          || ch->race == RACE_PIXIE || ch->race == RACE_GNOME || ch->race == RACE_CENTAUR || ch->race == RACE_CELESTIAL)
    priest = 5101;

  for(int i = 0; i < 3; ++i)
    if(!*slots[i])
    {
      slot = slots[i];
      return get_room_index(rooms[i]);
    }
  slot = NULL;
  return get_room_index(rooms[0]);
}

static bool commit_new_account_character(DESCRIPTOR_DATA *d, ROOM_INDEX_DATA *room)
{
  CHAR_DATA *ch = d->character;
  if(!ch || ch->desc != d || d->original || IS_NPC(ch) || !ch->pcdata
     || !login_account_name(d->login_account_session) || !valid_race_id(ch->race)
     || !valid_class_id(ch->Class) || !ch->pcdata->filename || str_cmp(ch->name, ch->pcdata->filename)) return FALSE;
  LoginOwnership &ownership = ch->pcdata->login_ownership;
  AccountResult result = begin_login_character_creation(d->login_account_session, ch->name, ownership);
  if(result != ACCOUNT_OK)
  {
    write_to_buffer(d, "Could not reserve this name for account creation.\r\n", 0);
    return FALSE;
  }
  switch(save_char_obj_checked(ch, TRUE, room))
  {
    case PLAYER_SAVE_OK:
      break;
    case PLAYER_SAVE_SKIPPED:
    case PLAYER_SAVE_FAILED:
    case PLAYER_SAVE_EXISTS:
      if(cancel_login_character_creation(ch->name, ownership) != ACCOUNT_OK)
        write_to_buffer(d, "The creation reservation needs staff review.\r\n", 0);
      return FALSE;
    case PLAYER_SAVE_UNCERTAIN:
      write_to_buffer(d, "The player file publication is uncertain; staff must review the creation record.\r\n", 0);
      return FALSE;
  }
  result = finish_login_character_creation(d->login_account_session, ch->name, ownership);
  if(result != ACCOUNT_OK)
  {
    write_to_buffer(d, "Account membership publication could not be confirmed; staff must review the creation record.\r\n", 0);
    return FALSE;
  }
  return login_account_character_access(d->login_account_session, ch->name, ownership);
}

void genesis(DESCRIPTOR_DATA *d, char *argument)
{
  char                    buf[MSL], arg[MSL];
  CHAR_DATA              *ch;
  int                     iClass, iRace;
  int                     bi;

  if(handle_account_input(d, argument))
    return;
  if(!login_account_name(d->login_account_session))
  {
    close_socket(d, FALSE);
    return;
  }
  while(isspace(static_cast<unsigned char>(*argument)))
    argument++;

  ch = d->character;
  if(d->connected != CON_GET_NAME && !ch)
  {
    show_account_menu(d);
    return;
  }
  if(!str_cmp(argument, "cancel") && (!ch || ch->level == 0 || d->connected == CON_ENTER_GAME))
  {
    discard_unentered_character(d);
    show_account_menu(d);
    return;
  }


  switch (d->connected)
  {
    default:
      bug("genesis: bad d->connected %d.", d->connected);
      close_socket(d, TRUE);
      return;

    case CON_OEDIT:
      break;

    case CON_REDIT:
      break;

    case CON_MEDIT:
      break;

      case CON_GET_NAME:
         nanny_get_name( d, argument );
         break;

    case CON_CONFIRM_NEW_NAME:
      if(!str_cmp(argument, "y") || !str_cmp(argument, "yes"))
      {
        write_to_buffer(d, "\r\nWhat is your sex (M/F/N)? ", 0);
        d->connected = CON_GET_NEW_SEX;
      }
      else if(!str_cmp(argument, "n") || !str_cmp(argument, "no"))
      {
        discard_unentered_character(d);
        d->connected = CON_GET_NAME;
        write_to_buffer(d, "New character name (or CANCEL): ", 0);
      }
      else
        write_to_buffer(d, "Please type Yes or No. ", 0);
      break;

    case CON_GET_NEW_SEX:
      switch (argument[0])
      {
        case 'm':
        case 'M':
          ch->sex = SEX_MALE;
          break;
        case 'f':
        case 'F':
          ch->sex = SEX_FEMALE;
          break;
        default:
          write_to_buffer(d, "That's not a sex.\r\nWhat IS your sex? ", 0);
          return;
      }
      write_to_buffer(d, "\r\nYou may choose from the following races, or type help [race] to learn more:\r\n[", 0);
      write_to_buffer(d, all_races(d), 0);
      d->connected = CON_GET_NEW_RACE;
      break;

    case CON_GET_NEW_RACE:
      argument = one_argument(argument, arg);
      if(!str_cmp(arg, "help"))
      {
        for(iRace = 0; iRace < MAX_PC_RACE; iRace++)
        {
          if((race_table[iRace] && VLD_STR(race_table[iRace]->race_name)
              && toupper(argument[0]) == toupper(race_table[iRace]->race_name[0])
              && !str_prefix(argument, race_table[iRace]->race_name)) || !str_cmp(argument, "multiclass") || !str_cmp(argument, "races") || !str_cmp(argument, "multiclass race"))
          {
            do_help(ch, argument);
            write_to_buffer(d, all_races(d), 0);
            write_to_buffer(d, "\r\nPlease choose a race: [ ", 0);
            return;
          }
        }
        write_to_buffer(d, "No help on that topic.  Please choose a race: [ ", 0);
        write_to_buffer(d, all_races(d), 0);
        return;
      }
      for(iRace = 0; iRace < MAX_PC_RACE; iRace++)
      {
        if(race_table[iRace] && VLD_STR(race_table[iRace]->race_name) && toupper(arg[0]) == toupper(race_table[iRace]->race_name[0]) && !str_prefix(arg, race_table[iRace]->race_name))
          break;
      }
      if(iRace == MAX_PC_RACE || !race_allows_ordinary_creation(iRace))
      {
        write_to_buffer(d, "That's not a race.\r\nWhat IS your race? [ ", 0);
        write_to_buffer(d, all_races(d), 0);
        return;
      }
      ch->race = iRace;
      if(check_bans(ch, BAN_RACE))
      {
        write_to_buffer(d, "That race is not currently available.\r\nWhat IS your race? [ ", 0);
        write_to_buffer(d, all_races(d), 0);
        return;
      }

      if(xIS_SET(race_table[ch->race]->flags, RACE_ADVANCED) && ch->race != RACE_DRAGON)
      {
        ch->Class = get_adv_class(ch->race);
        if(!valid_class_id(ch->Class) || named_race_denied(ch->Class, ch->race))
        {
          write_to_buffer(d, "Unknown error! Please choose new race/class and report to immortals ASAP.\r\n [ ", 0);
          write_to_buffer(d, all_races(d), 0);
          d->connected = CON_GET_NEW_RACE;
          break;
        }
        else
        {
          ch->secondclass = -1;
          ch->thirdclass = -1;
          write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
          name_stamp_stats(ch);
          snprintf(buf, MSL,
                   "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
                   ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
          write_to_buffer(d, buf, 0);
          d->connected = CON_ROLL_STATS;
          break;
        }
      }
      else
      {
        write_to_buffer(d, "\r\nYou may choose from the following classes, or type help [class] to learn more: \r\n[", 0);
        write_to_buffer(d, all_classes(d), 0);
        d->connected = CON_GET_NEW_CLASS;
        break;
      }
      return;

    case CON_GET_NEW_CLASS:
      argument = one_argument(argument, arg);
      if(!str_cmp(arg, "help"))
      {
        for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
        {
          if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && !class_restricts_race(iClass, d->character->race) && class_table[iClass]->starting)
          {
            if(toupper(argument[0]) == toupper(class_table[iClass]->who_name[0])
               && !str_prefix(argument, class_table[iClass]->who_name) || !str_cmp(argument, "multiclass") || !str_cmp(argument, "classes") || !str_cmp(argument, "multiclass race"))
            {
              do_help(ch, argument);
              write_to_buffer(d, "Please choose a class: [ ", 0);
              write_to_buffer(d, all_classes(d), 0);
              return;
            }
          }
        }
        write_to_buffer(d, "No such help topic.  Please choose a class: [ ", 0);
        write_to_buffer(d, all_classes(d), 0);
        return;
      }
      for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
      {
        if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && class_table[iClass]->starting)
        {
          if(toupper(arg[0]) == toupper(class_table[iClass]->who_name[0])
             && !str_prefix(arg, class_table[iClass]->who_name) && !class_restricts_race(iClass, d->character->race) && str_cmp(class_table[iClass]->who_name, "Ancient"))
          {
            ch->Class = iClass;
            break;
          }
        }
      }

      // Monk crap
      if(iClass == CLASS_MONK || iClass == CLASS_BEAST)
      {
        ch->secondclass = -1;
        ch->thirdclass = -1;
        write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
        name_stamp_stats(ch);
        snprintf(buf, MSL,
                 "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
                 ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
        write_to_buffer(d, buf, 0);
        d->connected = CON_ROLL_STATS;
        return;
      }
      if(iClass == MAX_PC_CLASS || !class_table[iClass]
         || !class_table[iClass]->starting || !VLD_STR(class_table[iClass]->who_name)
         || class_restricts_race(iClass, ch->race) || !str_cmp(class_table[iClass]->who_name, "unused") || !str_cmp(class_table[iClass]->who_name, "Ancient"))
      {
        write_to_buffer(d, "That's not a class.\r\nWhat IS your class? [ ", 0);
        write_to_buffer(d, all_classes(d), 0);
        return;
      }

      if(xIS_SET(race_table[ch->race]->flags, RACE_ADVANCED))
      {
        ch->secondclass = -1;
        ch->thirdclass = -1;
        write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
        name_stamp_stats(ch);
        snprintf(buf, MSL,
                 "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
                 ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
        write_to_buffer(d, buf, 0);
        d->connected = CON_ROLL_STATS;
      }
      else
      {
        write_to_buffer(d, "\r\nWould you like a second class? Y/N?\r\n", 0);
        d->connected = CON_GET_FIRST_CHOICE;
      }
      return;

    case CON_GET_FIRST_CHOICE:
      switch (argument[0])
      {
        case 'y':
        case 'Y':
        {
          bool                    fclass = TRUE;

          write_to_buffer(d, "\r\nYou may choose from the following classes, or type help [class] to learn more:\r\n[", 0);
          buf[0] = '\0';
          for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
          {
            if(d->character && !can_use_class_multi(d->character, iClass, TRUE))
              continue;
            if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && !class_restricts_race(iClass, ch->race) && class_table[iClass]->starting && iClass != ch->Class)
            {
              if(!fclass)
                mudstrlcat(buf, " ", MSL);
              fclass = FALSE;
              mudstrlcat(buf, class_table[iClass]->who_name, MSL);
              write_to_buffer(d, buf, 0);
              buf[0] = '\0';
            }
          }

        }
          mudstrlcat(buf, valid_class_id(CLASS_DRUID) && !named_race_denied(CLASS_DRUID, ch->race) && !named_combo_denied(ch->Class, CLASS_DRUID)
                        ? " Druid ]\r\n: " : " ]\r\n: ", MSL);
          write_to_buffer(d, buf, 0);
          buf[0] = '\0';
          d->connected = CON_GET_SECOND_CLASS;
          return;

        case 'n':
        case 'N':
          ch->secondclass = -1;
          ch->thirdclass = -1;
          write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
          name_stamp_stats(ch);
          snprintf(buf, MSL,
                   "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
                   ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
          write_to_buffer(d, buf, 0);
          d->connected = CON_ROLL_STATS;
          return;

        default:
          write_to_buffer(d, "Yes or No? ", 0);
          return;
      }
      break;

    case CON_GET_SECOND_CLASS:
      argument = one_argument(argument, arg);
      if(!str_cmp(arg, "help"))
      {
        for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
        {
          if(d->character && !can_use_class_multi(d->character, iClass, TRUE))
            continue;

          if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && class_table[iClass]->starting)
          {
            if(toupper(argument[0]) == toupper(class_table[iClass]->who_name[0])
               && !str_prefix(argument, class_table[iClass]->who_name) || !str_cmp(argument, "multiclass") || !str_cmp(argument, "classes") || !str_cmp(argument, "multiclass race"))
            {
              do_help(ch, argument);
              write_to_buffer(d, "Please choose a class: ", 0);
              return;
            }
          }
        }
        write_to_buffer(d, "No such help topic.  Please choose a class: ", 0);
        return;
      }

      if(!str_cmp(arg, "Monk") || iClass == CLASS_MONK)
      {
        write_to_buffer(d, "The Monk Class cannot multiclass, choose another class.\r\n", 0);
        d->connected = CON_GET_SECOND_CLASS;
        return;
      }
      if(!str_cmp(arg, "Beast") || iClass == CLASS_BEAST)
      {
        write_to_buffer(d, "The Beast master Class cannot multiclass, choose another class.\r\n", 0);
        d->connected = CON_GET_SECOND_CLASS;
        return;
      }

      if(!str_cmp(arg, "Druid") && valid_class_id(CLASS_DRUID) && !named_race_denied(CLASS_DRUID, ch->race) && !named_combo_denied(ch->Class, CLASS_DRUID))
      {
        ch->secondclass = CLASS_DRUID;
        write_to_buffer(d, "\r\nWould you like a third class? Y/N?\r\n", 0);
        d->connected = CON_GET_SECOND_CHOICE;
        return;
      }

      for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
      {
        if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && class_table[iClass]->starting)
        {
          if(d->character && !can_use_class_multi(d->character, iClass, TRUE))
            continue;

          if(toupper(arg[0]) == toupper(class_table[iClass]->who_name[0]) && !str_prefix(arg, class_table[iClass]->who_name) && str_cmp(class_table[iClass]->who_name, "Ancient"))
          {
            ch->secondclass = iClass;
            ch->firstlevel = 1;
            ch->secondlevel = 1;
            ch->secondexp = 0;
            ch->firstexpratio = 50;
            ch->secondexpratio = 50;
            break;
          }
        }
      }
      if(iClass == MAX_PC_CLASS || !class_table[iClass]
         || !class_table[iClass]->starting || !VLD_STR(class_table[iClass]->who_name)
         || class_restricts_race(iClass, ch->race) || !str_cmp(class_table[iClass]->who_name, "unused") || !str_cmp(class_table[iClass]->who_name, "Ancient"))
      {
        write_to_buffer(d, "That's not a class.\r\nWhat IS your class? ", 0);
        return;
      }

      if(ch->Class == iClass)
      {
        write_to_buffer(d, "\r\nYou cannot select the same class twice.\r\nPlease select another class.\r\n", 0);
        return;
      }
      if(!can_use_class_multi(ch, iClass, FALSE))
        return;
      write_to_buffer(d, "\r\nWould you like a third class? Y/N?\r\n", 0);
      d->connected = CON_GET_SECOND_CHOICE;
      break;

    case CON_GET_SECOND_CHOICE:
      switch (argument[0])
      {
        case 'y':
        case 'Y':
        {
          bool                    fclass = TRUE;

          write_to_buffer(d, "\r\nYou may choose from the following classes, or type help [class] to learn more:\r\n[", 0);
          buf[0] = '\0';
          for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
          {
            if(d->character && !can_use_class_multi(d->character, iClass, TRUE))
              continue;

            if(class_table[iClass]
               && VLD_STR(class_table[iClass]->who_name)
               && !class_restricts_race(iClass, ch->race)
               && str_cmp(class_table[iClass]->who_name, "Ancient") && class_table[iClass]->starting && iClass != ch->Class && iClass != ch->secondclass)
            {
              if(!fclass)
                mudstrlcat(buf, " ", MSL);
              fclass = FALSE;
              mudstrlcat(buf, class_table[iClass]->who_name, MSL);
              write_to_buffer(d, buf, 0);
              buf[0] = '\0';
            }
          }
          mudstrlcat(buf, " ]\r\n: ", MSL);
          write_to_buffer(d, buf, 0);
          buf[0] = '\0';
          d->connected = CON_GET_THIRD_CLASS;
        }
          return;

        case 'n':
        case 'N':
          ch->thirdclass = -1;
          write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
          name_stamp_stats(ch);
          snprintf(buf, MSL,
                   "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
                   ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
          write_to_buffer(d, buf, 0);
          d->connected = CON_ROLL_STATS;
          return;

        default:
          write_to_buffer(d, "Yes or No? ", 0);
          return;
      }
      return;

    case CON_GET_THIRD_CLASS:
      argument = one_argument(argument, arg);
      if(!str_cmp(arg, "help"))
      {
        for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
        {
          if(d->character && !can_use_class_multi(d->character, iClass, TRUE))
            continue;

          if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && class_table[iClass]->starting)
          {
            if(toupper(argument[0]) == toupper(class_table[iClass]->who_name[0])
               && !str_prefix(argument, class_table[iClass]->who_name) || !str_cmp(argument, "multiclass") || !str_cmp(argument, "classes") || !str_cmp(argument, "multiclass race"))
            {
              do_help(ch, argument);
              write_to_buffer(d, "Please choose a class: ", 0);
              return;
            }
          }
        }
        write_to_buffer(d, "No such help topic.  Please choose a class: ", 0);
        return;
      }

      if(!str_cmp(arg, "Monk") || iClass == CLASS_MONK)
      {
        write_to_buffer(d, "The Monk Class cannot multiclass, choose another class.\r\n", 0);
        d->connected = CON_GET_THIRD_CLASS;
        return;
      }

      if(!str_cmp(arg, "Beast") || iClass == CLASS_BEAST)
      {
        write_to_buffer(d, "The Beast Master Class cannot multiclass, choose another class.\r\n", 0);
        d->connected = CON_GET_THIRD_CLASS;
        return;
      }

      for(iClass = 0; iClass < MAX_PC_CLASS; iClass++)
      {
        if(d->character && !can_use_class_multi(d->character, iClass, TRUE))
          continue;

        if(class_table[iClass] && VLD_STR(class_table[iClass]->who_name) && class_table[iClass]->starting)
        {
          if(toupper(arg[0]) == toupper(class_table[iClass]->who_name[0]) && !str_prefix(arg, class_table[iClass]->who_name) && str_cmp(class_table[iClass]->who_name, "Ancient"))
          {
            ch->thirdclass = iClass;
            ch->firstlevel = 1;
            ch->secondlevel = 1;
            ch->thirdlevel = 1; // Temporary.
            ch->thirdexp = 0;
            ch->firstexpratio = 50; // Construct expratio defaults.
            // -Taon
            ch->secondexpratio = 30;
            ch->thirdexpratio = 20;
            break;
          }
        }
      }
      if(iClass == MAX_PC_CLASS || !class_table[iClass]
         || !class_table[iClass]->starting || !VLD_STR(class_table[iClass]->who_name)
         || class_restricts_race(iClass, ch->race) || !str_cmp(class_table[iClass]->who_name, "unused") || !str_cmp(class_table[iClass]->who_name, "Ancient"))
      {
        write_to_buffer(d, "That's not a class.\r\nWhat IS your class? ", 0);
        return;
      }
      if(check_bans(ch, BAN_CLASS))
      {
        write_to_buffer(d, "That class is not currently available.\r\nWhat IS your class? [ ", 0);
        write_to_buffer(d, all_classes(d), 0);
        return;
      }
      if(ch->Class == iClass || ch->secondclass == iClass)
      {
        write_to_buffer(d, "\r\nYou cannot select the same class twice. \r\n Please select another class.", 0);
        return;
      }

      if(!can_use_class_multi(ch, iClass, FALSE))
        return;

      /*
       * if (!IS_SET(class_table[iClass]->combo_restriction, BIT64(ch->class)) ||
       * !IS_SET(class_table[iClass]->combo_restriction, BIT64(ch->secondclass)) {
       * write_to_buffer(d, "You can't combine this class with your current
       * classes.\r\n", 0); return; } 
       */
      write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
      name_stamp_stats(ch);
      snprintf(buf, MSL,
               "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
               ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
      write_to_buffer(d, buf, 0);
      d->connected = CON_ROLL_STATS;
      break;

    case CON_ROLL_STATS:
      if(!str_cmp(argument, "str"))
      {
        if(get_curr_str(ch) >= 25)
        {
          write_to_buffer(d, "Your strength is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_str++;
        write_to_buffer(d, "\r\nYour strength has been increased by 1.\r\n", 0);
      }
      else if(!str_cmp(argument, "int"))
      {
        if(get_curr_int(ch) >= 25)
        {
          write_to_buffer(d, "Your intelligence is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_int++;
        write_to_buffer(d, "\r\nYour intelligence has been increased by 1.\r\n", 0);
      }
      else if(!str_cmp(argument, "wis"))
      {
        if(get_curr_wis(ch) >= 25)
        {
          write_to_buffer(d, "Your wisdom is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_wis++;
        write_to_buffer(d, "\r\nYour wisdom has been increased by 1.\r\n", 0);
      }
      else if(!str_cmp(argument, "dex"))
      {
        if(get_curr_dex(ch) >= 25)
        {
          write_to_buffer(d, "Your dexterity is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_dex++;
        write_to_buffer(d, "\r\nYour dexterity has been increased by 1.\r\n", 0);
      }
      else if(!str_cmp(argument, "con"))
      {
        if(get_curr_con(ch) >= 25)
        {
          write_to_buffer(d, "Your constitution is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_con++;
        write_to_buffer(d, "\r\nYour constitution has been increased by 1.\r\n", 0);
      }
      else if(!str_cmp(argument, "cha"))
      {
        if(get_curr_cha(ch) >= 25)
        {
          write_to_buffer(d, "Your charisma is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_cha++;
        write_to_buffer(d, "\r\nYour charisma has been increased by 1.\r\n", 0);
      }
      else if(!str_cmp(argument, "lck"))
      {
        if(get_curr_lck(ch) >= 25)
        {
          write_to_buffer(d, "Your luck is already as high as it can go.\r\n", 0);
          return;
        }
        ch->perm_lck++;
        write_to_buffer(d, "\r\nYour luck has been increased by 1.\r\n", 0);
      }
      else
      {
        write_to_buffer(d, "\r\nUse \"str\", \"int\", \"wis\", \"dex\", \"con\", \"cha\", \"lck\"\r\n", 0);
        return;
      }

      if(--ch->statpoints <= 0)
      {
        write_to_buffer(d, "\r\nWould you like ANSI, or no graphic/color support, (A/N)? ", 0);
        d->connected = CON_GET_ANSI;
        return;
      }

      write_to_buffer(d, "You may now use your points to increase your stats.\r\nFor example typing wis\r\nThis will increase your wisdom 1 point.", 0);
      snprintf(buf, MSL,
               "\r\nStr: %d  Int: %d  Wis: %d  Dex: %d  Con: %d  Cha: %d  Lck: %d Points: %d",
               ch->perm_str, ch->perm_int, ch->perm_wis, ch->perm_dex, ch->perm_con, ch->perm_cha, ch->perm_lck, ch->statpoints);
      write_to_buffer(d, buf, 0);
      break;

    case CON_GET_ANSI:
      switch (argument[0])
      {
        case 'a':
        case 'A':
          xSET_BIT(ch->act, PLR_ANSI);
          break;
        case 'n':
        case 'N':
          break;
        default:
          write_to_buffer(d, "Invalid selection.\r\nANSI or NONE? ", 0);
          return;
      }

      if(IS_SECONDCLASS(ch) && !IS_THIRDCLASS(ch))
        log_printf("%s@%s new %s %s/%s.", ch->name, d->host, race_table[ch->race]->race_name, class_table[ch->Class]->who_name, class_table[ch->secondclass]->who_name);
      if(IS_THIRDCLASS(ch))
        log_printf("%s@%s new %s %s/%s/%s.", ch->name, d->host,
                   race_table[ch->race]->race_name, class_table[ch->Class]->who_name, class_table[ch->secondclass]->who_name, class_table[ch->thirdclass]->who_name);
      if(!IS_SECONDCLASS(ch))
        log_printf("%s@%s new %s %s.", ch->name, d->host, race_table[ch->race]->race_name, class_table[ch->Class]->who_name);
      write_to_buffer(d, "\r\nAre you visually impaired? Type Y or N.", 0);
      d->connected = CON_GET_BLIND;
      break;

    case CON_GET_BLIND:
// ************ This portion code added by Vladaar to check to see if blind?  ********
      switch (argument[0])
      {
        case 'y':
        case 'Y':
          xSET_BIT(ch->act, PLR_BLIND);
          xSET_BIT(ch->act, PLR_BRIEF);
          SET_BIT(ch->pcdata->flags, PCFLAG_GAG);
          if(VLD_STR(ch->pcdata->prompt))
            STRFREE(ch->pcdata->prompt);
          ch->pcdata->prompt = STRALLOC(">");
          write_to_buffer(d, "\r\nHave a listen to our welcome audio if you are new here.\r\nhttp://6dragons.tk/intro.mp3", 0);
          break;
        case 'n':
        case 'N':
          break;
        default:
          write_to_buffer(d, "Invalid selection.\r\nYES or NO? ", 0);
          return;
      }
// ************ End of Vladaar Mess ********************************
      write_to_buffer(d, "\r\nPlease press [ENTER]", 0);
      d->connected = CON_ENTER_GAME;
      break;
    case CON_ENTER_MENU:
      write_to_buffer(d, "\r\nPlease press [ENTER]", 0);
      d->connected = CON_ENTER_GAME;
      break;
    case CON_ENTER_GAME:
    {
      const bool creating = ch->level == 0;
      if(!valid_class_id(ch->Class) || !valid_race_id(ch->race)
          || !account_entry_allowed(ch) || (creating && sysdata.DENY_NEW_PLAYERS)
          || (!creating && !login_account_character_access(d->login_account_session, ch->name, ch->pcdata->login_ownership)))
      {
        write_to_buffer(d, "Character entry is unavailable.\r\n", 0);
        discard_unentered_character(d);
        show_account_menu(d);
        return;
      }
      if(!creating)
      {
        genesis_menu(d);
        add_char(ch);
        d->connected = CON_PLAYING;
        if(ch->pcdata->clan)
          update_roster(ch);
        if(ch->pcdata->city)
          update_rollcall(ch);
      }
      if(creating)
      {
        OBJ_DATA               *obj;
        int                     iLang;
        int                     fakechance;

        ch->pcdata->clan = NULL;
        ch->affected_by = race_table[ch->race]->affected;
        ch->armor += race_table[ch->race]->ac_plus;
        ch->alignment += race_table[ch->race]->alignment;
        ch->attacks = race_table[ch->race]->attacks;
        ch->defenses = race_table[ch->race]->defenses;
        ch->saving_poison_death = race_table[ch->race]->saving_poison_death;
        ch->saving_wand = race_table[ch->race]->saving_wand;
        ch->saving_para_petri = race_table[ch->race]->saving_para_petri;
        ch->saving_breath = race_table[ch->race]->saving_breath;
        ch->saving_spell_staff = race_table[ch->race]->saving_spell_staff;
        fakechance = number_range(1, 10);
        if(fakechance < 3)
          ch->height = race_table[ch->race]->height - 6;
        if(fakechance >= 3 && fakechance < 6)
          ch->height = race_table[ch->race]->height;
        if(fakechance >= 6 && fakechance < 11)
          ch->height = race_table[ch->race]->height + 6;
        ch->weight = number_range((int)(race_table[ch->race]->weight * .9), (int)(race_table[ch->race]->weight * 1.1));
        if(ch->race == RACE_TROLL)
          ch->alignment = -1000;
        if((iLang = skill_lookup("common")) < 0)
          bug("genesis: cannot find common language.");
        else if(has_skill_acquisition_access(ch, iLang))
          ch->pcdata->learned[iLang] = 100;

        if(race_table[ch->race])
        {
          int                     uLang;

          for(iLang = 0; lang_array[iLang] != LANG_UNKNOWN; iLang++)
          {
            if(iLang < INTBITS && IS_SET(race_table[ch->race]->language, 1U << iLang))
            {
              if((uLang = skill_lookup(lang_names[iLang])) < 0)
                bug("%s: cannot find racial language [%s].", __FUNCTION__, lang_names[iLang]);
              else if(has_skill_acquisition_access(ch, uLang))
                ch->pcdata->learned[uLang] = 100;
            }
          }
        }

        reset_colors(ch);
        addname(&ch->pcdata->chan_listen, "chat");
        addname(&ch->pcdata->chan_listen, "say");
        ch->level = 1;
         grant_abilities(ch, TRUE);
        ch->exp = 0;
        ch->practice = 6;
        /*
         * Set htown data 
         */
        {
          HTOWN_DATA             *htown = NULL;

          if((ch)->race == RACE_HUMAN || (ch)->race == RACE_GNOME || (ch)->race == RACE_HALFLING || (ch)->race == RACE_PIXIE)
            htown = get_htown("Paleon City");
          if((ch)->race == RACE_ELF)
            htown = get_htown("Paleon City");
          if((ch)->race == RACE_DWARF)
            htown = get_htown("Paleon City");
          if((ch)->race == RACE_OGRE || (ch)->race == RACE_ORC || (ch)->race == RACE_TROLL || (ch)->race == RACE_GOBLIN)
            htown = get_htown("Dakar City");
          if((ch)->race == RACE_MINDFLAYER)
            htown = get_htown("Dakar City");
          if((ch)->race == RACE_CELESTIAL)
            htown = get_htown("Paleon City");
          if((ch)->race == RACE_DEMON || (ch)->race == RACE_SHADE || (ch)->race == RACE_DROW)
            htown = get_htown("Dakar City");
          if((ch)->race == RACE_CENTAUR)
            htown = get_htown("Paleon City");
          if((ch)->race == RACE_DRAGON)
          {
            htown = get_htown("Forbidden City");
          }
          if((ch)->race == RACE_VAMPIRE)
          {
            ch->blood = ch->blood + 10;
            ch->max_blood = ch->max_blood + 10;

            htown = get_htown("Dakar City");
          }
          if(htown)
          {
            if(VLD_STR(ch->pcdata->htown_name))
              STRFREE(ch->pcdata->htown_name);
            ch->pcdata->htown_name = STRALLOC(htown->name);
            ch->pcdata->htown = htown;
          }
        }

        if(ch->secondclass != -1 && ch->secondlevel == 0)
          ch->secondlevel = 1;
        if(ch->thirdclass != -1 && ch->thirdlevel == 0)
          ch->thirdlevel = 1;

        ch->max_hit = 80 + get_curr_con(ch);
        ch->max_mana += race_table[ch->race]->mana;
        ch->max_hit += race_table[ch->race]->hit;
        ch->hit = ch->max_hit;
        ch->mana = UMAX(1, ch->max_mana);
        ch->max_move = ch->max_move + 100;
        ch->move = ch->max_move;
        ch->pcdata->condition[COND_FULL] = STATED;
        ch->pcdata->condition[COND_THIRST] = STATED;
        SET_BIT(ch->pcdata->flags, PCFLAG_DEADLY);

        if(IS_BLOODCLASS(ch))
        {
          ch->max_blood = 10;
          ch->blood = 10;
        }
        GET_MONEY(ch, CURR_COPPER) += 2000;
        GET_MONEY(ch, CURR_BRONZE) += 100;
        // Added a little silver and gold to newbs. -Taon
        GET_MONEY(ch, CURR_SILVER) += 50;
        GET_MONEY(ch, CURR_GOLD) += 10;
        /*
         * Set player birthday to current mud day, -17 years - Samson 10-25-99
         */
        ch->pcdata->day = time_info.day;
        ch->pcdata->month = time_info.month;
        ch->pcdata->year = time_info.year - 17;
        ch->pcdata->age = 17;
        ch->pcdata->age_bonus = 0;

                set_title( ch, (char *)"the young adventurer" );
        /*
         * Added by Narn.  Start new characters with autoexit and autgold
         * * already turned on.  Very few people don't use those. 
         */
        xSET_BIT(ch->act, PLR_AUTOMONEY);
        xSET_BIT(ch->act, PLR_AUTOEXIT);
        /*
         * Added by Brittany, Nov 24/96.  The object is the adventurer's guide
         * * to the realms of despair, part of Academy.are. 
         */
        if((ch)->race == RACE_DRAGON)
        {
          OBJ_INDEX_DATA         *obj_ind;

          if((obj_ind = get_obj_index(21)) != NULL)
          {
            /*
             * ball of light 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_LIGHT);
          }
          if((obj_ind = get_obj_index(16038)) != NULL)
          {
            /*
             *  WATER
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
          }
          if((obj_ind = get_obj_index(16040)) != NULL)
          {
            /*
             *  FOOD
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
          }
          if((obj_ind = get_obj_index(68)) != NULL)
          {
            /*
             * BACKPACK
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_BACK);
          }
        }

        if((ch)->race != RACE_DRAGON)
        {
          OBJ_INDEX_DATA         *obj_ind;

          if((obj_ind = get_obj_index(67)) != NULL)
          {
            /*
             * hooded lantern 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_LIGHT);
          }

          if((obj_ind = get_obj_index(16038)) != NULL)
          {
            /*
             *  WATER
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
          }

          if((obj_ind = get_obj_index(16040)) != NULL)
          {
            /*
             *  FOOD
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
          }

          if((obj_ind = get_obj_index(4)) != NULL)
          {
            /*
             * shirt 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_BODY);
          }
          if((obj_ind = get_obj_index(5)) != NULL)
          {
            /*
             * pants 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_LEGS);
          }
          if((obj_ind = get_obj_index(6)) != NULL)
          {
            /*
             * cloak 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_ABOUT);
          }
          if((obj_ind = get_obj_index(27)) != NULL)
          {
            /*
             * vest 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_BODY);
          }
          if((obj_ind = get_obj_index(28)) != NULL)
          {
            /*
             * boots 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_FEET);
          }
          if((obj_ind = get_obj_index(29)) != NULL)
          {
            /*
             * BELT 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_WAIST);
          }
          if((obj_ind = get_obj_index(40)) != NULL)
          {
            /*
             * WRIST 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_WRIST_L);
          }
          if((obj_ind = get_obj_index(40)) != NULL)
          {
            /*
             * WRIST 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_WRIST_R);
          }
          if((obj_ind = get_obj_index(68)) != NULL)
          {
            /*
             * BACKPACK 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
            equip_creation_item(ch, obj, WEAR_BACK);
          }
        }
        {
          OBJ_INDEX_DATA         *obj_ind;

          if((obj_ind = get_obj_index(139)) != NULL)
          {
            /*
             * book of rules 
             */
            obj = create_object(obj_ind, 0);
            obj_to_char(obj, ch);
          }
        }
        if(has_skill_acquisition_access(ch, gsn_slice))
          ch->pcdata->learned[gsn_slice] = 50;
        if(ch->race == RACE_DRAGON && has_skill_acquisition_access(ch, gsn_devour) && ch->pcdata->learned[gsn_devour] == 0)
          ch->pcdata->learned[gsn_devour] = 95;
        grant_abilities(ch, TRUE);

        SET_BIT(ch->pcdata->flags, PCFLAG_HINTS);
        ch->pcdata->auth_state = 0;
        SET_BIT(ch->pcdata->flags, PCFLAG_UNAUTHED);

        bool *tutorial_slot = NULL;
        int priest_vnum;
        ROOM_INDEX_DATA *room = choose_tutorial_room(ch, tutorial_slot, priest_vnum);
        if(!room || !commit_new_account_character(d, room))
        {
          write_to_buffer(d, "Character creation did not complete; no gameplay entry was granted.\r\n", 0);
          discard_unentered_character(d);
          show_account_menu(d);
          return;
        }

        // Only a durable player file and membership can reach world placement.
        genesis_menu(d);
        add_char(ch);
        d->connected = CON_PLAYING;
        char_to_room(ch, room);
        if(tutorial_slot)
          *tutorial_slot = TRUE;
        else
          log_printf("All starting tutorial rooms for %s are occupied.", ch->name);
        bool has_mobile = FALSE;
        for(CHAR_DATA *person = room->first_person; person; person = person->next_in_room)
          if(IS_NPC(person))
          {
            has_mobile = TRUE;
            break;
          }
        if(!has_mobile && priest_vnum)
        {
          MOB_INDEX_DATA *priest = get_mob_index(priest_vnum);
          if(priest)
            char_to_room(create_mobile(priest), room);
        }
        add_to_auth(ch);
      }
      else if(!IS_IMMORTAL(ch) && ch->pcdata->release_date > 0 && ch->pcdata->release_date > current_time)
      {
        if(ch->in_room->vnum == 6 || ch->in_room->vnum == 8 || ch->in_room->vnum == 1206)
          char_to_room(ch, ch->in_room);
        else
          char_to_room(ch, get_room_index(8));
      }
      else if(ch->in_room && !IS_IMMORTAL(ch) && (IS_SET(ch->in_room->room_flags, ROOM_QUEST) || IS_SET(ch->in_room->area->flags, AFLAG_QUEST)))
      {
        ROOM_INDEX_DATA        *location = NULL;

        if(!IS_NPC(ch) && ch->pcdata->lair)
          location = get_room_index(ch->pcdata->lair);
        if(!IS_NPC(ch) && ch->pcdata->htown)
          if(ch->pcdata->lair < 1 && !ch->pcdata->clan)
            location = get_room_index(ch->pcdata->htown->recall);
        if(!IS_IMMORTAL(ch))
        {
          if(!IS_NPC(ch) && ch->pcdata->clan && ch->pcdata->lair < 1)
            location = get_room_index(ch->pcdata->clan->recall);
          if(!IS_NPC(ch) && !location && ch->level >= 5 && IS_SET(ch->pcdata->flags, PCFLAG_DEADLY) && ch->pcdata->lair < 1)
            location = get_room_index(ch->pcdata->htown->recall);
        }
        else if(IS_IMMORTAL(ch))
          location = get_room_index(ROOM_VNUM_CHAT);

        if(!location && !IS_NPC(ch))
          location = get_room_index(ch->pcdata->htown->recall);
        char_to_room(ch, location);
      }
      else if(ch->in_room && (IS_IMMORTAL(ch) || !IS_SET(ch->in_room->room_flags, ROOM_PROTOTYPE)))
        char_to_room(ch, ch->in_room);
      else if(ch->in_room && !IS_IMMORTAL(ch) && IS_SET(ch->in_room->room_flags, ROOM_PROTOTYPE))
        char_to_room(ch, get_room_index(ch->pcdata->htown->recall));
      else if(IS_IMMORTAL(ch))
        char_to_room(ch, get_room_index(ROOM_VNUM_CHAT));
      else if(!IS_IMMORTAL(ch) && !ch->pcdata->clan)
        char_to_room(ch, get_room_index(ch->pcdata->htown->recall));

      if(get_timer(ch, TIMER_SHOVEDRAG) > 0)
        remove_timer(ch, TIMER_SHOVEDRAG);
      if(get_timer(ch, TIMER_PKILLED) > 0)
        remove_timer(ch, TIMER_PKILLED);
      if((ch)->race == RACE_OGRE || (ch)->race == RACE_ORC || (ch)->race == RACE_TROLL || (ch)->race == RACE_GOBLIN || (ch)->race == RACE_SHADE || (ch)->race == RACE_DEMON || (ch)->race == RACE_DROW)
      {
        HTOWN_DATA             *htown = NULL;

        htown = get_htown("Dakar City");
      }
      if((ch)->race == RACE_DRAGON)
      {
        HTOWN_DATA             *htown = NULL;

        htown = get_htown("Forbidden City");
        if(htown)
        {
          if(VLD_STR(ch->pcdata->htown_name))
            STRFREE(ch->pcdata->htown_name);
          ch->pcdata->htown_name = STRALLOC(htown->name);
          ch->pcdata->htown = htown;
        }

      }

      if((ch->race == RACE_DRAGON || ch->Class == CLASS_DRAGONLORD) && ch->pcdata->tradeclass != 26)
      {
        ch->pcdata->tradeclass = 0;
        ch->pcdata->tradelevel = 0;
        if(ch->pcdata->learned[gsn_mine] > 0)
          ch->pcdata->learned[gsn_mine] = 0;
        if(ch->pcdata->learned[gsn_gather] > 0)
          ch->pcdata->learned[gsn_gather] = 0;
        if(ch->pcdata->learned[gsn_forge] > 0)
          ch->pcdata->learned[gsn_forge] = 0;
        if(ch->pcdata->learned[gsn_bake] > 0)
          ch->pcdata->learned[gsn_bake] = 0;
        if(ch->pcdata->learned[gsn_mix] > 0)
          ch->pcdata->learned[gsn_mix] = 0;
        if(ch->pcdata->learned[gsn_hunt] > 0)
          ch->pcdata->learned[gsn_hunt] = 0;
        if(ch->pcdata->learned[gsn_tan] > 0)
          ch->pcdata->learned[gsn_tan] = 0;
        if(ch->pcdata->learned[gsn_jewelry] > 0)
          ch->pcdata->learned[gsn_jewelry] = 0;
        if(ch->pcdata->learned[gsn_fell] > 0)
          ch->pcdata->learned[gsn_fell] = 0;
        if(ch->pcdata->learned[gsn_mill] > 0)
          ch->pcdata->learned[gsn_mill] = 0;
      }

      if(ch->level == 1 && ch->Class == CLASS_BEAST && ch->race == RACE_DROW)
      {
        if(ch->pcdata->title)
          STRFREE(ch->pcdata->title);
        ch->pcdata->title = STRALLOC(" the animal whisperer of Dakar City.");

      }
      if(ch->level == 1 && ch->Class == CLASS_BEAST && ch->race == RACE_ELF)
      {
        if(ch->pcdata->title)
          STRFREE(ch->pcdata->title);
        ch->pcdata->title = STRALLOC(" the animal whisperer of Paleon City.");

      }

      OBJ_DATA               *deed;

      for(deed = ch->first_carrying; deed; deed = deed->next_content)
      {
        if(deed->pIndexData->vnum == OBJ_VNUM_DEED && !str_cmp(deed->owner, ch->name))
          break;
      }

      if(ch->pcdata->ship > 0 && !deed)
      {
        ROOM_INDEX_DATA        *location = NULL;

        // Send them back to dock
        ch->pcdata->ship = 0;
        ch->pcdata->watervnum = 0;
        ch->pcdata->boatvnum = 0;
        ch->pcdata->direction = 0;
        location = get_room_index(ROOM_DOCK);
        char_to_room(ch, location);
      }

      act(AT_ACTION, "$n has entered the game.", ch, NULL, NULL, TO_CANSEE);
      send_to_char("\r\n\r\n", ch); // a spacer?
      checkBuidty(ch);
      if(xIS_SET(ch->act, PLR_TUTORIAL))
        xREMOVE_BIT(ch->act, PLR_TUTORIAL);
      get_curr_players();

      if(IS_SET(ch->pcdata->flags, PCFLAG_UNAUTHED))
      {
        ch->pcdata->auth_state = 0;
        add_to_auth(ch);  /* new auth */
        auth_update();
      }

      do_news(ch, (char *)"last");
      do_boards(ch, (char *)"");
      check_auction(ch);

      // add intro sound here
      if(xIS_SET(ch->act, PLR_MUSIC))
        send_to_char("!!SOUND(sound/logon.wav)\r\n", ch);

      if(IS_CLANNED(ch))
      {
        CLAN_DATA              *clan;
        ROSTER_DATA            *ros;
        int                     chieftimer;
        bool                    setchieftain = FALSE, setwarmaster = FALSE;

        clan = ch->pcdata->clan;

        /*
         * Send the clan intro here since some think they need more spam lol 
         */
        if(VLD_STR(clan->intro))
        {
          send_to_char("Clan Message of the Day...\r\n", ch);
          ch_printf(ch, "%s\r\n", clan->intro);
        }
        if(!VLD_STR(clan->chieftain))
          setchieftain = TRUE;
        if(!VLD_STR(clan->warmaster))
          setwarmaster = TRUE;
        for(ros = clan->first_member; ros; ros = ros->next)
        {
          if(!setchieftain && VLD_STR(clan->chieftain) && !str_cmp(clan->chieftain, ros->name))
          {
            chieftimer = ((current_time - ros->lastupdated) / 86400);
            if(chieftimer >= sysdata.clanlog)
              setchieftain = TRUE;
          }
          if(!setwarmaster && VLD_STR(clan->warmaster) && !str_cmp(clan->warmaster, ros->name))
          {
            chieftimer = ((current_time - ros->lastupdated) / 86400);
            if(chieftimer >= sysdata.clanlog)
              setwarmaster = TRUE;
          }
        }

        /*
         * Actually take the time to set them 
         */
        /*
         * Only set if need to set a new one, ch isn't immortal and not the warmaster 
         */
        if(!IS_IMMORTAL(ch))
        {
          if(setchieftain && (!VLD_STR(clan->warmaster) || str_cmp(clan->warmaster, ch->name)))
          {
            if(clan->chieftain)
              STRFREE(clan->chieftain);
            clan->chieftain = STRALLOC(ch->name);
            save_clan(clan);
            snprintf(buf, MIL, "&W[&RAnnouncement&W]&C %s has taken on the mantle of Clan Chieftain for the %s!\r\n", ch->name, clan->name);
            echo_to_all(AT_RED, buf, ECHOTAR_ALL);
          }
          /*
           * Only set if need to set a new one, ch isn't immortal and not the chieftain 
           */
          else if(setwarmaster && (!VLD_STR(clan->chieftain) || str_cmp(clan->chieftain, ch->name)))
          {
            if(clan->warmaster)
              STRFREE(clan->warmaster);
            clan->warmaster = STRALLOC(ch->name);
            save_clan(clan);
            if(str_cmp(clan->name, "Halcyon"))
              snprintf(buf, MIL, "&W[&RAnnouncement&W]&C %s has taken on the mantle of Clan Warmaster for the %s!\r\n", ch->name, clan->name);
            else
              snprintf(buf, MIL, "&W[&RAnnouncement&W]&C %s has taken on the mantle of Clan Ambassador for the %s!\r\n", ch->name, clan->name);
            echo_to_all(AT_RED, buf, ECHOTAR_ALL);
          }
        }

        {
          CLAN_DATA              *influenced = ch->in_room->area->influencer;

          if(influenced && influenced != ch->pcdata->clan)
          {
            if(!str_cmp(ch->pcdata->clan_name, "throng"))
            {
              if(clan->status == 1)
                ch_printf(ch, "\r\n\r\n&g[Shout] Throng Leader Barakus '%s to battle!  We aat Waar agaanst Allliaants!'\r\n\r\n", ch->name);
              else if(clan->status == 2)
                ch_printf(ch, "\r\n\r\n&g[Shout] Throng Leader Barakus '%s we aat Truuce witt Allliaants while we manuever our forces!'\r\n\r\n", ch->name);
              else if(clan->status == 3)
                ch_printf(ch, "\r\n\r\n&g[Shout] Throng Leader Barakus '%s we aat Peese witt Allliaants for now!'\r\n\r\n", ch->name);
            }
            else if(!str_cmp(ch->pcdata->clan_name, "alliance"))
            {
              if(clan->status == 1)
                ch_printf(ch, "\r\n\r\n&g[Shout] Alliance Leader Rodaen'%s to battle!  We are at War against the Throng!'\r\n\r\n", ch->name);
              else if(clan->status == 2)
                ch_printf(ch, "\r\n\r\n&g[Shout] Alliance Leader Rodaen'%s to battle!  We are at Truce with the Throng!'\r\n\r\n", ch->name);
              else if(clan->status == 3)
                ch_printf(ch, "\r\n\r\n&g[Shout] Alliance Leader Rodaen'%s to battle!  We are at Peace with the Throng!'\r\n\r\n", ch->name);
            }
          }
        }
      }

      if(IS_CITY(ch))
      {
        CITY_DATA              *city;
        ROLLCALL_DATA          *roll;
        int                     duketimer;
        bool                    fixcityorder = FALSE, shouldsavecity = FALSE;

        city = ch->pcdata->city;
        if(!VLD_STR(city->duke) || !VLD_STR(city->baron) || !VLD_STR(city->captain) || !VLD_STR(city->sheriff))
          fixcityorder = TRUE;
        for(roll = city->first_citizen; roll; roll = roll->next)
        {
          if(VLD_STR(city->duke) && !str_cmp(city->duke, roll->name))
          {
            duketimer = ((current_time - roll->lastupdated) / 86400);
            if(duketimer >= sysdata.clanlog)
            {
              if(city->duke)
                STRFREE(city->duke);
              fixcityorder = TRUE;
            }
          }
          if(VLD_STR(city->baron) && !str_cmp(city->baron, roll->name))
          {
            duketimer = ((current_time - roll->lastupdated) / 86400);
            if(duketimer >= sysdata.clanlog)
            {
              if(city->baron)
                STRFREE(city->baron);
              fixcityorder = TRUE;
            }
          }
        }

        if(fixcityorder)
        { /* Go ahead and redo the order */
          fix_city_order(city);
          shouldsavecity = TRUE;
        }

        /*
         * Actually take the time to set them 
         * Only set if need to set a new one, ch isn't immortal and not the baron 
         */
        if(!IS_IMMORTAL(ch))
        {
          /*
           * Fix the order first, to remove any unneeded people, move people up 
           * etc 
           */
          fix_city_order(city);
          if(!has_city_position(city, ch->name) && !VLD_STR(city->knight))
          {
            if(city->knight)
              STRFREE(city->knight);
            city->knight = STRALLOC(ch->name);
            save_city(city);
            snprintf(buf, MIL, "&W[&RAnnouncement&W]&C %s has been awarded the position of Knight for the %s!", city->knight, city->name);
            echo_to_all(AT_RED, buf, ECHOTAR_ALL);
          }
          /*
           * Fix the order again, to remove any unneeded people, move people up 
           * etc 
           */
          fix_city_order(city);
        }
      }

      if(xIS_SET(d->character->act, PLR_AFK))
        xREMOVE_BIT(ch->act, PLR_AFK);

      if(xIS_SET(ch->act, PLR_TUTORIAL) && ch->level > 1)
      {
        xREMOVE_BIT(ch->act, PLR_TUTORIAL);
      }

      if(ch->level < 2)
      {
        xSET_BIT(ch->act, PLR_AUTODOOR);
      }

/* Volk: Set their default text speed, if they don't have one yet. */
      if(!ch->pcdata->textspeed)
        ch->pcdata->textspeed = 5;

      grant_abilities(ch, FALSE, false); /* Login must not grant administrative proficiency. */

       /* Cap ordinary proficiency only. Stored inherent and administrative
        * proficiency is independent of current eligibility. */
       int                     sn;

       for(sn = 0; sn < top_sn; sn++)
       {
         if(skill_table[sn] && (skill_table[sn]->type == SKILL_ABILITY || skill_table[sn]->admin_only))
           continue;

         if(ch->pcdata->learned[sn] > get_maxadept(ch, sn, TRUE))
           ch->pcdata->learned[sn] = get_maxadept(ch, sn, TRUE);
       }

/* Volk: Bring back pets.. */
      if(ch->pcdata->pet)
      {
        act(AT_ACTION, "$n returns to $s master from the Void.", ch->pcdata->pet, NULL, ch, TO_NOTVICT);
        act(AT_ACTION, "$N returns with you to the realms.", ch, NULL, ch->pcdata->pet, TO_CHAR);
        CHAR_DATA              *pet = NULL;

        pet = ch->pcdata->pet;
        if(ch->pcdata->pethp > pet->max_hit)
          pet->max_hit = ch->pcdata->pethp;
      }

      if(ch->level > 1)
      {
        if(happyhouron || sysdata.happy)
        {
          send_to_char("&Y6Dragons HAPPY HOUR is currently under way!\r\n", ch);
          send_to_char("&REnjoy an hour of Double Experience when fighting, Double Experience when Crafting or Triple Experience if Grouped with other players.\r\n", ch);
        }
      }

      update_cities();

/* Volk: Remove puppet flag if still there  */
      if(IS_PUPPET(ch))
        REMOVE_BIT(ch->pcdata->flags, PCFLAG_PUPPET);

/* Volk: Prevent lowbies from getting yucky colors mixed up. */
      if(ch->level < 2)
        interpret(ch, (char *)"color _reset_");

      if(VLD_STR(ch->pcdata->city_name))
      {
        SIEGE_DATA             *siege = NULL;
        CITY_DATA              *ucity = NULL;

        if((ucity = get_city(ch->pcdata->city_name)))
        {
          for(siege = first_siege; siege; siege = siege->next)
          {
            if(ucity == siege->acity)
              ch_printf(ch, "Your city is attacking %s.\r\n", siege->dcity->name);
            if(ucity == siege->dcity)
              ch_printf(ch, "Your city is being attacked by %s.\r\n", siege->acity->name);
          }
        }
      }

      if(ch->position == POS_MOUNTED)
        ch->position = POS_STANDING;

      do_look(ch, (char *)"auto");
      // A crash after durable creation, or quitting at level one, can leave the
      // new character's authorization queue entry absent. Recreate only pending entries.
      if(NEW_AUTH(ch) && IS_SET(ch->pcdata->flags, PCFLAG_UNAUTHED) && !get_auth_name(ch->name))
        add_to_auth(ch);
      check_auth_state(ch); /* new auth */
      if(ch->pcdata->htown)
      {
        if(!ch->was_in_room && ch->in_room == get_room_index(ch->pcdata->htown->recall))
          ch->was_in_room = get_room_index(ch->pcdata->htown->recall);
        else if(ch->was_in_room == get_room_index(ch->pcdata->htown->recall))
          ch->was_in_room = get_room_index(ch->pcdata->htown->recall);
        else if(!ch->was_in_room)
          ch->was_in_room = ch->in_room;
      }
      else
      {
        if(!ch->was_in_room && ch->in_room == get_room_index(ROOM_VNUM_TEMPLE))
          ch->was_in_room = get_room_index(ROOM_VNUM_TEMPLE);
        else if(ch->was_in_room == get_room_index(ROOM_VNUM_TEMPLE))
          ch->was_in_room = get_room_index(ROOM_VNUM_TEMPLE);
        else if(!ch->was_in_room)
          ch->was_in_room = ch->in_room;
      }
      break;
    }
  }
  return;
}

void do_delete(CHAR_DATA *ch, char *argument)
{
  send_to_char("Character deletion is unavailable until it can update account ownership safely.\r\n", ch);
}

void nanny_get_name(DESCRIPTOR_DATA *d, char *argument)
{
  char canonical[13];
  if(sysdata.DENY_NEW_PLAYERS || sysdata.wiz_lock)
  {
    write_to_buffer(d, "New characters are currently unavailable.\r\n", 0);
    show_account_menu(d);
    return;
  }
  if(!canonical_login_character(argument, canonical) || !str_cmp(canonical, "new") || !check_parse_name(canonical, TRUE))
  {
    write_to_buffer(d, "Illegal name. New character name (or CANCEL): ", 0);
    return;
  }
  bool in_world = FALSE;
  for(CHAR_DATA *body = first_char; body; body = body->next)
    if(!IS_NPC(body) && body->name && !str_cmp(body->name, canonical))
    {
      in_world = TRUE;
      break;
    }
  if(in_world || !login_character_creation_clear(canonical) || login_account_has_member(d->login_account_session, canonical)
      || check_playing(d, canonical, FALSE))
  {
    write_to_buffer(d, "That name is not available. New character name: ", 0);
    return;
  }
  load_char_obj(d, canonical, FALSE, FALSE, TRUE, PLAYER_LOAD_NEW);
  if(!d->character)
  {
    write_to_buffer(d, "That name is not available. New character name: ", 0);
    return;
  }
  if(check_bans(d->character, BAN_SITE))
  {
    close_socket(d, FALSE);
    return;
  }
  char prompt[80];
  snprintf(prompt, sizeof(prompt), "Did I get that right, %s (Y/N)? ", canonical);
  write_to_buffer(d, prompt, 0);
  d->connected = CON_CONFIRM_NEW_NAME;
}
