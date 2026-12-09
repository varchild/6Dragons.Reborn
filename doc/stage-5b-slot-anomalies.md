# Stage 5B persistent skill-slot anomaly investigation

`slot_lookup()` (`src/magic.c`) linearly scans runtime `skill_table` order and returns the first matching positive slot. Runtime skill sorting can therefore determine which colliding definition wins. Object spell values and several saved affect modifiers convert persistent slots through this function (`src/db.c`, `src/save.c`, `src/tables.c`, `src/build.c`). A collision can reconstruct the wrong runtime skill/effect. Name-based player proficiency records are not slot-loaded and are a separate mechanism.

## Slot 39

| Definition | Type | Handler |
|---|---|---|
| Kindred Strength | Spell | `spell_smaug` |
| Lady Luck | Spell | `spell_smaug` |

The handlers are shared but the catalog messages/affects differ. Area references verified by name include Kindred Strength in multiple object/spell lists. No matching Lady Luck area reference was found by the scoped source/data search. This is not evidence that the collision is harmless: a numeric slot-39 reference can resolve to whichever sorted definition appears first.

## Slot 95

| Definition | Type | Handler |
|---|---|---|
| reserved | unknown | `spell_null` |
| extradimensional portal | Spell | `spell_extradimensional_portal` |
| fletch | Spell | `spell_smaug` |
| fortify | Spell | `spell_smaug` |
| indignation | Spell | `spell_smaug` |
| restore life | Spell | `spell_smaug` |
| sting | Spell | `spell_smaug` |
| uplift | Spell | `spell_smaug` |
| mine | Skill | `do_mine` |
| throat punch | Skill | `do_throat_punch` |
| unholy melody | Song | `do_unholy_melody` |

These definitions have different types and handlers. Verified named data/help references include extradimensional portal, restore life, throat punch and unholy melody. A numeric slot-95 object or affect reference can resolve to the first sorted slot-95 entry, potentially `reserved`, rather than the intended action.

## Remediation boundary

No slot was changed. A correction requires a separate stage that inventories every numeric area/object/affect reference, defines canonical ownership or intentional aliases, assigns approved stable replacement slots, and migrates affected non-player world data and any serialized affects. Arbitrary renumbering would be unsafe.
