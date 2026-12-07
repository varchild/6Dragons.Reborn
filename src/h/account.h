#ifndef REBORN_ACCOUNT_H
#define REBORN_ACCOUNT_H

#include <stdint.h>
#include <stdio.h>

#define LOGIN_ACCOUNT_DIR "accounts"
constexpr uint32_t ACCOUNT_KEY_MASK = 0x3FFFFFu;
constexpr unsigned LOGIN_ACCOUNT_NAME_MAX = 32;

struct LOGIN_ACCOUNT_DATA;
struct LOGIN_ACCOUNT_SESSION;

enum AccountResult
{
  ACCOUNT_OK, ACCOUNT_NOT_FOUND, ACCOUNT_INVALID, ACCOUNT_IO_ERROR, ACCOUNT_EXISTS,
  ACCOUNT_UNINITIALIZED, ACCOUNT_INSTANCE_MISSING, ACCOUNT_RANDOM_ERROR
};

enum LoginOwnershipState
{
  LOGIN_UNASSOCIATED, LOGIN_OWNERSHIP_UNCHECKED, LOGIN_OWNERSHIP_COMPLETE,
  LOGIN_OWNERSHIP_INCOMPLETE, LOGIN_OWNERSHIP_INVALID
};

// Trivial player data: calloc initializes new characters as unassociated.
struct LoginOwnership
{
  char name[LOGIN_ACCOUNT_NAME_MAX + 1];
  uint32_t link;
  LoginOwnershipState state;
  bool name_seen;
  bool link_seen;
};

// Explicit setup only; no startup or gameplay caller. Back up .instance.key.
AccountResult initialize_login_account_directories();
AccountResult initialize_login_account_instance();
AccountResult load_login_account_instance(uint32_t &key);

// On success load returns caller-owned data; release it with free_login_account.
AccountResult load_login_account(const char *name, LOGIN_ACCOUNT_DATA *&account);
void free_login_account(LOGIN_ACCOUNT_DATA *account);
// These are persistence interfaces, not login/creation workflows. Accept only a
// trusted password backend's encoded output, never password input from a client.
AccountResult create_login_account_record(const char *name, const char *encoded_hash);
AccountResult update_login_account_password_record(const LOGIN_ACCOUNT_DATA &account, const char *encoded_hash);

// No session can be created yet. A future password verifier in account.c must
// create one only after authenticating the account. The descriptor owns it.
void free_login_account_session(LOGIN_ACCOUNT_SESSION *session);
bool login_account_character_access(const LOGIN_ACCOUNT_SESSION *session, const char *character,
                                    const LoginOwnership &ownership);
// Consistency only; never use this function alone to authorize character access.
bool login_account_ownership_matches(const LOGIN_ACCOUNT_DATA &account, uint32_t instance_key,
                                     const char *character, const LoginOwnership &ownership);
bool calculate_account_link(uint32_t instance_key, uint32_t account_key, const char *character, uint32_t &link);

// Read a recognized ownership field after the save reader consumes its keyword.
void read_login_ownership_record(FILE *fp, LoginOwnership &ownership, bool is_name, bool whole_key);
void finish_login_ownership(LoginOwnership &ownership, bool complete_player_record);
void write_login_ownership(FILE *fp, const LoginOwnership &ownership);

#endif
