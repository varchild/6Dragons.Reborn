# 10G — Warning remediation

Checked all 20 check_ship functions: removed 40 unused lower/upper locals and their 40 constant assignments only. No reads or RNG calls removed. get_exit now accepts int direction, chance accepts int percent, and comparison temporaries no longer narrow to short. In build.c each table returns only compile-time constants: damage/hit rolls 1–200, HP 20–10000 and AC -1000–300. Return types and locals now use short with unchanged int input; rebuild every consumer. No skeleton or other mob formula changed.

Selected transient rolls, damage, blood snapshots and path results now use int. sset checks the proficiency token; three success/failure writes check storage after applying the original cap. Reward thresholds and roll ordering were not changed. Existing warning summarizer already supports --baseline. No comparable current diagnostic log or measured warning delta. Remaining legacy arithmetic and unused declarations require an owner build.
