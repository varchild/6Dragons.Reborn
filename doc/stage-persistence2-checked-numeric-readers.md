# Persistence 2 — Checked numeric readers

`src/h/checked_numeric.h` uses C++17 integer `from_chars`, range checks before assignment, bounded decimal tokens and checked additive `|` components. Fixed-column fields commit only after the entire line validates. No global KEY or fread_number replacement. Storage width is checked separately from field policy. Engine Boolean fields are bytes; the paired display flags explicitly require 0 or 1.

`save.c` checks selected character fields including all four levels, trust, temporary identities, attributes, resources, saving throws, colors, paired proficiencies and L affects. Optional class -1 survives. Level 108 is unchanged, 109–200 becomes 80, 201–208 loses 100, higher values fail. The active/inactive 0–100 values are not clamped to current eligibility. Existing Companion parsing is separate.

Object failures propagate to players and pets. Check count, nesting, prototype, currency, wear slot, crafting, seven values, signed timer and size 77 as well as 0–7. Mobile creation requires a prototype. On rejection before room entry, undo the create_mobile list and counts, clear load references and free the instance. Verify teardown under sanitizers. Full character loads require #END. Offline staff lookups check failure; reload prepares a replacement before extraction.

No new fields or version. Strict column counts and unknown mobile fields may reject older hand-edited records. Legacy single-proficiency and other remaining fread_number paths have not all been converted. Standalone world/auction readers do not yet propagate every failure. Do not deploy before disposable round trips, malformed-record cleanup and historical compatibility checks.
