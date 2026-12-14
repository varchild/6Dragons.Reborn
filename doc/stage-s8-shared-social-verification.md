# S8 — shared social verification

The existing two tables retain separate lookup and dispatch. `social_text::complete_messages` is shared by loading and pre-save validation. A missing optional field is omitted, not an empty tilde record. Target actor, observer and victim fields form a complete group. Private no-argument and self observer fields remain optional. Ordinary editing now requires exact identity rather than resolving a destructive prefix. Required fields cannot be cleared. Existing draft checks include registry, body session, revision, name, field and original text. Deletion or replacement invalidates a stale commit; `/cancel` releases the draft. Formatting remains bounded at 8192/16384 bytes.

`xsocial_command` still requires direct player input, uses the existing eligibility and staff gates and permits editor access before the participation check. Gameplay needs both opt-ins and reciprocal authorization. Revoke/off precede eligibility. No channel, I3 or third-party dispatch added. Snoop checks remain. Use only neutral fixtures on an isolated instance; verify both editors, deletion during draft, stale commit, save/reload, duplicate, missing required field, ignore, switch, snoop and immediate revoke.

```fish
python3 -B src/tests/convert_xsocials.py src/tests/fixtures/legacy-neutral.txt
python3 -B src/tests/convert_xsocials.py --review $source_file
python3 -B src/tests/convert_xsocials.py --native-review $approval_json $source_file
python3 -B src/tests/validate_socials.py --xsocials doc/xsocial-review/candidate.dat
python3 -B src/tests/import_socials.py --xsocials doc/xsocial-review/candidate.dat
```

Review creates an exclusive inert report. Native review requires real rights and metadata attestations, source sha256 and exact selected names. Neither operation activates content; the final command is a dry run. No production registry changes.
