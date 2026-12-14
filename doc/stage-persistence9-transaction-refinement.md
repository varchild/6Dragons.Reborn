# Persistence 9 — transaction boundaries

`save_char_obj_checked` owns the shared equipment snapshot until re-equipping finishes. Nested requests return SKIPPED before roster or equipment changes. Set saving_char to the actual owner; do_save no longer clears another save's marker. Existing pre-publication refusals precede acquisition; no intermediate returns while held. This assumes the existing single game loop.

Live rename and administrative reload now refuse pending progression before reservation or replacement. Test a failed complex Glory save, an uncertain Companion publication, denied rename and reload, failed manual retry, then confirmed manual save and retry. Verify prior banks on confirmed failure and no automatic rollback on uncertainty. Check successful, skipped, existing, failed and uncertain save outcomes; simulate nested save during equipment processing on disposable data.

Not a crash journal. Other callers clearing global state, callback extraction, object mutation, auxiliary staff records, multi-file recovery and non-player equipment snapshots remain separate risks. No format, credential, corpse or demotion changes.
