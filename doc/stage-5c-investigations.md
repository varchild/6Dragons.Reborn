# Stage 5C investigations and owner decisions

## Proficiency mutation inventory

| Path | Location | Existing permission/cap | Stage 5C policy |
|---|---|---|---|
| Successful use | `src/skills.c::learn_from_success` | acquisition access, learned > 0, random rules, adept; abilities require permanent `CAN_LEARN` | Integrated |
| Failed use | `src/skills.c::learn_from_failure` | acquisition access, learned > 0; abilities excluded; principally trade failure progression | Integrated |
| Trainer practice | `src/act_info.c::do_practice` | `CAN_LEARN`, teacher, sessions, non-Ability/Tongue, approximately 50/primary adept-6 | Unchanged/read-only |
| Language lessons | `src/act_comm.c` language learn branch | valid language, scholar, practices, cap 99 | Unchanged |
| Script tutoring | `src/mud_comm.c::do_mp_practice` | acquisition access, script maximum, combined adept | Unchanged |
| Staff skill editing | `src/skills.c` skill command and builder/staff paths | administrative authority/acquisition controls | Unchanged |
| Skill-modifying affects | `src/handler.c::modify_skill` | affect lifecycle and `get_maxadept()` on removal | Unchanged |
| Automatic acquisition | `src/multi.c::grant_abilities` | source metadata/lifecycle | Separate from advancement |
| Creation/special initialization | `src/genesis.c`, trade setup and special grants | explicit lifecycle rules | Unchanged |
| Save loading | `src/save.c` | persisted named proficiency validation | Unchanged |
| Form exchange | `src/dragon.c`, `src/custom.c` | `learned[]`/`dlearned[]` exchange | Unchanged |
| Companion restoration | `src/companion.c` | independent backup validity and restoration rules | Unchanged |

The repository contains many direct assignments, but most are lifecycle restoration, loading, staff actions or special gameplay rather than ordinary learning. They should not be intercepted indiscriminately.

## Natural weapon preparation

- Bite: catalog `Ability`, command `do_bite`, minimum combat position, learned natural-ability roll, existing target/form checks, delay and damage handler, successful-use advancement.
- Claw: catalog `Ability`, command `do_claw`, minimum combat position, learned roll, target/form/morph checks, existing damage and delay, successful-use advancement.
- Talons: class-supplied ability for Hellspawn, Vampire and Balrog at 1/95; it is not Katar. Preserve its handler, damage and assignments.
- Smell: catalog `Ability`, command `do_smell`; effective proficiency controls active search behavior/range. It is best modeled later as inherent sensory anatomy plus a trainable active action.
- Dragon tail and breath actions are form-specific active mechanics with their own resources and restrictions; anatomy alone must not imply mastery.

A future capability representation must support multiple named tokens rather than the current single-token parser. Proposed syntax remains a space-separated `Capabilities natural-flight natural-claws natural-bite enhanced-smell` line, backed by distinct bits, duplicate-token detection, unknown-token rejection, deterministic writer ordering and a character-level form/morph query. This is a proposal only.

## Movement capability preparation

Existing reusable state includes `AFF_FLYING`, `AFF_FLOATING`, aqua-breath affects, sector checks, swimming skills, breath timers, race/form state and equipment affects. Future capabilities should authorize anatomy or passive properties without duplicating active affects or movement state.

## Owner decision sheet A — racial starts

All ten migrated rows currently start at 3%, cap at 95%, improve by legitimate successful use, and natural abilities do not improve on failure. Increasing the start reduces early failure and accelerates practical mastery. Advancement 0 creates a fixed-like racial source but does not block practice/scripts or another advancing source. Thematically, anatomy supports access, not automatic expertise; retaining 3% is the closest legacy policy.

## Owner decision sheet B — practice

Recommended long-term model: separate `use advancement` from `practice/training`. Dragon Claw/Bite can improve through use while natural abilities remain trainer-ineligible; Lobohian Smell may later have an inherent sense plus trainable active search; ordinary class skills may permit both practice and use. A truly fixed proficiency needs an explicit policy covering every ordinary improvement mechanism, not merely advancement 0.

## Owner decision sheet C — anatomy

Possessing claws, teeth or talons answers whether the body can attempt an action. Proficiency answers how effectively the character uses them. Stage 5D should decide which forms possess each anatomy, whether anatomy alone permits an attempt, starting mastery, use advancement, and whether class training supplies an independent source.

## Owner decision sheet D — remaining flight

Dragon, Celestial, Vampire and Demon currently use learned Wings, including rolls and improvement. Vampire also uses blood/appendage behavior. Pixie is reliable innate takeoff. Future choices are: retain learned flight; add innate takeoff while retaining learned maneuvers; or define a race-specific flight profile. No migration should occur until cost, reliability, forms and improvement are approved per race.

## Owner decision sheet E — Felinus/Lobohian

Still required: source race, level, quest/progression condition, class prerequisite, class retention/replacement, transformation cost, attribute changes and grant changes. `Creation 0` is not a progression route.

## Owner decision sheet F — slots

Slot collisions can cause a saved numeric reference to load as the wrong effect. Before changing slots, the owner must approve canonical ownership, replacement IDs, treatment of ambiguous historical references, world-data migration, compatibility window and rollback. Renumbering definitions alone is unsafe.
