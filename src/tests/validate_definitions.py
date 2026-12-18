"""Read-only definition audit. Optional CSV/JSON output is separate from game data."""
import argparse
import csv
import json
import re
import shlex
import sys
from collections import Counter, defaultdict
from pathlib import Path

LIMIT = 160
APPROVED = dict(enumerate('Human Elf Dwarf Halfling Pixie Ogre Orc Troll Shade Goblin Drow Gnome Centaur Dragon Celestial Vampire Demon Mindflayer Animal Felinus Lobohian'.split()))
EXCLUDED = {5, 7, *range(13, 21)}
MASK = 2089120
TILDE = set('name filename whoname wherename description dammsg dice components teachers wearoff hitchar hitdest hitroom hitvict misschar missroom missvict immchar immroom immvict diechar dieroom dievict'.split())
ASSIGN = re.compile(r'''(?:'([^']+)'|"([^"]+)"|([^\s'"]+))[ \t]+([+-]?[0-9]+)[ \t]+([+-]?[0-9]+)(?:[ \t]+grant[ \t]+([+-]?[0-9]+)[ \t]+([+-]?[0-9]+)[ \t]+([+-]?[0-9]+))?''')
DEFAULT_GRANT = (-1, -1, -1)
CAPABILITY_ORDER = ('natural-flight', 'natural-claws', 'natural-bite', 'functional-wings',
                    'enhanced-smell', 'natural-talons', 'aquatic-movement', 'water-breathing')
CAPABILITY_LIMIT = 159  # capacity minus the terminating NUL


def acquisition_policy(kind):
    if kind == 'Ability':
        return (2, -1, -1)
    if kind in ('Skill', 'Spell', 'Weapon', 'Tongue', 'Song'):
        return (0, -1, -1)
    raise ValueError(f'unsupported assignment type {kind}')


def split_practice(raw):
    match = re.fullmatch(r'(.*?)[ \t]+practice[ \t]+(-1|0|1)', raw)
    return (match[1], int(match[2])) if match else (raw, -1)


def parse_assignment(raw, catalog=None):
    raw, practice = split_practice(raw)
    match = ASSIGN.fullmatch(raw)
    if not match:
        raise ValueError('malformed assignment')
    name = next(part for part in match.groups()[:3] if part is not None).casefold()
    if catalog is not None and name not in catalog:
        raise ValueError('unknown skill reference')
    level, adept = map(int, match.groups()[3:5])
    if not all(-32768 <= n <= 32767 for n in (level, adept)):
        raise ValueError('assignment outside signed short range')
    if practice != -1 and not 0 <= adept <= 100:
        raise ValueError('invalid practice assignment adept')
    grant = DEFAULT_GRANT
    if match[6] is not None:
        grant = tuple(map(int, match.groups()[5:]))
        automatic, starting, advancement = grant
        if not (0 <= adept <= 100 and -1 <= automatic <= 2
                and (automatic != 2 or (advancement == -1 and (catalog is None or catalog[name]['type'] == 'Ability'))) and -1 <= starting <= 100 and -1 <= advancement <= 1
                and (starting < 0 or automatic == 1) and starting <= adept):
            raise ValueError('invalid or inconsistent grant metadata')
    return name, level, adept, grant


def resolve_advancement(sources, legacy_cap):
    """Synthetic policy model for fixtures; not an engine implementation test.

    Each source is (eligible, advancement, cap). An explicit eligible policy
    activates source-aware cap resolution; otherwise the legacy combined cap wins.
    """
    eligible = [source for source in sources if source[0]]
    explicit = any(advancement != -1 for _, advancement, _ in eligible)
    if not explicit:
        return legacy_cap, False
    return max((cap for _, advancement, cap in eligible if advancement != 0), default=0), True


def race_options(fields):
    options = {}
    for key, value in fields:
        if key not in {'creation', 'capabilities'}:
            continue
        if key in options:
            raise ValueError(f'repeated {key}')
        if key == 'creation':
            if value.strip(' \t') not in {'0', '1'}:
                raise ValueError('invalid creation')
            options[key] = value.strip(' \t')
        else:
            # Include the separating space consumed by the C++ field reader.
            if len(value.encode('latin-1')) + 1 > CAPABILITY_LIMIT:
                raise ValueError('overlong capabilities')
            tokens = value.strip(' \t').split()
            if (not tokens or any(not re.fullmatch(r'[A-Za-z-]+', token) for token in tokens)
                    or any(token.casefold() not in CAPABILITY_ORDER for token in tokens)
                    or len(set(token.casefold() for token in tokens)) != len(tokens)):
                raise ValueError('invalid capabilities')
            options[key] = ' '.join(token for token in CAPABILITY_ORDER
                                    if token in {item.casefold() for item in tokens})
    return options.get('creation', '1') == '1', options.get('capabilities', '')


