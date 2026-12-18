# 10O — Diagnostics

No comparable owner build log found at root or src/build*.log. DEFERRED: top ten categories, top ten files, macro frequencies and measured deltas. No compiler, build wrapper or linker executed. Do not substitute a startup log.

Source-supported changes: checked conversion before class/race/command and affect edits, typed shop creator vnums, editor range checks, bounded filename generation, removal of stale ordinal/temporary reverse pointer bookkeeping in build.c:do_redit, widened arithmetic in resource_math.h. These address causes, not measured warning counts. No diagnostic switches or persisted widths changed. Keep helpers before mud.h (legacy bool/fclose macros). Check POSIX declarations and format diagnostics on both targets.

Owner only, from root in an isolated build tree, using the same mode, toolchain, architecture and full rebuild scope for comparison:

```sh
python3 -B src/tests/build_with_summary.py --force --log build-current.log
python3 -B src/tests/summarize_build_warnings.py --human build-current.log
python3 -B src/tests/summarize_build_warnings.py --baseline build-before.log build-current.log
```

Last command requires a comparable prior log. Keep separate logs per architecture; review expansion sites before changing macros. Do not infer portability from an AMD64 build alone.
