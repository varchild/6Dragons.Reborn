"""Offline only: reproduce a reviewed merge or restore a pinned backup. Dry run by default."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import tempfile

from convert_xsocials import convert, native_review
from import_socials import STAGE, parse, prepare
from validate_socials import ROOT, PRODUCTION, XPRODUCTION, command_table


def digest(data):
    return hashlib.sha256(data).hexdigest()


def checked(data, commands):
    ordinary = parse(PRODUCTION.read_bytes(), commands, True)
    private = parse(data, commands, True, True)
    if ordinary.keys() & private.keys():
        raise ValueError('ordinary social collision')
    return private


def reproduce(original, source, manifest, candidate, reviewed, commands):
    existing = checked(original, commands)
    ordinary = parse(PRODUCTION.read_bytes(), commands, True)
    report = convert(source, commands, ordinary)
    if native_review(report, manifest, commands, ordinary, existing) != candidate:
        raise ValueError('candidate differs from approved source')
    merged, _, _, _ = prepare(original, candidate, commands, True)
    if merged != reviewed:
        raise ValueError('stale or modified merge; review again')
    return merged


def publish(live, original, replacement, commands, expected, deploy=False):
    if live.resolve() != live or not live.is_file():
        raise ValueError('expected regular, non-redirected registry')
    before = checked(original, commands)
    after = checked(replacement, commands)
    pair = (digest(original), digest(replacement))
    if original == replacement:
        raise ValueError('no change')
    if expected and tuple(expected) != pair:
        raise ValueError('registry or proposed bytes differ from reviewed fingerprints')
    if live.read_bytes() != original:
        raise ValueError('registry changed since review')
    print(f'before={len(before)} after={len(after)} current={pair[0]} proposed={pair[1]}')
    if not deploy:
        print('Dry run; nothing written.')
        return None
    if not expected:
        raise ValueError('--deploy requires --expect CURRENT PROPOSED from independent review')
    # The server and other writers must be stopped. Never reuse a backup name.
    temp = tempfile.NamedTemporaryFile(dir=live.parent, prefix='.xsocials-', delete=False)
    staged = Path(temp.name)
    try:
        with temp:
            temp.write(replacement)
            temp.flush()
            os.fsync(temp.fileno())
        if staged.read_bytes() != replacement:
            raise ValueError('staged bytes differ')
        backup = live.with_name(live.name + '.' + pair[0] + '.bak')
        os.link(live, backup)
        print('Backup:', backup)
        if backup.read_bytes() != original or live.read_bytes() != original:
            raise ValueError('live registry changed before publication')
        os.replace(staged, live)
        try:
            current = live.read_bytes()
            if current != replacement or checked(current, commands) != after:
                raise ValueError('published registry differs')
            directory = os.open(live.parent, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(directory)
            finally:
                os.close(directory)
        except (OSError, ValueError) as exc:
            raise ValueError(f'publication occurred; keep server stopped and verify or roll back using {backup}: {exc}') from exc
        print('Published and revalidated.')
        return backup
    finally:
        staged.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--source', type=Path)
    mode.add_argument('--rollback', type=Path, help='previous digest-named backup')
    parser.add_argument('--approval', type=Path)
    parser.add_argument('--expect', nargs=2, metavar=('CURRENT', 'PROPOSED'))
    parser.add_argument('--deploy', action='store_true')
    args = parser.parse_args()
    try:
        commands = command_table()
        original = XPRODUCTION.read_bytes()
        if args.rollback:
            replacement = args.rollback.read_bytes()
            backup = XPRODUCTION.with_name(XPRODUCTION.name + '.' + digest(replacement) + '.bak')
            if args.approval or args.rollback.absolute() != backup or backup.is_symlink():
                raise ValueError('use original unmodified digest-named backup only')
        else:
            if not args.approval:
                raise ValueError('--source requires --approval')
            replacement = reproduce(original, args.source.read_bytes(), json.loads(args.approval.read_text('utf8')),
                                    (ROOT/'doc/xsocial-review/candidate.dat').read_bytes(),
                                    (STAGE/'xsocials.dat').read_bytes(), commands)
        publish(XPRODUCTION, original, replacement, commands, args.expect, args.deploy)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
