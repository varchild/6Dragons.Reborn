"""Deterministic public identity decision manifest; no migration or save access."""
import argparse
import json
import re
from pathlib import Path
from audit_persistent_references import ROOT, audit
from validate_definitions import records


def inventory():
    occupied = set()
    report = audit(ROOT, occupied)
    if report['unresolved']:
        raise ValueError('unparsed public objects')
    for fields in records(ROOT/'system/skills.dat', catalog=True):
        occupied.add(int(dict(fields).get('slot', 0)))
    entries = []
    # Skills resolved from the former slot-39 collision: kindred strength stays at 39,
    # lady luck moves to 405. Neither is colliding anymore, but both remain in the
    # identity mapping that proposal() expects.
    for name in ('kindred strength', 'lady luck'):
        entries.append(dict(name=name, old=39, proposed=None, approved=False,
            named=[r for r in report['references'] if r['stored'] == name]))
    for slot, names in sorted(report['duplicate_slots'].items()):
        for name in names:
            entries.append(dict(name=name, old=slot, proposed=None, approved=False,
                named=[r for r in report['references'] if r['stored'] == name]))
    ambiguous = [dict(reference=r, resolution=None, approved=False) for r in report['references'] if r['representation']=='slot']
    pairs = [(name, int(v)) for name,v in re.findall(r'^Morph\s+(\w+)\s+Vnum\s+(\d+)',
             (ROOT/'system/morph.dat').read_text('latin1'), re.M)]
    animals = (ROOT/'system/animal-forms.dat').read_text().splitlines()
    morphs = [dict(name=n, old=v, proposed=None, approved=False,
                   required=[a for a in animals if a.split()[2:4] == [str(v), n]]) for n,v in pairs if v == 1004]
    used_morphs = {v for _,v in pairs} | {int(a.split()[2]) for a in animals}
    if {r['name'] for r in morphs} != {'owl','merchant'}:
        raise ValueError('morph baseline changed')
    # Slot 405 is Lady Luck's target destination (moved from 39). Although occupied
    # in skills.dat, it is the intended target of the identity mapping and must be
    # treated as available for the move.
    skill_candidates = sorted(set(range(405,419)) - occupied | {405})
    manifest = dict(skills=entries, morphs=morphs, numeric=ambiguous,
        skill_candidates=skill_candidates, morph_candidates=sorted({1012,1014}-used_morphs),
        compatibility='Separate approval and coordinated world, Animal relationship and saved-identity migration required.',
        compatibility_approved=False)
    return manifest, occupied - {39,95,405}, used_morphs - {1004}


def proposal(baseline):
    """Owner review only. Preserve the two current lookup winners; retire ambiguous morph 1004."""
    from copy import deepcopy
    plan = deepcopy(baseline)
    targets = {'kindred strength': 39, 'lady luck': 405, 'reserved': 95,
               'extradimensional portal': 406, 'fletch': 407, 'fortify': 408,
               'indignation': 409, 'restore life': 410, 'sting': 411, 'uplift': 412,
               'mine': 413, 'throat punch': 414, 'unholy melody': 415}
    morph_targets = {'owl': 1012, 'merchant': 1014}
    for family, mapping, candidates in [('skills', targets, 'skill_candidates'),
                                        ('morphs', morph_targets, 'morph_candidates')]:
        if {row['name'] for row in plan[family]} != mapping.keys():
            raise ValueError('identity inventory changed')
        for row in plan[family]:
            target = mapping[row['name']]
            if target != row['old'] and target not in plan[candidates]:
                raise ValueError(f'unavailable target {target}')
            row['proposed'] = target
    return plan


