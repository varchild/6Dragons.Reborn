"""Dry-run native socials.dat validation. No imports or writes."""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PRODUCTION = ROOT / 'system/socials.dat'
XPRODUCTION = ROOT / 'system/xsocials.dat'
FIELDS = set('name charnoarg othersnoarg charfound othersfound victfound charauto othersauto'.split())


def limit(name):
    header = (ROOT / 'src/h/social_limits.h').read_text()
    return int(re.search(rf'\bMAX_SOCIAL_{name}_BYTES\s*=\s*(\d+);', header)[1])


TEMPLATE, OUTPUT = limit('TEMPLATE'), limit('OUTPUT')
# Local commands win in interp.c; channels.c independently resolves @social.
CHANNEL_PAIRS = {'beckon': 'do_beckon', 'gratz': 'do_gratz'}


def command_table():
    text = (ROOT / 'system/commands.dat').read_text('latin1')
    result = {}
    for block in text.split('#COMMAND')[1:]:
        name = re.search(r'^Name\s+([^~\n]+)~', block, re.M | re.I)
        code = re.search(r'^Code\s+(\S+)', block, re.M | re.I)
        if not name:
            raise ValueError('invalid command entry')
        result[name[1].lower()] = code[1] if code else ''
    return result


def expansion(text, target, name_bytes=64):
    size = 0
    for token in re.findall(r'\$.?|[^$]+', text, re.S):
        if not token.startswith('$'):
            size += len(token)
        elif len(token) != 2 or token[1] not in 'nNiemqsIEMQS':
            raise ValueError(f'unsupported substitution {token!r}')
        elif not target and token[1] in 'NiIEMSQ':
            raise ValueError(f'missing target for {token}')
        else:
            size += name_bytes if token[1] in 'nNiI' else 5
    return size


def validate(data, existing=(), commands=(), *, records=None, production=False, extended=False):
    # Latin-1 maps each source byte to one character, including UTF-8 input.
    text = data.decode('latin1').replace('\r', '')
    if re.search(rb'[\x00-\x08\x0b\x0c\x0e-\x1f\x7f\xff]', data):
        return set(), ['unsupported control byte'], (0, '', '')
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
            if end < 0 or re.search(r'(?im)\n[ \t]*(?:#social|#end|end|charnoarg|othersnoarg|charfound|othersfound|victfound|charauto|othersauto|name)(?:\s|$)', text[pos:end]):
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
        if (not name or len(name) >= 2048 or re.search(r'\s', name)
                or '$' in name or (extended and name in {'list','save','/cancel'})):
            errors.append(f'invalid name {name!r}')
        if name in names or name in existing:
            errors.append(f'{name}: duplicate or existing social')
        if name in commands and not (production and not extended and name in CHANNEL_PAIRS and commands[name] == CHANNEL_PAIRS[name]):
            errors.append(f'{name}: command collision')
        names.add(name)
        if records is not None:
            records[name] = record
        if extended and ('charnoarg' not in record or ('othersauto' in record and 'charauto' not in record)):
            errors.append(f'{name}: missing actor field')
        groups = [{'charfound', 'othersfound', 'victfound'}]
        if not extended:
            groups += [{'charnoarg', 'othersnoarg'}, {'charauto', 'othersauto'}]
        for group in groups:
            if ('charnoarg' in group or group.intersection(record)) and not group.issubset(record):
                errors.append(f'{name}: missing {sorted(group - record.keys())}')
        for field, value in record.items():
            if field == 'name':
                continue
            longest = max(longest, (len(value), name, field))
            if len(value) > TEMPLATE:
                errors.append(f'{name} {field}: over template limit')
            try:
                if expansion(value, not field.endswith('noarg')) > OUTPUT:
                    errors.append(f'{name} {field}: expansion risk at 64-byte names')
            except ValueError as exc:
                errors.append(f'{name} {field}: {exc}')
        record = None
    return names, errors, longest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('candidate', nargs='?', type=Path)
    parser.add_argument('--xsocials', action='store_true')
    args = parser.parse_args()
    base = XPRODUCTION if args.xsocials else PRODUCTION
    path = args.candidate or base
    production = path.resolve() == base.resolve()
    existing = () if production else validate(base.read_bytes(), extended=args.xsocials)[0]
    commands = command_table()
    names, errors, longest = validate(path.read_bytes(), existing, commands, production=production, extended=args.xsocials)
    other = PRODUCTION if args.xsocials else XPRODUCTION
    if other.exists():
        for name in sorted(names & validate(other.read_bytes(), extended=not args.xsocials)[0]):
            errors.append(f'{name}: cross-registry social collision')
    if production and not args.xsocials:
        for name in sorted(names & CHANNEL_PAIRS.keys()):
            if commands.get(name) == CHANNEL_PAIRS[name]:
                print(f'{name}: local {commands[name]}, channel @{name}')
    print(f'Dry run: {len(names)} names; longest (bytes, social, field): {longest}; findings: {len(errors)}')
    for error in errors:
        print(error)
    return int(bool(errors))


if __name__ == '__main__':
    raise SystemExit(main())
