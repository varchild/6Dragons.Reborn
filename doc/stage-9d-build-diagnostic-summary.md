# 9D — optional diagnostic capture

Owner only, from the repository root:

```fish
python3 -B src/tests/build_with_summary.py --force --log build-before.log
echo $status
python3 -B src/tests/build_with_summary.py --force --baseline build-before.log --log build-current.log
echo $status
python3 -B src/tests/summarize_build_warnings.py --human --baseline build-before.log build-current.log
python3 -B src/tests/summarize_build_warnings.py --baseline build-before.log build-current.log
```

Omit --force for incremental; --mode normal|debug|sanitize, -j 1 (default), --verbose passes V=1 and streams everything. The wrapper invokes make all directly. No Makefile change. Omit --log for a new UTC-stamped build-warnings-MODE-*.log at repository root. Explicit paths must be new. Captures merged bytes and an exit trailer. On write failure it drains the process, reports the capture error and returns nonzero, preserving a failed make status. A compiler error is printed as recognized; buffering inside tools can delay it. Signals map to 128 plus signal number. Raw logs without a trailer cannot certify success. Additional linker/make failure lines are not independent compiler error counts. Compare equivalent forced builds; location movement alone does not indicate new defects. Tests mock the process and file failures; no actual build executed by agent.