def masks(value):
    if not re.fullmatch(r'[+-]?[0-9]+(?:&[+-]?[0-9]+){0,4}', value):
        raise ValueError('invalid extended mask')
    words = [int(word) for word in value.split('&')]
    if any(not -(1 << 31) <= word <= (1 << 31) - 1 for word in words):
        raise ValueError('extended mask word out of signed 32-bit range')
    return sum((word & 0xffffffff) << (32 * i) for i, word in enumerate(words))


def records(path, catalog=False):
    """Parse record and field boundaries, including multiline tilde strings.

    Nonidentity fields are consumed but not semantically validated here.
    """
    fields, pending, buf, in_record, ended = [], None, '', not catalog, False
    for number, line in enumerate(path.read_text(encoding='latin-1').splitlines(), 1):
        if pending:
            buf += '\n' + line
            if '~' not in line:
                continue
            value, extra = buf.split('~', 1)
            if extra.strip():
                raise ValueError(f'{path}:{number}: trailing tilde-field data')
            fields.append((pending, value))
            pending = None
            continue
        if line.lstrip().casefold().startswith('capabilities') and len(line.encode('latin-1')) > CAPABILITY_LIMIT:
            raise ValueError(f'{path}:{number}: overlong capabilities line')
        line = line.strip()
        if not line or line.startswith('*'):
            continue
        if catalog and line == '#END' and not in_record:
            ended = True
            break
        if catalog and line == '#SKILL' and not in_record:
            in_record = True
            continue
        if line.casefold() == 'end' and in_record:
            yield fields
            fields, in_record = [], False
            if not catalog:
                ended = True
                break
            continue
        if not in_record:
            raise ValueError(f'{path}:{number}: expected record header')
        pair = line.split(None, 1)
        key, value = pair[0].casefold(), pair[1] if len(pair) == 2 else ''
        if key in TILDE and '~' not in value:
            pending, buf = key, value
        elif key in TILDE:
            value, extra = value.split('~', 1)
            if extra.strip():
                raise ValueError(f'{path}:{number}: trailing tilde-field data')
            fields.append((key, value))
        else:
            fields.append((key, value))
    if not ended:
        raise ValueError(f'{path}: missing terminator or unfinished field')


def named_members(d, family, identities):
    keys = ('allowed' + family, 'excluded' + family)
    present = [key for key in keys if key in d]
    if not present:
        return None
    legacy = ('races', 'racerestrictions') if family == 'races' else ('nocombo', 'comborestrictions')
    if len(present) != 1 or any(key in d for key in legacy):
        raise ValueError('conflicting restriction declarations')
    names = {name.casefold(): i for i, name in identities.items()}
    if len(names) != len(identities) or any(not 0 <= i < LIMIT for i in identities):
        raise ValueError('invalid restriction registry')
    members = set()
    for token in shlex.split(d[present[0]].casefold()):
        if token not in names or names[token] in members:
            raise ValueError('unknown or duplicate restriction name: ' + token)
        members.add(names[token])
    return present[0] == keys[0], members