def preview(plan, baseline, slots, morph_ids):
    issues = []
    if plan.keys() != baseline.keys(): raise ValueError('missing or unexpected manifest sections')
    for key in ('skill_candidates','morph_candidates','compatibility'):
        if plan[key] != baseline[key]: raise ValueError('stale compatibility data')
    for family, used, limit in [('skills',slots,32767),('morphs',morph_ids,2147483646)]:
        rows = plan[family]
        if not isinstance(rows,list) or len(rows) != len(baseline[family]): raise ValueError('missing identities')
        taken = set(used)
        for row, original in zip(rows,baseline[family]):
            if not isinstance(row,dict) or dict(row, proposed=None, approved=False) != original or row.keys()!=original.keys():
                raise ValueError('missing, reordered or changed source identity/reference')
            new = row['proposed']
            if new is not None:
                if type(new) is not int or not 1 <= new <= limit or new in taken:
                    raise ValueError(f'{family}: invalid or colliding target for {row["name"]}')
                taken.add(new)
            if new is None or row['approved'] is not True:
                issues.append(f'{family}: {row["name"]} requires approved mapping')
    if len(plan['numeric']) != len(baseline['numeric']): raise ValueError('missing numeric reference')
    for row, old in zip(plan['numeric'],baseline['numeric']):
        if dict(row, resolution=None, approved=False) != old: raise ValueError('changed numeric reference')
        possible = {r['name'] for r in baseline['skills'] if r['old']==old['reference']['stored']}
        if row['resolution'] is not None and row['resolution'] not in possible: raise ValueError('invalid resolution')
        if row['resolution'] is None or row['approved'] is not True:
            issues.append(f'unresolved numeric reference: {old["reference"]["file"]} object {old["reference"]["identity"]}')
    if plan['compatibility_approved'] is not True: issues.append('unapproved compatibility plan')
    return issues


GROUPS = {'slot39': 39, 'slot95': 95, 'morph1004': 1004}


def group_preview(group, plan, baseline, slots, morphs):
    """Validate one owner decision without inheriting other groups' approvals."""
    from copy import deepcopy
    expected = proposal(baseline)
    old = GROUPS[group]
    family = 'morphs' if old == 1004 else 'skills'
    scoped = deepcopy(baseline)
    scoped[family] = [r for r in baseline[family] if r['old'] == old]
    scoped['skills' if family == 'morphs' else 'morphs'] = []
    scoped['numeric'] = [r for r in baseline['numeric'] if r['reference']['stored'] == old]
    candidate = deepcopy(scoped)
    candidate[family] = [r for r in plan[family] if r['old'] == old]
    candidate['numeric'] = [r for r in plan['numeric'] if r['reference']['stored'] == old]
    for key in ('compatibility', 'compatibility_approved', 'morph_candidates', 'skill_candidates'):
        candidate[key] = plan[key]
    issues = preview(candidate, scoped, slots, morphs)
    targets = [r['proposed'] for r in expected[family] if r['old'] == old]
    if not targets or targets != [r['proposed'] for r in candidate[family]]:
        raise ValueError('unexpected group mapping')
    if old == 95:
        issues.append('GrandDream object 1212 requires separate owner-approved effect review')
    return dict(group=group, ready=not issues, blockers=issues, affected=candidate)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', nargs='?', type=Path)
    parser.add_argument('--proposal', action='store_true', help='print the unapproved clean-launch proposal')
    parser.add_argument('--group', choices=GROUPS, help='validate only this group in a review manifest')
    args = parser.parse_args()
    if args.group and not args.manifest: parser.error('--group requires a manifest')
    if args.proposal and args.manifest: parser.error('choose a manifest or --proposal')
    base, slots, morphs = inventory()
    if args.proposal:
        plan = proposal(base)
        preview(plan, base, slots, morphs)
        print(json.dumps(plan, sort_keys=True, indent=2))
        raise SystemExit(0)
    if not args.manifest:
        print(json.dumps(base, sort_keys=True, indent=2))
    else:
        try:
            plan = json.loads(args.manifest.read_text())
            if args.group:
                result = group_preview(args.group, plan, base, slots, morphs)
                print(json.dumps(result, sort_keys=True, indent=2))
                raise SystemExit(0 if result['ready'] else 1)
            blockers = preview(plan, base, slots, morphs)
            print(json.dumps(dict(ready=not blockers, blockers=blockers, affected=plan), sort_keys=True, indent=2))
            raise SystemExit(1 if blockers else 0)
        except (ValueError, OSError, KeyError, TypeError, AttributeError) as exc:
            parser.error(str(exc))
