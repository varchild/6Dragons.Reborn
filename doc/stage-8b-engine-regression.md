# 8B — Test scope

Run `python3 -B src/tests/test_definition_fixtures.py` from root. Existing 33 tests plus ten new tests cover parser behavior, synthetic policies and source contracts. The warning fixture deliberately contains an error line. The unapproved identity preview deliberately reports not ready. Neither is a compiler result.

Owner only: `make -C src modular-regression -j1` then `./src/o/tests/modular-regression`. The optional target links assignments.c parsers, mud_prog.c keyword handling and interp.c one_argument with GNU section garbage collection. The rest of the engine, including command dispatch and external symbols, is intended to be discarded. A successful game build does not prove this linkage. Test-only assert calls stay enabled by -UNDEBUG. No test binary was built or run here.

Shared C++ tests cover wait saturation, grant caps, registered membership, Common, authorization, morph selectors, numeric AffectL types, unique slots, social bounds and context, reciprocal session identity, stop lines and simulated complete/partial/interrupted/blocked/invalid/fatal sends. They are not an actual registry boot, interpreter, save/reload, compression or network test. Use the disposable-instance checks in stage-11-integrated-deployment-checklist.md for those behaviors. No network or live data dependency is intended for the isolated harness.
