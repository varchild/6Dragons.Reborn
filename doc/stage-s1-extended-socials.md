# S1.2 — Extended local socials

`src/h/social_limits.h` controls the 8,192-byte template and 16,384-byte expanded payload. Length is bytes, not characters; embedded LF becomes LF/CR and counts twice. `comm.c::act_string` reserves another three bytes for CRLF and NUL. `interp.c::check_social` uses `social_act` on all 13 social-template sends, including NPC replies. Both wrappers use `deliver_act`; ordinary `act` retains 8,189 payload bytes. Position, ignore, visibility, pronouns, PLR_NO_EMOTE, recipient filtering and enhanced-client cues stay at their existing sites. Overexpansion returns a short error instead of a prefix. Channel and I3 wrappers are not the local extended-social path; do not assume the new limits there.

`tables.c::fread_social` uses an integer-byte, tilde-terminated reader independent of the general MSL reader. It normalizes newline bytes, drains oversize fields through the tilde, rejects NUL, EOF, duplicates, unknown fields, invalid substitutions and embedded record keys. Avoid starting continuation lines with native field names or End. On structural failure it frees the unpublished record, logs the name/key and stops loading subsequent records rather than trusting synchronization. Accepted strings use STRALLOC/free_social ownership. The loader retains historical minimum fields (Name, CharNoArg); the offline import gate is stricter. Existing writer prints the strings without a fixed intermediate buffer.

**Delivery.** `mprog_act_trigger` checks a dynamically folded copy; `str_dup` owns the deferred text until `update.c` consumes and releases it. Mob, room and object wordlist handlers allocate copies and token storage sized from input/pattern, not MIL. The local act path directly calls the mob trigger, not every object/room handler. Matching retains phrase and word boundaries. `colorize` appends counted spans and copies HTTP runs directly, not through a MIL array. Its current storage is 184,400 bytes including NUL; a two-byte color token can yield up to 19 bytes. Puppet redirection uses a complete dynamic string. `send_to_char_color` → `send_to_char` → `send_to_desc` → `write_to_buffer` preflights MXP (up to six bytes per literal quote) before enqueue. The queue is capped at 512,000 bytes per descriptor with terminator/prefix allowance. Saturation rejects the new write without clearing the queue or recursively sending an error. ANSI output and MXP escapes are separate expansions; a 16,384-byte stream of quotes expands to 98,304 bytes plus line ending. Client-speed chunks are 512–5,120 bytes. TCP chunks may split a sequence; the receiver must process the stream. Snoop has its own queue. MCCP honors explicit slice lengths without scanning the slice for NUL. Network, snoop, compression, puppet and slow-client behavior require owner testing.

**Staff edits.** Existing short syntax stays. For a replacement draft use the following (disposable installation):

```
sedit quietwave create
sedit quietwave cnoarg /begin
sedit quietwave cnoarg /line You lift a hand.
sedit quietwave cnoarg /line You wave
sedit quietwave cnoarg /append .
sedit quietwave cnoarg /commit
sedit quietwave onoarg $n waves quietly.
sedit quietwave show
sedit save
```

Repeat the command prefix for each line. `/append` does not insert a newline. `/cancel` discards the descriptor's single draft; disconnect discards it too. `/begin` starts empty. Oversize lines are refused; commit validates length, nonempty text, substitutions and unchanged original before replacement. No raw social pointer survives a command. Save permissions unchanged. This uses explicit commands, not the general editor's substate. Fields: cnoarg, onoarg, cfound, ofound, vfound, cauto, oauto. Use complete target and self groups. Ordinary input remains MIL 2048; send short chunks. Drafts do not survive copyover.

**Dry-run only**: `python3 -B src/tests/validate_socials.py` or append a candidate native-format path. Candidates are checked against production names and commands; no download, conversion or import. Actor codes `$n $e $m $s $q`; target contexts additionally allow `$N $E $M $S $i $I $Q`. No arbitrary object/text pointers. The expansion estimate uses 64-byte names and five-byte pronouns; actual names vary and the formatter enforces the real limit. Exit 1 means findings. Production: 202 names; longest `pimpslap` CharFound, 154 bytes. Seven inherited findings: `beckon` and `gratz` collide with commands; `eep`, `elaugh`, `muhaha`, `salute`, `tsk` lack OthersAuto. Not corrected or suppressed. Resolve separately before treating production as a clean import baseline.
