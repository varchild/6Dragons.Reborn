# Permanent skill slots — implemented, runtime verification pending

`system/skills.dat` (`SKILL_FILE`) already contained the approved assignments at f0f411a. Lady Luck moved in 0cea250 and the ten alternatives to 95 in f0f411a. No new renumbering or world edits were needed. `stage-launch4-identity-proposal.json` records the exact named fields and approved mappings. This status supersedes the historical skill review gates in Launch 4 and 6.

|Original|Permanent|Definition|Registered public references|
|---:|---:|---|---|
|39|39|Kindred Strength|Dragon Lord and 15 named object fields|
|39|405|Lady Luck|None found|
|95|95|Reserved|GrandDream 1212, A 30 95|
|95|406|Extradimensional Portal|Mage|
|95|407|Fletch|None found|
|95|408|Fortify|None found|
|95|409|Indignation|None found|
|95|410|Restore Life|Hero|
|95|411|Sting|None found|
|95|412|Uplift|None found|
|95|413|Mine|None found|
|95|414|Throat Punch|Thief|
|95|415|Unholy Melody|Bard|

## Persistence and resolution

`python3 -B src/tests/audit_persistent_references.py` compares registered public definitions with the historical tree. Each has 113 areas, 2,740 objects, 20 affected name references (five class, no race, 15 object), one affected numeric field and no unresolved object parses. Reborn has no shared positive slots. 416–418 remain unused. No literal numeric slot_lookup calls were found. The audit does not certify arbitrary scripts, unregistered areas, private records or external stores.

- `tables.c` reads/writes Slot, sorts by type and name after pinned index zero, and translates skill affect modifiers in `remap_slot_numbers`/`fwrite_skill`. Runtime skill numbers are not persistent slots. Qualifying applies are WEAPONSPELL, WEARSPELL, REMOVESPELL, STRIPSN and RECURRINGSPELL (30, 56, 57, 60, 68).
- `db.c:load_objects` reads these A modifiers as slots. Version-zero pill/potion/scroll values 1–3, staff/wand 3 and salve 4/6 also use slots; newer formats use spell names. `build.c:fold_area` converts runtime references for storage. Class, race and named object fields need no rewrite.
- `area/staff.are:1047–1048` remains `A` / `30 95`. `magic.c:slot_lookup(95)` still selects index zero, Reserved (`spell_null`). `IS_VALID_SN` includes zero, so the weapon callback in `fight.c` is unchanged. Folding maps index zero back to 95. The builder's original intent is unknown; no new combat spell is inferred.
- `save.c` uses named object spells and slot-based spell modifiers. Current character AffectL/AffectDataL conversion uses `affect_identity::unique_slot`/`unique_index`, which deliberately exclude index zero. This is distinct from public object lookup. Learned records remain name-based.

## Enforcement and verification

`tables.c:definition_number` and `skills.c:do_sset` restrict catalog slots to 0–32767. Zero may repeat; negative lookup sentinels are not assignable identities. `db.c:boot_db` checks each loaded entry against its predecessors before sorting or remapping, then checks Reserved at index zero/95. `do_sset` checks a temporary value against all other skills, including Reserved, before writing and prevents moving Reserved. Herbs are separate. Conflicts identify the slot and both names; no automatic repair.

Run `python3 -B src/tests/test_definition_fixtures.py` for boundary, duplicate, name, object, GrandDream and repeatability checks. Run `python3 -B src/tests/preview_identities.py doc/stage-launch4-identity-proposal.json` to compare the approved inventory. `modular_regression.cpp` exercises conflict detection and index conversions with synthetic entries. Offline checks do not verify a running engine.

Owner: back up the matched installation, compile the game and run the modular regression target on disposable data. Cold boot valid definitions; separately introduce a duplicate 39/95 and an invalid slot and require boot refusal. Test sset self-assignment, duplicate refusal without mutation, zero and range failures. Check skill save/reload, named objects, GrandDream combat and area fold/reload, fresh character affects and relog. Do not deploy until these pass.

Clean launch excludes legacy characters; no migration or wipe here. For rollback restore the matched executable, catalog, public world and same-epoch state together. To undo only these guards use the pre-guard f0f411a sources with their already-correct catalog. Never mix a duplicate-era registry with the guarded executable.
