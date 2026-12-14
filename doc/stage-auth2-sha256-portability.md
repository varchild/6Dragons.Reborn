# Auth 2 — SHA-256 compatibility boundary

`h/sha256.h` uses signed int state and count. `sha256.c` decodes a high byte with a signed left shift. SHR and ROTR right-shift signed words, which may sign-extend in C++17. The schedule, round sums, state addition and signed bit-count update can overflow. Length truncation and the signed carry comparison do not implement portable modulo-2^32 accounting. Padding aims at byte 56 mod 64 before writing the big-endian count. Current and historical code differ in byte extraction and the snprintf capacity for digest hex, not the signed round algorithm.

Legacy callers occur in act_info, act_wiz, bank and build. Converting compression words to unsigned can change credential comparisons. No hashing, stored records or authentication behavior changed. Explicit owner approval and a compatibility strategy are prerequisites for any digest change.

`./src/o/tests/modular-regression --sha256` separately runs production SHA256_Init/Update/Final against nine synthetic hashlib reference values, once as a whole and once bytewise. Empty, abc, the published 56-byte vector, repeated a at lengths 55, 56, 63, 64, 65, and 61 00 62 ff. Nonzero exit means a mismatch; preserve results by platform and optimization level. Run normal first; UBSan may terminate on inherited arithmetic. Do not use real passwords.
