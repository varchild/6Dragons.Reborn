# 6A.4 — Complete class acquisition

Baseline `b78c1677d1031d9a611efda97beae9dbbf90c117`. Compare `stage-6c-inventory/class_assignments.csv` to `stage-6a4-inventory/class_assignments.csv` by ID, owner, catalog name, level and adept. All 2,156 tuples retain order and values. The 1,395 existing policies are unchanged. The new inventory includes every row and the catalog/type join in `class_acquisition_categories.csv`.

|Type|Rows|Explicit before|Explicit after|Policy|
|---|---:|---:|---:|---|
|Skill|1108|1108|1108|`grant 0 -1 -1`|
|Spell|287|287|287|`grant 0 -1 -1`|
|Weapon|186|0|186|`grant 0 -1 -1`|
|Tongue|513|0|513|`grant 0 -1 -1`|
|Ability|52|0|52|`grant 2 -1 -1`|
|Song|10|0|10|`grant 0 -1 -1`|

Zero implicit rows. All ten racial assignments remain level 1, adept 95, `grant 1 3 1`. Catalog: 569 definitions (318 Skill, 202 Spell, 17 Weapon, 17 Tongue, 4 Ability, 10 Song, one unknown). Coverage 424; no assignments invented for the other 145. Slots 39 and 95 remain shared. No changes to lookup precedence or morph identities.

## Adding an assignment

Use a registered owner file, before End: `Skill 'name' LEVEL ADEPT grant AUTOMATIC START ADVANCEMENT` optionally followed by `practice 0` or `practice 1`. Use the exact catalog name once, regardless of type. Check the handler actually exists before adding a new definition. Numeric metadata is not learned state. `-1` inherits the respective behavior; automatic 0 adds no initializer. Automatic 1 requests a source-capped start (explicit 0–adept, or default 3 for Ability and 0 otherwise). Advancement 0 excludes that source from use advancement, 1 permits it, -1 leaves the existing fallback when no eligible policy overrides it. Practice 0 excludes that source at the trainer; 1 permits it subject to existing access/caps, not a free lesson. No production practice overrides. See `multi.c` learning-source, advancement and practice resolvers. Production validation deliberately pins this release: review and update golden inventories and fixtures separately for an authorized addition.

- Skill and Spell: use the ordinary nonautomatic suffix. Neither gains universal automatic learning. New actions require handler and catalog integration, not just an assignment.
- Weapon: same suffix. `fight.c::weapon_prof_bonus_check` selects the proficiency by equipment, including Katar. `prof_gsn` is used by success/failure learning. No change to damage, wield permission, natural weapons or Talons (Skill).
- Tongue: same suffix. `genesis.c` initializes Common and racial languages separately. `act_comm.c::do_languages` checks language, access, fluency and scholar; cost `2 - CHA/17`, gain `5 + INT/6 + WIS/7`, maximum 99 for lessons. `knows_language` remains unchanged. An assignment is not fluency. Remort retains the inherited `skill_lookup("common") == 0` condition in `player.c`; it is not evidence of a guaranteed 100% reset. Review separately, do not change it for migration.
- Ability: use `grant 2 -1 -1` only for the historical class policy. `assignments.c` validates class and type. `multi.c::grant_abilities` treats eligible 2 and legacy -1 identically: combine a single `min(3, get_maxadept(ch, sn, TRUE))` with the maximum independent explicit source request. Example: positional cap 1, combined cap 5 gives 3, not 1; combined cap 1 with racial request 2 gives 2. Positive 80 stays 80 even if effective cap drops. The access/admin guards precede initialization. No change to anatomy, morph prohibitions, temporary 3%, form banks, Pixie flight or skill progression. Do not assign Pixie Wings.
- Song: use the nonautomatic suffix. `skills.c::check_skill` and `do_play` retain song dispatch, instrument and resource requirements. New instrumental titles may also require updating the explicit play handler.

`python3 -B src/tests/migrate_class_acquisition.py` previews; `--apply` is the authorized one-time conversion switch, not needed after migration. It checks registry, catalog types and tuples before writing any files. A second preview reports `Proposed: 0 {}`. See [owner validation](stage-6a4-owner-checks.md).
