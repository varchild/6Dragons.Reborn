/***************************************************************************
 * - Chronicles Copyright 2001, 2002 by Brad Ensley (Orion Elder)          *
 * - AFKMud     Copyright 1997, 1998, 1999, 2000, 2001, 2002 by Alsherok   *
 * - SMAUG 1.4  Copyright 1994, 1995, 1996, 1998 by Derek Snider           *
 * - Merc  2.1  Copyright 1992, 1993 by Michael Chastain, Michael Quan,    *
 *   and Mitchell Tse.                                                     *
 * - DikuMud    Copyright 1990, 1991 by Sebastian Hammer, Michael Seifert, *
 *   Hans-Henrik St�rfeldt, Tom Madsen, and Katja Nyboe.                   *
 ***************************************************************************
 * - Copyover module                                                       *
 ***************************************************************************/

#include <ctype.h>
#include <cerrno>
#include <sys/stat.h>
#include "h/key.h"
#if defined(WIN32)
#include <process.h>
#else
#include <dirent.h>
#endif
#include <string.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#ifndef F_GETPIPE_SZ
#define F_GETPIPE_SZ 1032 /* Linux fcntl ABI; project supports Linux only. */
#endif
#include "h/mud.h"
#include "h/copyover.h"
#include "h/auction.h"
#include "h/files.h"
#include "h/city.h"
#include "h/hometowns.h"
#include "h/mccp.h"
#include "h/account_menu.h"
#include "h/new_auth.h"

void                    get_curr_players(void);

#define MAX_NEST  100
static OBJ_DATA        *rgObjNest[MAX_NEST];
ROOM_INDEX_DATA        *room_index_hash[MAX_KEY_HASH];
extern int              control;
extern int              installation_lock_fd;
void                    end_tag(void);
void                    open_mud_log(void);
bool write_to_descriptor args((DESCRIPTOR_DATA *d, const char *txt, int length));
bool write_to_descriptor_old args((int desc, const char *txt, int length));

/* Used by copyover code */
void save_areas(void)
{
  AREA_DATA              *tarea;
  char                    filename[256];

  for(tarea = first_build; tarea; tarea = tarea->next)
  {
    if(!IS_SET(tarea->status, AREA_LOADED))
      continue;
    snprintf(filename, 256, "%s%s", BUILD_DIR, tarea->filename);
    fold_area(tarea, filename, FALSE);
  }
}

/* Account-aware copyover. The pipe read descriptor is the authentication
 * capability: it is created by this process, inherited across exec, and has no
 * filesystem pathname that a stale cold start can replay. */
bool copyover_connected_socket(int fd)
{
  int type = 0; socklen_t length = sizeof(type);
  struct sockaddr_storage peer;
  socklen_t peer_length = sizeof(peer);
  return fd >= 0 && fcntl(fd, F_GETFD) != -1
      && getsockopt(fd, SOL_SOCKET, SO_TYPE, &type, &length) == 0
      && (type == SOCK_STREAM || type == SOCK_SEQPACKET)
      && getpeername(fd, reinterpret_cast<struct sockaddr *>(&peer), &peer_length) == 0;
}

bool copyover_listener_socket(int fd)
{
  int accepting = 0;
  socklen_t length = sizeof(accepting);
  return fd >= 0 && getsockopt(fd, SOL_SOCKET, SO_ACCEPTCONN, &accepting, &length) == 0 && accepting;
}

static bool copyover_inheritable(int fd)
{
  const int flags = fcntl(fd, F_GETFD);
  return flags >= 0 && !(flags & FD_CLOEXEC);
}

static bool parse_handoff_int(const std::string &text, int minimum, int maximum, int &value)
{
  if(text.empty() || isspace(static_cast<unsigned char>(text[0])))
    return false;
  char *end = NULL;
  errno = 0;
  const long parsed = strtol(text.c_str(), &end, 10);
  if(errno == ERANGE || end == text.c_str() || *end || parsed < minimum || parsed > maximum)
    return false;
  value = static_cast<int>(parsed);
  return true;
}

static bool write_handoff_exact(int fd, const std::string &payload)
{
  size_t written = 0;
  while(written < payload.size())
  {
    const ssize_t amount = write(fd, payload.data() + written, payload.size() - written);
    if(amount > 0)
    {
      written += static_cast<size_t>(amount);
      continue;
    }
    if(amount < 0 && errno == EINTR)
      continue;
    return false;
  }
  return true;
}

