# Permanent morph registry integrity

Boot (`src/polymorph.c`, `load_morphs`, `fread_morph`) stages a private list. Missing, repeated, malformed, out-of-int, nonpositive or retired Vnum values fail boot. Duplicate numbers report both names and the number before publication. No repair by renumbering. `setup_morph_vnum` chooses the successor of the highest registered number (floor 1000), skips 1004, and treats exhaustion as unavailable. This is not an archive of every previously deleted identity.

Current inventory: 1001 wolf, 1002 fish, 1003 bear, 1005 elderly, 1006 gryphon, 1007 treant, 1008 soldier, 1009 kodiak, 1010 peasant, 1011 lady, 1012 owl, 1013 bat, 1014 merchant. Animal choice/class/number: 1/25/1001, 2/26/1012, 3/27/1002, 4/28/1003, 5/29/1006, 6/30/1007, 7/3/1013. See stage-launch8-completed-morph-identities.md for the exact saved-name exception at 1004. No public area morph invocation at 1004 was found. Never substitute unrelated numeric world values.

`morphset` cannot renumber definitions; self-assignment is a no-op. Creation/copy checks availability before allocation. A copy retains its name; select by unique number or number:name until renamed. Rename and destroy retain required-form, active player/NPC and editing-session checks. No live character migration.

Owner: on an isolated copy try morphstat 1012:owl and 1014:merchant, attempt conflicting and unchanged vnums, create and copy a disposable form, rename its copy, then save and reload. Refuse destruction during editing or active use and for all seven required forms. Test duplicate, missing, zero, negative, oversized and retired numbers only on disposable boot fixtures; expect non-successful boot. Restore matched executable, definitions and development snapshots before resuming if a lookup fails.
