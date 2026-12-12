# S3 — Offline preparation, not a live importer

Only native #SOCIAL records ending in End, followed by #END, are supported. Name is the identity. CharNoArg/OthersNoArg address actor/room, CharFound/OthersFound/VictFound address actor/bystanders/target and CharAuto/OthersAuto address actor/room on self-target. Do not guess how external fields map. Future adapters must return native bytes at the convert_native boundary after owner review. No external collection was downloaded.

From root, preview a separate file:

```sh
python3 -B src/tests/validate_socials.py src/tests/fixtures/neutral-social.dat
python3 -B src/tests/import_socials.py src/tests/fixtures/neutral-social.dat
```

Substitute the reviewed candidate path later. The validator rejects any existing name; the merger reports identical records as explicit no-ops. Case-insensitive duplicates within the candidate, changed existing records and new command collisions fail. Resolve conflicts manually. Original bytes are retained, additions sorted, fields ordered, newlines normalized. The merged collection is reparsed and compared before any write. Names estimated at 64 bytes; ANSI and MXP estimates are independent worst-case multipliers (10 and 6), not guaranteed combined output. The runtime formatter enforces real sizes.

Only after approval: `python3 -B src/tests/import_socials.py path/to/reviewed.dat --apply`. This publishes only `doc/social-import/socials.dat` via a validated, flushed same-directory temporary file and atomic no-clobber link. Archive any different prior review artifact first. Never treats a preview as approval. Archive original production bytes and matched executable separately, review the complete diff, test a disposable deployment, then obtain separate authorization for live replacement. Roll back using the matched backup, not by deleting individual records. The fixture preview gives 202 → 203, max stored 154, estimated 313, five substitutions, independent ANSI/MXP bounds 3130/1878. Apply was not run.
