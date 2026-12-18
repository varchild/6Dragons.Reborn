# 8H — Integrated evidence and handoff

Base main b7ec1d3e1859ea05290f3a0d61a2c9861c027aff. At resume: 24 tracked modifications (+578/-336), untracked definition_publication/editor_checks/resource_math headers, world audit, engine fixtures and tools. Not a clean baseline. Preexisting .gitignore and src/symref.c timestamp left untouched. This continuation added exit and keeper safeguards, advanced candidate export, duplicate registration provenance, two Python tests, direction assertions and nine reports. See 7F, 10M, persistence10-definition, world1, 10N, knowledge1, launch8 and 10O for source sites, limitations and manual cases.

EXECUTED PYTHON TEST PASS: owner-reported previous 78, resumed 89, final 91 distinct tests in one aggregate invocation (7.481s). No additional discovery counts. Commands from root:

```sh
python3 -B src/tests/test_definition_fixtures.py -v
python3 -B src/tests/validate_definitions.py
python3 -B src/tests/validate_socials.py
python3 -B src/tests/validate_socials.py --xsocials
python3 -B src/tests/migrate_class_acquisition.py
python3 -B src/tests/audit_persistent_references.py
python3 -B src/tests/audit_world_integrity.py --strict --human
python3 -B tools/game_knowledge.py export
```

Definition errors/warnings empty, no proposed acquisition migrations. 569 names: Skill 318, Spell 202, Weapon 17, Tongue 17, Ability 4, Song 10, unknown 1. Classes 33/21 starting; races 21; assignments 2156/10; 148 advanced candidates; Necromancer 32 has 67. Ordinary/extended 202/0, zero validator findings. Seven Animal links, thirteen distinct morph IDs, Owl 1012, Merchant 1014, no 1004. No duplicate positive slots. Energy Drain 25 and Drain 346 distinct. Kindred Strength 39, reserved 95, slots 405–415 in order: Lady Luck, Extradimensional Portal, Fletch, Fortify, Indignation, Restore Life, Sting, Uplift, Mine, Throat Punch, Unholy Melody. No alteration of GrandDream 1212 or interpretation of 95 as a resolved gameplay decision.

C++ TEST SOURCE PREPARED; REQUIRES OWNER COMPILATION and REQUIRES OWNER RUNTIME TEST. Owner only, isolated checkout with reviewed changes, disposable instance and unused port:

```sh
make -C src -j1
make -C src modular-regression -j1
./src/o/tests/modular-regression
./src/o/tests/modular-regression --sha256
./6dragons 4567
```

Repeat on Linux AMD64 and ARM64 with GNU C++17, matching dependencies and local filesystems supporting rename and directory fsync. Check signed char, integer bounds, format diagnostics and ABI macros. Compare SHA vectors without changing production arithmetic. Exercise admin refusal/round trips, forced reversion, independent form proficiency, remort, advanced grants, Common initialization, combat extraction, account ownership, Telnet/copyover and xsocial authorization/privacy. Offline counts cannot verify those runtime paths. No launch/reset approval. Keep matched binary, registry, world and protected account/state checkpoints; stop writers before rollback. Never discard the original dirty tree or mix identity epochs.
