# Final acceptance runbook — owner, isolated instance

## Build and targeted gates (fish, checkout root)

```fish
python3 -B src/tests/build_with_summary.py --force
make -C src modular-regression -j1
and ./src/o/tests/modular-regression
./src/o/tests/modular-regression --sha256
make -C src MODE=sanitize modular-regression -j1
and env ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ./src/o/sanitize/tests/modular-regression
```

Stop after each failed gate. For a comparable, existing owner baseline use the following instead of the first command; choose an unused output name, never overwrite logs:

```fish
python3 -B src/tests/build_with_summary.py --force --log build-final.log --baseline build-before.log
```

```fish
python3 -B src/tests/validate_definitions.py
python3 -B src/tests/test_definition_fixtures.py
python3 -B src/tests/migrate_class_acquisition.py
python3 -B src/tests/validate_socials.py
python3 -B src/tests/validate_socials.py --xsocials
python3 -B src/tests/audit_persistent_references.py
python3 -B src/tests/preview_identities.py doc/stage-launch4-identity-proposal.json
for group in slot39 slot95 morph1004
    python3 -B src/tests/preview_identities.py --group $group doc/stage-launch4-identity-proposal.json
end
git diff --check
```

Audit requires the sibling historical checkout. No preview writes records. Require ready true, no pending rows and no blockers. Unsigned `--proposal` is not approval. Python fixtures combine parsers, models and source contracts; the umbrella suite includes the three imported suites. C++ helpers test numeric boundaries, ownership/rollback eligibility, bank restoration, morph resolution and slot round trips, not full engine callbacks. None substitute for gameplay.

## Disposable gameplay, in order

Use synthetic accounts, approved test staff, disposable items and rooms only. Command names follow system/commands.dat and system/skills.dat; substitute valid names and targets. Capture before/after `score`, `skills`, `spells`, `songs`, `inventory`, `equipment`, save and relog after each durable operation. Never supply credentials in logs.

1. Authenticate, check rejection and account isolation, choose `C` in account_menu.c, create a character and select its roster number. Test `authorize <name> accept`, `pcrename <old> <new>`, `save`, `quit`, restart, old-name denial and relog. Deny another account's access. Test stale reservations and publication failure in isolation.
2. `showclass Necromancer`, `showrace Pixie`, `practice`, `level`, `remort`, then `remort yes` **only on expendable eligible fixtures**. Verify ordinary and advanced destinations, level 2, XP, Common, trade exemptions, primary ProgressionGrant 5, cap/learning independence. Confirm Necromancer 32, starting, 67 grants, Energy Drain 8/95 at 25, no learnable Drain 346. Check `cast 'energy drain' <target>` and `cast 'animate skeleton'` with legitimate prerequisites and minion limits.
3. On eligible fixtures check `cast 'lady luck'`, `cast 'kindred strength'` and the spell names in stage-launch7 using `cast '<name>'` with appropriate targets. Check `mine`, `throat <target>` and `play unholy` (skills.c do_play). For unassigned entries use definition and object round trips, not new grants. `ostat GrandDream`, `wield GrandDream` and controlled combat: no new spell effect; null feedback may appear. Verify area reload retains 30 95.
4. `morphstat list`, `morphstat 1012:owl`, `morphstat 1014:merchant`, `morph merchant`, `unmorph`. Use eligible `animal wolf`, `animal owl`, `animal fish`, `animal bear`, `animal gryphon`, `animal treant` and separate `bat` skill. Test return, forced reversion, save/relog, equipment, `smell`, fish movement/breath debt, independent magic, `fly` (Pixie 25 movement without Wings grant), Vampire flight, natural attacks, temporary 3% and learned banks. Test historical name-aware and ambiguous synthetic morph records separately.
5. `glory costs`, `glory add <item> rename <text>`, `glory add <item> rekey <keywords>`, `glory add <item> glow`, `companion <buddy>`, `companion revert`. Follow stage-persistence10 for injected outcomes. Reload nested corpses including malformed neighboring files and pets. Test shop `list`, `buy <item>`, `sell <item>` for exactly one transfer and debit/credit, refusal and save failure.
6. Staff: follow stage-admin1. `mortalize <name>` must refuse without mutation; no successful demotion expected. Check `afreeze <name>` failure rollback, sparse ban selectors, rating rejection and authorized `oset` edits. `socials`, `sedit <social>` and a disposable ordinary edit: verify formatting, recipients and protections. Validate the separate registry offline only; no activation.
7. With authenticated disposable sessions, owner performs `copyover` and verifies account binding, room, inventory and pending guards after reconnect. Compare transfer counters before/after known input/output, compression and restart using transfer.c accounting and owner instrumentation. `transfer` is a bank command, not a traffic report. Verify large totals without wrapping. Stop on duplication, data loss, ambiguous identity or sanitizer reports. Follow stage-launch9 before any release action.