void do_copyover(CHAR_DATA *ch, char *)
{
  CMDTYPE *command = find_command("copyover");
  if(!ch || IS_NPC(ch) || !ch->desc || ch->desc->character != ch || ch->desc->original
     || ch->switched || IS_PUPPET(ch) || IS_AFFECTED(ch, AFF_POSSESS)
     || invocation_is_forwarded() || !has_admin_invoker(ch) || !command || get_trust(ch) < command->level)
    return;
  if(!copyover_listener_socket(control) || !copyover_inheritable(control))
  {
    send_to_char("Copyover refused: the listener cannot be inherited.\r\n", ch);
    return;
  }
  if(first_siege || auction->item)
  {
    send_to_char("Copyover refused while a siege or auction is active.\r\n", ch);
    return;
  }

#ifdef I3
  const int reserved_i3_fd = I3_socket > 0 ? I3_socket : -1;
  if(reserved_i3_fd >= 0 && (!copyover_connected_socket(reserved_i3_fd) || !copyover_inheritable(reserved_i3_fd)))
  {
    send_to_char("Copyover refused: the I3 descriptor is not a connected socket.\r\n", ch);
    return;
  }
#else
  const int reserved_i3_fd = -1;
#endif
  std::set<int> descriptors;
  std::set<std::string> characters;
  std::set<std::string> accounts;
  size_t bytes = 32;
  for(DESCRIPTOR_DATA *d = first_descriptor; d; d = d->next)
  {
    const char *account_name = login_account_name(d->login_account_session);
    const std::string account = account_name ? account_name : "";
    if(d->account_revoked || account.empty() || refresh_login_account_session(d->login_account_session) != ACCOUNT_OK)
    {
      ch_printf(ch, "Copyover refused: descriptor %d has a stale account session.\r\n", d->descriptor);
      return;
    }
    char canonical_account[LOGIN_ACCOUNT_NAME_MAX + 1];
    if(validate_login_account_name(account.c_str(), canonical_account) != ACCOUNT_OK || account != canonical_account)
    {
      ch_printf(ch, "Copyover refused: descriptor %d has a noncanonical account identity.\r\n", d->descriptor);
      return;
    }
    if(!d->host || !*d->host || strlen(d->host) > 255 || strpbrk(d->host, " \t\r\n\f\v")
       || !copyover_connected_socket(d->descriptor) || !copyover_inheritable(d->descriptor) || d->descriptor == reserved_i3_fd
       || d->descriptor == control || d->descriptor == installation_lock_fd || !descriptors.insert(d->descriptor).second)
    {
      ch_printf(ch, "Copyover refused: descriptor %d is not a connected client socket.\r\n", d->descriptor);
      return;
    }
    if(d->connected != CON_PLAYING && d->connected != CON_ACCOUNT_MENU)
    {
      ch_printf(ch, "Copyover refused: descriptor %d is still authenticating or editing.\r\n", d->descriptor);
      return;
    }
    if(d->wire_pending || d->social_draft)
    {
      ch_printf(ch, "Copyover refused: descriptor %d has unsent wire data or an open social draft.\r\n", d->descriptor);
      return;
    }
    if(d->telnet_input_state || d->inbuf[0] || d->incomm[0]
       || (d->mccp && d->mccp->out_compress))
    {
      ch_printf(ch, "Copyover refused: descriptor %d has pending input or an active MCCP stream. Disable compression before retrying.\r\n", d->descriptor);
      return;
    }
    // Invocation identifiers are normal command/session identity, not pending work.
    if(d->original || d->staff_switch)
    {
      ch_printf(ch, "Copyover refused: descriptor %d is switched.\r\n", d->descriptor);
      return;
    }
    if(!accounts.insert(account).second && !login_account_is_admin(d->login_account_session))
    {
      send_to_char("Copyover refused: duplicate ordinary account session.\r\n", ch);
      return;
    }
    if(d->connected == CON_PLAYING)
    {
      CHAR_DATA *body = d->character;
      char canonical_character[13];
      if(!body || IS_NPC(body) || !body->pcdata || !body->name
         || !canonical_login_character(body->name, canonical_character) || strcmp(body->name, canonical_character)
         || body->pcdata->rename_pending || !account_entry_allowed(body)
         || body->fighting || body->substate != SUB_NONE || body->redirect
         || IS_PUPPET(body) || IS_AFFECTED(body, AFF_POSSESS) || !body->in_room
         || !characters.insert(canonical_character).second
         || !login_account_character_access(d->login_account_session, body->name, body->pcdata->login_ownership))
      {
        ch_printf(ch, "Copyover refused: %s has combat, delayed work, control, or ownership state that cannot resume.\r\n",
                  body && body->name ? body->name : "a character");
        return;
      }
    }
    const CHAR_DATA *body = d->connected == CON_PLAYING ? d->character : NULL;
    if(d->idle < 0 || (body && (body->in_room->vnum < 0 || (body->was_in_room && body->was_in_room->vnum < 0))))
    {
      ch_printf(ch, "Copyover refused: descriptor %d has an invalid room or idle value.\r\n", d->descriptor);
      return;
    }
    bytes += account.size() + (body ? strlen(body->name) : 1) + strlen(d->host) + 96;
  }
  if(bytes > 32768)
  {
    send_to_char("Copyover refused: handoff exceeds its bounded size.\r\n", ch);
    return;
  }

  std::string payload("6DRAGONS-COPYOVER 2\n");
  size_t record_count = 0;
  for(DESCRIPTOR_DATA *d = first_descriptor; d; d = d->next)
  {
    if(++record_count > 512)
    {
      send_to_char("Copyover refused: too many handoff records.\r\n", ch);
      return;
    }
    CHAR_DATA *body = d->connected == CON_PLAYING ? d->character : NULL;
    char record[512];
    const int length = snprintf(record, sizeof(record), "S %d %d %d %d %d %d %s %s %s\n", d->descriptor, d->connected,
      body && body->in_room ? body->in_room->vnum : 0,
      body && body->was_in_room ? body->was_in_room->vnum : 0, d->idle, d->input_after_cr ? 1 : 0,
      login_account_name(d->login_account_session), body ? body->name : "-", d->host);
    if(length < 0 || static_cast<size_t>(length) >= sizeof(record) || payload.size() + static_cast<size_t>(length) + 4 > 32768)
    {
      send_to_char("Copyover refused: handoff record is too large.\r\n", ch);
      return;
    }
    payload.append(record, static_cast<size_t>(length));
  }
  payload += "END\n";

  int pipefd[2];
  if(pipe(pipefd) != 0)
  {
    send_to_char("Copyover handoff creation failed.\r\n", ch);
    return;
  }
  int flags = fcntl(pipefd[0], F_GETFD);
  const int write_flags = fcntl(pipefd[1], F_GETFD);
  if(flags < 0 || write_flags < 0 || fcntl(pipefd[1], F_SETFD, write_flags | FD_CLOEXEC) != 0
     || fcntl(pipefd[0], F_SETFD, flags & ~FD_CLOEXEC) != 0)
  {
    close(pipefd[0]); close(pipefd[1]);
    send_to_char("Copyover handoff setup failed.\r\n", ch);
    return;
  }
  const int capacity = fcntl(pipefd[1], F_GETPIPE_SZ);
  const int handoff_flags = fcntl(pipefd[1], F_GETFL);
  if(capacity < 0 || handoff_flags < 0 || payload.size() > static_cast<size_t>(capacity))
  {
    close(pipefd[0]); close(pipefd[1]);
    send_to_char("Copyover refused: inherited pipe capacity is insufficient.\r\n", ch);
    return;
  }
  for(DESCRIPTOR_DATA *d = first_descriptor; d; d = d->next)
  {
    if(d->connected != CON_PLAYING) continue;
    CHAR_DATA *body = d->character;
    // This is the authoritative player file, not a legacy room-object dump.
    // Keep normal inventory rules (in particular, do not omit carried corpses).
    const PlayerSaveResult saved = save_char_obj_checked(body, FALSE);
    if(saved != PLAYER_SAVE_OK)
    {
      close(pipefd[0]); close(pipefd[1]);
      send_to_char("Copyover refused: a required character save could not be confirmed.\r\n", ch);
      return;
    }
  }
  bool handoff_written = fcntl(pipefd[1], F_SETFL, handoff_flags | O_NONBLOCK) == 0;
  if(handoff_written)
    handoff_written = write_handoff_exact(pipefd[1], payload);
  const int write_close = close(pipefd[1]);
  if(!handoff_written || write_close != 0)
  {
    close(pipefd[0]);
    send_to_char("Copyover handoff publication failed.\r\n", ch);
    return;
  }
  for(DESCRIPTOR_DATA *d = first_descriptor; d; d = d->next)
    if(!write_to_descriptor(d, "\r\nThe flow of time pauses for a secure hotboot.\r\n", 0) || d->wire_pending)
    {
      close(pipefd[0]);
      send_to_char("Copyover refused: cannot flush the handoff notice.\r\n", ch);
      return;
    }

  char portbuf[32], controlbuf[32], i3buf[32], handoffbuf[32], lockbuf[32];
  snprintf(portbuf, sizeof(portbuf), "%d", port);
  snprintf(controlbuf, sizeof(controlbuf), "%d", control);
  snprintf(handoffbuf, sizeof(handoffbuf), "%d", pipefd[0]);
  snprintf(lockbuf, sizeof(lockbuf), "%d", installation_lock_fd);
  snprintf(i3buf, sizeof(i3buf), "%d", reserved_i3_fd);
  const int lock_flags = fcntl(installation_lock_fd, F_GETFD);
  if(lock_flags < 0 || fcntl(installation_lock_fd, F_SETFD, lock_flags & ~FD_CLOEXEC) != 0)
  {
    close(pipefd[0]);
    send_to_char("Copyover refused: cannot inherit the installation lock.\r\n", ch);
    return;
  }
  execl(EXE_FILE, "6dragons", portbuf, "copyover", controlbuf, i3buf, handoffbuf, lockbuf, (char *)NULL);
  if(fcntl(installation_lock_fd, F_SETFD, lock_flags) != 0)
    log_string("WARNING: could not restore close-on-exec on the installation lock.");
  close(pipefd[0]);
  perror("do_copyover: execl");
  send_to_char("Copyover failed; the existing server and sessions remain active.\r\n", ch);
}

