# Stage 4C.3 compatibility fixtures and next stages

**NOT EXECUTED.** These are owner-executable instructions, not test results. Use only repository definitions and invented data. No credentials or live saves belong in a fixture.

## Definition audit and exports

From the repository root, with Python 3 and no external dependencies:

```sh
python3 src/tests/test_definition_fixtures.py
python3 src/tests/validate_definitions.py
python3 src/tests/validate_definitions.py --output doc/definition-inventory
```

The first command uses temporary synthetic definition files and should pass four tests. To avoid local import bytecode, use `python3 -B`. The second reads only selected authoritative definition files and should report zero errors; inherited anomalies may appear as warnings. The third additionally creates a **new**, previously nonexistent directory. The CSV and JSON outputs are derived reports, not game inputs. Do not overwrite a previous report or use a live-data path as the output directory.

- `catalog.csv`: canonical name, type, catalog handler token, slot (zero for absent/zero), known role annotations and verification scope. It does not assert every handler is distinct or every token has a working compiled implementation.
- `class_assignments.csv`, `race_assignments.csv`: direct registry-file assignments, stable owner ID, name, acquisition level and adept. Join to `catalog.csv` by name; an effect can have several sources.
- `coverage.json`: counts and exact sets of uncovered/newly covered names; `anomalies.json`: hard errors and warnings, including shared positive slots. Inline catalog grants, if introduced, are flagged separately; direct registry-file counts do not silently treat them as class-file grants.

The audit understands `#SKILL` and `End`, tilde-terminated multiline fields, quoted assignment names, registry `$`, and signed ampersand-separated extended words. It does not run the C++ loader, verify nonidentity mechanics, or resolve aliases from every command/object script. Independent source inspection counted 569 catalog definitions, 33 classes (21 starting), and 21 races. Coverage after activation: 424 class, 380 starting-class, 4 racial, 424 combined, 145 neither. `spell_null` is a handler token, not proof of an unused definition.

## Engine integration — exact synthetic case specification

A standalone parser test is **not** an authenticated engine-load harness. On a separate installation, create a test character using the normal account flow, then stop the server and snapshot it. Modify a *disposable copy* of the synthetic save, one field per case, keeping ownership and the rest of the record unchanged. Reboot and attempt selection; restore the snapshot between attempts. Verify the server remains available and the malformed file is not rewritten as a different identity. For legacy compatibility, use synthetic saves produced by supported binaries and do not use a live player file. Test cold login first; do not handcraft an authentication pipe.

| IDs / record | Expected result |
|---|---|
| Primary class `0`, `31`, `32` | Registered player IDs; 32 must resolve to Necromancer when the race is appropriate. NPC class semantics remain separate. |
| `Secondclass -1`, `Thirdclass -1` | Valid absent-class sentinel. |
| Primary class or race `-1`; any class `-2` | Reject; no identity substitution. |
| Player classes `63`, `64`, `127`, `128`, `159` | In range but unregistered here; reject. NPC table also cannot represent 32 or higher. |
| Race `31`, `32`, `63`, `64`, `127`, `128`, `159` | In range but unregistered here; reject. |
| Class/race `160`, a value larger than a short, an overflowing decimal, or trailing garbage | Reject before narrowing; no fallback to a valid ID. |
| Reserved slot named `unused`, omitted primary class/race, malformed race on a legacy forced-class save | Reject instead of making it valid by normalization. |

For definition-audit negative cases, copy only `classes/`, `races/` and `system/skills.dat` to a new fixture root and run `python3 src/tests/validate_definitions.py --root /path/to/fixture`. Change one thing per run: duplicate ID/name, nonexistent list file, unknown quoted grant, missing `End`, high extended word, or a Necromancer extended bit outside its approved mask. Expect no rewrite and an unsuccessful exit. Test bits 31, 32, 63, 64, 127, 128 and 159 separately from whether those IDs are registered. Both format representations are exclusions; the engine combines legacy and extended bits. The current Necromancer policy excludes the ten approved IDs and **does not automatically exclude a future race ID** without an explicit bit or rule.

## Existing skill behavior to characterize before migration

Use small synthetic grants or equivalent existing examples on disposable characters, with no staff skill override. Keep special trade/ability cases separate from ordinary skills. In `src/multi.c`, `meets_skill_learning_requirements()` tests the applicable source levels; `can_use_skill` and the adept/ability helpers also consult learned and effective proficiency.

| Cases | Existing expectation to preserve |
|---|---|
| Primary only; secondary only; tertiary only | Respect that class's level (primary uses `firstlevel` with applicable secondary class, otherwise total level), then its positional cap. |
| Race only; race and class | Race uses character level. Eligible sources compete for best applicable adept; a race grant is not inherently lower priority. |
| Two acquisition levels; two adept values | Earlier eligible source unlocks; later source must meet its own level before contributing its higher cap. |
| Stored proficiency above a temporary effective cap | Verify the natural-ability stored/effective distinction; don't infer that ordinary practice can raise the current cap. |
| Eligible unlearned racial ability; eligible unlearned ordinary skill | `grant_abilities` gives a natural ability `min(3, adept)` if permanently eligible. Ordinary eligibility isn't the same as automatic learned proficiency. |
| Below acquisition level | No training/use via that source; verify alternate sources are genuinely absent. |
| Animal form | Secondary and tertiary acquisition contributions are suppressed. |
| Trade skill | Exercise the existing trade-class exception independently of combat classes. |

## Copyover owner regression

