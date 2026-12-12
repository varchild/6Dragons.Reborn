# Stage 8 — Regression workflow

From repository root:

```sh
git status --short
git diff --check
python3 -B src/tests/test_definition_fixtures.py
python3 -B src/tests/validate_definitions.py
python3 -B src/tests/migrate_class_acquisition.py
python3 -B src/tests/validate_socials.py
python3 -B src/tests/import_socials.py src/tests/fixtures/neutral-social.dat
python3 -B src/tests/audit_persistent_references.py
```

Expected: 33 Python parser/model/source-contract tests, zero definition errors and the two existing slot warnings, zero migration proposals, 202 socials without findings, preview only 202 to 203, public audit as in `persistent-reference-inventory/public.json`. The audit requires the sibling 6dragons4.4 reference. No private installation data required.

Owner only, not executed here:

```sh
make -C src modular-regression -j1
./src/o/tests/modular-regression
make -C src -j1
make -C src -B -j1
```

C++ test executable should exit 0 silently or fail an assertion. It links actual assignments.c metadata/owner parsers and mud_prog.c keyword matching, including interp.c one_argument. GNU-compatible function/data sections and linker garbage collection are intended to drop unrelated engine functions, not independently link-verified. ID 159 means in capacity, not registered. Pure production helpers cover acquisition cap merging, mode 2, progression parsing, membership, Common, authorization, morph resolution, social limits and simulated partial sends. Python models and source checks do not execute C++ or simulate a live descriptor. If the linker retains unexpected engine globals, record the unresolved symbols; do not stub security or gameplay checks.

In a disposable matched installation start `./6dragons 4000`. Check existing login and `authorize` listing, pending versus approved/rename states, reconnect and `copyover` with authenticated sessions. Test all three eligible `remort` / `remort yes` routes, `score`, `languages`, `languages learn elven` at a scholar when eligible, `skills`, `spells`, `practice`, later advancement and positive values after `save`, `quit`, relog. Common should be 100; other languages must not be universally taught. Compare Hero Dodge at level 2 and Continual Light at 3. Check `wave`, self and target, `ignore`, the five S2 self-targets, local commands versus channel @social and multiline `sedit` per stage-s1-extended-socials.md. Cancel or commit drafts before copyover. Run the NETWORK1 slow-client scenarios and MORPH1 unique/ambiguous cases. Exercise existing Owl Animal choice 2 and restoration after relog. No live save editing.

Rollback: stop the disposable instance. Deploy a matched executable, classes, races, skill catalog, social and morph definitions and world snapshot from `75248ca364c8be373b02edb3e47d5168f035cd6a`, including system/animal-forms.dat. Preserve earned proficiency and existing 5% grants; no save conversion is required. Do not pair extended templates with an old unsafe formatter. Keep the current work separately; no destructive Git operation is needed.
