# Persistent skill-slot decision package

Run `python3 -B src/tests/audit_persistent_references.py` from root. JSON snapshot: `persistent-reference-inventory/public.json`. It reads the two registered area lists, class/race lists and public skill catalogs, not player data. The two results agree: 113 areas, 2,740 object blocks, 20 named references, one numeric reference and zero object parse exceptions per installation. Scope is structured assignment, spell-value and affect fields, not prose, arbitrary program logic, private records or every external data store. Counts below are per installation.

|Slot|Definition|Confirmed references and decision|
|---|---|---|
|39|Kindred Strength|15 named object spell fields plus Dragon Lord assignment; current sorted winner, not proven owner.|
|39|Lady Luck|No scoped references; distinct Spell, not proven alias.|
|95|reserved|Reserved runtime index 0; current first match, not evidence of intended weapon effect.|
|95|extradimensional portal|Mage assignment by name.|
|95|fletch|No scoped reference.|
|95|fortify|No scoped reference.|
|95|indignation|No scoped reference.|
|95|restore life|Hero assignment by name.|
|95|sting|No scoped reference.|
|95|uplift|No scoped reference.|
|95|mine|Skill, no scoped reference.|
|95|throat punch|Thief assignment by name.|
|95|unholy melody|Bard Song assignment by name.|

**Ambiguous:** `area/staff.are`, #OBJECTS 1212 GrandDream, lines 1047–1048: `A` then `30 95`. Location 30 is APPLY_WEAPONSPELL. Both worlds have it. `db.c:2302–2303` runs slot_lookup(95), currently reaching reserved; the object's descriptive text does not establish a particular spell. Do not convert it to any colliding action without owner evidence. No numeric 39 reference was found in these parsed fields. Zero observed references does not mean unused.

## Reader/writer classification

- `tables.c:35–57` leaves index 0 pinned and sorts others by type then strcmp name. `magic.c:407–418` takes first matching positive slot. Current order establishes runtime resolution, not historical ownership. `tables.c` stores the catalog Slot; remap_slot_numbers and fwrite_skill exchange modifiers for APPLY_WEAPONSPELL, WEARSPELL, REMOVESPELL, STRIPSN, RECURRINGSPELL (30,56,57,60,68).
- `db.c:2268–2360` version 1+ uses quoted spell names for pill/potion/scroll 1–3, staff/wand 3 and salve 4/6; version 0 interprets those values as slots. Object A records use slots for the five locations regardless of version. Other numeric values are not slot evidence. `build.c:5487,5734–5757,6186–6202` resolves editor names to runtime indices; fold_area at 7478–7602 encodes spell fields and converts qualifying affect indices back to slots.
- `save.c:1192–1242,3717–3751` saved object spells use named Spell lines, affected modifiers use slots for the same locations. Learned records are name-based. **Separate compatibility risk:** character AffectDataL/AffectL writer at 950–952 emits raw modifiers but reader at 1901–1902 converts qualifying values through slot_lookup. The L reader at 1880 also tests `Affect` instead of `AffectL`. These source mismatches are not evidence of any particular saved record. No save writer, reader or lookup precedence changed.

## Migration order (approval required)

1. Resolve GrandDream's intended effect and whether reserved should own a positive slot at all. Neither catalog independently establishes original ownership. Verify external references and resolve character serialization policy before migrating data.
2. Review 405–418 as currently unused **catalog** candidates only; check downstream namespaces and obtain an explicit per-definition mapping. Do not choose owners from sorting or frequency.
3. Back up matched binaries, definitions, public world and separately authorized persistence. Migrate confirmed numeric references with the approved mapping; retain named references. Isolate ambiguous records rather than guessing. Test cold boot, area round trip, object/character affects, save/relog and authenticated copyover. Enforce unique positive slots only after migration. Roll back executable, definitions and affected data together.
