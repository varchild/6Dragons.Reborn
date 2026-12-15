# Focused warning and safety increment

No comparable owner compiler log was available. These are source corrections, not a measured warning delta. No flags, wrappers, combat formulas or persistent widths changed.

|Family|Correction|
|---|---|
|Pointer lifetime|ban.c fread_ban copies host before STRFREE and never mutates shared strings; add_ban strips wildcards in local storage.|
|Null paths|ban_host checks descriptor/host; add_ban checks calendar conversions.|
|Narrowing|fread_ban checks level/duration after consuming the record; add_ban checks persisted day/expiry fields.|
|Overflow|do_ban, do_warn, do_allow and add_ban reject unrepresentable decimal input; out-of-range expiry fails before mutation.|
|Index bounds|Reject empty wildcard tails and registry holes; player.c glory_add rejects flag MAX_BITS.|
|Buffer bounds|ban_host bounds before copy, refuses oversize rather than matching a truncated address. Timestamp copy explicitly terminates 24 bytes.|
|Signedness|Glory cost loops use size_t and assert parallel array lengths. Genesis avoids negative ctype input.|
|Redundant declarations|act_wiz.c removes repeated room_index_hash and doubleexp declarations.|
|Unused storage|Remove unused ban user/host allocations, saved-mobile result local and automatic generation count.|
|Control flow|Parenthesize class help alternatives, guard empty prefixes and terminate malformed mobile scans on stream error.|

Remaining review: inherited affect-bit shifts and callback lifetimes, legacy calendar/int limits, unreviewed uninitialized locals, other narrowing and truncated diagnostics. Shadowing, unused parameters and redundant declarations elsewhere need an owner log before ranking. A 32-bit stored expiry is still limited; do not wrap. Test upper/lower boundaries, missing and oversized hosts, mixed-case names, wildcard-only input, sparse selectors and calendar overflow in isolation. Preserve reads, supported rating random draws and damage ordering. Compile GNU C++17 on both target architectures before accepting.
