# 8C — Targeted regression and save outcomes

`quit_character` now requires PLAYER_SAVE_OK before offline announcements, auth changes, pet removal or extraction. A failed, skipped or uncertain result returns without completing quit. Prior gameplay preparation such as dismounting is not rolled back. `do_saveall` reports per-player results, suppresses a failed group success broadcast and checks ordinary social publication. Unchecked table writers cannot certify a safe reboot. Copyover and manual save already have checked paths.

Offline: `python3 -B src/tests/test_definition_fixtures.py` includes source assertions for the fire guard and quit ordering and synthetic native review and diagnostic checks. Owner only: `make -C src modular-regression -j1; and ./src/o/tests/modular-regression`. The unexecuted C++ additions cover production numeric parsing and transfer helpers.

In an isolated world, simulate write, flush, rename and directory-sync failures. Check equipment, pets, session and retry behavior; distinguish unpublished from durability-uncertain. Check normal and failed offline reload, object nesting and rejected mobile cleanup. Also test the combat, social and transfer scenarios described in adjacent stage notes. The legacy denial/destruction and mortalization paths are not transactionally protected; do not run them against retained data. Many legacy save callers still ignore results.

Rollback requires the matched executable, definitions, command and social registries and compatible disposable persistence snapshot from cea829326340050aaf00742ab2ce903bac1c18f0. Preserve owner changes separately. Do not reset the tree or rewrite live saves.
