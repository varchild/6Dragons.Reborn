#include <time.h>

extern const unsigned char echo_off_str[];
extern const unsigned char echo_on_str[];

#include <errno.h>
#include <string.h>
#include "h/mud.h"
#include "h/account_menu.h"
#include "h/ban.h"
#include "h/files.h"
#include "h/mssp.h"
#include "h/new_auth.h"

bool check_playing(DESCRIPTOR_DATA *d, char *name, bool kick);
bool check_reconnect(DESCRIPTOR_DATA *d, char *name, bool attach);

constexpr unsigned account_page_size = 20;

struct AccountPrompt
{
  char name[LOGIN_ACCOUNT_NAME_MAX + 1];
  char current[129];
  char proposed[129];
  char deletion_name[13];
  char visible[account_page_size][13];
  unsigned visible_count;
  bool has_next;
};

void clear_account_prompt(DESCRIPTOR_DATA *d)
{
  if(d->account_prompt)
  {
    clear_login_secret(d->account_prompt, sizeof(*d->account_prompt));
    DISPOSE(d->account_prompt);
  }
}

void discard_unentered_character(DESCRIPTOR_DATA *d)
{
  if(d->character)
  {
    CHAR_DATA *discard = d->character;
    d->character = NULL;
    discard->desc = NULL;
    if(cur_char == discard)
    {
      cur_char = NULL;
      cur_room = NULL;
    }
    free_char(discard);
  }
}

bool account_password_state(int state)
{
  return state == CON_LOGIN_ACCOUNT_PASSWORD || state == CON_REGISTER_ACCOUNT_PASSWORD
      || state == CON_REGISTER_ACCOUNT_CONFIRM || state == CON_ACCOUNT_CURRENT_PASSWORD
      || state == CON_ACCOUNT_NEW_PASSWORD || state == CON_ACCOUNT_CONFIRM_PASSWORD
      || state == CON_ACCOUNT_DELETE_PASSWORD;
}

static void password_prompt(DESCRIPTOR_DATA *d, int state, const char *prompt)
{
  // Do not consume an already queued line as the answer to a new secret prompt.
  clear_login_secret(d->inbuf, sizeof(d->inbuf));
  d->connected = state;
  write_to_buffer(d, (const char *)echo_off_str, 0);
  write_to_buffer(d, prompt, 0);
}

static void account_name_prompt(DESCRIPTOR_DATA *d)
{
  clear_account_prompt(d);
  clear_login_secret(d->inbuf, sizeof(d->inbuf));
  clear_login_secret(d->inlast, sizeof(d->inlast));
  write_to_buffer(d, (const char *)echo_on_str, 0);
  d->connected = CON_LOGIN_ACCOUNT_NAME;
  write_to_buffer(d, "\r\nEnter your account name, or type NEW to create an account.\r\nAccount: ", 0);
}

struct MemberListing
{
  DESCRIPTOR_DATA *descriptor;
  unsigned count;
};

static void print_member(void *context, const char *name)
{
  MemberListing *listing = static_cast<MemberListing *>(context);
  DESCRIPTOR_DATA *d = listing->descriptor;
  AccountPrompt *page = d->account_prompt;
  ++listing->count;
  if(listing->count <= d->account_menu_page * account_page_size)
    return;
  if(page->visible_count == account_page_size)
  {
    page->has_next = TRUE;
    return;
  }
  mudstrlcpy(page->visible[page->visible_count++], name, sizeof(page->visible[0]));
  char row[48];
  snprintf(row, sizeof(row), "  %u. %s\r\n", listing->count, name);
  write_to_buffer(d, row, 0);
}