Run only on a disposable installation with actual authenticated test clients and the normal `copyover` command. Record sockets, account-menu/playing state, room, learned scores, nested inventory, worn equipment, a carried PC corpse if obtainable, and pet presence before and after. Test both one playing and one account-menu client together. Verify ID 32 after recovery. Turn MCCP off first for success; separately confirm active-stream refusal and fresh offer after success. Use a synthetic Telnet client capable of splitting CRLF or CR-NUL across the hotboot, then confirm no second submission; test unfinished IAC refusal. V1-to-V2 requires a matched previously built Stage 4C.1/4C.2 sender and updated replacement executable in a disposable installation; V1 defaults suffix state clear, V2 carries it. Do not run a downgrade hotboot from a V2 writer into a V1-only reader. Do not mock an authenticated pipe from account names. Check listener and client survival, competing-start lock refusal, and count/cleanup after a legitimate refusal. Test storage, inherited-descriptor and bad-save fault injection only in a disposable copy. A fully automated exec/descriptor harness was not constructed.

## Racial preparation — design only

The 21 race files and authoritative list are unchanged. Race files supply baseline attributes, resource modifiers, masks, language and selected skill grants; they are not a complete anatomy, equipment or progression model. The previous Stage 4C.2 race table remains the base-property inventory. A permanent race affect, a learned percentage and a timed affect applied by a command must remain independent. Current special cases include race-specific breath timers (`act_move.c`), tutorial/stats/progression branches (`genesis.c`), Dragon and animal transformations, and landing presentation (`act_info.c`). A complete per-race equipment, anatomy, remort and temporary-affect cross-reference remains open.

**Candidate first migration: natural Pixie flight.** `Pixie.race` gives Wings 1/95; `grant_abilities()` seeds an eligible unlearned natural ability at 3%, not by ordinary practice. `fly` and `do_wings()` call `do_fly_natural()`; it requires Wings eligibility, gates physical conditions/DragonLord form, charges resources and uses proficiency for takeoff, then applies timed `AFF_FLYING`. Movement checks the affect, not the race grant. `land` removes active flight and has Pixie-specific text. Player affect records are persisted separately from learned records; test actual expiry and visible state across relog, rather than inferring permanent flight from persistence.

Propose `Capabilities natural-flight` in `races/Pixie.race`, parsed/written in `src/races.c`, with a defined capability bit in the race struct. Query that capability in `src/skills.c::do_fly_natural()` without requiring Wings for the explicitly approved innate branch. Keep `AFF_FLYING` as current state and reuse `can_fly`, landing and movement checks. Owner must settle takeoff reliability, cost, duration, morph exclusions and disposition of existing Pixie Wings proficiency before implementation. Preserve stored proficiency; no forced migration or deletion. Test new and existing Pixies at zero Wings, exhaustion, underwater/form restrictions, landing, timed expiry, relog and non-Pixie parity. Roll back the data flag and branch together, preserving old records. No capability data or code was added here.

**Other candidates:** Claw/Bite/Talons describe anatomy but their combat commands can remain trainable sources; Smell is a sense capability with an explicit action/proficiency today. Tail and breath attacks may need form-specific handlers and restrictions. Talons stays a class skill at 1/95 for Hellspawn, Vampire and Balrog, not the Katar weapon proficiency. For swim, breath, senses and equipment, first distinguish persistent capabilities from timed affects and preserve any existing effective state checks rather than duplicate them.

**Owner decision — Felinus/Lobohian:** Their flags currently allow the ordinary race route despite the intended advanced status. A future explicit nonstarting selector must affect both display and typed selection without invalidating saves. Do not merely set the existing advanced flag: `get_adv_class()` lacks a mapping and could make ordinary selection fail without providing an intended progression route. Decide the source race, requirements and whether class is retained or reassigned. No race definition or eligibility changed here.

## Dependency-ordered roadmap

| Stage | Scope and tests | Compatibility/decision and rollback |
|---|---|---|
| 1. Activate and characterize | Done in source for Necromancer; owner runs creation, playtest, persistence and hotboot. | Balance deferred; rollback new creation with `Starting 0` after saves exist. |
| 2. Finish identity boundary fixtures | Use current audit and synthetic specs, then harden remaining parser and admin consumers (`save.c`, `classes.c`, `races.c`, `build.c`) only with matching valid/invalid fixtures. | Keep stable IDs, sentinels, NPC semantics and saves. Roll back patches independently. |
| 3. Shared registry and skill queries | Characterize existing `multi.c` and `assignments.c` precedence; migrate one trainer/use/score or creation path at a time, without data conversion. | Compare before/after acquisition and adept; retain prior adapters for rollback. |
| 4. Grant records | Extend sparse grants with automatic grant, starting proficiency and advancement flags, separate from learned storage. Read existing records with equivalent defaults. | Owner approves any new grants; test old saves and race/form changes. Keep old readers and definition backups. |
| 5. First capability and racial migration | Implement approved Pixie candidate in race loader, flight entry and data; then migrate one capability family and racial grant group at a time. | No silent proficiency deletion; fixture parity for unchanged races. Remove matching opt-in data/branch to roll back. |
| 6. Advanced race and class progression | Explicit creation eligibility and approved transitions in `genesis.c`, class/race definitions and editors; then migrate class grants. | Decide Felinus/Lobohian routes first. Preserve numeric IDs, morph and remort results. Restore matched definitions on rollback. |
| 7. Restrictions and editors | Add explicit allow/exclude policy and explicit future-ID default alongside legacy masks; stage `setrace`/`setclass` support and canaries. | Necromancer's exact eleven-race policy is a regression fixture. Keep legacy readers and backups. |
| 8. Capacity and disposable additions | Only profile-driven dynamic changes after direct indexing and persistent-ID dependencies are isolated. Add disposable race/class fixtures, then test full gameplay and persistence on AMD64/ARM64. | No renumbering, no production migration without owner approval, restore matched binary/definitions/data snapshot. |
