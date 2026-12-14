"""Read GCC/Clang build logs, never run a build."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path

ANSI = re.compile(r'\x1b\[[0-9;]*[mK]')
DIAGNOSTIC = re.compile(r'^(.*?):(?:(\d+):(?:(\d+):)?)?\s*(warning|fatal error|error):\s*(.*)', re.I)
FAILURE = re.compile(r'\b(?:undefined reference to|multiple definition of|unresolved external symbol|linker command failed|cannot find -l|relocation truncated|ld returned \d+ exit status)\b|(?:^|/)(?:ld(?:\.\w+)?|collect2): (?!warning:|note:)(?:.*(?:cannot find|cannot open|not found|unrecognized|failed|invalid|file format|no such file))|^\s*(?:g?make(?:\[\d+\])?: .*?\*\*\*|[^:]+:\d+: \*\*\*|(?:fatal )?error:)', re.I)
EXIT = re.compile(r'^\[build-summary\] make exit: (-?\d+)$')


def error_line(line):
    line = ANSI.sub('', line)
    diagnostic = DIAGNOSTIC.match(line)
    if diagnostic:
        return diagnostic[4].lower() != 'warning'
    return 'note:' not in line and bool(FAILURE.search(line))


def summarize(text):
    text = ANSI.sub('', text)
    warnings, files, macros, locations = Counter(), Counter(), Counter(), set()
    by_file, messages, examples = {}, Counter(), {}
    diagnostics = set()
    errors = failures = 0
    current = status = None
    seen = set()
    for line in text.splitlines():
        stamp = EXIT.match(line)
        if stamp:
            status = int(stamp[1])
            continue
        diagnostic = DIAGNOSTIC.match(line)
        if diagnostic:
            path, row, col, kind, body = diagnostic.groups()
            current = kind.lower()
            seen.clear()
            if row:
                diagnostics.add((path, row, col))
            if current != 'warning':
                errors += 1
                continue
            group = re.search(r'\[(-W[^]]+)\]\s*$', body)
            category = group[1] if group else 'uncategorized'
            examples.setdefault(category, ':'.join(x for x in (path, row, col) if x))
            warnings[category] += 1
            by_file.setdefault(path, Counter())[category] += 1
            messages[body] += 1
            files[path] += 1
            locations.add((path, row, col))
        elif error_line(line):
            failures += 1
            current = None
        elif current == 'warning' and 'note:' in line:
            match = re.search(r'(?:(?:expansion|definition) of|expanded from) macro [‘\'"`]([\w]+)', line)
            if match and match[1] not in seen:
                macros[match[1]] += 1
                seen.add(match[1])
    marker = 'Done Compiling 6dragons' in text
    outcome = ('failed' if errors or failures or status not in (None, 0) else
               'succeeded' if status == 0 else 'completion marker only' if marker else 'unknown')
    return dict(warnings=sum(warnings.values()), errors=errors, unique_locations=len(locations),
                diagnostic_locations=len(diagnostics), other_failure_lines=failures, examples=examples,
                categories=dict(warnings.most_common()), files=dict(files.most_common()),
                macros=dict(macros.most_common()), WAIT_STATE=macros['WAIT_STATE'],
                by_file={path: dict(sorted(counts.items())) for path, counts in sorted(by_file.items())},
                frequent_messages=dict(messages.most_common(10)), completion_marker=marker,
                make_exit=status, build_status=outcome)


def compare(result, base):
    result['delta'] = {key: result[key] - base[key] for key in ('warnings', 'errors', 'unique_locations')}
    for group, field in [('categories', 'category_delta'), ('files', 'file_delta')]:
        result[field] = {key: result[group].get(key, 0) - base[group].get(key, 0)
                         for key in sorted(result[group].keys() | base[group].keys())}
    result['new_categories'] = sorted(result['categories'].keys() - base['categories'].keys())


def human(result, log):
    lines = [f"Build: {result['build_status']} (make exit: {result['make_exit'] if result['make_exit'] is not None else 'not captured'})",
             f"Warnings: {result['warnings']}  Errors: {result['errors']}  Other failure lines: {result['other_failure_lines']}  Unique diagnostic locations: {result['diagnostic_locations']}"]
    for group in ('categories', 'files', 'macros'):
        if not result[group]:
            continue
        lines.append(f'Top {group}:')
        for key, count in list(result[group].items())[:10]:
            example = '  ' + result['examples'][key] if group == 'categories' else ''
            lines.append(f'  {count:6}  {key}{example}')
    if 'delta' in result:
        lines.append(f"Warning change (current - baseline): {result['delta']['warnings']:+d}")
        lines.append('New categories: ' + (', '.join(result['new_categories']) or 'none'))
        for key, count in sorted(result['file_delta'].items(), key=lambda pair: -abs(pair[1]))[:10]:
            if count:
                lines.append(f'  {count:+6}  {key}')
    lines.append(f'Full log: {Path(log).absolute()}')
    return '\n'.join(lines)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('logs', nargs='+', type=Path)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--human', action='store_true')
    args = parser.parse_args()
    base = summarize(args.baseline.read_text(errors='replace')) if args.baseline else None
    for log in args.logs:
        result = summarize(log.read_text(errors='replace'))
        if base:
            compare(result, base)
        print(human(result, log) if args.human else json.dumps({str(log): result}, indent=2))