void show_account_menu(DESCRIPTOR_DATA *d)
{
  cancel_character_deletion(d->login_account_session);
  clear_account_prompt(d);
  write_to_buffer(d, (const char *)echo_on_str, 0);
  if(refresh_login_account_session(d->login_account_session) != ACCOUNT_OK)
  {
    write_to_buffer(d, "\r\nAccount session unavailable. Please reconnect.\r\n", 0);
    close_socket(d, FALSE);
    return;
  }
  d->connected = CON_ACCOUNT_MENU;
  d->invocation_session = d->invocation_body = d->invocation_player = 0;
  d->staff_switch = FALSE;
  d->repeat = 0;
  clear_login_secret(d->inbuf, sizeof(d->inbuf));
  clear_login_secret(d->inlast, sizeof(d->inlast));
  char heading[128];
  snprintf(heading, sizeof(heading), "\r\n=== 6DRAGONS REBORN ACCOUNT MENU ===\r\nAccount: %s\r\n\r\nYour characters:\r\n",
           login_account_name(d->login_account_session));
  write_to_buffer(d, heading, 0);
  CREATE(d->account_prompt, AccountPrompt, 1);
  MemberListing listing{d, 0};
  visit_login_account_members(d->login_account_session, print_member, &listing);
  if(!listing.count)
    write_to_buffer(d, "  Your account currently has no characters.\r\n", 0);
  if(d->account_prompt->has_next)
    write_to_buffer(d, "N. Next character page\r\n", 0);
  if(d->account_menu_page)
    write_to_buffer(d, "B. Previous character page\r\n", 0);
  write_to_buffer(d, "\r\nC. Create a new character\r\nD. Delete a character\r\nP. Change account password\r\nQ. Disconnect\r\n\r\nSelection: ", 0);
}

static void select_character(DESCRIPTOR_DATA *d, const char *input)
{
  char name[13] = {};
  if(*input && strspn(input, "0123456789") == strlen(input))
  {
    errno = 0;
    const unsigned long number = strtoul(input, NULL, 10);
    const unsigned offset = d->account_menu_page * account_page_size;
    if(errno != ERANGE && d->account_prompt && number > offset && number - offset <= d->account_prompt->visible_count)
      mudstrlcpy(name, d->account_prompt->visible[number - offset - 1], sizeof(name));
  }
  else if(!canonical_login_character(input, name))
    name[0] = '\0';

  if(!name[0] || !login_character_creation_clear(name)
     || refresh_login_account_session(d->login_account_session) != ACCOUNT_OK
     || !login_account_has_member(d->login_account_session, name)
     || check_playing(d, name, FALSE))
  {
    write_to_buffer(d, "That character is not available for selection.\r\n", 0);
    show_account_menu(d);
    return;
  }
  AUTH_LIST *auth = get_auth_name(name);
  if(auth && auth->state == AUTH_DENIED)
  {
    write_to_buffer(d, "Character entry is denied.\r\n", 0);
    show_account_menu(d);
    return;
  }
  bool loaded = load_char_obj(d, name, FALSE, FALSE, FALSE, PLAYER_LOAD_ACCOUNT);
  CHAR_DATA *ch = d->character;
  if(!loaded || !ch || !ch->pcdata || !ch->name || str_cmp(ch->name, name)
     || !login_account_character_access(d->login_account_session, name, ch->pcdata->login_ownership)
     || ch->level < 1 || !account_entry_allowed(ch))
  {
    discard_unentered_character(d);
    write_to_buffer(d, "Character entry refused: unavailable data, ownership, or entry restrictions.\r\n", 0);
    show_account_menu(d);
    return;
  }
  clear_account_prompt(d);
  const bool attached = check_reconnect(d, name, TRUE);
  if(attached == BERR)
  {
    discard_unentered_character(d);
    show_account_menu(d);
    return;
  }
  if(attached)
    return;

  log_printf_plus(LOG_COMM, get_trust(ch), "%s (%s) has connected.", ch->name, d->host);
  char day[50], row[MSL];
  time_t now = time(0);
  strftime(day, sizeof(day), "%a %b %d %H:%M:%S %Y", localtime(&now));
  snprintf(row, sizeof(row), "%20s %24s has logged on.", ch->name, day);
  append_to_file(LAST_FILE, row);
  auth_update();
  if(xIS_SET(ch->act, PLR_COMMUNICATION))
    send_to_char("!!SOUND(sound/player.wav)\r\n", ch);
  d->connected = CON_ENTER_GAME;
  write_to_buffer(d, "\r\nPlease press [ENTER]", 0);
}

