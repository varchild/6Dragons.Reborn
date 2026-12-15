# Owner-only release gates

No reset or deployment authorized. Retain the account database, instance identity and credentials. Preserve SAVEVERSION 8 (`src/save.c`) and all development data. The data classification and cross-reference rules in clean-launch-data-reset-plan.md apply, including operational data requiring separate approval. Never infer ownership from a name alone.

1. Review implementation, diffs and unresolved risks, including disabled demotion and non-atomic equipment callbacks.
2. Owner builds the matching engine and captures a complete log (stage-8g).
3. Run targeted normal, sanitizer and SHA tests. `./src/o/tests/modular-regression --sha256` must pass before considering any hash modernization. A failure is a stop, not permission to reset passwords.
4. Confirm both audits and all identity groups against the exact deployed public files.
5. Exercise gameplay, restart and recovery on a disposable installation.
6. Close access, drain sessions, resolve pending publications and take protected coordinated backups. Demonstrate isolated restoration.
7. Obtain explicit reset scope and approval, including handling of operational dependencies and provisioning first staff.
8. Owner performs only approved character reset, including approved character-specific possessions, backups, authorization and corpses. Keep historical material isolated from live recovery.
9. Reconcile retained account memberships, ownership links, intents, reservations and approved external references. Check for leaked access or blocked names.
10. Authenticate and create a new character. Verify initial progression, authorization, legitimate ownership, relog and restart.
11. Repeat acceptance on the candidate before opening access; stop for stale links, mismatched IDs, save failures, hash failures or unauthorized access.

Pre-reset rollback checkpoint 0cea250741284eb19a1ef5046282565428492c23 includes Lady Luck 405. Use a matched snapshot including operational data and saves; do not combine a previous engine with newly numbered records. Post-reset recovery must remain in the new ownership epoch.
