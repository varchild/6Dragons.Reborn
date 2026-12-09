# Stage 5B direct racial ability inventory and owner decisions

All current direct racial assignments are catalog type `Ability`, level 1, adept 95, legacy automatic acquisition (`min(3, applicable adept)`), use-based +1 success advancement, and no explicit grant metadata. Practice/trainer availability remains governed by legacy trainer code; Stage 5B does not change it.

| Race (ID) | Ability | Handler | Learned roll | Key restrictions / other sources | Future classification recommendation |
|---|---|---|---|---|---|
| Dragon (13) | Bite | `do_bite` | Yes | Combat position/target/form checks; several animal/dragon classes also assign it | Anatomy capability plus trainable action; preserve dragon specialization sources |
| Dragon (13) | Claw | `do_claw` | Yes | Combat checks and morph prohibitions; several animal/dragon classes | Anatomy capability plus trainable action |
| Dragon (13) | Smell | `do_smell` | Yes | Search range/effective proficiency and morph restrictions; many animal classes | Inherent sense access with trainable active use |
| Dragon (13) | Wings | `do_wings` | Yes | Shared takeoff gates; dragon classes also assign it; fly-home is separate | Owner decision: innate takeoff plus separately learned maneuvers, but do not migrate yet |
| Celestial (14) | Wings | `do_wings` | Yes | Existing learned cost/roll/duration; Angel class also supplies Wings | Determine whether eventual natural flight shares Pixie profile or needs a behavior profile |
| Vampire (15) | Wings | `do_wings` | Yes | Blood/resource and appendage behavior; Vampire class also assigns Wings | Likely transformation/anatomy-specific capability, not automatically Pixie-equivalent |
| Demon (16) | Wings | `do_wings` | Yes | Existing learned path; Hellspawn/Balrog classes supply Wings | Owner decision on innate versus trained demonic flight |
| Felinus (19) | Claw | `do_claw` | Yes | Creation remains 0; no new progression route | Anatomy capability plus trainable attack; preserve stored proficiency |
| Lobohian (20) | Bite | `do_bite` | Yes | Creation remains 0; no new progression route | Anatomy capability plus trainable attack |
| Lobohian (20) | Smell | `do_smell` | Yes | Creation remains 0; morph restrictions | Inherent sense access with trainable active use |

Pixie is no longer in this assignment table: natural flight is a capability, not a Wings grant. A Pixie can still retain or obtain Wings from an independent legitimate source.

## Talons

Hellspawn, Vampire and Balrog each assign `talons` at level 1/95. Talons is not Katar. Its active proficiency is class-supplied, while the physical-anatomy prerequisite is implicit in form/class logic and should be characterized before a future capability migration.

## Owner decision sheet

For each remaining racial action, decide independently:

1. Is access inherent without proficiency?
2. May the race practice the action?
3. Is it automatically granted, and at what starting percentage?
4. Does legitimate use improve it?
5. Is proficiency fixed?
6. Which physical forms permit it, and which morph prohibitions override it?
7. Which class sources remain ordinary skills?

Recommended order: Dragon anatomy/actions first only after Pixie runtime validation; then Celestial/Demon/Vampire flight profiles; then Felinus/Lobohian only after progression policy approval. No recommendation in this document changes gameplay.
