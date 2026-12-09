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

Normal startup prepares private account storage before accepting connections.
Create an account with `NEW` at the Account prompt, then use `C` to create a
character with the existing creation sequence. Select owned characters by the
number displayed or by an exact name. An ordinary permitted `quit` saves the
character and returns to the account menu. Use `P` to change the account
password and `Q` to disconnect. After a confirmed password change, other
sessions on that account are disconnected through the normal link-dead path
and must authenticate again. Legacy character passwords cannot log in.

Server startup and `--initialize-accounts` take an exclusive advisory lock on
`.6dragons.lock` in the installation root. A second writer is refused. The lock
is retained across copyover and released when the process exits; do not remove
or replace the lock file while the server is running. The read-only account
inspection commands do not acquire the lock.

To prepare storage without launching the server, run
`./6dragons --initialize-accounts` from the installation root as the server's
filesystem owner. Repeating either startup mode does not replace a valid
instance key. If a missing established or malformed key is reported, restore
the original from a consistent backup; do not generate a replacement to recover
existing characters.

Back up `accounts/` (including `.instance.key` and `.initialized`) together with
its corresponding player files while the server is stopped. Keep that backup
private and retain ownership/permissions when restoring it. Do not put account
data or these backups in Git. No placeholders are needed in a fresh checkout.

## Fresh-install administrator provisioning

This procedure needs no existing administrator, special account, bootstrap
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
not gain any permissions. Administrators can enable Holylight when ordinary
concealment prevents them from finding a target with administrative commands.

## Interrupted creation and deferred operations

Creation writes a private `accounts/.create.<Name>` intent before publishing the
player file. It then publishes account membership and clears the intent before
world entry. A known pre-publication failure cancels the intent. If publication
or durability is uncertain, the intent is left for owner review and that name
cannot be created or selected while it remains. The server never adopts or
removes an existing player file on restart. A name or matching 22-bit link is
not proof of provenance. Review the trusted backups and operation history
before clearing any intent, with the server stopped. If provenance is unclear,
leave it reserved and use another name rather than guessing.

With the server stopped, run `./6dragons --inspect-account-creation CharacterName`
from the installation root as the filesystem owner. This read-only command
reports whether the intent and its account membership exist and whether the
player path is absent or contains a regular file. It checks the intent against
the account and the current instance without printing keys or hashes. It streams the player save without constructing a character, inventory, or pet.
It checks record framing, saved name, and ownership consistency, but does not
validate gameplay field values. Unknown record types or fields are refused
rather than guessed. A consistent save does not prove that this operation
created it. A missing account, invalid record, or I/O
error is not permission to clear the intent. No files are modified by inspection.

Staff can approve names normally or use non-destructive `deny` for a loaded
character. For current deletion, rename and copyover limitations, see the
lifecycle and hotboot sections below.

If `system/auth.dat` is genuinely absent at startup, the server publishes an
empty `#END` authorization list without overwriting an existing file. If an
existing file is unreadable or malformed, startup fails; inspect or restore
that file rather than replacing it with a blank list. This file is separate
from login accounts.

## Optional archive before reusing old test names

Unassociated player saves cannot log in. They can stay in place if you will
use different names. To reuse particular test names, stop the server and
archive the matching primary player files. The following fish example moves
only explicitly named test-character files. Replace the example list with the
names you intend to abandon. Do not use it on account-linked characters.

```fish
umask 077
set -l archive (mktemp -d "$HOME/6dragons-old-players.XXXXXXXX")
if test -n "$archive"; and test -d "$archive"
    for name in Example Another
        if not string match -rq '^[A-Z][a-z]{2,11}$' -- "$name"
            echo "Skipping invalid character name: $name" >&2
            continue
        end
        set -l initial (string lower -- (string sub -s 1 -l 1 -- "$name"))
        for entry in "player/$initial/$name" "player/$initial/$name.bak" "staff/$name" "corpses/$name"
            if test -f "$entry"; or test -L "$entry"
                mkdir -p -- "$archive/"(dirname -- "$entry"); and mv -n -- "$entry" "$archive/$entry"
            end
        end
    end
    printf 'Private archive: %s\n' "$archive"
end
```

Only the primary player file blocks name creation. `staff/` entries affect staff
list generation; corpses and any old backup copies are optional cleanup for the
selected names. The current saver does not create per-character `.bak` files.
Keep `system/auth.dat`: boot requires it and prunes authorization entries whose
players are missing. Keep `system/reserved.lst`, shared bank/clan/city data,
building areas, and logs unless you separately decide to archive specific old
material. Reserved names remain reserved. The player alphabet directories and
Git placeholders are not moved. The generated staff list is rebuilt at boot.
Do not move `accounts/`, its instance key, or shared world definitions as part
of this procedure.

### Character deletion

Quit normally to the account menu, select `D. Delete a character`, and enter
its full name. Enter the current account password, then type `DELETE Name`
exactly as prompted. Enter a blank line at any prompt to cancel. The character
must be completely offline; reconnect and quit normally if it is link-dead.
Deleting the last character leaves the account and its password intact.

