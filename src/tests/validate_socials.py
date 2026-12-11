"""Dry-run native socials.dat validation. No imports or writes."""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PRODUCTION = ROOT / 'system/socials.dat'
FIELDS = set('name charnoarg othersnoarg charfound othersfound victfound charauto othersauto'.split())


def expansion(text, target, name_bytes=64):
    size = 0
    for token in re.findall(r'\$.?|[^$]+', text, re.S):
        if not token.startswith('$'):
            size += len(token)
        elif len(token) != 2 or token[1] not in 'nNiemqsIEMQS':
            raise ValueError(f'unsupported substitution {token!r}')
        elif not target and token[1] in 'NiIEMS':
            raise ValueError(f'missing target for {token}')
        else:
            size += name_bytes if token[1] in 'nNiI' else 5
    return size


def validate(data, existing=(), commands=()):
    # Latin-1 maps each source byte to one character, including UTF-8 input.
    text = data.decode('latin1').replace('\r', '')
    names, errors, longest = set(), [], (0, '', '')
    record = None
    pos = 0
    while True:
        match = re.compile(r'\s*(\S+)').match(text, pos)
        if not match:
            errors.append('missing End or #END')
            break
        key, pos = match[1].lower(), match.end()
        if key.startswith('*'):
            pos = text.find('\n', pos)
            if pos < 0:
                errors.append('missing #END')
                break
            continue
        if record is None and key == '#end':
            if text[pos:].strip():
                errors.append('data after #END')
            break
        if record is None and key == '#social':
            record = {}
            continue
        if record is None or key not in FIELDS | {'end'}:
            errors.append(f'unexpected {key!r} or missing record terminator at byte {pos}')
            break
        if key != 'end':
            end = text.find('~', pos)
            if end < 0 or re.search(r'(?im)^\s*(?:#social|#end|end|charnoarg|othersnoarg|charfound|othersfound|victfound|charauto|othersauto|name)(?:\s|$)', text[pos:end]):
                errors.append(f'{record.get("name", "?")} {key}: missing tilde')
                break
            if key in record:
                errors.append(f'duplicate field {key}')
            value = text[pos:end].lstrip(' \t\n\v\f').replace('\n', '\n\r')
            if not value or '\0' in value:
                errors.append(f'empty or invalid {key}')
            record[key], pos = value, end + 1
            continue
        name = record.get('name', '').lower()
        if not name or len(name) >= 2048 or re.search(r'\s', name):
            errors.append(f'invalid name {name!r}')
        if name in names or name in existing:
            errors.append(f'{name}: duplicate or existing social')
        if name in commands:
            errors.append(f'{name}: command collision')
        names.add(name)
        for group in ({'charnoarg', 'othersnoarg'}, {'charfound', 'othersfound', 'victfound'}, {'charauto', 'othersauto'}):
            if ('charnoarg' in group or group.intersection(record)) and not group.issubset(record):
                errors.append(f'{name}: missing {sorted(group - record.keys())}')
        for field, value in record.items():
            if field == 'name':
                continue
            longest = max(longest, (len(value), name, field))
            if len(value) > 8192:
                errors.append(f'{name} {field}: over template limit')
            try:
                if expansion(value, not field.endswith('noarg')) > 16384:
                    errors.append(f'{name} {field}: expansion risk at 64-byte names')
            except ValueError as exc:
                errors.append(f'{name} {field}: {exc}')
        record = None
    return names, errors, longest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('candidate', nargs='?', type=Path, default=PRODUCTION)
    args = parser.parse_args()
    existing = () if args.candidate.resolve() == PRODUCTION.resolve() else validate(PRODUCTION.read_bytes())[0]
    commands = set(re.findall(r'^Name\s+([^~\n]+)~', (ROOT / 'system/commands.dat').read_text('latin1'), re.M | re.I))
    names, errors, longest = validate(args.candidate.read_bytes(), existing, {s.lower() for s in commands})
    print(f'Dry run: {len(names)} names; longest (bytes, social, field): {longest}; findings: {len(errors)}')
    for error in errors:
        print(error)
    return int(bool(errors))


if __name__ == '__main__':
    raise SystemExit(main())
