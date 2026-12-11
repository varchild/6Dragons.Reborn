"""Validate the complete registry before appending any missing Stage 6A.4 policies."""
import argparse
import csv
from collections import Counter
from pathlib import Path
from validate_definitions import acquisition_policy, parse_assignment, records, registry, DEFAULT_GRANT


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--apply', action='store_true')
    apply = parser.parse_args().apply
    root = Path(__file__).resolve().parents[2]
    catalog = {}
    for fields in records(root / 'system/skills.dat', catalog=True):
        entry = dict(fields)
        name = entry['name'].casefold()
        if name in catalog:
            raise ValueError(f'duplicate skill: {name}')
        catalog[name] = entry
    with (root / 'doc/stage-6c-inventory/catalog.csv').open(newline='') as fp:
        if {r['name']: r['type'] for r in csv.DictReader(fp)} != {k: v['type'] for k, v in catalog.items()}:
            raise ValueError('catalog identities or types changed')
    with (root / 'doc/stage-6c-inventory/class_assignments.csv').open(newline='') as fp:
        baseline = list(csv.DictReader(fp))
    pending, errors = [], []
    totals = Counter()
    classes = registry(root, 'classes', 'class', errors)
    if errors or set(classes) != {int(r['owner_id']) for r in baseline}:
        raise ValueError(f'invalid class registry: {errors}')
    for ident, definition in classes.items():
        owner = definition['name']
        expected = {r['skill']: (int(r['level']), int(r['adept'])) for r in baseline
                    if int(r['owner_id']) == ident and r['owner_name'] == owner}
        path = root / 'classes' / definition['filename']
        lines = path.read_bytes().splitlines(keepends=True)
        seen = set()
        for pos, line in enumerate(lines):
            if line.lower().split(None, 1)[:1] != [b'skill']:
                continue
            content = line.rstrip(b'\r\n')
            if b'practice' in content.lower().split() or len(content) >= 2047:
                raise ValueError('unexpected practice policy')
            name, level, adept, grant = parse_assignment(content.split(None, 1)[1].decode('latin1'), catalog)
            if expected.get(name) != (level, adept) or name in seen:
                raise ValueError(f'unexpected assignment: {owner} {name}')
            seen.add(name)
            kind = catalog[name]['type']
            policy = acquisition_policy(kind)
            if grant == policy:
                continue
            if kind in ('Skill', 'Spell') or grant != DEFAULT_GRANT or b'grant' in content.lower().split():
                raise ValueError(f'unexpected metadata: {owner} {name}')
            suffix = ' grant %d %d %d' % policy
            lines[pos] = content + suffix.encode('ascii') + line[len(content):]
            totals[kind] += 1
            print(f'{owner}: {kind} {name} {level} {adept}{suffix}')
        if not expected or seen != expected.keys() or len(seen) != len(definition['assignments']):
            raise ValueError(f'{owner}: incomplete definition')
        if b''.join(lines) != path.read_bytes():
            pending.append((path, b''.join(lines)))
    print(f'Proposed: {sum(totals.values())} {dict(totals)}')
    if apply:
        for path, data in pending:
            path.write_bytes(data)


if __name__ == '__main__':
    main()