Authorized staff can use `destroy Name`. For a supported connected character,
this attempts the ordinary checked-save and quit-to-menu path first. If the
character cannot quit safely, destruction is refused; have them quit normally.
Staff/builder records and personal builder areas currently block destruction
rather than risk losing builder work or overwriting an existing backup.

**Interrupted deletion:** Stop the server and preserve filesystem backups
before reviewing the transaction. Run from the installation root:

```fish
./6dragons --inspect-account-deletion CharacterName
```

This only reports the reservation, membership and primary/quarantine paths.
The reservation is `accounts/.delete.Name`; quarantine is the private
`.deleted/Name` directory entry in the corresponding player-letter directory.
If the primary still exists and there is no quarantine or membership change,
publication may not have started. If the quarantine exists and membership is
present, staging may have finished without publishing membership. If membership
is absent, cleanup or disposal may still be incomplete; if both paths are
absent, only intent removal may remain. An unexpected entry, or any uncertain
sync or cleanup, requires owner review. Matching device/inode is a clue, not
permission to remove or restore a file. Keep the reservation; do not manually
clear it, edit membership, or remove either copy based only on this inspection.
A new `Delete 2 Ready` receipt means membership removal, primary-path removal,
and authorization, clan and city cleanup were confirmed before quarantine
release. Only this terminal stage of an account-associated deletion can be
finalized offline:

```fish
./6dragons --finalize-account-deletion CharacterName
```

The command takes the exclusive installation lock, reloads the account, and
requires the primary path to be absent. If quarantine remains, it checks the
original file fingerprint and ownership before unlinking it. If quarantine is
already absent, it synchronizes the directory and finishes clearing the
reservation. A repeat after completion refuses because no reservation exists.
An unexpected file or failed check stops recovery. If the final reservation
unlink itself cannot be synchronized, the deletion data is already durable,
but whether the reservation will reappear after a crash is uncertain.

Older intents and deletions still awaiting auxiliary cleanup are not supported
by this command. Keep those reservations and provide the diagnostic and server
logs for review alongside a consistent stopped-server backup.

The game is the only supported writer while running. Do not replace player,
account or quarantine files concurrently from outside the server. The transaction
uses checked filesystem identity and no-overwrite staging, not a lock against a
privileged local process. The player tree must support hard links within the
letter directory and directory synchronization.

### Account-associated character rename

Staff may use the existing exact-room command:

```text
pcrename Oldname Newname
```

For an associated character, the target must be a safe, connected, unswitched,
noncombat character. The operation reserves both names, publishes a complete
new save without overwriting, replaces account membership and recalculates the
AccountLink. It updates authorization, clan roster and leadership names, and
city rollcall and office names before removing the old save. A collision with
an existing auxiliary identity refuses the rename. If an auxiliary write
fails, earlier published changes remain and both names stay reserved for owner
review. The affected character is disconnected and removed from play without
an ordinary save or link-dead authorization update.

A staff authorization request remains:

```text
auth Oldname name
```

This records `AUTH_CHANGE_NAME`; it does not rename automatically. The affected
player may then use:

```text
name Newname
```

Only a character currently in `AUTH_CHANGE_NAME` may use `name`. Successful
renames submit the replacement through the existing authorization list. Name
changes are not available as arbitrary self-renaming.

## Secure account-aware hotboot

`copyover` now preserves ordinary authenticated playing sessions and authenticated
account-menu sessions through a private inherited pipe. The pipe descriptor is
the one-use authentication capability; the handoff contains no password or
password hash and has no replayable filesystem pathname. Every restored account
is reloaded from authoritative account storage, and character membership,
ownership, AccountLink, socket type, descriptor uniqueness, account uniqueness,
and lifecycle reservations are revalidated. Playing sessions use the checked
account loader and recheck entry restrictions before entering the world. The
private handoff carries one CR-suffix bit so a split CRLF or CR-NUL does not
become a second submission across the restart.

Hotboot is refused while an auction or siege is active, when a required checked
save is not confirmed, or when any connection is in login, registration,
password entry, deletion confirmation, creation, editing, combat, switch,
possession, puppet, redirection, or unresolved lifecycle state. Pending text,
partial Telnet negotiations and active MCCP streams also block hotboot. Use
`compress` to turn off an active stream, or have that client reconnect without
compression; recovered clients receive a fresh MCCP offer. On `execl()`
failure the inherited handoff is closed and the original process and sessions
remain active. Cold startup never consumes stale handoff data.

## Account lifecycle diagnostics

Run maintenance commands from the installation root with the server stopped:

```fish
cd /home/kosh/Development/6Dragons.Reborn
./6dragons --inspect-account-creation CharacterName
./6dragons --inspect-account-deletion CharacterName
./6dragons --inspect-account-rename Oldname
```

