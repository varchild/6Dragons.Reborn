# Owner-managed private social deployment (Linux, fish)

No collection is approved or deployed here. Keep review material, approvals and backups private and out of version control. Do not stage the backup under system/. Use a trusted checkout and a private local directory. Archive previous review artifacts before a new run; candidate and merged output refuse conflicting replacement. Never run legacy code.

## 1. Audit and review

```fish
cd /home/kosh/Development/6Dragons.Reborn
find . ~/Downloads -type f -name sexact-curated.txt -print
read -P 'Exact local source path: ' sourcefile
set review doc/xsocial-review
set approval $review/approval.json
set candidate $review/candidate.dat
set merged doc/social-import/xsocials.dat
python3 -B src/tests/convert_xsocials.py "$sourcefile"
python3 -B src/tests/convert_xsocials.py "$sourcefile" --review
less $review/converted.json
```

Stop on any unexpected failure. The table starts at a decimal count line or after the explicit `/*This is the data-file xsocials.dat ...*/` marker. Preamble is inert; audit reads to EOF regardless of count. Each row contains Name, CharNoArg, OthersNoArg, CharFound, OthersFound, VictFound, CharAuto, OthersAuto, each terminated by tilde then optional horizontal space and LF or CRLF. One line of seven signed 32-bit decimal integers follows: gender, stage, position, self, other, extra, chance. None are runtime instructions. Unexpected trailing data fails. Latin-1 is a reversible byte mapping, not a request to transcode the source. Multiline fields are preserved with native newline normalization. Empty optional fields are omitted. Review required actor text, complete target groups, substitutions, lengths (8192 template, 16384 expanded), reserved names and collisions. Unsupported rows cannot be repaired by approval alone. Correct the original separately and repeat review or explicitly select only valid rows.

The owner must independently establish rights, inspect all unsupported metadata and decide which exact names to include. Create a UTF-8 JSON object with `sha256` equal to the reviewed source digest, `names` a nonempty array of unique exact names, and Boolean `rights_reviewed` and `metadata_reviewed`. Both must be true only after those reviews. No example attestation is supplied. Preserve a record of excluded rows. These local attestations are not signatures.

```fish
sha256sum "$sourcefile"
nano "$approval"
python3 -B src/tests/convert_xsocials.py "$sourcefile" --native-review "$approval"
python3 -B src/tests/validate_socials.py --xsocials "$candidate"
python3 -B src/tests/import_socials.py --xsocials "$candidate"
python3 -B src/tests/import_socials.py --xsocials "$candidate" --apply
diff -u system/xsocials.dat "$merged"
sha256sum system/xsocials.dat "$merged"
python3 -B src/tests/deploy_xsocials.py --source "$sourcefile" --approval "$approval"
```

`--apply` above publishes a review artifact only. Diff exit 1 means differences, not an execution error. Have an independent reviewer check the full diff, source, approved selection, candidate and both registry fingerprints. Do not automatically capture approval values. Dry run rebuilds the native candidate and merge and compares both byte-for-byte. The ordinary registry, command table and current private registry must validate. Nothing goes into socials.dat.

## 2. Explicit offline deployment

Stop the server and all other registry writers first. Use the server file owner. This Linux procedure requires a trusted regular path, same-directory hard links and atomic rename. A new temporary file is private by default; confirm server access before restart. No chmod or ACL copying is performed. No locking against other writers is promised. Keep the exact fingerprints independently.

```fish
read -P 'Reviewed current SHA-256: ' oldhash
read -P 'Reviewed merged SHA-256: ' newhash
set backup system/xsocials.dat.$oldhash.bak
python3 -B src/tests/deploy_xsocials.py --source "$sourcefile" --approval "$approval" --expect "$oldhash" "$newhash" --deploy
and python3 -B src/tests/validate_socials.py --xsocials
and python3 -B src/tests/validate_socials.py
sha256sum "$backup" system/xsocials.dat
```

The tool fsyncs and checks staged bytes, creates a no-clobber hard-link backup of the old inode, rechecks live bytes, replaces atomically, reopens and validates, then syncs the directory. A backup collision stops publication. Archive verified old backups securely before repeating a transition. Do not edit hard-linked backups in place. A failure after replacement is reported separately: keep the server stopped, inspect hashes, and recover before restart. If current bytes cannot validate or the disk is faulty, do not bypass validation: recover from an independently verified offline snapshot.

## 3. Rollback (same stopped-server requirement)

```fish
python3 -B src/tests/deploy_xsocials.py --rollback "$backup" --expect "$newhash" "$oldhash"
and python3 -B src/tests/deploy_xsocials.py --rollback "$backup" --expect "$newhash" "$oldhash" --deploy
and python3 -B src/tests/validate_socials.py --xsocials
and python3 -B src/tests/validate_socials.py
sha256sum system/xsocials.dat
```

Rollback also backs up the displaced registry. If either hash changed, stop and review, never substitute the latest hash blindly.

## 4. Runtime checks

In isolation verify direct authorized `xsedit list`, `xsedit NAME show`, `xsedit NAME cnoarg /begin`, `xsedit NAME cnoarg /line Neutral test.`, `xsedit /cancel`, then a deliberate `/commit` and `xsedit save` on a disposable registry. Check reload. Test `xsocials on`, reciprocal `xsocials allow PLAYER`, `xsocials use NAME PLAYER`, `xsocials revoke` and `xsocials off`. Confirm refusal for missing or underage eligibility, unilateral permission, ignore, NPC, switched/forced/forwarded commands and snooping. Confirm no bystander, channel or I3 delivery. These are owner runtime tests, not demonstrated by offline publication.
