# Necromancer playtest — Stage 4C.3

Source-assessed only. No game, build, or fixture was run for this stage. Keep a naturally leveled character for balance and a separate disposable character for staff shortcuts.

## Build, smoke test, and rollback

1. From the repository root run `git branch --show-current`, `git rev-parse HEAD`, `git status --short`, `git diff --check`, and `git diff -- classes/Necromancer.class classes/class.lst`. Expect one registration before `$`, ID 32, `Starting 1`, mask 2089120 and 67 assignments. Bat stays ID 3.
2. Stop the test installation cleanly (`shutdown mud now` from an authorized staff character). Take a private, complete, stopped-server backup, e.g. `cp -a -- /path/to/stopped-install /path/to/new-private-backup`. Keep test data and accounts separate from production. Use synthetic test accounts. Do not copy private data into fixtures or attach it to results.
3. In the test installation root, `make -C src -B -j1`, then `./6dragons 4000` (or another unused nonprivileged port). Run from the root so the working-directory-relative lists and hotboot executable resolve. Build may regenerate tracked `src/symref.c` and the executable; inspect changes, do not revert unrelated owner files.
4. **Short smoke test:** fresh login, make a Human Necromancer, finish stats and authorization, check `score` and `practice`, fight a suitable low-level NPC, quit and relog. Check identity, early proficiencies and equipment. This does not substitute for the matrix below.
5. For the full creation matrix, create or stage disposable characters as Human, Elf, Dwarf, Halfling, Pixie, Orc, Shade, Goblin, Drow, Gnome and Centaur. Check that `Necromancer` is both shown and accepted at the primary class prompt. For Ogre, Troll, Dragon, Celestial, Vampire, Demon, Mindflayer, Animal, Felinus and Lobohian, verify either that the race follows its separate route without a Necromancer choice or that the class is both absent from the menu and refused when typed. Do not use staff overrides as evidence of ordinary eligibility. Verify racial abilities, stat allocation, authorization and score; independent bans still apply.
6. Before rollout, do save/relog, city rollcall, normal existing character, hotboot and pet checks. Record outcomes, then `shutdown mud now`.

Before ID-32 saves exist, restore matched pre-activation files and data if needed. Afterwards, disable new selection with `Starting 0`, **keep the class registered at ID 32**, and keep compatible definitions/binary for retained saves. Rolling back to an installation without ID 32 requires a matched earlier snapshot, not deleting the registry entry from current data.

## Milestones (level / assignment)

| Level | Unlocks |
|---:|---|
| 1 | Aid, Behead, Climb, Cook, Dye, Flint Fire (adept 30), Mount, Punch, Restring, Scan, Slice, Swim; 1h Short Blades, Staves. Tongues: Celestial, Common, Demonic, Dwarven, Elven, Gnomish, Goblic, Hobbit, Infernal, Ogrian, Orcish (99); Centaurian, Pixish, Silent, Trollese (95). |
| 2 | Continual Light, Dodge |
| 3 | Bone |
| 5 | Extract Skeleton |
| 8 | Energy Drain, Invis, Lesser Skeleton |
| 10 | Dehydrate, Kick, Truesight |
| 14 | Remove Invis, Second Attack (85) |
| 15 | Detect Invis |
| 17 | Detect Hidden, Unholy Strength |
| 18 | Locate Object |
| 19 | Identify |
| 20 | Wizard Sight, Meditate, Parry |
| 28 | Third Attack (75) |
| 32 | Harness Mana, Weaken |
| 34 | Word of Recall |
| 37 | Necromantic Touch |
| 38 | Sleep |
| 39 | Gouge |
| 44 | Fourth Attack (65) |
| 60 | Brittle Bone |
| 69 | Razorbait |
| 70 | Phase (70) |
| 76 | Dark Blessings |
| 84 | Lich Touch |
| 85 | Dual Wield (50) |
| 87 | Demonskin |
| 96 | Black Lightning |
| 98 | Shadowform |
| 100 | Paralyze (50) |

Adept is 95 unless noted. An unlock is eligibility, not immediate mastery. Use `practice` and an appropriate trainer; some combat skills, weapons and tongues are proficiencies rather than typed casts. Test one level below unlock as well as at unlock, avoiding alternate class or race grants.

### Representative abilities

