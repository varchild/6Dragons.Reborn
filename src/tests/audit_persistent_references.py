"""Public definitions only. Deterministic JSON to stdout; never rewrites records."""
import json
import re
import shlex
from collections import defaultdict
from pathlib import Path
from validate_definitions import records

ROOT = Path(__file__).resolve().parents[2]
SPELL_FIELDS = {2: (1, 2, 3), 3: (3,), 4: (3,), 10: (1, 2, 3), 26: (1, 2, 3), 60: (4, 6)}
SPELL_APPLIES = {30, 56, 57, 60, 68}
CRAFT = {16243, 16244, 16245, 16246, 11247, 11248, 11249, 11250, 35548}


def public_list(root, directory, filename, suffix):
    for entry in (root / directory / filename).read_text('latin1').split():
        if entry == '$':
            return
        if not re.fullmatch(r'[\w.-]+\.' + suffix, entry):
            raise ValueError(f'unexpected registry entry {entry!r}')
        path = root / directory / entry
        if path.is_symlink():
            raise ValueError(f'unexpected symlink {entry}')
        yield path
    raise ValueError('missing registry terminator')


def object_fields(block, version, vnum):
    parts = block.split('~', 4)
    if len(parts) != 5:
        raise ValueError('missing object strings')
    lines = parts[4].strip().splitlines()
    kind = int(lines[0].split()[0])
    values = lines[1].split()
    positions = SPELL_FIELDS.get(kind, ())
    count = 3 + (version > 1) + (version > 3) + 4*(version >= 10) + 20*(version >= 8 and vnum in CRAFT)
    tail = '\n'.join(lines[2:]).split(None, count)
    if len(tail) < count:
        raise ValueError('incomplete object data')
    rest = tail[count] if len(tail) > count else ''
    if positions and version:
        named, _, rest = rest.partition('\n')
        spells = shlex.split(named)
        if len(spells) != len(positions):
            raise ValueError('unexpected spell line')
        for pos, name in zip(positions, spells):
            yield f'value[{pos}]', 'name', name.lower()
    elif positions:
        for pos in positions:
            if pos < len(values):
                yield f'value[{pos}]', 'slot', int(values[pos])
    # Object programs follow static fields; never interpret program text as A records.
    while rest.strip():
        rest = rest.lstrip()
        if rest.startswith('>'):
            break
        if rest.startswith('E'):
            rest = rest.split('~', 2)[2]
        elif rest.startswith('S'):
            rest = rest.partition('\n')[2]
        elif rest.startswith('A'):
            match = re.match(r'A\s+(-?\d+)\s+(-?\d+)', rest)
            if not match:
                raise ValueError('malformed affect')
            if int(match[1]) in SPELL_APPLIES:
                yield 'A ' + match[1], 'slot', int(match[2])
            rest = rest[match.end():]
        else:
            raise ValueError('unknown object field')


# Migration policy is separate from the identities actually found in either tree.
TARGETS = dict(zip(('kindred strength', 'lady luck', 'reserved', 'extradimensional portal',
                    'fletch', 'fortify', 'indignation', 'restore life', 'sting', 'uplift',
                    'mine', 'throat punch', 'unholy melody'), (39, 405, 95, *range(406, 416))))
ORIGINAL = {name: 39 if target in (39, 405) else 95 for name, target in TARGETS.items()}


def audit(root, observed_slots=None):
    catalog = list(records(root / 'system/skills.dat', catalog=True))
    slots = defaultdict(list)
    for fields in catalog:
        d = dict(fields)
        slot = int(d.get('slot', 0))
        if slot > 0:
            slots[slot].append(d['name'].lower())
    collisions = {s: names for s, names in slots.items() if len(names) > 1}
    names = {n for group in collisions.values() for n in group}
    names.update(TARGETS)
    tracked = set(TARGETS.values()) | set(collisions)
    numeric = set()
    refs, unresolved = [], []
    def add(path, identity, key, representation, value, reader, writer):
        if representation == 'slot' and value > 0:
            numeric.add(value)
        if value in (names if representation == 'name' else tracked):
            refs.append(dict(file=str(path.relative_to(root)), identity=identity, field=key,
                             representation=representation, stored=value, reader=reader, writer=writer,
                             resolves=value if representation == 'name' else (slots.get(value) or [None])[0],
                             intent='explicit' if representation == 'name' else
                             ('ambiguous' if value in collisions else 'unique' if value in slots else 'missing')))
    for fields in catalog:
        for key, raw in fields:
            if key == 'affect':
                parts = shlex.split(raw)
                if int(parts[1]) in SPELL_APPLIES and parts[2].isdigit():
                    add(root / 'system/skills.dat', dict(fields)['name'], 'Affect '+parts[1], 'slot', int(parts[2]),
                        'tables.c remap_slot_numbers', 'tables.c fwrite_skill')
    for kind in ('class', 'race'):
        for path in public_list(root, 'classes' if kind == 'class' else 'races', kind+'.lst', kind):
            definition = path.read_text('latin1')
            owner = re.search(r'(?im)^Name\s+([^~]+)~', definition)[1]
            for match in re.finditer(r'''(?im)^Skill\s+['"]([^'"]+)['"]''', definition):
                add(path, owner, 'Skill', 'name', match[1].lower(), 'load_'+kind+'_file', 'write_'+kind+'_file')
    count = areas = 0
    for path in public_list(root, 'area', 'area.lst', 'are'):
        areas += 1
        data = path.read_text('latin1')
        ver = re.search(r'(?im)^#VERSION\s+(\d+)', data)
        version = int(ver[1]) if ver else 0
        for section in re.finditer(r'(?ims)^#OBJECTS\s*$(.*?)^#0\s*$', data):
            blocks = re.split(r'(?m)^#(\d+)[ \t]*$', section[1])
            for i in range(1, len(blocks), 2):
                vnum = int(blocks[i]); count += 1
                try:
                    for key, mode, value in object_fields(blocks[i+1], version, vnum):
                        add(path, vnum, key, mode, value, 'db.c load_objects', 'build.c fold_area')
                except (ValueError, IndexError) as exc:
                    unresolved.append([path.name, vnum, str(exc)])
    if observed_slots is not None:
        observed_slots.update(numeric)
    candidates = sorted(set(range(405, 419)) - slots.keys() - numeric)
    return dict(areas=areas, objects=count, duplicate_slots=collisions, references=refs,
                numeric_count=sum(r['representation']=='slot' for r in refs), named_count=sum(r['representation']=='name' for r in refs),
                unresolved=unresolved, unused_candidates=candidates,
                identities={n: s for s, group in slots.items() for n in group if n in TARGETS})


def validate_report(report, expected):
    groups = defaultdict(list)
    for name, slot in expected.items():
        groups[slot].append(name)
    duplicates = {s: names for s, names in groups.items() if len(names) > 1}
    if (report['identities'] != expected or report['duplicate_slots'] != duplicates or
            report['unresolved'] or not report['objects']):
        raise ValueError('identity or public reference inventory differs from expected state')
    numeric = [(r['file'], r['identity'], r['field'], r['stored'], r['resolves'])
               for r in report['references'] if r['representation'] == 'slot']
    if numeric != [('area/staff.are', 1212, 'A 30', 95, 'reserved')]:
        raise ValueError('review numeric public references')


if __name__ == '__main__':
    reports = {'reborn': audit(ROOT), 'historical': audit(ROOT.parent / '6dragons4.4')}
    validate_report(reports['historical'], ORIGINAL)
    validate_report(reports['reborn'], TARGETS)
    print(json.dumps(reports, indent=2, sort_keys=True))
