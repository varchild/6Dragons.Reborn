# 8F — owner verification

Run the offline definition fixtures and public validators first. The tracked proposal and its three group reviews must remain blocked. Mocked build tests do not compile anything. Use stage-9d for exclusive log capture with matching compiler, mode and forced rebuild baseline.

Owner only, from repository root (fish):

```fish
make -C src modular-regression -j1
and ./src/o/tests/modular-regression
./src/o/tests/modular-regression --sha256
make -C src MODE=sanitize modular-regression -j1
and env ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ./src/o/sanitize/tests/modular-regression
python3 -B src/tests/build_with_summary.py --force --log build-current.log
```

Stop on any failure. Exercise the stage-launch5 disposable-instance matrix plus large damage, missing keeper, malformed race/player numbers, sparse finger labels, nested saves, pending progression rename/reload refusal and manual retry. Verify behavior on AMD64 and ARM64. No reset or identity change is part of testing. Roll back with matched executable, definitions and operational data; do not mix save epochs.
