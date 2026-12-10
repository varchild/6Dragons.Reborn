# Proposed persistent-slot remediation stage (not implemented)

## Evidence

`slot_lookup()` scans sorted runtime definitions and returns the first matching slot. Numeric slots are consumed when loading object spell fields and selected affect modifiers in `src/db.c`, `src/save.c`, `src/tables.c` and builder serialization. Player learned proficiency is name-based and separate.

Collisions remain:

- 39: Kindred Strength, Lady Luck.
- 95: reserved, extradimensional portal, fletch, fortify, indignation, restore life, sting, uplift, mine, throat punch, unholy melody.

Named area references do not establish which numeric slot was intended. The same number appearing in unrelated value fields is not slot evidence. Current source does not establish safe canonical ownership for either collision.

## Required future work

1. Instrument or statically classify each object/affect field whose parser applies `slot_lookup()`.
2. Inventory only those authoritative numeric references.
3. Compare vanilla catalog ordering and history to establish canonical owners where possible.
4. Assign approved unique positive slots to definitions that genuinely require persistence.
5. Migrate catalog and world data together.
6. Define handling for ambiguous saved objects/affects; player save inspection requires separate authorization.
7. Add duplicate-slot errors or an explicit alias mechanism after migration.
8. Test cold load, saved objects, affects, pets, copyover and rollback using matched binaries/data.

Do not change `slot_lookup()` to prefer an arbitrary definition. Do not renumber before the reference inventory and migration policy are approved.
