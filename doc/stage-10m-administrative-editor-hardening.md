# 10M — Administrative editors

IMPLEMENTED; REQUIRES OWNER RUNTIME TEST. Handler bindings in `system/commands.dat` include lines 590, 2376–2403, 2740–2749, 3139–3148, 3600, 3889, 4361, 5068. Locations below are in src/. No new trust grants. Test on disposable areas as authorized and out-of-range builders; save, restart and compare both endpoints and keeper ownership after each accepted change. Rejections should leave definitions unchanged.

|Handler / source|Before → after; owner case|
|---|---|
|build.c do_redit 6344–6385|Unchecked teleport/sector conversions → destination existence or zero, typed delay, sector bounds. Try unknown room and overflowing delay.|
|do_redit 6509–6669|Failed implicit creation could leave null exit; `ex_to_room` only changed vnum. Check lookup, use normal exit mutation. `get_dir` defaulted bad keys to north and 10 to east; exit/bexit use editor_checks::direction. Try bad key, `10`, `nw`. Redirect A→B to A→C then remove B→A and A→C: detach old reciprocal link before new pairing because handler.c:3747 dereferences it at deletion. Reject already paired destination.|
|do_redit 6700–6766|Two-way edit could touch a foreign reverse or re-resolve a different #N after deletion. Check destination can_rmodify, reverse ownership, lengths and redirect before mutation; retain destination number. Remove first of two ordinal exits and check second survives. do_at is still a separate dispatch, not a transaction.|
|do_ocreate 6917 / do_mcreate 6997|Unchecked copy vnums → reject invalid, missing or oversized numeric sources and missing names before allocation. Try absent source vs valid copy. Existing builder limits remain.|
|build.c do_vassign 10507; act_wiz.c vnums_are_free/do_rassign/do_oassign/do_massign 4566–4750|Endpoint-only overlap missed enclosure. Validate endpoints and intersect inclusive intervals, guard existing endpoints and clearing. Test enclosing, adjacent, reversed and zero bounds. Review persisted builder assignment after restart.|
|shops.c do_makeshop 1633, do_makerepair 1869|`atoi` accepted `123junk` as mobile 123. Require full numeric 1..MAX_VNUM before lookup, can_medit and duplicate checks. Try overflow and duplicate on each registry. Existing shopset/repairset ownership checks retained.|
|act_wiz.c do_cedit 7354–7635|Prefix/duplicate mutation, loose numeric inputs and active deletion → exact key, xsocial exclusion, trust/field bounds and execution guard. Try self-delete and duplicate rename; compare commands.dat.|
|skills.c do_sset 1425–1470; polymorph.c do_morphset|Adding reverse offset before checking failed lookup masked -1; invalid resistance/bit could reach mutation. Validate base, tokens and bit indices first. Try unknown !location, resistance and morph flag; inspect saved affects.|

C++ TEST SOURCE PREPARED: modular_regression.cpp range, direction, key, numeric and name checks. Python source checks are not editor simulations. DEFERRED: other legacy get_dir callers, exit flag/key atoi paths, rollback on failed secondary dispatch, exhaustive stale substate analysis. Test builder walk, aliases, ordinal removal and cross-area refusal before deployment.
