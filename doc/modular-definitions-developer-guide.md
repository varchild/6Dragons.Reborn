# Adding an ordinary definition

## Class checklist

1. Allocate an unused stable ID, not a position in the list. Use a distinct `Name` and a `Filename` stem that matches the new `.class` file. Register the filename before `$` in `classes/class.lst`. Do not copy another class's numeric ID.
2. Set `Starting 1` only for a creation choice. Review prime/secondary/deficient attributes, HP/mana/move minima and maxima, experience and craft bases, equipment and titles. Check both sides of named combination restrictions. Keep special remort and color destinations nonstarting.
3. Use existing exact catalog names and the assignment syntax below. Test `classes`, `showclass <name>`, typed creation, acquisition, trainer eligibility and successful/failed advancement independently. Check administrative output against the persistent numeric ID, not the mortal list ordinal.

## Race checklist

1. Add `races/<Name>.race` and register it before `$` in `races/race.lst`. Choose an unused `Race` ID and explicit `Creation 1` or `Creation 0`. Review stats, size, languages, recalls, flags and class allowlists. Do not infer an advanced destination from a race name.
2. Specify existing physical capability tokens using an approved race as a reference, e.g. Pixie's `Capabilities natural-flight functional-wings`. A capability is not a learned grant. Keep explicit racial Skill records separate. Do not grant Wings to Pixie. Test `races`, `showrace <name>`, menu and typed selection, morph restrictions, save/relog and reversion.
3. Exercise an isolated fixture with a gap before the new ID. Staff numeric selectors must reject the gap, not select the following entry. No registry expansion is required.

## Synthetic registration exercise (not production data)

In an isolated definition fixture, start from complete templates and leave a gap before each new ID. For example, after confirming these IDs are free, register `Surveyor.class` with `Name Surveyor~`, `Filename Surveyor~`, `Class 70`, `Starting 1`, `AllowedRaces Human Reedfolk` and `Skill 'energy drain' 8 95 grant 0 -1 -1`. These are individual records, not a complete file or a balance recommendation. Remove copied grants/restrictions that are not part of the design. Register `Reedfolk.race` with `Name Reedfolk~`, `Race 71`, `Creation 1`, `Capabilities enhanced-smell` and an independently reviewed racial grant if needed. Resolve both lists together. Do not edit generated symbols or create C++ constants for ordinary records.

Check that a placeholder before each ID cannot consume a typed prefix and cannot be banned by number; test a named ban, reload and release in the fixture. Verify primary, secondary and tertiary choices, both inclusion and exclusion rules, morph restriction display and definition round-trip. Template-specific hard-coded behavior does not transfer with copied data: custom minions, dragon transformations, Pixie takeoff and special remort destinations require explicit engine review.

## Sparse lookup checks

Test numeric and exact named staff selectors on either side of a gap. Use valid_class_id and valid_race_id before indexing; do not infer identity from list position. Test all three class labels and the race in finger output. See stage-7d-registry-consumer-cleanup.md.

## Assignment and exceptional mechanics

The leading keyword is `Skill` even for Spells, Weapons, Tongues, Abilities and Songs. Select the family in the catalog, not by guessing from the name. For each source choose level and adept, automatic grant, independent practice and advancement. Do not reduce existing learned state when an assignment becomes inaccessible. Dragon colors, form stat exchanges, remort destinations, exceptional multiclass checks, instrument requirements and special equipment still need source review; adding a registry entry does not implement them.

1. Select a stable unused player ID within 0–159; do not recycle persistent identities or use the NPC limit as a player limit. Register exactly once in `classes/class.lst` or `races/race.lst` before `$`. Follow an existing complete registered file, including Name, Class or Race ID, class Filename, stats, Starting or Creation and End. Race name storage permits 15 bytes plus NUL. Prefer explicit starting/creation decisions.
2. Class restrictions: use one of AllowedRaces/ExcludedRaces and one of AllowedClasses/ExcludedClasses as appropriate. Use exact names, double-quote multiword names. An allowlist denies future unlisted identities; exclusions remain open. Do not combine legacy masks with named rules in the same family. Review both combination directions and special progression checks.
3. Resolve the catalog name and type in `system/skills.dat`. Assignment syntax for every family is `Skill 'name' LEVEL ADEPT grant AUTOMATIC START ADVANCEMENT` optionally followed by `practice 0` or `practice 1`. Skill, Spell, Weapon, Tongue and Song normally use `grant 0 -1 -1`. This is not automatic mastery. Equipment rules, language lessons and instrumental handlers still apply. New handlers, persistent slots and command registration are separate reviewed changes.
4. Class Ability mode `grant 2 -1 -1` requests historical combined-cap initialization up to 3. Racial grants use `grant 1 3 1`; mode 1 uses that eligible source's positional cap. -1 inherits/defaults, 0 is explicit. Advancement 0 excludes that source from use gains, 1 permits it within applicable caps. Practice controls trainer eligibility independently. `ProgressionGrant 5` is a separate nonstarting primary-class policy, currently only Hero, Two-headed and Balrog. It does not create a new remort path.
5. Race Capabilities and `system/animal-forms.dat` describe physical access, not stored mastery. PRESENT supplies natural capability, ABSENT prohibits it and UNKNOWN preserves legacy rules. Keep temporary 3% separate from learned banks and magical effects. The seven relationships require registered classes and exact `system/morph.dat` pairs. New forms, advanced destinations and special anatomy handlers may require C++.
6. Run `python3 -B src/tests/test_definition_fixtures.py`, `python3 -B src/tests/validate_definitions.py`, and `python3 -B src/tests/migrate_class_acquisition.py`. Release fixtures deliberately pin the approved inventory. Update expected data only with authorization. Test menus, typed selection, practice, use, cap changes, save/relog, morph restoration and remort on disposable characters. Do not alter baseline assignments to meet a count.
