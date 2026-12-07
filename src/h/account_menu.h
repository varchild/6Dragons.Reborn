#ifndef REBORN_ACCOUNT_MENU_H
#define REBORN_ACCOUNT_MENU_H

// Include after mud.h so these flags use the engine's Boolean type.
bool handle_account_input(DESCRIPTOR_DATA *d, const char *input);
bool account_password_state(int state);
bool account_entry_allowed(CHAR_DATA *ch);
void show_account_menu(DESCRIPTOR_DATA *d);
void clear_account_prompt(DESCRIPTOR_DATA *d);
void discard_unentered_character(DESCRIPTOR_DATA *d);

bool character_deletion_eligible(const char *name);
AccountResult delete_offline_account_member(LOGIN_ACCOUNT_SESSION *session, const char *name);

#endif
