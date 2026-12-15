# Persistent skill slots — applied public mapping

Checkpoint 0cea250741284eb19a1ef5046282565428492c23 already has Kindred Strength 39 and Lady Luck 405 (historically both 39). Reserved stays 95. Former 95 entries in order: 406 Extradimensional Portal, 407 Fletch, 408 Fortify, 409 Indignation, 410 Restore Life, 411 Sting, 412 Uplift, 413 Mine, 414 Throat Punch, 415 Unholy Melody. Only ten Slot lines changed. Runtime indices still come from the engine.

Before editing, 406–415 were free in both catalogs and parsed numeric references. Both audits covered 113 registered areas, 2,740 objects, 20 tracked named references and one tracked numeric reference, without parse failures. The candidate window 405–418 now leaves 416–418. The audit records observations first; the CLI checks original and final policies separately. This is not a scan of private saves or arbitrary dynamically constructed script text.

## GrandDream (area/staff.are, object 1212)

Keep `A` / `30 95`. `db.c:2302` loads APPLY_WEAPONSPELL through `magic.c:408` slot_lookup, scanning from zero. `tables.c:55` sorts from index one. The first definition is reserved, Code spell_null, before and after. `fight.c:2789` checks prototype affects and IS_VALID_SN includes zero. `magic.c:156` emits “That's not a spell!” and returns rNONE: no combat effect, but not silent. Removing the affect would remove observable feedback. `build.c:7599` writes the resolved slot back as 95. `save.c` writes instance affects separately (fwrite_obj) and resolves their slots in fread_obj. The strict player-affect helper is not the area loader.

## Review and rollback

The stage-launch4 JSON is now the reviewed decision record; `--proposal` intentionally generates an unsigned review copy. `old`, `current`, `proposed`, `approved` and runtime preview lists `applied`, `verified_applied` (unique public identities) and `pending` are distinct. A matching destination belongs only to its current owner. Repeat previews are read-only, not a save migration. The Stage 4/6 open questions are historical. Verify the full manifest and each group using stage-8g. No old numeric 95 proves intent to use any moved skill. Review anomalous development data separately. Roll back only as a matched snapshot with compatible saves, not by reverting Lady Luck.
