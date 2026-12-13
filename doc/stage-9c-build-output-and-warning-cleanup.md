# 9C — Build output

The game and modular regression recipes use concise GEN/CXX/LINK/TEST lines by default. `V=1` shows the corresponding commands. Compiler stderr, dependency generation, C++17, warning flags, object modes and link publication are unchanged. `ships.c`, `track.c`, `update.c`, `comm.c` and `mccp.c` use existing shared declarations.

Owner only, fish shell from repository root:

```fish
make -C src -B -j1 2>&1 | tee build-current.log
set build_status $pipestatus
printf '%s\n' $build_status
python3 -B src/tests/summarize_build_warnings.py build-current.log
```

Repeat with `V=1` and a different log for command inspection. Use `--baseline build-before.log build-current.log` on comparable full logs. Per-file categories, frequent messages, macro notes and deltas supplement raw counts. A completion marker is not a substitute for checking the make exit code. No new compiler counts are available.
