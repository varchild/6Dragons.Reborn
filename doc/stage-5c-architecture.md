# Stage 5C — explicit racial grants and use-based advancement

## Assignment format

```text
Skill 'name' LEVEL ADEPT grant AUTOMATIC START ADVANCEMENT
```

- `LEVEL`: source acquisition level.
- `ADEPT`: source maximum.
- `AUTOMATIC`: `-1` legacy acquisition, `0` no automatic grant from this source, `1` automatic grant.
- `START`: `-1` applicable default, `0` explicit zero, or `1..100` requested initial proficiency. A nonnegative start requires automatic `1` and cannot exceed adept.
- `ADVANCEMENT`: `-1` legacy use-based behavior, `0` this source cannot authorize use-based improvement, `1` this source can authorize ordinary use-based improvement.

Metadata belongs to one class/race source. It is not a global skill policy. A zero value is explicit, while `-1` preserves legacy behavior.

## Proficiency concepts

Definitions, acquisition permission, source eligibility, automatic acquisition, starting proficiency, stored proficiency, effective proficiency, usable cap, improvement cap, use-based learning, practice, and staff editing are separate decisions. Stored `learned[]` is never reduced by the Stage 5C policy. Effective natural-ability use remains capped by the existing eligibility and `get_maxadept()` logic.

`skill_advancement_policy()` enumerates eligible primary, secondary, tertiary and racial assignments without allocation. If no applicable source has explicit advancement metadata, it returns the exact legacy combined `get_maxadept()` result. Once an applicable explicit policy exists, sources with advancement `0` are excluded from the improvement cap; sources with `-1` or `1` permit their source-specific capped maximum. The best permitted cap wins. An ineligible or absent source contributes nothing. Trade progression and immortal behavior retain their existing exceptional combined caps.

Example: a nonadvancing racial source at 95 and an advancing class source at 50 produces an improvement cap of 50. Stored proficiency above 50 is retained but cannot increase through the shared use-learning paths.

## Implemented consumers

`learn_from_success()` and `learn_from_failure()` now call the shared advancement policy before their existing random learning logic. Existing increments, probabilities, messages, XP awards, NPC exclusions, acquisition protection and ability permanent-source check remain. Natural abilities still improve by exactly one on successful legitimate use. Failure learning remains absent for natural abilities. Temporary morph permission is not a class/race source and cannot authorize permanent advancement.

The following are intentionally not governed by advancement metadata in Stage 5C:

- `do_practice()` trainer sessions.
- Language scholar lessons.
- `mppractice` scripted tutoring.
- Staff proficiency editing.
- Affect-based `modify_skill()` changes.
- Character creation/lifecycle initialization.
- Save loading.
- Transformation `learned[]`/`dlearned[]` exchanges.
- Companion restoration.
- Explicit special awards and trade initialization.

Therefore `grant 1 50 0` means automatic start at 50 with no ordinary success/failure improvement through that source. It is not globally fixed if another eligible source permits advancement or an unintegrated practice/script/admin path changes the value.

## Explicit racial migration

The ten post-Pixie direct racial assignments now use `grant 1 3 1`: Dragon Bite, Claw, Smell and Wings; Celestial Wings; Vampire Wings; Demon Wings; Felinus Claw; Lobohian Bite and Smell. Level 1 and adept 95 are unchanged.

This is acquisition-equivalent because every migrated race source itself supplies an eligible 95 cap, so legacy `min(3, combined cap)` and explicit source start both produce 3. It is advancement-equivalent because the explicit racial source permits improvement to 95, the same cap that previously dominated overlapping lower positional class caps. Existing positive proficiency is skipped by `grant_abilities()` and remains name-persisted in player saves.

Pixie remains capability-driven and has no racial Wings assignment. No other race gained a capability.

## Lifecycle and compatibility

Existing `grant_abilities()` callers cover creation, existing advancement and existing race/class/form-related paths. The pre-existing silent login call remains; Stage 5C adds no lifecycle hook. Positive learned proficiency is never overwritten. Losing a source does not clear stored proficiency. Returning to an eligible source restores ordinary effective access subject to existing rules.

Legacy rows remain readable and retain legacy advancement behavior. Extended rows round-trip through the class/race writers. No player save format changed. Older executables may reject grant suffixes or ignore capability policy; use matched binaries and definitions for rollback.

## Developer workflow

- Ordinary trainable racial skill: `Skill 'name' level adept`.
- Legacy natural ability: omit grant metadata.
- Automatic 3% and ordinary use improvement: `grant 1 3 1`.
- Automatic fixed-like source: `grant 1 START 0`, noting practice and independent sources remain separate.
- No automatic grant from this source: `grant 0 -1 ADVANCEMENT`.
- Innate non-proficiency property: use an approved `Capabilities` declaration instead of a skill grant.

## Practice policy decisions

Practice currently excludes `Ability` and `Tongue`, requires `CAN_LEARN`, a suitable trainer/teacher, practice sessions, and caps ordinary training around 50 or primary-class adept minus six. It does not consult advancement metadata. Long term, practice permission should be separately configurable from use advancement: anatomy may authorize an action while use improves it, a class may allow training but not automatic mastery, and a fixed racial grant may still be trainable through an independent class.

## Portability and dependencies

Files use `.c` names but compile as C++. Standard functions require their direct standard headers, and member access requires complete project type definitions. Two prior failures illustrate both rules:

1. `src/races.c` needed `<cstring>` for `strspn`, `strlen` and `strcmp`.
2. `src/races.c` needed `h/polymorph.h` to access `char_morph` and `morph_data` members rather than only their forward declarations.

Both includes remain. Stage 5C's advancement code uses existing project types and macros declared through `h/mud.h`; it introduces no standard-library API. Owner ARM64 compilation remains required.

## Roadmap

1. Stage 5D: anatomical capability representation and one owner-approved natural weapon family.
2. Stage 5E: enhanced senses, swimming/breathing, movement and approved flight profiles.
3. Stage 5F: approved Felinus/Lobohian and other advanced-race progression.
4. Stage 6A: explicit class grants and class proficiency policy.
5. Stage 6B: practice/trainer policy and remaining ordinary proficiency mutation paths.
6. Stage 7A/7B: explicit restriction defaults, then measured registry extensibility.
7. Independent slot-remediation stage.
8. Stage 8: ARM64/AMD64, character, persistence, account and copyover regression.