def registry(root, folder, kind, errors):
    directory = root / folder
    tokens = (directory / (kind + '.lst')).read_text(encoding='latin-1').split()
    if not tokens or tokens[-1] != '$' or '$' in tokens[:-1]:
        raise ValueError(f'{kind} list must end with one $')
    seen_names, seen_files, result = set(), set(), {}
    for entry in tokens[:-1]:
        if not re.fullmatch(r'[A-Za-z0-9_.-]+\.' + kind, entry) or entry.startswith('.') or entry.casefold() in seen_files:
            errors.append(f'invalid or duplicate {kind} filename: {entry}')
            continue
        seen_files.add(entry.casefold())
        fields, = records(directory / entry)
        d = dict(fields)
        ident, name = int(d[kind]), d['name'].strip()
        if (not 0 <= ident < LIMIT or ident in result or not name or name.casefold() in seen_names
                or name.casefold() == 'unused' or (kind == 'race' and len(name.encode('latin1')) >= 16)):
            errors.append(f'invalid or duplicate {kind} identity: {entry} ({ident}, {name})')
            continue
        if any(sum(k == key for k, _ in fields) > 1 for key in (kind, 'name', 'races', 'racerestrictions', 'nocombo', 'comborestrictions', 'starting', 'progressiongrant',
                                                                    'allowedraces', 'excludedraces', 'allowedclasses', 'excludedclasses')):
            errors.append(f'{entry}: repeated identity or restriction field')
        seen_names.add(name.casefold())
        legacy = int(d.get('races', '0'))
        combo = int(d.get('nocombo', '0'))
        if not 0 <= legacy < (1 << 64) or not 0 <= combo < (1 << 64):
            errors.append(f'{entry}: invalid legacy restriction mask')
        d['mask'] = legacy | masks(d.get('racerestrictions', '0'))
        masks(d.get('comborestrictions', '0'))
        if kind == 'race':
            try:
                d['ordinary_creation'], d['capability'] = race_options(fields)
            except ValueError as exc:
                errors.append(f'{entry}: {exc}')
        d['assignments'] = [v for k, v in fields if k == 'skill']
        d['id'], d['filename'] = ident, entry
        result[ident] = d
    return result


def animal_relationships(root, classes):
    text = (root / 'system/morph.dat').read_text(encoding='latin-1')
    pairs = re.findall(r'^Morph[ \t]+([^\s:~]+)[ \t]*\nVnum[ \t]+([0-9]+)[ \t]*$', text, re.M | re.I)
    if any(len(re.findall(rf'^{key}\b', text, re.M | re.I)) != len(pairs) for key in ('Morph', 'Vnum')):
        raise ValueError('missing, malformed or repeated morph identity')
    morphs = Counter((name.lower(), int(vnum)) for name, vnum in pairs)
    rows = []
    if (len(pairs) != len({n.lower() for n, _ in pairs}) or
            any(n.isdecimal() or n.lower() == 'end' or n.startswith(('"', "'")) or re.search(r'[\x00-\x1f\x7f]', n) for n, _ in pairs) or
            sum(morphs.values()) != len({v for _, v in morphs}) or
            any(not 0 < v <= 2147483647 or v == 1004 for _, v in morphs) or morphs['merchant', 1014] != 1):
        raise ValueError('invalid, retired or duplicate morph identity')
    for line in (root / 'system/animal-forms.dat').read_text().splitlines():
        choice, owner, vnum, name, *tokens = line.split()
        ident, vnum = int(owner), int(vnum)
        if morphs[name.lower(), vnum] != 1 or classes.get(ident, {}).get('name', '').lower() != name.lower():
            raise ValueError(f'invalid or ambiguous Animal relationship: {name}, {vnum}, {owner}')
        caps = {}
        for token in tokens:
            cap = token[1:].lower()
            if token[0] not in '+-' or cap not in CAPABILITY_ORDER or cap in caps:
                raise ValueError(f'invalid or repeated body capability: {token}')
            caps[cap] = token[0]
        if not caps:
            raise ValueError(f'empty body profile: {name}')
        rows.append((int(choice), ident, vnum, name, *(' '.join(c for c in CAPABILITY_ORDER if caps.get(c) == sign)
                                                       for sign in '+-')))
    expected = [(1, 25, 1001), (2, 26, 1012), (3, 27, 1002), (4, 28, 1003),
                (5, 29, 1006), (6, 30, 1007), (7, 3, 1013)]
    if sorted(row[:3] for row in rows) != expected:
        raise ValueError('changed, missing or repeated Animal relationship')
    return sorted(rows)


def acquisition_category(owner, name, definition):
    # Ownership exceptions take precedence over catalog type (also exported).
    if owner == 'Necromancer' or name == 'talons' or definition.get('adminonly') == '1':
        return 'protected'
    if owner in {'Wolf', 'Owl', 'Fish', 'Bear', 'Gryphon', 'Treant', 'Bat'}:
        return 'animal-form'
    if owner in {'Dragon Lord', 'Black', 'Blue', 'Gold', 'Red', 'Silver', 'Two-headed'}:
        return 'dragon-form'
    # trade_supplies_skill and learn_from_failure's trade exceptions
    if name in {'mine', 'forge', 'gather', 'bake', 'mix', 'tan', 'hunt', 'jewelry', 'mill', 'fell', 'unearth', 'produce'}:
        return 'trade'
    return {'Skill': 'nonautomatic skill', 'Spell': 'nonautomatic spell', 'Ability': 'combined-cap automatic ability',
            'Weapon': 'weapon', 'Tongue': 'tongue', 'Song': 'song'}.get(definition['type'], 'unresolved')


