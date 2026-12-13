"""Read GCC/Clang build logs, never run a build."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path


def summarize(text):
    text = re.sub(r'\x1b\[[0-9;]*[mK]', '', text)
    warnings, files, macros, locations = Counter(), Counter(), Counter(), set()
    by_file, messages = {}, Counter()
    errors = 0
    current = None
    seen = set()
    for line in text.splitlines():
        diagnostic = re.match(r'^(.*?):(?:(\d+):(?:(\d+):)?)?\s*(warning|fatal error|error):\s*(.*)', line)
        if diagnostic:
            path, row, col, kind, body = diagnostic.groups()
            current = kind
            seen.clear()
            if kind != 'warning':
                errors += 1
                continue
            group = re.search(r'\[(-W[^]]+)\]\s*$', body)
            category = group[1] if group else 'uncategorized'
            warnings[category] += 1
            by_file.setdefault(path, Counter())[category] += 1
            messages[body] += 1
            files[path] += 1
            locations.add((path, row, col))
        elif current == 'warning' and 'note:' in line:
            match = re.search(r'(?:expansion|definition) of macro [‘\'"`]([\w]+)', line)
            if match and match[1] not in seen:
                macros[match[1]] += 1
                seen.add(match[1])
    return dict(warnings=sum(warnings.values()), errors=errors, unique_locations=len(locations),
                categories=dict(warnings.most_common()), files=dict(files.most_common()),
                macros=dict(macros.most_common()), WAIT_STATE=macros['WAIT_STATE'],
                by_file={path: dict(sorted(counts.items())) for path, counts in sorted(by_file.items())},
                frequent_messages=dict(messages.most_common(10)),
                completion_marker='Done Compiling 6dragons' in text)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', type=Path)
    parser.add_argument('--baseline', type=Path)
    args = parser.parse_args()
    base = summarize(args.baseline.read_text(errors='replace')) if args.baseline else None
    for log in args.logs:
        result = summarize(log.read_text(errors='replace'))
        if base:
            result['delta'] = {key: result[key] - base[key] for key in ('warnings', 'errors', 'unique_locations')}
            result['category_delta'] = {key: result['categories'].get(key, 0) - base['categories'].get(key, 0)
                                        for key in sorted(result['categories'].keys() | base['categories'].keys())}
        print(json.dumps({str(log): result}, indent=2))
