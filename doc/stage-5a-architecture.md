# Stage 5A — shared skill and race foundations

## Definitions, learned state, and queries

Production loads `system/skills.dat` (and the separate herb catalog), sorts the skill table, and then loads `classes/class.lst` and `races/race.lst`. Runtime skill indices are not persistent IDs. Keep canonical skill names, numeric class/race IDs and persistent object spell slots stable. `AssignmentList` holds sparse owner records, not learned percentages. Player learned state stays in the existing save format.

| Question | Existing interface |
|---|---|
| Definition and grant | `IS_VALID_SN`, `skill_lookup`, `skill_assignment`; its `present` member distinguishes absent assignment from a present grant. |
| Registry identity | `valid_class_id`, `valid_race_id`; do not use `Creation` to validate existing bodies. `valid_proficiency_class` is an older, local permissive table-slot check. |
| Admin permissions | `has_skill_acquisition_access` (recipient), `has_skill_admin_access` (invocation). |
| Which static source supplies eligibility? | New `skill_learning_source` exposes owner, applicable level, raw assignment and grant metadata, by primary/secondary/tertiary/race. False means there is no applicable owner for that position; true does **not** mean an assignment exists or the skill can be used. |
| Eligibility and practice | `meets_skill_learning_requirements` checks source requirements; `CAN_LEARN` adds acquisition permission. Actual practice also applies trainer and command restrictions. |
| Raw learned vs effective ability | `pcdata->learned`, `natural_ability_proficiency`, `get_effective_proficiency`, `meets_ability_use_requirements`; morph prohibition and temporary grants are not learned state. |
| Maximum, improvement and automatic acquisition | `get_maxadept` returns an applicable proficiency cap; `get_maxskill` resolves level information under its own rules. `grant_abilities` grants legacy natural abilities, and success/failure learning and `can_use_skill` handle improvement and rolls. Individual commands still enforce physical and environmental restrictions. |

The learning query now consumes the static source accessor, preserving tertiary/secondary/primary/race order, applicable `firstlevel`, Animal suppression and legacy default-level tests. `trade_supplies_skill` consolidates duplicated trade predicates in learning and maximum adept, with the same admin/NPC check order at their respective call sites. Maximum adept's independently defined class-position caps and best-source behavior are unchanged (including how its primary cap chooses the level when a secondary slot is present). No heap allocation in the query and no player-facing lists changed. Do not treat these queries as one universal permission to cast.

## Definition additions

```text
Skill 'wings' 1 95
Skill 'invented ability' 1 95 grant 1 0 1
Creation 0
Capabilities natural-flight
```

- `grant AUTOMATIC START ADVANCEMENT` is optional on race/class `Skill` rows only. `-1` means unspecified; automatic/advancement also accept `0` and `1`; start accepts `0..100`. Explicit rows require adept `0..100`. Zero start is not missing. The loader validates suffixes and rejects repeated assignments if either carries explicit metadata; legacy repeated assignments keep the old replacement rule. The all-unspecified suffix canonicalizes to a plain legacy row. Metadata is **stored and exported, not applied** by any acquisition or advancement code yet. No production grant opts in. Source replacement via existing level/adept editing preserves metadata; removing the assignment removes metadata with it. The shared class/race writer preserves explicit values. No new live editor syntax was added.
- `Creation 0` excludes ordinary character creation; omission or `Creation 1` retains legacy behavior. Writers omit the default. Felinus and Lobohian alone opt out; both remain registered, with their original flags and skills. `all_races()` and typed race selection call `race_allows_ordinary_creation()`; the original Animal display exception and existing advanced routes are retained. This is not checked during player load, transformation, administrative editing, saved-character selection or copyover. No new advanced mapping exists.
- `Capabilities natural-flight` declares a permanent property of a registered race. Duplicate fields, duplicate tokens and unknown tokens are rejected. `race_has_capability()` validates the race and capability and does not read active affects or learned skill. No production race opts in, and no flight command consumes the capability yet. This is the intentional pilot boundary; a future character-level check must explicitly resolve form and morph overrides rather than grant a transient form permanent capability.

Older executables may ignore unknown race fields and lose them on write, and their old skill-row parser rejects appended grant metadata. Back up definitions and use a matched binary/data set for rollback; do not expect old binaries to enforce `Creation 0`. No on-disk player format or skill slot change is needed. The grant adds three small fields only to sparse entries (plus alignment); no dense arrays or external dependencies. Measure actual ARM64 memory only if needed, rather than treating source estimates as profiling.

## Developer workflow

1. Add a catalog definition with a unique name, an existing handler token and an appropriate noncolliding persistent slot when required. Use the validator and verify that the engine resolves the handler. A genuinely new action still needs code and registration/dispatch review.
2. Add `Skill 'name' level adept` to the appropriate registered race or class; use the explicit `grant` suffix only when an approved future policy consumes it. Source availability does not give learned mastery by itself.
3. To define an existing capability, use its documented token and verify engine writer round-trip. Do not add production natural-flight declarations until the pilot is approved.
4. Register a race by stable ID and list entry. Add `Creation 0` if it should load for existing characters but not be offered to new ones. This supplies no progression route.
5. Register a class by stable ID, list entry, starting flag, restrictions and assignments. Existing forced-class, remort/form, equipment, trainer and invocation paths may still need source review; the system is not fully data-driven.

## Owner decisions