static bool retry_account_input(DESCRIPTOR_DATA *d)
{
  // Charges failed operations including failed confirmations; no IP-wide policy.
  if(++d->account_attempts < 3)
    return true;
  write_to_buffer(d, (const char *)echo_on_str, 0);
  write_to_buffer(d, "\r\nToo many failed account attempts. Please reconnect.\r\n", 0);
  close_socket(d, FALSE);
  return false;
}

static void authenticate_input(DESCRIPTOR_DATA *d, const char *password, bool create)
{
  LOGIN_ACCOUNT_SESSION *session = NULL;
  AccountPrompt *input = d->account_prompt;
  AccountResult result = create ? register_login_account(input->name, input->proposed, password, session)
                                 : authenticate_login_account(input->name, password, session);
  write_to_buffer(d, (const char *)echo_on_str, 0);
  clear_account_prompt(d);
  if(result == ACCOUNT_OK)
  {
    if(admit_login_account_session(d, session))
    {
      d->account_attempts = 0;
      show_account_menu(d);
      return;
    }
    free_login_account_session(session);
    write_to_buffer(d, "\r\nThis account already has an interactive session.\r\n", 0);
    close_socket(d, FALSE);
    return;
  }
  if(create)
    write_to_buffer(d, login_account_result_message(result), 0);
  else
    write_to_buffer(d, "\r\nAccount authentication failed.\r\n", 0);
  if(retry_account_input(d))
    account_name_prompt(d);
}

static bool take_password(char (&dest)[129], const char *input)
{
  const size_t length = strlen(input);
  if(length < 8 || length >= sizeof(dest))
    return false;
  memcpy(dest, input, length + 1);
  return true;
}

