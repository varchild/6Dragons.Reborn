"""Owner-only make runner. Retain a new, byte-preserving combined log on every run."""
import argparse
from datetime import datetime, timezone
import os
from pathlib import Path
import re
import subprocess
import sys
from summarize_build_warnings import compare, error_line, human, summarize

ROOT = Path(__file__).resolve().parents[2]


def capture(process, stream, verbose=False):
    failure = None
    count = 0
    for raw in process.stdout:
        if failure is None:
            try:
                if stream.write(raw) != len(raw):
                    raise OSError('short log write')
            except OSError as exc:
                failure = exc
                print(f'Log error: {exc}; forwarding remaining output', file=sys.stderr)
        line = raw.decode('utf-8', 'replace').rstrip('\r\n')
        if verbose or failure or error_line(line) or re.match(r'^\s*(?:LINK|GEN|TEST)\s', line):
            print(line, flush=True)
        elif re.match(r'^\s*CXX\s', line):
            count += 1
            if count == 1 or count % 20 == 0:
                print(f'[{count}] {line.strip()}', flush=True)
    code = process.wait()
    if failure is None:
        try:
            stamp = f'\n[build-summary] make exit: {code}\n'.encode()
            if stream.write(stamp) != len(stamp):
                raise OSError('short status write')
            stream.flush()
        except OSError as exc:
            failure = exc
    return code, failure


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--log', type=Path)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--force', action='store_true')
    parser.add_argument('--mode', choices=('normal', 'debug', 'sanitize'), default='normal')
    parser.add_argument('-j', '--jobs', type=int, default=1)
    parser.add_argument('--verbose', action='store_true', help='make V=1 and stream all output')
    args = parser.parse_args(argv)
    if args.jobs < 1:
        parser.error('jobs must be positive')
    stamp = datetime.now(timezone.utc).strftime('%Y%m%d-%H%M%S-%f')
    log = args.log or ROOT / f'build-warnings-{args.mode}-{stamp}.log'
    command = ['make', '-C', 'src', f'-j{args.jobs}', f'MODE={args.mode}']
    if args.force:
        command.append('-B')
    if args.verbose:
        command.append('V=1')
    command.append('all')
    code = None
    try:
        base = summarize(args.baseline.read_text(errors='replace')) if args.baseline else None
        with log.open('xb', buffering=0) as stream:
            print('Capturing:', log.absolute(), flush=True)
            with subprocess.Popen(command, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as process:
                code, failure = capture(process, stream, args.verbose)
            if failure:
                raise failure
            os.fsync(stream.fileno())
        result = summarize(log.read_text(errors='replace'))
        if base:
            compare(result, base)
        print(human(result, log))
    except OSError as exc:
        print(f'Build capture failed: {exc}; make exit: {code}', file=sys.stderr)
        if not code:
            return 1
    return code if code >= 0 else 128 - code


if __name__ == '__main__':
    raise SystemExit(main())
