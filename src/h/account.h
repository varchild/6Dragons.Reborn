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
  ACCOUNT_UNINITIALIZED, ACCOUNT_INSTANCE_MISSING, ACCOUNT_RANDOM_ERROR,
  ACCOUNT_AUTH_REJECTED, ACCOUNT_BAD_PASSWORD, ACCOUNT_PASSWORD_MISMATCH, ACCOUNT_CRYPTO_ERROR, ACCOUNT_DELETE_PENDING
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
  unsigned char name_seen;
  unsigned char link_seen;
};

// Structural precondition only. Session membership and the calculated link must also match.
inline bool complete_login_ownership(const LoginOwnership &owner)
{
  return owner.state == LOGIN_OWNERSHIP_COMPLETE && owner.name_seen && owner.link_seen
      && owner.name[0] && !owner.name[LOGIN_ACCOUNT_NAME_MAX] && owner.link <= ACCOUNT_KEY_MASK;
}

// Explicit local setup only. Back up .instance.key with the account directory.
AccountResult initialize_login_account_directories();
AccountResult initialize_login_account_instance();
AccountResult load_login_account_instance(uint32_t &key);

// For use by a local launcher or, after lifecycle integration, account-first boot.
AccountResult prepare_login_account_storage();
void describe_login_account_storage_failure(FILE *out);
const char *login_account_result_message(AccountResult result);

// Pass an initialized null session to authentication/creation; the caller owns
// the returned session. Password arguments are borrowed, not retained. The
// input owner must wipe its buffers even on rejection or disconnection.
AccountResult authenticate_login_account(const char *name, const char *password, LOGIN_ACCOUNT_SESSION *&session);
// Copyover-only restoration: callers must possess the inherited private handoff.
AccountResult restore_login_account_session(const char *name, LOGIN_ACCOUNT_SESSION *&session);
AccountResult validate_login_account_name(const char *name, char (&canonical)[LOGIN_ACCOUNT_NAME_MAX + 1]);
AccountResult check_login_account_availability(const char *name);
AccountResult register_login_account(const char *name, const char *password, const char *confirmation,
                                     LOGIN_ACCOUNT_SESSION *&session);
AccountResult refresh_login_account_session(LOGIN_ACCOUNT_SESSION *session);
AccountResult verify_login_account_password(LOGIN_ACCOUNT_SESSION *session, const char *password);
AccountResult change_login_account_password(LOGIN_ACCOUNT_SESSION *session, const char *current,
                                            const char *replacement, const char *confirmation);
void free_login_account_session(LOGIN_ACCOUNT_SESSION *session);
void clear_login_secret(void *storage, size_t size);

// Identity and membership names are borrowed until refresh/change/release.
// A visitor must not mutate or release the session while being called.
using LoginMemberVisitor = void (*)(void *, const char *);
const char *login_account_name(const LOGIN_ACCOUNT_SESSION *session);
unsigned char login_account_is_admin(const LOGIN_ACCOUNT_SESSION *session);
void visit_login_account_members(const LOGIN_ACCOUNT_SESSION *session, LoginMemberVisitor visit, void *context);
unsigned char login_account_has_member(const LOGIN_ACCOUNT_SESSION *session, const char *character);
unsigned char login_account_character_access(LOGIN_ACCOUNT_SESSION *session, const char *character,
                                             const LoginOwnership &ownership);
// Stage only in memory for a new character; grants neither membership nor entry.
AccountResult prepare_new_character_ownership(LOGIN_ACCOUNT_SESSION *session, const char *character,
                                              LoginOwnership &ownership);
// One exclusive intent per canonical player name. Only finish after PLAYER_SAVE_OK;
// only cancel after a known pre-publication failure. Recovery never adopts a file.
AccountResult begin_login_character_creation(LOGIN_ACCOUNT_SESSION *session, const char *character, LoginOwnership &ownership);
AccountResult finish_login_character_creation(LOGIN_ACCOUNT_SESSION *session, const char *character, const LoginOwnership &ownership);
AccountResult cancel_login_character_creation(const char *character, const LoginOwnership &ownership);
unsigned char login_character_creation_clear(const char *character);
unsigned char login_character_name_available(const char *character);
AccountResult begin_account_character_rename(LOGIN_ACCOUNT_SESSION *session, const char *old_name, const char *new_name);
AccountResult finish_account_character_rename(LOGIN_ACCOUNT_SESSION *session, const char *old_name, const char *new_name);
AccountResult cancel_account_character_rename(const char *old_name, const char *new_name);
// Local, read-only diagnostics: never load a player or disclose record secrets.
AccountResult inspect_login_creation(const char *character, const char *player_dir, FILE *out);

enum CharacterInspection
{
  CHARACTER_INVALID_ID, CHARACTER_ABSENT, CHARACTER_IO, CHARACTER_MALFORMED,
  CHARACTER_UNASSOCIATED, CHARACTER_ASSOCIATED, CHARACTER_ACCOUNT_ABSENT,
  CHARACTER_ACCOUNT_INVALID, CHARACTER_MEMBERSHIP_ABSENT, CHARACTER_LINK_MISMATCH,
  CHARACTER_INSTANCE_INVALID, CHARACTER_CREATION_PENDING
};
// Snapshot only: future mutators must revalidate the same file under their transaction.
CharacterInspection inspect_offline_character(const char *character);
unsigned char calculate_account_link(uint32_t instance_key, uint32_t account_key, const char *character, uint32_t &link);
AccountResult calculate_login_account_character_link(LOGIN_ACCOUNT_SESSION *session, const char *character, uint32_t &link);
unsigned char canonical_login_character(const char *name, char (&canonical)[13]);

// Read a recognized ownership field after the save reader consumes its keyword.
// Use explicit unsigned-char flags across the engine's inherited bool macro.
void read_login_ownership_record(FILE *fp, LoginOwnership &ownership, unsigned char is_name, unsigned char whole_key);
void finish_login_ownership(LoginOwnership &ownership, unsigned char complete_player_record);
void write_login_ownership(FILE *fp, const LoginOwnership &ownership);

// Password proof is single-use, specific to a character and this session.
AccountResult authorize_character_deletion(LOGIN_ACCOUNT_SESSION *session, const char *name, const char *password);
AccountResult inspect_login_deletion(const char *character, FILE *out);
// Local maintenance only; caller holds the exclusive installation lock.
AccountResult finalize_login_deletion_locked(const char *character);
AccountResult inspect_login_rename(const char *character, FILE *out);
void cancel_character_deletion(LOGIN_ACCOUNT_SESSION *session);
AccountResult delete_account_character(LOGIN_ACCOUNT_SESSION *session, const char *name, unsigned char (*cleanup)(char *));

#endif