- `bone`: level 3, catalog mana 10/delay 14; practice first. Check carry capacity and the conjured dagger's damage. At caster level 10+ it carries the distinct Drain proc; level 50+ also adds Energy Drain. Use different-level casters to verify one dagger does not alter another or the area prototype. Inspect again after relog.
- `extract <corpse-keyword>` and `lesser <skeleton-keyword>`: the ordinary skill dispatcher accepts the leading skill word. Don't include the remainder of the skill's name in the object argument. Extract: delay 12, eligible fresh NPC corpse on the ground; never use a player corpse. An unsuccessful extraction must not consume it. Lesser: delay 13 on success; practice first. Inspect the skeleton and pet, including on grouped-object fixtures. These definitions do not list a base mana cost.
- `cast 'energy drain' <victim>`: base mana 35/delay 20. Compare an ordinary target, magic-immune target, and drain-immune but not magic-immune target. A rejected cast must not drain XP, mana or movement, inflict resulting drain damage, change alignment through the drain, or heal the caster through it. Repeat with bone dagger procs and separate ordinary weapon damage from spell effects. A staff-controlled disposable PC can provide observable XP/HP/mana/move; do not experiment on another player's character.
- `cast 'wizard sight'`: self, mana 15/delay 12, +1 Int for `3 × level + 25` affect units. Check the affect and expiry. Ordinary wilderness automap enters `do_lookmap` in `auto` mode; the explicit `map <size>` command is trust 107 in the current command table. Do not count staff map access as a mortal benefit or expect auto mode to request width 49.
- `necromantic <victim>` and `cast 'lich touch' <victim>`: practice and test against an opponent missing enough HP to survive, while the caster is also below max HP. Compare 25/12 and 35/14 catalog mana/delay. The raw Q and Z damage ranges are `40 + L .. 120 + L` and `12L .. 16L`; healing dice are 4d6 and 4d12, respectively. Record final damage separately from raw rolls and check resistant targets. Neither definition specifies a save.
- `brittle <victim>` (or current opponent): skill roll, delay 14 on success, temporary movement reduction and initial damage. `cast 'razorbait' <victim>`, `cast 'unholy strength' <ally>`, `cast 'dark blessings' <ally>`, `cast demonskin`, `cast 'black lightning' <victim>` and `cast shadowform` cover debuff, strength/buff, self-defense, direct damage and group effects. Test costs, repeat attempts, expiry, target restrictions and skill improvement individually. These are not new abilities added for this stage.

## Staff shortcuts — disposable characters only

Trust numbers are from `system/commands.dat`; handler checks and character-specific authority still apply. Account Admin alone gives no staff powers.

| Command | Trust | Use |
|---|---:|---|
| `advance <character> <level>` | 108 | Separate, lower-trust online PC, not self. Increasing advances through levels and calls advancement; equal/lower level can reset stats, XP, practice and skills. Do not use on the natural-play baseline. |
| `sset <victim> '<skill name>' <percent>` | 107 | Set a single test proficiency instead of `all`. Check real practice and acquisition separately. |
| `mset <target> <field> <value>` | 101 | Inspect handler-supported stat fields before use; avoid using raw level/stat surgery as balance evidence. Prefer `advance` for PCs. |
| `restore <character>` | 105 | Reset resources between controlled comparisons; ordinary restrictions still apply. |
| `minvoke <vnum>`; `oinvoke <vnum> <level>` | 101 | Spawn approved fixture NPC/object prototypes. Create corpses by killing an approved NPC rather than treating an arbitrary object as a valid corpse. |
| `goto <room-vnum>`; `mstat <target>`; `affected` | 101 / 101 / 1 | Reach a test room, inspect character stats/affects, or inspect your own active affects. |

## Minion sequence and comparisons

1. Kill an eligible NPC in a controlled room. Examine the corpse; extract; examine the resulting skeleton and confirm the source cannot be extracted again. Include failed proficiency and wrong-object tests.
2. Use Lesser Skeleton; inspect the minion, then issue `order <follower> <command>` with a harmless supported movement or idle command. Check a second summon is refused while the pet is attached. Test room movement and record whether the pet follows. Use `dismiss <follower>` when finished and check that a new summon works.
3. Snapshot before destructive tests. Test player death and minion death separately, then compare logout/relog and copyover. Check pet/reference, charm and follower-count state and that unrelated followers survive. With `sysdata.save_pets` on, the player saver writes the single `pcdata->pet` mobile; with it off, that record is not written. Ordinary followers need not be charmed; temporary charmed followers need not be persistent pets. Do not infer multiple persistent summon slots from being able to control other followers.
4. Compare a same-race Mage at the same naturally reached level, equipment and proficiency. Compare several Necromancers too: e.g. Dwarf (HP modifier +30, mana −6), Pixie (HP −5, mana +100), and Human (0/0). Record actual level-up deltas separately from base race modifiers and class ranges. Use the same targets and distinguish combat damage, proc damage, healing and recovery between fights.

## Observation worksheet

```text
Build/architecture and character:
Race / level / primary, secondary, tertiary:
Max HP / mana / move before and after leveling:
Attributes (Str Int Wis Con Cha Dex Luck):
Equipment / weapon / skill and proficiency:
Target level / type / relevant resistance or immunity:
Ability and exact command / attempted result:
HP, mana, move, XP and alignment before/after (both sides as relevant):
Damage / healing / resource cost / delay / affect duration:
Success, failure or refusal (message):
Save, relog, pet or copyover outcome (if applicable):
Unexpected behavior / how it felt / proposed adjustment:
```
