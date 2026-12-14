# 7C — three bounded registry corrections

1. `build.c::get_pc_race` previously dereferenced every slot through MAX_RACE. It now uses valid_race_id, so empty and reserved slots cannot match or crash lookup. The legacy named morph restriction reader uses that lookup as well.
2. `polymorph.c::do_morphset` skips unregistered classes and checks registered class/race identities before either extended or legacy bit changes. Checked numeric parsing prevents a wrapped short from selecting a different identity. Existing 64-bit mirror updates remain limited to IDs below 64.
3. `races.c::do_races` now reports actual IDs for staff, not compacted ordinals after a hole. Mortal presentation remains one-based. Class staff display already accounts for holes.

Registry loading uses high-water marks, not entry counts. Class/race list serialization, creation and named restrictions, shared assignment policy, practice and advancement remain independent. No ID or capacity change. Test a disposable gap followed by a registered ID through listing, lookup and morph editing. Other specialized consumers (including separate ban-list searches) still require review; these three changes do not certify every sparse consumer. See modular-definitions-developer-guide.md for ordinary versus exceptional work.