**Pixie flight:** Today Pixies receive Wings via their race, and eligible unlearned natural abilities start at up to 3%. Takeoff requires the Wing ability, consumes 25 movement for Pixies **even when the proficiency roll fails**, and successful flight lasts `4 × level + 5 × Constitution` affect units. Landing clears active flight. The handler requires enough movement, excludes DragonLord and mounted characters and applies position checks. Fighting is not categorically forbidden by `can_fly()`; command position requirements also matter. Morph prohibition is enforced by the ability query. `can_fly()` itself has no explicit underwater check: water traversal and other movement restrictions must be tested separately. Ocean movement has an explicit zero-move flight-loss branch, not a general promise of automatic landing everywhere. Player affects and learned proficiency are separate save state.

For Stage 5B decide: guaranteed takeoff under valid conditions versus keeping a failure roll; 25 movement versus a lower/free cost; timed flight versus until landing/exhaustion; combat and underwater initiation rules; morph precedence; retaining Wings for maneuvers/practice visibility; and whether new Pixies learn any Wings if takeoff is innate. Recommend starting with reliable takeoff under the existing gates, retaining the existing cost and duration for an isolated comparison, and preserving stored Wings regardless of acquisition policy. This is a proposal, not live behavior.

**Racial grants:** A capability needs no percentage (future natural Pixie flight). A race-supplied trainable skill is eligibility to practice, not mastery. Legacy natural Wings illustrate an automatic starting percentage. An explicit starting zero differs from an absent field; improvement through use must be decided separately. Existing `grant_abilities` and progression still govern every live character.

**Felinus/Lobohian:** Decide source race, level/quest/conditions, optional class prerequisite, retain or replace class, attribute/grant changes and transformation cost. `Creation 0` is not a progression rule; no existing character changes identity.

**Restrictions:** A Necromancer allowlist of the eleven named races would reject a future race by default. Its present exclusion mask does not. Owner must choose explicit default semantics per policy before migrating definitions. No mask was changed.

## Natural weapons and rollout

Claw/Bite can describe anatomy plus active attacks with learned proficiency; Smell is a sense plus a currently trainable action, not simply an always-active detection affect. Wings combines anatomy and takeoff today. Talons remains a class skill at 1/95 for Hellspawn/Vampire/Balrog, distinct from the Katar weapon proficiency. Tail and breath attacks may need separate form-specific mechanics and resource limits. After Pixie policy is verified, first characterize anatomy availability, command eligibility, morph grants/prohibitions and combat effects separately, then migrate one eligibility family at a time. Do not equate physical anatomy with automatic mastery or change damage formulas in the capability migration.

| Next stage | Scope and gate |
|---|---|
| 5B | Owner-approved Pixie takeoff branch; verify zero Wings, saved Wings, landing, morph/DragonLord and non-Pixie parity. Roll back the capability opt-in and consumer together. |
| 5C | Explicit racial automatic grants and advancement after owner approval; preserve stored skills and test race changes. Roll back consumers while keeping legacy readers. |
| 5D | Natural weapons, swim, breath, senses and equipment in separately characterized families. Keep old consumer as comparison. |
| 5E | Define advanced progression data and tests after Felinus/Lobohian decisions; preserve IDs and saved characters. |
| 6A/6B | Modular class grants and progression, then further shared eligibility migrations. Test acquire/use/adept and exceptional sources separately. |
| 7A/7B | Explicit default/allow/exclude data alongside legacy masks; profile before dynamic registry changes. Test disposable race/class definitions and restore matched inputs on rollback. |
| 8 | Owner build and full AMD64/ARM64 gameplay, save, account, form and copyover regression before deployment. |

## Owner verification

From the repository root, inspect `git status --short`, `git diff --check` and the scoped diff. For fixtures create a new repo-local directory (`mkdir src/tests/.owner-stage5a-tmp`), then run `TMPDIR="$PWD/src/tests/.owner-stage5a-tmp" python3 -B src/tests/test_definition_fixtures.py` and `python3 -B src/tests/validate_definitions.py`; remove the empty test directory with `rmdir`. Generate additional inventory only into a fresh output directory. These tests check definition syntax/policy and registry consistency, not compiled behavior.

On a stopped-server backup or disposable installation, build `make -C src -B -j1`, cold-start `./6dragons 4000` from the installation root, and check ordinary login, existing-character relog and Shade Necromancer relog. Try both displayed and typed Felinus/Lobohian selection including abbreviations; confirm rejection and test synthetic existing valid characters of both races separately, without editing live saves. Check established Dragon/Celestial/Vampire/Demon/Mindflayer routes and legacy Animal handling. Check Pixie flight and racial abilities, class practice, firstlevel and positional adept caps, save/relog, and authenticated copyover per the Stage 4C.3 compatibility guide. Shut down with `shutdown mud now`. The stage author did not run any of these engine cases.

For a disposable C++ definition round trip, add a valid named capability to a test race and grants with omitted, zero and positive start; reload normally, save through `setrace`/`setclass` or the corresponding writer, then inspect definitions and restart. Change unrelated properties and level/adept independently; verify metadata preservation, replacement, removal on assignment removal, and no actual auto-grants. Try invalid/duplicate capability and `Creation` rows, invalid owner IDs and conflicting metadata only in isolated copies. Compare capability without learned or active flight against learned/active flight without capability; no condition currently changes flight eligibility. Use existing malformed-player fixture specifications rather than live characters.