bool handle_account_input(DESCRIPTOR_DATA *d, const char *input)
{
  const int state = d->connected;
  if(state != CON_ACCOUNT_MENU && state != CON_LOGIN_ACCOUNT_NAME && state != CON_REGISTER_ACCOUNT_NAME
     && state != CON_ACCOUNT_DELETE_NAME && state != CON_ACCOUNT_DELETE_CONFIRM && !account_password_state(state))
    return FALSE;

  if(state == CON_LOGIN_ACCOUNT_NAME)
  {
    if(!str_cmp(input, "MSSP-REQUEST"))
    {
      send_mssp_data(d);
      close_socket(d, FALSE);
      return TRUE;
    }
    clear_account_prompt(d);
    CREATE(d->account_prompt, AccountPrompt, 1);
    if(!str_cmp(input, "new"))
    {
      d->connected = CON_REGISTER_ACCOUNT_NAME;
      write_to_buffer(d, "New account name (or CANCEL): ", 0);
    }
    else if(validate_login_account_name(input, d->account_prompt->name) == ACCOUNT_OK)
      password_prompt(d, CON_LOGIN_ACCOUNT_PASSWORD, "Account password (empty line cancels): ");
    else
      write_to_buffer(d, "Invalid account name. Account: ", 0);
    return TRUE;
  }
  if(state == CON_ACCOUNT_MENU)
  {
    if(refresh_login_account_session(d->login_account_session) != ACCOUNT_OK)
    {
      show_account_menu(d);
      return TRUE;
    }
    if(!str_cmp(input, "q"))
    {
      write_to_buffer(d, "Goodbye.\r\n", 0);
      close_socket(d, FALSE);
    }
    else if(!str_cmp(input, "n") && d->account_prompt && d->account_prompt->has_next)
    {
      ++d->account_menu_page;
      show_account_menu(d);
    }
    else if(!str_cmp(input, "b") && d->account_menu_page)
    {
      --d->account_menu_page;
      show_account_menu(d);
    }
    else if(!str_cmp(input, "c"))
    {
      if(sysdata.DENY_NEW_PLAYERS || sysdata.wiz_lock)
      {
        write_to_buffer(d, "New characters are currently unavailable.\r\n", 0);
        show_account_menu(d);
      }
      else
      {
        clear_account_prompt(d);
        d->connected = CON_GET_NAME;
        write_to_buffer(d, "New character name (or CANCEL): ", 0);
      }
    }
    else if(!str_cmp(input, "d"))
    {
      cancel_character_deletion(d->login_account_session);
      d->connected = CON_ACCOUNT_DELETE_NAME;
      write_to_buffer(d, "Which character would you like to delete? Enter the exact name, or press ENTER to cancel.\r\nCharacter: ", 0);
    }
    else if(!str_cmp(input, "p"))
    {
      clear_account_prompt(d);
      CREATE(d->account_prompt, AccountPrompt, 1);
      password_prompt(d, CON_ACCOUNT_CURRENT_PASSWORD, "Current account password (empty line cancels): ");
    }
    else
      select_character(d, input);
    return TRUE;
  }
  if(!d->account_prompt)
  {
    close_socket(d, FALSE);
    return TRUE;
  }
  if(state == CON_ACCOUNT_DELETE_NAME || state == CON_ACCOUNT_DELETE_PASSWORD || state == CON_ACCOUNT_DELETE_CONFIRM)
  {
    AccountPrompt &deletion = *d->account_prompt;
    if(!*input || !strcmp(input, " "))
    {
      show_account_menu(d);
      return TRUE;
    }
    if(state == CON_ACCOUNT_DELETE_NAME)
    {
      if(!canonical_login_character(input, deletion.deletion_name)
         || refresh_login_account_session(d->login_account_session) != ACCOUNT_OK
         || !login_account_has_member(d->login_account_session, deletion.deletion_name)
         || !character_deletion_eligible(deletion.deletion_name)
         || inspect_offline_character(deletion.deletion_name) != CHARACTER_ASSOCIATED)
      {
        write_to_buffer(d, "That character is not eligible. It must be owned, completely offline, and have no pending operation or staff/building data.\r\n", 0);
        show_account_menu(d);
      }
      else
        password_prompt(d, CON_ACCOUNT_DELETE_PASSWORD, "Enter your current account password: ");
    }
    else if(state == CON_ACCOUNT_DELETE_PASSWORD)
    {
      const AccountResult result = authorize_character_deletion(d->login_account_session, deletion.deletion_name, input);
      write_to_buffer(d, (const char *)echo_on_str, 0);
      if(result != ACCOUNT_OK)
      {
        write_to_buffer(d, "Deletion authorization failed.\r\n", 0);
        if(retry_account_input(d))
          show_account_menu(d);
        return TRUE;
      }
      clear_login_secret(d->inbuf, sizeof(d->inbuf));
      d->connected = CON_ACCOUNT_DELETE_CONFIRM;
      char warning[180];
      snprintf(warning, sizeof(warning), "\r\nWARNING: This will permanently delete %s.\r\nTo confirm, type DELETE %s.\r\nPress ENTER to cancel.\r\nConfirmation: ",
               deletion.deletion_name, deletion.deletion_name);
      write_to_buffer(d, warning, 0);
    }
    else
    {
      char expected[24];
      snprintf(expected, sizeof(expected), "DELETE %s", deletion.deletion_name);
      if(strcmp(input, expected))
        write_to_buffer(d, "Deletion cancelled; confirmation did not match.\r\n", 0);
      else
      {
        const AccountResult result = delete_offline_account_member(d->login_account_session, deletion.deletion_name);
        write_to_buffer(d, result == ACCOUNT_OK ? "Character deleted." : login_account_result_message(result), 0);
        write_to_buffer(d, "\r\n", 0);
      }
      show_account_menu(d);
    }
    return TRUE;
  }

  const bool changing = state == CON_ACCOUNT_CURRENT_PASSWORD || state == CON_ACCOUNT_NEW_PASSWORD
                     || state == CON_ACCOUNT_CONFIRM_PASSWORD;
  if(!*input || !strcmp(input, " ") || (state == CON_REGISTER_ACCOUNT_NAME && !str_cmp(input, "cancel")))
  {
    if(changing)
      show_account_menu(d);
    else
      account_name_prompt(d);
    return TRUE;
  }

  AccountPrompt &pending = *d->account_prompt;
  switch(state)
  {
    case CON_REGISTER_ACCOUNT_NAME:
      if(validate_login_account_name(input, pending.name) != ACCOUNT_OK)
        write_to_buffer(d, "Invalid account name. New account name: ", 0);
      else if(check_login_account_availability(pending.name) != ACCOUNT_OK)
        write_to_buffer(d, "That account name is not available. New account name: ", 0);
      else
        password_prompt(d, CON_REGISTER_ACCOUNT_PASSWORD, "New password (8-128 printable ASCII characters; empty cancels): ");
      break;
    case CON_LOGIN_ACCOUNT_PASSWORD:
      authenticate_input(d, input, false);
      break;
    case CON_REGISTER_ACCOUNT_PASSWORD:
    case CON_ACCOUNT_NEW_PASSWORD:
      if(take_password(pending.proposed, input))
        password_prompt(d, changing ? CON_ACCOUNT_CONFIRM_PASSWORD : CON_REGISTER_ACCOUNT_CONFIRM,
                        "Confirm the new password: ");
      else
        write_to_buffer(d, "Use 8 to 128 printable ASCII characters. Password: ", 0);
      break;
    case CON_REGISTER_ACCOUNT_CONFIRM:
      authenticate_input(d, input, true);
      break;
    case CON_ACCOUNT_CURRENT_PASSWORD:
      if(take_password(pending.current, input))
        password_prompt(d, CON_ACCOUNT_NEW_PASSWORD, "New account password (empty line cancels): ");
      else
        write_to_buffer(d, "Invalid password length. Current password: ", 0);
      break;
    case CON_ACCOUNT_CONFIRM_PASSWORD:
    {
      char account[LOGIN_ACCOUNT_NAME_MAX + 1];
      const char *name = login_account_name(d->login_account_session);
      mudstrlcpy(account, name ? name : "", sizeof(account));
      AccountResult result = change_login_account_password(d->login_account_session, pending.current, pending.proposed, input);
      write_to_buffer(d, (const char *)echo_on_str, 0);
      clear_account_prompt(d);
      if(result == ACCOUNT_OK || result == ACCOUNT_IO_ERROR)
      {
        /* Defer close_socket callbacks to the descriptor loop. No revoked
         * descriptor may process another command in the meantime. */
        for(DESCRIPTOR_DATA *other = first_descriptor; other; other = other->next)
        {
          const char *other_name = login_account_name(other->login_account_session);
          if(other != d && account[0] && other_name && !str_cmp(account, other_name))
          {
            cancel_character_deletion(other->login_account_session);
            clear_account_prompt(other);
            other->account_revoked = true;
          }
        }
        if(result == ACCOUNT_OK)
        {
          d->account_attempts = 0;
          write_to_buffer(d, "\r\nAccount password changed.\r\n", 0);
          show_account_menu(d);
        }
        else
        {
          d->account_revoked = true;
          write_to_buffer(d, "\r\nPassword publication uncertain; reconnect and authenticate again.\r\n", 0);
        }
      }
      else
      {
        write_to_buffer(d, "\r\nCould not confirm a saved password change.\r\n", 0);
        if(retry_account_input(d))
          show_account_menu(d);
      }
      break;
    }
    default:
      close_socket(d, FALSE);
      break;
  }
  return TRUE;
}