They are read-only and do not establish provenance from a filename or
AccountLink alone. No general modifying recovery command is provided: ambiguous
historical transactions retain their reservations for owner review.

## Registry capacity

Class and race identifiers use stable numeric slots in the practical range
`0..159`, matching the engine's five-word extended bitvector. Existing numeric
identities and save records remain unchanged. Class race/combo restrictions keep
reading legacy 64-bit `Races` and `Nocombo` fields and may additionally use
`RaceRestrictions` and `ComboRestrictions` extended bitvectors. Identifiers
above 63 therefore do not require unsafe fixed-width shifts. Class ID 32 is
within the supported architecture; no Necromancer definition is activated by
this change.

## Installation and generated files

Use an owner-controlled Linux filesystem with normal Unix ownership, hard links,
and directory `fsync` support; ext4 is recommended. Account storage deliberately
refuses symbolic links, foreign ownership, and group/other-writable directories
(including mode `0777`). Run account initialization and all maintenance commands
from the repository root.

The existing Makefile builds `.c` files as C++ and regenerates `src/symref.c`
using `src/mktables`. `src/o/.gitkeep` preserves the object directory while
objects remain ignored. After committing the `.gitignore` change, the owner
should remove the already tracked generated source from the index once:

```fish
git rm --cached src/symref.c
git commit -m "Stop tracking generated symref source"
```

Do not delete the working copy before a build; `make` regenerates it. The same
index-only procedure may be used for currently tracked runtime files after
confirming they are not required distribution data:

```fish
git rm --cached i3/i3.channels i3/i3.password nohup.out corpses/Aniella \
  system/i3/i3.channels system/i3/i3.password system/bugs.dat \
  system/last.lst system/log.dat system/log.txt system/scores.dat \
  system/shutdown.txt system/time.dat
```

Keep `system/auth.dat` distributed. Do not broadly untrack `system/*.dat`.

## Phase 4A registry and hotboot notes

Morph class eligibility and race prohibition now have `EXT_BV` backing through
`ClassRestrictions` and `RaceRestrictions` fields. Existing `Class` and `Race`
records remain readable; their low-64 values are copied into the extended sets.
The legacy fields remain written for compatible low identifiers. Class eligibility
means **allowed**; morph race eligibility means **prohibited**. The practical
class/race and morph-restriction identifier limit remains `0..159`.

Secure copyover now builds its complete bounded handoff in memory before writing.
It queries the actual Linux pipe capacity with `F_GETPIPE_SZ`, refuses a handoff
that does not fit before `exec`, uses nonblocking exact-write handling for
partial writes/EINTR, and never waits for a replacement process to read the pipe.
This is source-level protection; owner runtime testing remains required.

The inactive `classes/Necromancer.class` definition now has stable class ID 32.
It remains absent from `classes/class.lst`, `Starting 0`, and therefore inactive.
No player class selection or balance is enabled by this identity correction.

## Account multi-session flag

Account files accept an optional strict field:

```text
Admin        0
```

`Admin 0` (and a missing field) permits one authenticated account session.
`Admin 1` permits multiple independently password-authenticated sessions for
different characters on that same account. It does **not** grant staff commands,
level, trust, switching privileges, or access to other accounts.

To enable it, stop the MUD cleanly, back up the relevant private account file,
add exactly `Admin        1` inside its `#ACCOUNT` record, and restart. Do not
change Name, Password, AccountKey, or Character records. The server rejects
duplicate or malformed Admin records. New accounts always start at Admin 0.

Changing an account password causes later authoritative session refreshes to
reject other sessions authenticated with the old hash. The session that changes
the password remains authenticated; other playing sessions are not forcibly
extracted, but cannot perform further account-authorized lifecycle operations.

## Necromancer technical records (inactive class)

The inactive Necromancer assignments now resolve through three catalog records:
`drain`, `wizard sight`, and `extract skeleton`. `drain` deliberately uses the
existing `spell_energy_drain` implementation and its existing mechanics; its
catalog values are provisional until class activation review. `wizard sight`
uses the existing self-affect implementation (+1 intelligence; duration
`level * 3 + 25`) with provisional self target, 15 mana, and 12 rounds.

`extract skeleton` is a skill handler. It accepts only a fresh eligible NPC
corpse, first creates the existing skeleton object, transfers corpse contents
to the room exactly once, records the original NPC identity/quality needed by
Animate Skeleton, then consumes the corpse. Player corpses are rejected.
The handler is declared in `mud.h`; the owner-controlled build regenerates
`src/symref.c` from that non-generated declaration. Do not edit generated
`src/symref.c` manually.

A provisional playable Necromancer review patch is **not active**: add
`Necromancer.class` to `classes/class.lst` only after approving Starting,
race restrictions, and statistics. A transparent Mage-derived starting-test
proposal is: `Starting 1`, Mage prime/secondary attributes, Mage HP/Mana/Move
and experience values, adept 90, and Mage's current forbidden-race mask.
This is a test proposal, not a production balance recommendation.
