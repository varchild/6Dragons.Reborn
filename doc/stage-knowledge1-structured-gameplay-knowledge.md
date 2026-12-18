# Knowledge 1 — Public definition queries

Run from repository root; Python standard library and local Git, no server or network.

```sh
python3 -B tools/game_knowledge.py export
python3 -B tools/game_knowledge.py skill 'energy drain' --compact --fields type,slot,handler,defined,source
python3 -B tools/game_knowledge.py class necromancer --fields assignments --page 2 --page-size 5
python3 -B tools/game_knowledge.py race pixie --human
python3 -B tools/game_knowledge.py morph owl --compact
python3 -B tools/game_knowledge.py animal fish --compact
python3 -B tools/game_knowledge.py references drain --bytes 2048
```

Schema `6dr-knowledge/1`: export has revision (HEAD, not proof of clean tree), coverage, warnings and entities keyed by kind, each a list. Queries return schema/revision/kind/name/result/totals/page/page_size. Exact case-folded name only; ambiguity and absence are errors. `--fields` selects top-level keys; lists paged independently, one-based, 1–100 entries. ASCII JSON payload limit excludes terminal newline. Compact 4096 bytes is a heuristic, not a token count. Overflow returns valid error JSON with required_bytes, limit and hint, nonzero exit. Human mode indents when it fits.

* `source` = relative file, one-based line and whole-file SHA-256. `defined` retains parsed strings including raw costs, rounds, minpos, targets, class attributes/restrictions and race flags where present. Not a lossless file dump: omitted fields and repeated scalar keys cannot establish defaults. Handler candidates are textual matches, not proof of linkage or calls. Unresolved is not absence of gameplay.
* Skill type, integer slot (0 means no positive slot, never an index), handler, affects, assignments and object references. `references` reverses those two joins only. Class/race IDs are permanent. Assignment includes skill, level, adept, automatic/start/advancement and practice policy codes from validate_definitions, line and reverse owner information. Class progression_grant is the configured integer or zero; advanced_candidate is derived from the validator, not a promise of acquisition. Race creation/capabilities and named rules are parsed or joined, not an exhaustive eligibility engine.
* Animal choice joins class_id to vnum/name and ordered present/absent capabilities. Class and morph rows expose that link; null means no Animal match, not inability to transform. No inference from names, no claim about unmodeled C++ exceptions.

EXECUTED PYTHON TEST PASS: Necromancer 32, 67 assignments and allowlist, Energy Drain 8/95 slot 25 vs unassigned Drain 346; Talons 1/95 for Hellspawn/Vampire/Balrog, Katar Weapon, Pixie natural flight without Wings, Dragon natural bite, Rogue exclusions, Felinus/Lobohian unavailable, 148 candidates on 20/21/22, Owl 1012 class 26, Merchant 1014 outside Animal, seven links including Fish water breathing and removed functional wings. Synthetic checks cover ambiguity, pagination and overflow. See test_engine_integrity.py.
