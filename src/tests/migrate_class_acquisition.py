"""Byte-preserving registered Skill/Spell migration against the 6A.1 inventory."""
import argparse
import csv
from collections import Counter
from pathlib import Path
from validate_definitions import acquisition_category, parse_assignment, records, registry


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--apply', action='store_true')
    apply = parser.parse_args().apply
    root = Path(__file__).resolve().parents[2]
    catalog = {dict(f)['name'].lower(): dict(f) for f in records(root / 'system/skills.dat', catalog=True)}
    with (root / 'doc/stage-6a1-inventory/class_assignments.csv').open(newline='') as fp:
        baseline = list(csv.DictReader(fp))
    pending = []
    errors = []
    classes = registry(root, 'classes', 'class', errors)
    if errors or set(classes) != {int(r['owner_id']) for r in baseline}:
        raise ValueError(f'invalid class registry: {errors}')
    for definition in classes.values():
        owner = definition['name']
        expected = {r['skill']: (int(r['level']), int(r['adept'])) for r in baseline if r['owner_name'] == owner}
        path = root / 'classes' / definition['filename']
        original = path.read_bytes()
        lines = original.splitlines(keepends=True)
        seen, changed = set(), Counter()
        for pos, line in enumerate(lines):
            if line.split(None, 1)[:1] != [b'Skill']:
                continue
            content = line.rstrip(b'\r\n')
            if b'practice' in content.lower().split():
                raise ValueError('unexpected later-stage practice policy')
            name, level, adept, grant = parse_assignment(content.split(None, 1)[1].decode('latin1'), catalog)
            if expected.get(name) != (level, adept) or name in seen:
                raise ValueError(f'unexpected assignment: {owner} {name}')
            seen.add(name)
            category = acquisition_category(owner, name, catalog[name])
            if catalog[name]['type'] in {'Skill', 'Spell'}:
                if grant == (0, -1, -1):
                    print(f'{owner}: retain explicit {name}')
                    continue
                if grant != (-1, -1, -1) or b' grant ' in content:
                    raise ValueError(f'unexpected metadata: {owner} {name}')
                lines[pos] = content + b' grant 0 -1 -1' + line[len(content):]
                changed[catalog[name]['type']] += 1
                print(f'{owner}: migrate {name} ({category})')
            else:
                print(f'{owner}: exclude {name}: catalog type {catalog[name]["type"]} outside Skill/Spell migration')
        if seen != expected.keys():
            raise ValueError('missing baseline assignments')
        print(f'{owner}: proposed {dict(changed)}')
        if changed:
            pending.append((path, b''.join(lines), sum(changed.values())))
    if apply:
        for path, data, count in pending:
            path.write_bytes(data)
            print(f'{path.name}: applied {count}')


if __name__ == '__main__':
    main()
