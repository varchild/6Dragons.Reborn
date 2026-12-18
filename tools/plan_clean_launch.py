"""Read-only plan for an empty category model, never a live data tree."""
import argparse
import json
import os
from pathlib import Path

CATEGORIES = {
    'characters': ('reset', 'isolate saves, character possessions and recovery copies'),
    'accounts': ('preserve', 'retain credentials and instance key; no account reset'),
    'membership': ('reconcile', 'verify ownership links, intents, reservations and pending authorization'),
    'corpses': ('reconcile', 'identify character property before reset'),
    'world': ('preserve', 'retain coordinated public definitions and identity epoch'),
    'auction': ('reconcile', 'settle escrow before last save'),
    'property': ('owner decision', 'separate personal housing, vaults and bank assets from world property'),
    'organizations': ('owner decision', 'resolve clan, council, city, staff and builder references'),
    'staff': ('owner decision', 'approve first staff provisioning and protected recovery access'),
    'operations': ('owner decision', 'scores, boards, moderation, logs and retention schedule')}
MARKER = 'synthetic-launch-v1'
FLAGS = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC


def plan(root):
    path = Path(root)
    if not path.is_absolute() or '..' in path.parts or len(path.parts)<3 or path.name!=MARKER:
        raise ValueError('require absolute, dedicated synthetic-launch-v1 fixture root')
    fd = os.open('/',FLAGS)
    try:
        for component in path.parts[1:]:
            child = os.open(component,FLAGS,dir_fd=fd)
            os.close(fd)
            fd = child
        if set(os.listdir(fd)) != set(CATEGORIES):
            raise ValueError('fixture must contain exactly the documented category directories')
        for key in sorted(CATEGORIES):
            category = os.open(key,FLAGS,dir_fd=fd)
            try:
                if os.listdir(category): raise ValueError('only empty category directories permitted')
            finally: os.close(category)
    finally: os.close(fd)
    return dict(schema=1,mode='synthetic plan only',approved=False,account_reset=False,
                required_backups=['matched executable and definitions','account instance and credentials',
                                  'character saves and recovery copies','world and operational state'],
                categories=[dict(category=k,action=a,dependency=d) for k,(a,d) in sorted(CATEGORIES.items())])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',required=True)
    args=parser.parse_args()
    try: print(json.dumps(plan(args.root),sort_keys=True,indent=2))
    except OSError: parser.error('unsafe or unavailable fixture directory')
    except ValueError as exc: parser.error(str(exc))
