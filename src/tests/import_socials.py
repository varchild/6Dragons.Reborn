"""Offline native social preparation. Never writes the live social table."""
import argparse
import os
import re
import tempfile
from pathlib import Path
from validate_socials import ROOT, PRODUCTION, XPRODUCTION, command_table, expansion, validate

STAGE = ROOT / 'doc/social-import'


def convert_native(data):
    # External adapters must eventually return native bytes; none are assumed.
    return data.replace(b'\n\r', b'\n').replace(b'\r\n', b'\n').replace(b'\r', b'\n')


def parse(data, commands, production, extended=False):
    records = {}
    _, errors, _ = validate(data, commands=commands, records=records, production=production, extended=extended)
    if errors:
        raise ValueError('; '.join(errors))
    return records


def prepare(original, candidate, commands, extended=False):
    old = parse(original, commands, True, extended)
    incoming = parse(convert_native(candidate), {}, False, extended)
    other = PRODUCTION if extended else XPRODUCTION
    if other.exists():
        other_names, errors, _ = validate(other.read_bytes(), extended=not extended)
        if errors:
            raise ValueError('invalid other social registry')
        if (old.keys() | incoming.keys()) & other_names:
            raise ValueError('ordinary social collision' if extended else 'private social collision')
    additions, identical = {}, []
    for name, record in sorted(incoming.items()):
        if name in old:
            if dict(old[name], name=name) != dict(record, name=name):
                raise ValueError(f'{name}: conflicting existing social; resolve manually')
            identical.append(name)
        elif name in commands:
            raise ValueError(f'{name}: command collision')
        else:
            additions[name] = record
    end = re.search(rb'(?im)^#END\s*\Z', original)
    if not end:
        raise ValueError('missing standalone production #END')
    buf = bytearray(original[:end.start()])
    fields = 'Name CharNoArg OthersNoArg CharFound OthersFound VictFound CharAuto OthersAuto'.split()
    for record in additions.values():
        buf.extend(b'#SOCIAL\n')
        for field in fields:
            if field.lower() in record:
                text = record[field.lower()].replace('\r', '')
                buf.extend(f'{field:<12}{text}~\n'.encode('latin1'))
        buf.extend(b'End\n\n')
    merged = bytes(buf) + original[end.start():]
    after = parse(merged, commands, True, extended)
    if after != {**old, **additions}:
        raise ValueError('merged collection did not round trip')
    return merged, len(old), len(after), identical


def publish(merged, commands, extended=False):
    # Only publish a review artifact. Do not replace an earlier different review.
    STAGE.mkdir(exist_ok=True)
    if STAGE.resolve() != STAGE:
        raise ValueError('refusing redirected review directory')
    target = STAGE / ('xsocials.dat' if extended else 'socials.dat')
    if target.exists():
        if target.read_bytes() != merged:
            raise ValueError('archive the previous review artifact first')
        return target
    with tempfile.NamedTemporaryFile(dir=STAGE) as temp:
        temp.write(merged)
        temp.flush()
        os.fsync(temp.fileno())
        saved = Path(temp.name).read_bytes()
        if saved != merged:
            raise ValueError('incomplete staged write')
        parse(saved, commands, True, extended)
        os.link(temp.name, target)  # atomic no-clobber publication
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--xsocials', action='store_true')
    parser.add_argument('--apply', action='store_true', help='publish merged review artifact only')
    args = parser.parse_args()
    try:
        if args.candidate.samefile(PRODUCTION) or (XPRODUCTION.exists() and args.candidate.samefile(XPRODUCTION)):
            raise ValueError('supply a separate candidate')
        commands = command_table()
        original = (XPRODUCTION if args.xsocials else PRODUCTION).read_bytes()
        merged, before, after, identical = prepare(original, args.candidate.read_bytes(), commands, args.xsocials)
        rows = parse(merged, commands, True, args.xsocials)
        values = [(v, not k.endswith('noarg')) for r in rows.values() for k, v in r.items() if k != 'name']
        if not values: values = [('', False)]
        sizes = [expansion(v, target) for v, target in values]
        print(f'before={before} added={after-before} after={after} identical={identical}')
        print(f'max stored={max(len(v) for v, _ in values)} estimated expanded={max(sizes)} '
              f'max substitutions={max(v.count("$") for v, _ in values)}')
        print(f'conservative independent bounds: ANSI={10*max(sizes)} MXP={6*max(sizes)} bytes before CRLF')
        if args.apply:
            print('Review only:', publish(merged, commands, args.xsocials))
        else:
            print('Dry run; nothing written.')
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
