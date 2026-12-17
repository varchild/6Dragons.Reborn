# Integrated offline and owner verification

From the repository root (fish):

```fish
python3 -B src/tests/validate_definitions.py
python3 -B src/tests/test_definition_fixtures.py
python3 -B src/tests/audit_persistent_references.py
python3 -B src/tests/migrate_class_acquisition.py
python3 -B src/tests/validate_socials.py
python3 -B src/tests/validate_socials.py --xsocials
git diff --check
```

Use the aggregate fixture entry point once: it imports the other suites. Generic unittest discovery repeats imported cases. Baseline 69 plus nine new tests = 78. The reference audit expects the sibling vanilla repository. No migration --apply. Neutral deployment only uses temporary directories. See stage-s9-xsocial-import-and-deployment.md.

Expected: 569 catalog, 33 classes (21 starting), 21 races, 2156 class and ten direct racial assignments, 148 advanced candidates, 67 Necromancer assignments, seven Animal relationships, thirteen unique morph numbers, no duplicate positive slots, 202 ordinary socials. The private registry is empty before owner deployment. GrandDream stays A 30 95. No gameplay or historical save migration is tested by these counts.

Owner-only, not run during implementation:

```fish
python3 -B src/tests/build_with_summary.py --force
make -C src modular-regression -j1
and ./src/o/tests/modular-regression
./src/o/tests/modular-regression --sha256
```

The modular harness exercises identity conflicts, self, retirement, exhaustion and copy selectors. The combat translation unit exercises production append and numeric parsing with small independent arrays, bad entries and full counters. These are not full boot, editor or gameplay tests. Follow the stage-launch7, stage-7e and stage-s9 isolated runtime checklists. Verify both GNU C++17 AMD64 and ARM64 builds before declaring portability.
