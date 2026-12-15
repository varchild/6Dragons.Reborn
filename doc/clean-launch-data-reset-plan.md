# Clean launch — read-only specification, not a reset utility

No reset is authorized here. Do not enumerate live character identities or edit credentials. Paths below come from `src/h/files.h`, `src/h/account.h`, `src/save.c`, `src/account.c` and `src/transfer.c`, not from opening runtime records.

|Control boundary|Data and treatment|
|---|---|
|Future character reset, owner only|`player/`, player backups and recovery copies, character-specific progression, equipment, learned/alternate/Companion banks, saved pets, morph state and quest flags. Review `corpses/`, character entries in `system/auth.dat`, scores and references to removed characters. A pending operation must be reconciled, not mistaken for disposable debris.|
|Retain accounts and credentials|`accounts/`, instance identity/key, account names, credentials, settings, privileges, character lists, pending creation/rename/deletion intents and name reservations. Default to retention and protected backup as a unit. No automatic credential reset. Membership links to retired characters require an explicit account-aware reconciliation even if accounts are retained. Never expose account contents in a report.|
|Preserve definitions|`area/area.lst` and registered areas, rooms, mobiles, objects, shops, repairs, resets and scripts; `mudprogs/`, `classes/`, `races/`, `system/skills.dat`, herbs, tongues, commands, morphs, Animal forms, quests, socials and xsocials. These are not historical player data.|
|Separate operational decisions|Global banks and bank credentials, auctions and item escrow, `boards/`, `clans/`, councils, storage, housing, city/hometown membership, staff and builder records (`staff/`, `building/`), world time, transfer counters, operational logs, admin configuration, reserved names and moderation records. Preserve until retention and cross-reference policy is approved. Distinguish world-owned objects from player-owned contents.|

## Dependency order and stop conditions

1. Review implementation and freeze an approved revision. Owner compiles final engine and retains build logs and a matched executable.
2. Run normal, separate compatibility and sanitizer regression; resolve failures.
3. Validate the approved identity manifest and both reference inventories. Require zero pending mappings, including GrandDream's retained 30 95.
4. Deploy coordinated definitions to a disposable instance, never mixing revised IDs with old saved references.
5. Validate creation, gameplay, saves, ownership, recovery and world reload there. Stop on ambiguous identity, publication or accounting errors.
6. Owner freezes writes, drains sessions, resolves pending operations and takes an offline, access-controlled matched backup including account instance material. Verify restoration away from live data.
7. Only after separate explicit authorization may the owner reset character-specific data. Keep public access closed.
8. Reconcile retained account memberships, reservations, pending intents and operational references. Stop if any stale ownership grants access or blocks a legitimate name. Decide how the first staff identity is provisioned before opening registration.
9. Create a fresh authenticated character; verify membership, authorization, initial grants and a full save/restart/relogin cycle.
10. Accept only after isolated failure tests, inventory checks and a final owner review. Open public access last.

**Selected policy:** retain all accounts, credentials and instance identity. Reconcile roster links separately from credentials; do not reuse retired links. Keep the existing Reborn player format. No account reset, historical import or development-data deletion is authorized. See stage-launch9-final-readiness.md for the eleven gates.

## Independent review gates

Record slot39, slot95 and morph1004 decisions separately (stage-launch6-independent-identity-migration.md). A ready subset is not a launch approval. Require complete compatibility review, explicit GrandDream disposition, no pending ownership or progression transactions and the owner checks in stage-8f-engine-and-launch-regression.md before any reset.

## Rollback

Before reset: restore an internally matched executable, definitions, compatible development saves, account associations and operational snapshot from checkpoint `0cea250741284eb19a1ef5046282565428492c23` or the corresponding approved release snapshot. Protect legitimate earned state. Keep unsupported legacy admission disabled. After reset: restore only a coordinated post-reset checkpoint of the same identity epoch. Preserve newly earned state separately if rolling back the engine. Never attach old character records to retained/reissued account names or automatically resurrect removed characters. Any pre-reset restoration requires a separate owner decision and isolated reconciliation.