static void init_copyover_descriptor(DESCRIPTOR_DATA *d, int desc, const char *host, int idle)
{
  d->descriptor = desc; d->connected = CON_COPYOVER_RECOVER; d->outsize = 2000;
  d->idle = idle; d->scrlen = 24; d->prevcolor = 0x08;
  CREATE(d->outbuf, char, d->outsize); d->host = STRALLOC(host); CREATE(d->mccp, MCCP, 1);
  LINK(d, first_descriptor, last_descriptor, next, prev);
}

void copyover_recover(int handoff_fd, int reserved_i3_fd)
{
  struct stat handoff_stat;
  if(handoff_fd < 0 || fcntl(handoff_fd, F_GETFD) == -1 || fstat(handoff_fd, &handoff_stat) != 0
     || !S_ISFIFO(handoff_stat.st_mode))
  { log_string("Copyover recovery refused: inherited handoff is not a pipe."); exit(EXIT_FAILURE); }
  FILE *fp = fdopen(handoff_fd, "r");
  char line[1024];
  if(!fp || !fgets(line, sizeof(line), fp)
     || (strcmp(line, "6DRAGONS-COPYOVER 1\n") && strcmp(line, "6DRAGONS-COPYOVER 2\n")))
  {
    if(fp) (fclose)(fp); else close(handoff_fd);
    log_string("Copyover recovery refused: invalid handoff header."); exit(EXIT_FAILURE);
  }
  const bool has_cr_state = !strcmp(line, "6DRAGONS-COPYOVER 2\n");
  struct Record { int desc, state, room, lastroom, idle, after_cr; std::string account, character, host; };
  std::vector<Record> records;
  std::set<int> descriptors; std::set<std::string> characters, restored_accounts;
  bool valid = false;
  while(fgets(line, sizeof(line), fp))
  {
    if(!strcmp(line, "END\n")) { valid = fgetc(fp) == EOF && !ferror(fp); break; }
    // Require the physical newline to be present before any NUL in the buffer.
    if(records.size() >= 512 || !strchr(line, '\n')) break;
    Record r{};
    std::string tag, desc, state, room, lastroom, idle, after_cr, account, character, host, extra;
    std::istringstream input(line);
    char canonical_account[LOGIN_ACCOUNT_NAME_MAX + 1], canonical_character[13];
    if(!(input >> tag >> desc >> state >> room >> lastroom >> idle)
       || (has_cr_state && (!(input >> after_cr) || (after_cr != "0" && after_cr != "1")))
       || !(input >> account >> character >> host)
       || (input >> extra) || tag != "S" || account.size() > LOGIN_ACCOUNT_NAME_MAX || character.size() > 12
       || host.empty() || host.size() > 255
       || !parse_handoff_int(desc, 0, INT_MAX, r.desc)
       || !parse_handoff_int(state, SHRT_MIN, SHRT_MAX, r.state)
       || !parse_handoff_int(room, 0, INT_MAX, r.room)
       || !parse_handoff_int(lastroom, 0, INT_MAX, r.lastroom)
       || !parse_handoff_int(idle, 0, SHRT_MAX, r.idle)
       || !copyover_connected_socket(r.desc)
       || r.desc == control || r.desc == installation_lock_fd || r.desc == handoff_fd
       || r.desc == reserved_i3_fd
       || (r.state != CON_PLAYING && r.state != CON_ACCOUNT_MENU) || !descriptors.insert(r.desc).second
       || validate_login_account_name(account.c_str(), canonical_account) != ACCOUNT_OK || account != canonical_account
       || (r.state == CON_ACCOUNT_MENU && (character != "-" || r.room || r.lastroom))
       || (r.state == CON_PLAYING && (!canonical_login_character(character.c_str(), canonical_character)
           || character != canonical_character || !characters.insert(canonical_character).second)))
    { valid = false; break; }
    r.after_cr = after_cr == "1";
    r.account = account; r.character = character; r.host = host; records.push_back(r);
  }
  (fclose)(fp);
  if(!valid)
  {
    log_string("Copyover recovery refused: malformed, duplicate, or incomplete handoff.");
    for(const Record &r : records) closesocket(r.desc);
    exit(EXIT_FAILURE);
  }
  for(const Record &r : records)
  {
    LOGIN_ACCOUNT_SESSION *session = NULL;
    if(restore_login_account_session(r.account.c_str(), session) != ACCOUNT_OK)
    { log_printf("Copyover descriptor %d: account restoration failed.", r.desc); closesocket(r.desc); continue; }
    if(!restored_accounts.insert(r.account).second && !login_account_is_admin(session))
    {
      log_printf("Copyover descriptor %d: duplicate ordinary session.", r.desc);
      free_login_account_session(session); closesocket(r.desc); continue;
    }
    DESCRIPTOR_DATA *d; CREATE(d, DESCRIPTOR_DATA, 1);
    init_copyover_descriptor(d, r.desc, r.host.c_str(), r.idle);
    ++num_descriptors; // close_socket decrements even for an unentered body.
    d->login_account_session = session;
    d->input_after_cr = r.after_cr;
    if(r.state == CON_ACCOUNT_MENU)
    {
      write_to_buffer(d, reinterpret_cast<const char *>(will_compress2_str), 0);
      show_account_menu(d);
      continue;
    }
    char canonical[13];
    const char *failure = NULL;
    ROOM_INDEX_DATA *location = NULL;
    if(!canonical_login_character(r.character.c_str(), canonical) || !login_account_has_member(session, canonical))
      failure = "invalid character identity or membership absent";
    else if(!login_character_creation_clear(canonical))
      failure = "lifecycle reservation present or could not be checked";
    else if(!load_char_obj(d, canonical, FALSE, TRUE, FALSE, PLAYER_LOAD_ACCOUNT) || !d->character || !d->character->pcdata)
      failure = "checked character load failed (save or ownership)";
    else if(!login_account_character_access(session, canonical, d->character->pcdata->login_ownership))
      failure = "ownership or membership validation failed";
    else if(d->character->level < 1 || !account_entry_allowed(d->character))
      failure = "entry restrictions";
    else
    {
      if(r.room) location = get_room_index(r.room);
      if(!location && r.lastroom) location = get_room_index(r.lastroom);
      if(!location && d->character->pcdata->htown) location = get_room_index(d->character->pcdata->htown->recall);
      if(!location) failure = "room restoration failed";
    }
    if(failure)
    {
      log_printf("Copyover descriptor %d: %s.", r.desc, failure);
      write_to_descriptor(d, "\r\nHotboot recovery refused; reconnect normally.\r\n", 0);
      discard_unentered_character(d);
      close_socket(d, TRUE);
      continue;
    }
    CHAR_DATA *body = d->character;
    add_char(body);
    d->connected = CON_PLAYING;
    // Boot normalizes pending online entries to offline. Only revive that state
    // after account, character ownership and entry checks have succeeded.
    if(body->pcdata && IS_SET(body->pcdata->flags, PCFLAG_UNAUTHED)
       && get_auth_state(body) == AUTH_OFFLINE)
      check_auth_state(body);
    d->invocation_session = d->invocation_body = d->invocation_player = 0;
    char_to_room(body, location);
    if(char_died(body) || body->desc != d)
      continue;
    write_to_buffer(d, reinterpret_cast<const char *>(will_compress2_str), 0);
    write_to_descriptor(d, "\r\nTime resumes after the secure hotboot.\r\n", 0);
  }
  get_curr_players(); update_cities(); log_string("Account-aware copyover recovery complete.");
}
