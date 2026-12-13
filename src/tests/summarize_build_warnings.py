"""Read GCC/Clang build logs, never run a build."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path


def summarize(text):
    text = re.sub(r'\x1b\[[0-9;]*[mK]', '', text)
    warnings, files, macros, locations = Counter(), Counter(), Counter(), set()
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
            warnings[group[1] if group else 'uncategorized'] += 1
            files[path] += 1
            locations.add((path, row, col))
        elif current == 'warning' and 'note:' in line:
            match = re.search(r'(?:expansion|definition) of macro [‘\'"`]([\w]+)', line)
            if match and match[1] not in seen:
                macros[match[1]] += 1
                seen.add(match[1])
    return dict(warnings=sum(warnings.values()), errors=errors, unique_locations=len(locations),
                categories=dict(warnings.most_common()), files=dict(files.most_common()),
                macros=dict(macros.most_common()), WAIT_STATE=macros['WAIT_STATE'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', type=Path)
    for log in parser.parse_args().logs:
        print(json.dumps({str(log): summarize(log.read_text(errors='replace'))}, indent=2))
