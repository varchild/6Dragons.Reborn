# Launch 4 — proposed public identity decisions (not approved)

`stage-launch4-identity-proposal.json` binds each row to the audited file, owner/vnum and field. Rebuild in memory with `python3 -B src/tests/preview_identities.py --proposal`. Check with `python3 -B src/tests/preview_identities.py doc/stage-launch4-identity-proposal.json`. Exit 1 and ready=false are intentional until 13 skill, two morph, one numeric-reference and one compatibility decisions have been approved. A preview never edits definitions.

|Old|Name|Proposed|Purpose and known named references|
|---:|---|---:|---|
|39|kindred strength|39|Strength buff; Dragon Lord and 15 named object fields|
|39|lady luck|405|Luck buff|
|95|reserved|95|Pinned index zero, spell_null, not a usable grant|
|95|extradimensional portal|406|Creates magical container 63; Mage|
|95|fletch|407|Creates arrow 21085 from component 21086|
|95|fortify|408|Hit restoration 3d8+(level-6)|
|95|indignation|409|Hitroll and damroll bonus for level/2|
|95|restore life|410|Hit restoration level+600; Hero|
|95|sting|411|Self-target spell_smaug with no explicit dice or affect, not do_sting|
|95|uplift|412|20-hit restoration definition|
|95|mine|413|Mining skill, do_mine|
|95|throat punch|414|Offensive skill, do_throat_punch; Thief|
|95|unholy melody|415|Combat song applying fungal toxin; Bard|

The default inventory matches stage 11. Both sources still have 113 registered areas, 2740 objects, 20 named matches and one numeric collision. Proposed new slots 405–415 fit signed short and were available in the 405–418 window after catalog, numeric skill-affect and structured object checks. `db.c` load_mobiles does not perform slot_lookup; load_objects handles numeric spell applies and historical item values. No literal target slot lookups identified. This does not certify dynamically generated scripts, private persistence, external builds or unregistered areas. Recheck before applying. Keep both historical lookup winners to avoid silently redirecting unknown references.

## Blocking evidence

Both `area/staff.are` copies, object 1212 lines 1022–1048: GrandDream of Kaiser, glowing runes and a black-and-purple aura, `A` then `30 95`. No named spell. `fight.c` calls a non-null spell_fun with the hit victim and (weapon level+3)/3. Reserved currently wins; a sentinel is not evidence of intent. The seven spells in the 95 rows have callable spell definitions but none establishes the advertised destructive effect. In particular an offensive hit could heal or buff the victim, or create an object. A skill or song handler is not a spell callback. Do not choose by theme or remove the affect. Obtain original builder evidence or an explicit owner design decision. If the intended effect is outside this group, revise the review tool and decision separately before deployment.

## Morph and cutover

Retire ambiguous bare 1004 rather than silently directing old bare references to one survivor. Recommend owl 1012, merchant 1014. Change both system/morph.dat entries and system/animal-forms.dat choice 2, class 26 owl together. Preserve capability flags and exact name/vnum handling. Update the pinned validator, Python and C++ fixtures, examples, selector help and inventory; check public programs and external references again. No production change now.

Approve all identities and the GrandDream resolution, freeze writes, back up the matched installation, apply definitions and references together in a separate assignment, regenerate validation expectations and manifests, cold boot disposable data, exercise spell applies and both morphs, then deploy with the approved reset. Never reinterpret development saves against the new identities. Restore the old matched executable, definitions and same-epoch state together on failure.
