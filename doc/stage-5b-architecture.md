# Stage 5B — natural racial flight and explicit grants

## Natural flight

`Capabilities natural-flight` is an innate declaration on a registered race. `race_has_capability()` reads the definition; `character_has_racial_capability()` resolves the current character race and rejects an applicable morph `NoSkills` prohibition for the related action. It does not treat a morph-granted skill, learned percentage, or active affect as a permanent racial capability.

Pixie (race 4) now declares natural flight and no longer directly assigns Wings. `fly` is the canonical command (`system/commands.dat`, minimum position 107). `do_fly()` retains the separate `fly home` authorization and otherwise enters the shared `do_fly_natural()` handler. The handler validates `gsn_wings`, applies DragonLord, mounted/already-flying and other existing `can_fly()` restrictions, requires 25 movement, applies the existing Wings delay, charges the existing resource once, and applies one timed `AFF_FLYING` affect using duration `4 * level + 5 * current Constitution`.

For innate flight, takeoff does not call the Wings proficiency roll and does not call `learn_from_success()`. For learned Wings, the existing eligibility, roll, Vampire blood behavior, failure behavior, duration and improvement remain. When both sources exist, innate flight wins and there is no unnecessary roll. `gsn_wings` remains the affect type for serialization, expiry, landing and dispel compatibility; that internal identity does not grant or imply learned Wings.

Learned percentages remain in `pcdata->learned[]`. The player writer emits every positive learned or transformation percentage by skill name regardless of current assignment eligibility, so removing Pixie's racial source does not discard an existing positive Wings percentage. No player save format changed. `do_land()` and affect expiry remain unchanged. Combat and underwater initiation were not given new policy restrictions; existing command position and physical/environmental behavior remains authoritative.

To give another registered race the same innate capability, add exactly one `Capabilities natural-flight` field and validate it. A new capability token, different resource profile, new form policy, or new action still requires source changes.

## Explicit assignment grants

Definition syntax remains:

```text
Skill 'name' LEVEL ADEPT grant AUTOMATIC START ADVANCEMENT
```

`-1` is unspecified; zero is explicit. Automatic 0 means that source does not automatically grant. Automatic 1 enables an eligible permanent source. Starting 0 is retained as metadata but cannot create an observable acquired-zero state because `learned[] == 0` also means unlearned. Starting 1..100 is capped by that source's race/class-position adept. Starting must not exceed adept and may only be specified with automatic 1. Invalid values and inconsistent rows are rejected.

`grant_abilities()` is the initial consumer. It enumerates eligible primary, secondary, tertiary and racial assignments through `skill_learning_source()`. Explicit automatic sources resolve to the highest valid source-capped starting value. One source's automatic 0 does not suppress another source. Existing positive proficiency is never overwritten. Ineligible sources, absent assignments and temporary morph permission do not contribute. Explicit automatic ordinary skills require an explicit positive start to become learned; unspecified start conservatively resolves to zero. Explicit automatic abilities with unspecified start use 3%. Wholly unspecified natural abilities preserve the legacy `min(3, combined applicable adept)` behavior. No production definition opts into explicit grant metadata in Stage 5B.

The consumer runs only at the existing `grant_abilities()` lifecycle hooks (creation, advancement and existing race/class/form-related callers). Stage 5B did not add per-command polling or a new login-only retroactive policy. Existing login already calls the function silently with administrative grants disabled; this pre-existing hook can grant newly eligible approved metadata and is documented rather than expanded.

Advancement metadata is stored, validated and written, but **is not consumed** in Stage 5B. Use-based learning, failure learning, practice/training, trade progression and staff editing have different semantics. Whether `advancement 0/1` governs use, practice, or both requires owner policy, so no partial global block was introduced.

## Definition integrity

Class/race loaders now reject unknown assignment names. They check publication return values and roll back assignments already published for the rejected owner, preventing a partially published definition. Shared source queries reject reserved/negative skill indices and distinguish an absent assignment from an eligible assignment. Administrative level/adept replacement still preserves metadata; assignment removal removes it.

The capability writer preserves Pixie's declaration during unrelated supported race edits. Omission means no capability. Duplicate or unknown declarations remain invalid. Legacy race files remain readable.

## Developer workflow

1. **Innate capability:** add a supported `Capabilities` token to a registered race; run fixtures and validator; build and runtime-test the real handler.
2. **Ordinary trainable skill:** add `Skill 'name' level adept` without grant metadata.
3. **Automatic grant:** add `grant 1 START ADVANCEMENT`; use a positive explicit START for ordinary skills.
4. **Initial proficiency:** choose 0..adept. Zero is metadata-only with current storage and does not make the skill usable.
5. **Advancement:** record `-1/0/1`, but do not claim enforcement until an approved consumer is implemented.
6. **Player preservation:** never clear `learned[]`; positive name-based save records survive source removal.
7. **Class additions:** use the same assignment records and shared source query; stable class/race/skill identities remain mandatory.

## Portability

The project uses `.c` filenames but compiles them as C++. Every modified translation unit must directly include declarations for newly used standard facilities. The ARM64 failure caused by `strspn`, `strlen` and `strcmp` in `src/races.c` demonstrated why accidental transitive includes are unsafe; `<cstring>` remains present. This rule supplements, and does not replace, ARM64 and AMD64 compilation.

## Remaining roadmap

- **5C:** owner-approved policies for existing racial grants, starts and advancement.
- **5D:** natural weapons and one additional capability family at a time.
- **5E:** approved Felinus/Lobohian progression.
- **6A:** modular class grants using the same metadata.
- **6B:** separately migrate practice, trainers, improvement, spells, combat, displays and staff tools.
- **7A/7B:** explicit restriction defaults, then measured registry extensibility.
- **8:** comprehensive race/class/form/persistence/copyover and ARM64/AMD64 regression.
