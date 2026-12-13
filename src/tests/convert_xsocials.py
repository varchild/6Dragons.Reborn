"""Audit the delimited legacy table. Embedded source is never interpreted."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
from validate_socials import ROOT, TEMPLATE, OUTPUT, expansion, command_table, validate, PRODUCTION

FIELDS = 'Name CharNoArg OthersNoArg CharFound OthersFound VictFound CharAuto OthersAuto'.split()
META = 'gender stage position self other extra chance'.split()
MARKER = re.compile(rb'(?im)^/\*This is the data-file xsocials\.dat[^\n]*\*/[ \t]*\r?\n')


def convert(data, commands=(), ordinary=()):
    marks = list(MARKER.finditer(data))
    if len(marks) > 1:
        raise ValueError('multiple table markers')
    start = marks[0].end() if marks else 0
    count = re.compile(rb'[ \t]*([0-9]+)[ \t]*\r?\n').match(data, start)
    if not count:
        raise ValueError('expected standalone count first or explicit xsocials.dat table marker')
    pos = count.end()
    result, names = [], set()
    while pos < len(data):
        blank = re.compile(rb'[ \t]*\r?\n').match(data, pos)
        if blank:
            pos = blank.end()
            continue
        fields, lines, issues = {}, {}, []
        for key in FIELDS:
            line = data.count(b'\n', 0, pos) + 1
            lines[key] = line
            end = data.find(b'~', pos)
            if end < 0 or not re.match(rb'[ \t]*\r?\n', data[end+1:]):
                raise ValueError(f'line {line}: invalid {key} delimiter')
            raw = data[pos:end]
            if re.search(rb'(?m)^\s*[+-]?\d+(?:[ \t]+[+-]?\d+){6}[ \t]*\r?$', raw):
                raise ValueError(f'line {line}: missing tilde before metadata')
            fields[key] = raw.decode('latin1')
            pos = data.index(b'\n', end) + 1
            if not raw:
                issues.append(f'empty {key}')
            if key != 'Name':
                text = fields[key].replace('\r','').replace('\n','\n\r')
                if len(text) > TEMPLATE:
                    issues.append(f'overlong {key}')
                if re.search(rb'[\x00-\x08\x0b\x0c\x0e-\x1f\x7f\xff]', raw):
                    issues.append(f'control byte {key}')
                try:
                    if expansion(text, not key.endswith('NoArg')) > OUTPUT:
                        issues.append(f'expansion risk {key}')
                except ValueError as exc:
                    issues.append(f'{key}: {exc}')
        name = fields['Name'].lower()
        if not name or re.search(r'\s', name) or name in names:
            raise ValueError(f'line {lines["Name"]}: invalid or duplicate identity')
        names.add(name)
        if name in commands: issues.append('local command overlap')
        if name in ordinary: issues.append('ordinary social overlap')
        line = data.count(b'\n', 0, pos) + 1
        raw, sep, _ = data[pos:].partition(b'\n')
        values = raw.split()
        if len(values) != 7 or not all(re.fullmatch(rb'[+-]?\d+', v) and -2147483648 <= int(v) <= 2147483647 for v in values):
            raise ValueError(f'line {line}: expected seven signed 32-bit integers')
        pos += len(raw) + len(sep)
        result.append(dict(lines=lines, metadata_line=line, fields=fields, metadata=dict(zip(META, map(int, values))),
                           review=issues, activation='blocked: review all legacy metadata'))
    return dict(declared=int(count[1]), actual=len(result), count_line=data.count(b'\n', 0, start)+1,
                sha256=hashlib.sha256(data).hexdigest(), preamble=data[:start].decode('latin1'),
                source_table=data[start:].decode('latin1'), records=result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--review', action='store_true', help='write a private review JSON, never a deployable registry')
    args = parser.parse_args()
    try:
        report = convert(args.source.read_bytes(), command_table(), validate(PRODUCTION.read_bytes())[0])
        print('declared={declared} actual={actual} count_line={count_line}'.format(**report))
        if report['actual'] != report['declared']:
            print('WARNING: stale declared count; parsed to EOF')
        issues = Counter(issue.split(':')[0] for row in report['records'] for issue in row['review'])
        print('review findings:', dict(sorted(issues.items())))
        print('all records blocked for metadata review:', ', '.join(META))
        if args.review:
            folder = ROOT/'doc/xsocial-review'
            if folder.resolve() != folder: raise ValueError('redirected review directory')
            folder.mkdir(exist_ok=True)
            with (folder/'converted.json').open('x', encoding='ascii') as fp:
                json.dump(report, fp, indent=2, sort_keys=True, ensure_ascii=True)
                fp.write('\n')
    except (ValueError, OSError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
