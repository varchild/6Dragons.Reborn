# Stage 11 — Owner verification and deployment

Baseline `08b0f3b57b103a672eb84762423621ef00366b64`. The owner compiled that baseline, not this working tree. No game build, regression binary, network or live-data test was performed by the agent.

## Offline checks from root

```sh
git status --short
git diff --check
python3 -B src/tests/test_definition_fixtures.py
python3 -B src/tests/validate_definitions.py
python3 -B src/tests/migrate_class_acquisition.py
python3 -B src/tests/validate_socials.py
python3 -B src/tests/validate_socials.py --xsocials
python3 -B src/tests/convert_xsocials.py ../sexact-curated.txt
python3 -B src/tests/import_socials.py --xsocials src/tests/fixtures/neutral-social.dat
python3 -B src/tests/audit_persistent_references.py
python3 -B src/tests/preview_identities.py doc/stage-11-inventory/identity-manifest.json
```

Expect zero migration proposals, two inherited slot warnings, 202 ordinary and zero active private socials. The structural audit reports a stale count, not approval. No source text is needed for boot. The preview deliberately exits 1 for unapproved identity decisions. Public audit expects the historical sibling checkout. The converter's optional ignored JSON review file is not a runtime input. See stage-s4-xsocial-architecture.md for the approval gates.

## Owner only: build and compare

Use a Bash shell with pipefail so tee cannot hide compiler failure. Preserve an existing complete baseline log separately as build-warnings-before.log if available. Compare like-for-like compiler versions, features, architecture and full rebuilds, not a partial warning excerpt.

```bash
set -o pipefail
make -C src modular-regression -j1
./src/o/tests/modular-regression
make -C src -j1
make -C src -B -j1 2>&1 | tee build-warnings.log
python3 -B src/tests/summarize_build_warnings.py build-warnings.log
python3 -B src/tests/summarize_build_warnings.py build-warnings-before.log build-warnings.log
```

The summary reports total warnings/errors, warning switches, distinct source locations, files and macro counts including WAIT_STATE. A successful harness is silent with exit 0. Check build status separately. Optional diagnostics: `make -C src MODE=debug -B -j1` or `make -C src MODE=sanitize -B -j1`. Sanitized harness: `make -C src MODE=sanitize modular-regression -j1` then `./src/o/sanitize/tests/modular-regression`. Rebuild independently on AMD64 and ARM64. Do not enable strict warnings as a deployment gate yet.

## Matched installation

Include the new src/xsocials.c and headers in the build; regenerate the symbol table through make. Verify do_xsocials and do_xsedit register. Deploy the matching executable, system/commands.dat, system/skills.dat, registered classes and races with their list files, system/animal-forms.dat (required), system/morph.dat, system/socials.dat, system/xsocials.dat, public area list/files and the installation's existing approved configuration. Missing optional xsocial data gives no entries, not an ordinary fallback. Supply the empty #END file by default. Install neither the converter input/review output nor test binaries as gameplay definitions. Keep runtime credentials and private data outside the source package. Use a cold start after changing descriptor layout, not a mixed-version copyover.

## Disposable runtime only

Start the matched installation from its root with `./6dragons 4000`.

1. **Progression:** compare `score`, `skills`, `spells`, `practice`, `practice dodge` at a trainer. Check Beastmaster Smell at 8, Red Dragon racial/class overlap at 1, temporary versus stored mastery. For separate eligible avatars use `remort` and `remort yes`; verify destination, level 2, retained experience/trades, `languages` Common 100, 5% Skill/Spell when eligible, later-level grants and no overwriting positive mastery. Compare `save`, `quit`, relog.
2. **Pacing:** compare consecutive actions, NPC combat and immortal delays. Use prepared nuisance-stage 4 and 5 cases and an existing longer wait. Compare Tumble absent/learned, `recall`, `cityrecall`, wilderness boundaries, Fish aquatic behavior, Pixie takeoff cost 25 and reliable flight. Do not retune damage to make tests pass.
3. **Ordinary socials:** `wave`, `wave <player>`, `wave <own-name>`, `ignore <player>`, `sedit` draft workflow. Test a long neutral field near a matching ACT_PROG NPC. Confirm local `beckon`/`gratz` commands and channel `@beckon`/`@gratz` lookup. Check independent I3 rejection for oversized expansion.
4. **Private socials:** in the disposable installation only, use the neutral fixture as system/xsocials.dat before boot. As eligible staff try `xsedit list`, `xsedit quietgreeting show`, `xsedit quietgreeting cnoarg /begin`, `/line` with the same prefix, then `/commit`, `xsedit save`, restart and compare. Test `/cancel`, concurrent mutation, delete/recreate, body switch and disconnect. For target tests add `xsedit quietgreeting cfound You wave at $N.`, `xsedit quietgreeting ofound $n waves at $N.` and `xsedit quietgreeting vfound $n waves at you.` Use two eligible adults and a third observer. Verify default denial, both `xsocials on`, reciprocal `xsocials allow <name>`, `xsocials use quietgreeting <name>`, then `xsocials revoke` during wait. Confirm no delivery after revocation, ignore, switch, logout, underage status, NPC, snoop, puppet or alias attempts. The observer and ACT_PROG must receive nothing. Test optional self/no-argument omissions. Do not activate curated messages.
5. **Persistence:** test synthetic numeric, exact name, unique slot, invalid and shared-slot affect records on disposable fixtures only. Confirm old file retention and explicit refusal on unsupported writes. Check `morphstat 1004` refusal, `morphstat 1004:owl`, normal eligible Owl choice, save and relog. See COMPAT2 before deploying: untagged historical raw values cannot be recovered by inference.
6. **Network:** test login, `authorize` listing, name approval and reconnect. Compare ANSI, negotiated MXP/MCCP, long HTTP, `snoop`, puppets, slow readers and saturation; verify exact byte order and absence of duplicate encodings on resume. Confirm `copyover` refusal with active compression, drafts or pending wire bytes and successful authenticated handoff once safe. Participation must be off after recovery.

## Rollback

Stop the disposable instance. Use a separate matched executable, commands, definitions, world and compatible persistence snapshot from the baseline. Preserve earned proficiencies and the required Animal relationships. The previous executable does not need xsocials.dat: isolate the new file, restore baseline commands and restart. Do not mix old formatters with extended templates. Keep new saves separate until backward conversion of AffectL and qualifying modifiers is independently tested. Do not rewrite live saves or use destructive Git operations. Permanent slot and morph mappings, GrandDream's intended effect and legacy metadata/redistribution approval remain separate decisions.
