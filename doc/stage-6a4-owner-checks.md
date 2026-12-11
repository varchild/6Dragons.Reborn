# Owner verification and rollback

Run from the repository root. Python tests exercise parsers, data and policy models only. The social gate intentionally exits 1 for the seven inherited findings documented in [S1.2](stage-s1-extended-socials.md). Check the list rather than ignoring the exit status.

```sh
git status --short
git diff --check
python3 -B src/tests/test_definition_fixtures.py
python3 -B src/tests/validate_definitions.py
python3 -B src/tests/migrate_class_acquisition.py
python3 -B src/tests/validate_socials.py
```

Owner only, not run by the agent:

```sh
work=$(mktemp -d)
g++ -std=c++17 -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections -x c++ src/tests/modular_regression.cpp src/assignments.c src/mud_prog.c src/interp.c -o "$work/modular-regression" && "$work/modular-regression"
make -C src -j1
make -C src -B -j1
```

The second make command forces a serial rebuild; prefer it after header layout changes. The isolated test uses production metadata parsers, social field/copy helpers and trigger keyword matching, not a full descriptor or game simulation. Commands are prepared, not build-verified. Start only in an isolated disposable installation with a matched executable and data:

```sh
./6dragons 4000
```

- At creation compare eligible menus and typed choices on primary, secondary and tertiary paths. Test Human/Necromancer versus Ogre/Necromancer. Verify Rogue is unavailable for Dragon; Lobohian and Felinus are not ordinary creation choices. Test sparse IDs in fixtures only.
- `skills`, `spells`, `practice`, `practice dodge` at a trainer. Compare a level-2 Warrior and a Mage eligible for `cast 'magic missile' <target>` at 32. Use `wield <item>` with a suitable 1h short blade, `kill <target>` on a disposable training opponent; compare practice and use gains. No free new weapon mastery.
- Human Bard: `languages`, `languages learn elven` near a suitable scholar; compare cost and comprehension, `speak elven` when known. `songs`, `play` and `play druidic` with the correct instrument, Play at 11 and Druidic Hymn at 18. Check costs and advancement, no automatic song grant.
- Check Beastmaster Smell at 8, Dragon racial and Red class Bite/Claw at 1, racial Smell before Red's level 9 assignment. `smell`, `bite <target>`, `claw <target>` in appropriate circumstances. Verify 3 not 6, legitimate gains, known absence and temporary form access; repeat after form return and relog. Check Pixie flight and movement separately.
- On each eligible disposable avatar use `remort` then `remort yes`. Compare `score`, `practice`, `skills`, `spells`, `languages` and retained trade values. Verify Hero, Two-headed and Balrog routes, level 2, no secondary/tertiary, no unconditional language grant. Hero Dodge at 2 and Continual Light at 3 illustrate immediate and later eligibility. Raise proficiency, `save`, `quit`, log in and check it was not replaced with 5.
- `wave`, `wave <player>`, `wave <own-name>`, `ignore <player>`. Check both perspectives and observers, sleeping and no-emote restrictions, NPC responses and enhanced cues. Use the [draft workflow](stage-s1-extended-socials.md) for long neutral messages, cancel, oversize refusal, disconnect, save and reload. Verify an ACT_PROG NPC with a matching keyword at the end receives the trigger. Compare `ansi` and MXP-negotiating/plain clients, MCCP, snoop, puppets, and slow output. Test exact payloads and one-byte overflow using the isolated test and a disposable native-format fixture. Do not publish candidate content.
- Only with authorized staff, authenticated disposable sessions, inheritable listener and no auction/siege: `copyover`. Verify reconnect, social definitions and proficiency banks. Do not expect unsaved drafts to persist.

**Rollback:** Keep an independent matched executable and definition snapshot of `b78c1677d1031d9a611efda97beae9dbbf90c117`. Stop the disposable instance, switch the deployment as a unit to that executable and its class/race registries, skill definitions, original short socials, `system/animal-forms.dat` and corresponding world data. Do not feed extended templates or new grants to the old executable. Preserve player data and legitimately acquired mastery, including 5% grants; do not edit saves. Keep current source changes and curated data separately. No Git reset or branch change required.