def audit(root):
    errors, warnings = [], []
    defs, slots, inline = {}, defaultdict(list), []
    normalized_names = set()
    definition_count = 0
    for fields in records(root / 'system/skills.dat', catalog=True):
        definition_count += 1
        d = dict(fields)
        name = d['name'].casefold()
        historical = d['name'] in {'kinetic barrier ', 'whip of murazor '}
        if (not name or name.strip() in normalized_names or (not historical and name != name.strip()) or re.search(r"[\x00-\x1f\x7f'~]", name)
                or sum(k == 'name' for k, _ in fields) != 1):
            errors.append(f'duplicate or invalid catalog name: {name!r}')
            continue
        normalized_names.add(name.strip())
        d['slot'] = int(d.get('slot', '0'))
        if definition_count == 1 and (name, d['slot'], d.get('code')) != ('reserved', 95, 'spell_null'):
            errors.append('expected reserved at index zero with slot 95 and spell_null')
        for key in ('type', 'code'):
            if not d.get(key):
                errors.append(f'{name}: missing {key}')
                d[key] = ''
        if not 0 <= d['slot'] <= 32767:
            errors.append(f'{name}: slot outside nonnegative short range')
        if d['slot'] > 0:
            slots[d['slot']].append(name)
        for key, value in fields:
            if key in {'class', 'class2', 'class3', 'race'}:
                inline.append((name, key, value))
        defs[name] = d
    for slot, names in sorted(slots.items()):
        if len(names) > 1:
            errors.append(f'shared positive slot {slot}: {", ".join(names)}')
    classes = registry(root, 'classes', 'class', errors)
    races = registry(root, 'races', 'race', errors)
    rows = {'class': [], 'race': []}
    practice_policies = {}
    persistent_roles = {'drain': 'bone dagger proc (src/skills.c::do_bone)', 'wings': 'natural ability; also race/class assignments'}
    if inline:
        warnings.append(f'{len(inline)} inline catalog grants found; report counts registry-file direct grants only')
    for kind, owners in [('class', classes), ('race', races)]:
        for ident, d in sorted(owners.items()):
            supplied = {}
            for raw in d['assignments']:
                try:
                    name, level, adept, grant = parse_assignment(raw, defs)
                except ValueError as exc:
                    errors.append(f'{d["filename"]}: {exc}: {raw!r}')
                    continue
                key = (kind, ident, name)
                practice = split_practice(raw)[1]
                if name in supplied:
                    errors.append(f'{d["filename"]}: duplicate assignment: {name}')
                    continue
                if not (0 <= level <= 101 and 0 <= adept <= 100):
                    errors.append(f'{d["filename"]}: invalid assignment {raw!r}')
                if practice != -1:
                    practice_policies[key] = practice
                supplied[name] = (ident, d['name'], name, level, adept, *grant)
            rows[kind].extend(supplied[name] for name in sorted(supplied))
    named = []
    for i, definition in classes.items():
        for family, identities in [('races', races), ('classes', classes)]:
            try:
                rule = named_members(definition, family, {j: entry['name'] for j, entry in identities.items()})
                if rule is not None:
                    allow, members = rule
                    named.append((i, family, allow, ' '.join(str(j) for j in sorted(members))))
            except ValueError as exc:
                errors.append(f'{definition["name"]}: {exc}')
    if sorted(named) != [(24, 'races', False, '13 20'), (32, 'races', True, '0 1 2 3 4 6 8 9 10 11 12')]:
        errors.append('named policy differs from approved Rogue exclusions or Necromancer allowlist')
    necro = classes.get(32, {})
    if not (necro.get('filename') == 'Necromancer.class' and necro.get('name') == 'Necromancer'
            and necro.get('starting') == '1' and 'allowedraces' in necro
            and sum(1 << i for i, race in races.items() if race['name'].casefold() not in shlex.split(necro['allowedraces'].casefold())) == MASK):
        errors.append('Necromancer registration, starting status or effective race mask differs')
    if classes.get(24, {}).get('name') != 'Rogue':
        errors.append('Rogue registration differs')
    balance = dict(attrprime='1', attrsecond='0', attrdeficient='0', nocombo='0', reclass='0 0 0',
                   skilladept='90', thac0='18', thac32='6', hpmin='10', hpmax='15', manamin='16', manamax='20',
                   movemin='50', movemax='80', expbase='1150', craftbase='0', resist='0', suscept='0')
    for field, value in balance.items():
        if ' '.join(necro.get(field, '').split()) != value:
            errors.append(f'Necromancer playtest baseline differs: {field}')
    if classes.get(3, {}).get('name') != 'Bat' or {i: d['name'] for i, d in races.items()} != APPROVED:
        errors.append('Bat or registered race identity differs from activation baseline')
    if {i for i, d in races.items() if d.get('ordinary_creation') is False} != {19, 20}:
        errors.append('ordinary creation policy differs from Stage 5A (Felinus/Lobohian)')
    expected_capabilities = {4: 'natural-flight functional-wings',
                             13: 'natural-claws natural-bite functional-wings enhanced-smell',
                             14: 'functional-wings', 16: 'functional-wings',
                             19: 'natural-claws', 20: 'natural-bite enhanced-smell'}
    if {ident: d.get('capability', '') for ident, d in races.items() if d.get('capability')} != expected_capabilities:
        errors.append('race capability declarations differ from the Stage 5D pilot')
    grants = {name: (level, adept) for i, _, name, level, adept, *_ in rows['class'] if i == 32}
    expected = {'energy drain': 8, 'wizard sight': 20, 'extract skeleton': 5, 'lesser skeleton': 8,
                'necromantic touch': 37, 'lich touch': 84}
    if len(grants) != 67 or len(necro.get('assignments', [])) != 67 or any(grants.get(n) != (l, 95) for n, l in expected.items()) or set(grants) & {'drain', 'animate skeleton', 'animate corpse', 'death field', 'corpse rot'}:
        errors.append('Necromancer assignment baseline differs')
    for name, slot in [('drain', 346), ('energy drain', 25)]:
        if defs.get(name, {}).get('slot') != slot or slots[slot] != [name]:
            errors.append(f'{name}: expected distinct slot {slot}')
    race_wings = {ident for ident, _, name, *_ in rows['race'] if name == 'wings'}
    if 'wings' not in defs or 4 in race_wings or race_wings != {13, 14, 15, 16}:
        errors.append('Pixie Wings migration or remaining racial Wings assignments differ')
    if len(rows['race']) != 10:
        errors.append(f'expected 10 direct race assignments after Pixie migration, found {len(rows["race"])}')
    approved_racial_grants = {
        (13, 'bite'), (13, 'claw'), (13, 'smell'), (13, 'wings'),
        (14, 'wings'), (15, 'wings'), (16, 'wings'),
        (19, 'claw'), (20, 'bite'), (20, 'smell')
    }
    actual_explicit_racial = {(ident, name) for ident, _, name, _, _, *grant in rows['race']
                              if tuple(grant) != DEFAULT_GRANT}
    if actual_explicit_racial != approved_racial_grants:
        errors.append('explicit racial grant metadata differs from the approved Stage 5C migration')
    if any((level, adept, automatic, starting, advancement) != (1, 95, 1, 3, 1)
           for ident, _, name, level, adept, automatic, starting, advancement in rows['race']
           if (ident, name) in approved_racial_grants):
        errors.append('approved racial grants must remain level 1, adept 95, grant 1 3 1')
    if practice_policies:
        errors.append('explicit practice policies are not approved for production')
    class_pilots = [row for row in rows['class'] if tuple(row[5:]) != DEFAULT_GRANT]
    classifications = [(i, owner, name, defs[name]['type'], acquisition_category(owner, name, defs[name]))
                       for i, owner, name, *_ in rows['class']]
    with (root / 'doc/stage-6c-inventory/class_assignments.csv').open(newline='') as fp:
        baseline = Counter((int(r['owner_id']), r['owner_name'], r['skill'], int(r['level']), int(r['adept']))
                           for r in csv.DictReader(fp))
    if Counter(r[:5] for r in rows['class']) != baseline:
        errors.append('class assignment tuples differ from Stage 6C')
    for row in rows['class']:
        if row[5:] != acquisition_policy(defs[row[2]]['type']):
            errors.append(f'{row[:3]}: missing or incorrect acquisition policy')
    progression = {i: d['progressiongrant'] for i, d in classes.items() if 'progressiongrant' in d}
    if progression != {20: '5', 21: '5', 22: '5'} or any(classes[i].get('starting') != '0' for i in progression):
        errors.append('unexpected advanced progression grant')
    starts = {ident for ident, d in classes.items() if d.get('starting') == '1'}
    cls = {r[2] for r in rows['class']}
    start = {r[2] for r in rows['class'] if r[0] in starts}
    race = {r[2] for r in rows['race']}
    pre_cls = {r[2] for r in rows['class'] if r[0] != 32}
    pre_start = {r[2] for r in rows['class'] if r[0] in starts - {32}}
    coverage = dict(catalog_definitions=definition_count, catalog_names=len(defs),
                    spell_null_token_count=sum(d['code'] == 'spell_null' for d in defs.values()),
                    catalog_types=dict(Counter(d['type'] for d in defs.values())),
                    registered_classes=len(classes), starting_classes=len(starts), registered_races=len(races),
                    class_coverage=len(cls), starting_coverage=len(start), race_coverage=len(race),
                    combined_coverage=len(cls | race), without_direct_assignment=sorted(set(defs) - cls - race),
                    explicit_practice_policies=len(practice_policies),
                    explicit_racial_grants=len(actual_explicit_racial), explicit_class_grants=len(class_pilots),
                    new_class_coverage=sorted(set(grants) - pre_cls), new_starting_coverage=sorted(set(grants) - pre_start))
    tables = {'catalog': (['name', 'type', 'handler_symbol', 'slot', 'known_role', 'verification'],
                          [(n, d['type'], d['code'], d['slot'], persistent_roles.get(n, ''), 'definition only') for n, d in sorted(defs.items())])}
    for kind, data in rows.items():
        tables[kind + '_assignments'] = (['owner_id', 'owner_name', 'skill', 'level', 'adept',
                                          'automatic', 'starting', 'advancement'], data)
    tables['registry_identities'] = (['kind', 'id', 'name', 'file', 'progression_grant'],
        [(kind, i, d['name'], d['filename'], d.get('progressiongrant', '0'))
         for kind, registry_data in [('class', classes), ('race', races)] for i, d in sorted(registry_data.items())])
    tables['named_restrictions'] = (['owner_id', 'family', 'allowlist', 'member_ids'], named)
    # SF_SECRETSKILL is extended bit 16 (src/h/mud.h).
    tables['advanced_progression'] = (['id', 'class', 'skill', 'level', 'adept', 'type'],
        [(i, owner, name, level, adept, defs[name]['type']) for i, owner, name, level, adept, *_ in rows['class']
         if i in progression and defs[name]['type'] in ('Skill', 'Spell')
         and defs[name].get('adminonly', '0') == '0' and not masks(defs[name].get('flags', '0')) & (1 << 16)])
    tables['class_acquisition_categories'] = (['id', 'owner', 'name', 'type', 'category'], classifications)
    tables['class_grant_policies'] = (tables['class_assignments'][0], class_pilots)
    tables['race_capabilities'] = (['race_id', 'race_name', 'capability'],
                                   [(ident, d['name'], capability)
                                    for ident, d in sorted(races.items())
                                    for capability in d.get('capability', '').split()])
    tables['race_creation_policy'] = (['race_id', 'race_name', 'ordinary_creation'],
                                      [(ident, d['name'], int(d.get('ordinary_creation', True)))
                                       for ident, d in sorted(races.items())])
    tables['transformation_relationships'] = (['choice', 'class_id', 'morph_vnum', 'form', 'present', 'absent'],
                                               animal_relationships(root, classes))
    return coverage, tables, errors, warnings


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[2])
    p.add_argument('--output', type=Path, help='new directory for separate CSV and JSON reports')
    args = p.parse_args()
    try:
        coverage, tables, errors, warnings = audit(args.root)
        result = dict(coverage=coverage, errors=sorted(errors), warnings=sorted(warnings))
        print(json.dumps(result, indent=2, sort_keys=True))
        if args.output:
            args.output.mkdir()
            for name, (header, rows) in tables.items():
                with (args.output / (name + '.csv')).open('x', newline='', encoding='utf-8') as fp:
                    writer = csv.writer(fp, lineterminator='\n')
                    writer.writerow(header)
                    writer.writerows(rows)
            for name, data in [('coverage', coverage), ('anomalies', dict(errors=sorted(errors), warnings=sorted(warnings)))]:
                (args.output / (name + '.json')).write_text(json.dumps(data, indent=2, sort_keys=True) + '\n', encoding='utf-8')
        return int(bool(errors))
    except (OSError, ValueError, KeyError) as exc:
        print(f'definition audit failed: {exc}', file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
