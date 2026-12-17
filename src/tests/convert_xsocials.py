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
        identity = f'record {len(result) + 1}'
        for key in FIELDS:
            line = data.count(b'\n', 0, pos) + 1
            lines[key] = line
            end = data.find(b'~', pos)
            if end < 0 or not re.match(rb'[ \t]*\r?\n', data[end+1:]):
                raise ValueError(f'{identity} line {line}: invalid {key} delimiter')
            raw = data[pos:end]
            if re.search(rb'(?m)^\s*[+-]?\d+(?:[ \t]+[+-]?\d+){6}[ \t]*\r?$', raw):
                raise ValueError(f'{identity} line {line}: {key} missing tilde before metadata')
            fields[key] = raw.decode('latin1')
            pos = data.index(b'\n', end) + 1
            if key == 'Name':
                name = fields[key].lower()
                if (not name or len(raw) >= 2048 or re.search(rb'[\x00-\x20\x7f\xff$]', raw)
                        or re.search(r'\s', name) or name in names):
                    raise ValueError(f'{identity} line {line}: invalid or duplicate Name')
                identity += f' ({name})'
                names.add(name)
            elif not raw:
                issues.append(f'empty {key}')
            elif raw[:1].isspace() or re.search(rb'\r(?!\n)', raw):
                issues.append(f'lossy whitespace {key}')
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
        required = ['CharNoArg']
        if fields['OthersAuto']:
            required.append('CharAuto')
        if any(fields[key] for key in FIELDS[3:6]):
            required.extend(FIELDS[3:6])
        issues.extend(f'missing required {key}' for key in required if not fields[key])
        if name in commands: issues.append('local command overlap')
        if name in ordinary: issues.append('ordinary social overlap')
        line = data.count(b'\n', 0, pos) + 1
        raw, sep, _ = data[pos:].partition(b'\n')
        values = re.split(rb'[ \t]+', raw.removesuffix(b'\r').strip(b' \t'))
        if len(values) != len(META):
            raise ValueError(f'{identity} line {line}: metadata requires seven integers')
        for key, value in zip(META, values):
            if not re.fullmatch(rb'[+-]?\d+', value) or not -2147483648 <= int(value) <= 2147483647:
                raise ValueError(f'{identity} line {line}: invalid metadata {key}')
        pos += len(raw) + len(sep)
        result.append(dict(lines=lines, metadata_line=line, fields=fields, metadata=dict(zip(META, map(int, values))),
                           review=issues, activation='blocked: review all legacy metadata'))
    if not result:
        raise ValueError('no legacy records found')
    return dict(declared=int(count[1]), actual=len(result), count_line=data.count(b'\n', 0, start)+1,
                sha256=hashlib.sha256(data).hexdigest(), preamble=data[:start].decode('latin1'),
                source_table=data[start:].decode('latin1'), records=result)


def native_review(report, approval, commands=(), ordinary=(), existing=()):
    """Render only explicitly reviewed rows; never write to the active registry."""
    if (not isinstance(approval, dict) or approval.get('sha256') != report['sha256']
            or approval.get('metadata_reviewed') is not True or approval.get('rights_reviewed') is not True):
        raise ValueError('source digest, rights and legacy metadata review required')
    names = approval.get('names')
    if (not isinstance(names, list) or not names or not all(isinstance(n, str) for n in names)
            or len(set(names)) != len(names)):
        raise ValueError('expected a nonempty list of unique exact names')
    selected = set(names)
    chunks = []
    for row in report['records']:
        fields = row['fields']
        if fields['Name'] not in selected:
            continue
        selected.remove(fields['Name'])
        chunks.append('#SOCIAL\n')
        for key in FIELDS:
            value = fields[key]
            if not value:
                continue
            if value[0].isspace() or re.search(r'\r(?!\n)', value):
                raise ValueError(f'{fields["Name"]} line {row["lines"][key]}: lossy whitespace {key}')
            chunks.append(f'{key} {value}~\n')
        chunks.append('End\n\n')
    if selected:
        raise ValueError('unknown review selection')
    data = (''.join(chunks) + '#END\n').encode('latin1')
    actual, errors, _ = validate(data, set(existing) | set(ordinary), commands, extended=True)
    if errors or len(actual) != len(names):
        raise ValueError('invalid native selection: ' + '; '.join(errors))
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--review', action='store_true', help='write a private review JSON, never a deployable registry')
    parser.add_argument('--native-review', type=Path, metavar='APPROVAL_JSON')
    args = parser.parse_args()
    try:
        report = convert(args.source.read_bytes(), command_table(), validate(PRODUCTION.read_bytes())[0])
        print('declared={declared} actual={actual} count_line={count_line} sha256={sha256}'.format(**report))
        if report['actual'] != report['declared']:
            print('WARNING: stale declared count; parsed to EOF')
        issues = Counter(issue.split(':')[0] for row in report['records'] for issue in row['review'])
        print('review findings:', dict(sorted(issues.items())))
        print('all records blocked for metadata review:', ', '.join(META))
        if args.review or args.native_review:
            folder = ROOT/'doc/xsocial-review'
            if folder.resolve() != folder: raise ValueError('redirected review directory')
            folder.mkdir(exist_ok=True)
        if args.native_review:
            from validate_socials import XPRODUCTION
            approval = json.loads(args.native_review.read_text(encoding='utf8'))
            data = native_review(report, approval, command_table(), validate(PRODUCTION.read_bytes())[0],
                                 validate(XPRODUCTION.read_bytes(), extended=True)[0])
            with (folder/'candidate.dat').open('xb') as fp:
                fp.write(data)
        if args.review:
            with (folder/'converted.json').open('x', encoding='ascii') as fp:
                json.dump(report, fp, indent=2, sort_keys=True, ensure_ascii=True)
                fp.write('\n')
    except (ValueError, OSError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
