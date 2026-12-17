# Focused warning review

No owner build log was available for this checkout. No measured reduction, ranked diagnostics or verified compiler result. The following are source-level changes only.

* In skills.c do_stun, check_parry and check_dodge and fight.c multi_hit_round and damage_with_proficiency, six transient number_range results stay int. Values start in 1..4 or 1..10; boosts add at most one, and arrow adjustments remain in int. No roll, sequence, damage formula, resource, WAIT_STATE or threshold changed. These narrowings were unnecessary, not evidence of actual truncation.
* In do_slookup/do_sset, replace atoi on selectors, affect deletion and class/race numeric edits. Parse int before use, bound indices, require positive removal indices, levels 0..MAX_LEVEL (108), adept 0..100. Invalid input is rejected rather than silently clamped or interpreted as zero. The explicit level reset syntax is separate. Type lookup returns an enum value as int; checked assignment protects the short destination. No character structure changes.

Owner: compare forced normal builds using the same compiler, flags and job count. Supply an existing comparable baseline as build-before.log; the wrapper refuses to overwrite a log. From the repository root in fish:

```fish
python3 -B src/tests/build_with_summary.py --force --log build-current.log --baseline build-before.log
python3 -B src/tests/summarize_build_warnings.py --human --baseline build-before.log build-current.log
python3 -B src/tests/summarize_build_warnings.py --baseline build-before.log build-current.log
```

Review remaining conversions, macro expansions, format/truncation, initialization, pointer and unused diagnostics in that output. Do not infer counts from source. On an isolated server test both endpoints and malformed, overflow and out-of-range admin inputs with unchanged definitions on refusal.
