This is a README/Help file for the files in this reposity.

This is a version of 6dragons v4.4 which has been modified to compile and run on a 64-bit Linux operating system
installed on a Rapsberry Pi. 
These will compile and operate just fine on a Raspberry 3/4.

How to compile on Ubuntu:

After cloning the git reposity navigate into the /src/ directory and take "make clean".
This will compile the files and create the executable.
There will be warnings displayed during the compiling process.

After the compiling has completed, to execute the MUD program, 
type ./6dragons on the command line in the directory above the /src/ directory.
One 
6dragons uses the port 4100.

General tips for running the MUD:
nohup ./6dragons <selected port> &

## Login-account storage and build requirements

Building on Linux requires the development headers and linker library for
libcrypt (`crypt.h`, `crypt_r`, `-lcrypt`; `libcrypt-dev` on Debian/Ubuntu and
Raspberry Pi OS). There is no password-hashing fallback. The backend uses a
random 96-bit salt and 10,000 SHA-512-crypt rounds for new passwords. Its accepted
work-factor range is 5,000–20,000; measure password verification on the Pi Zero
2 W before a production rollout. Password hashing protects stored credentials,
not the connection: ordinary Telnet is plaintext.

**Account-first networking is not active in this revision.** Do not create real
account ownership or archive player data as part of testing this revision. To
prepare only the account storage on a disposable installation, stop the server
and, from the installation root, run `./6dragons --initialize-accounts` as the
server's filesystem owner. This local mode creates private account directories
and one instance key when the installation is uninitialized, then exits without
starting the game. Repeating it does not replace a valid instance key. If it
reports a missing established or malformed key, restore the original from a
consistent backup; do not generate a new one to recover existing characters.

Back up `accounts/` (including `.instance.key` and `.initialized`) together with
its corresponding player files while the server is stopped. Keep that backup
private and retain ownership/permissions when restoring it. Do not put account
data or these backups in Git. No placeholders are needed in a fresh checkout.

## Fresh-install administrator provisioning

This is the supported procedure once account-first login and character creation
are enabled. It needs no existing administrator, special account, bootstrap
command, or default password.

1. Build and launch the MUD. Create an ordinary account through the normal login flow.
2. Create the intended administrator as an ordinary character on that account.
3. Save the character and log out, then shut down the MUD.
4. Take a private backup. In a text editor, open that character's save under
   `player/<initial>/` and change its existing `Level` record to `108`. Leave all
   other records unchanged. An ordinary new character uses level-based trust
   (its `Trust` is absent or zero); an explicit nonzero `Trust` remains an override.
5. Launch the MUD again, authenticate normally, and select that character. The
   engine applies its existing level-108 permissions to that character only.

Do not edit the account file, change either key, or regenerate `AccountLink`.
The link uses only the instance key, account key, and character name, so this
level edit does not affect ownership. Other characters on the same account do
not gain any permissions.

Account-first login is not active in this revision. Do not use legacy character
passwords or copyover to try to enter an account-linked character.
