# 10F — Numeric boundaries

`tables.c` rejects invalid converted skill/command fields before registration. The portable nonnegative range shared by signed and unsigned plain char is 0–127. Existing position remapping and herb handling remain. `skills.c` sset checks numeric input before storing selected fields; shop and repair setters distinguish names from numeric values, reject invalid item IDs and retain the existing hours/profit checks. Trade IDs are not resolved as ordinary classes.

`sha256.c` extracts big-endian output bytes through unsigned masks. The legacy signed compression rounds, count arithmetic, stored hashes and authentication policy were not replaced. This is not a claim of full SHA standard conformance. Compare historical and current results using synthetic inputs only, including lengths 0, 55, 56, 63, 64 and 65. Do not use live credentials.

Remaining: wider gameplay arithmetic and administrative call sites need an owner warning log. The inherited keeper changes in shopset/repairset look up the original vnum rather than the requested keeper; no transfer-of-ownership behavior was changed.
