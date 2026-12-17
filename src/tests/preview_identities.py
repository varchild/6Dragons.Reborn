"""Deterministic public identity decision manifest; no migration or save access."""
import argparse
import json
import re
from pathlib import Path
from audit_persistent_references import ROOT, TARGETS, ORIGINAL, audit
from collections import Counter

MORPHS = {'owl': 1012, 'merchant': 1014}
from validate_definitions import records


def inventory():
    occupied = set()
    report = audit(ROOT, occupied)
    if report['unresolved']:
        raise ValueError('unparsed public objects')
    catalog = [dict(fields) for fields in records(ROOT/'system/skills.dat', catalog=True)]
    occupied.update(int(d.get('slot', 0)) for d in catalog)
    if catalog[0]['name'] != 'reserved' or catalog[0].get('code') != 'spell_null':
        raise ValueError('reserved dispatch changed')
    counts = Counter(d['name'].lower() for d in catalog)
    for slot, names in report['duplicate_slots'].items():
        if any(ORIGINAL.get(n) != slot for n in names):
            raise ValueError('unexpected duplicate skill slot')
    entries = []
    for name, old in ORIGINAL.items():
        current = report['identities'].get(name)
        if counts[name] != 1 or current not in (old, TARGETS[name]):
            raise ValueError('unexpected skill identity: '+name)
        entries.append(dict(name=name, old=old, current=current, proposed=None, approved=False,
            unique=current not in report['duplicate_slots'],
            named=[r for r in report['references'] if r['stored'] == name]))
    numeric = [dict(reference=r, resolution=None, approved=False) for r in report['references'] if r['representation']=='slot']
    if len(numeric) != 1:
        raise ValueError('review numeric references')
    pairs = [(name, int(v)) for name,v in re.findall(r'^Morph\s+(\S+)\s+Vnum\s+(\d+)',
             (ROOT/'system/morph.dat').read_text('latin1'), re.M)]
    animals = (ROOT/'system/animal-forms.dat').read_text().splitlines()
    ids = Counter(v for _,v in pairs)
    if any(count > 1 and v != 1004 for v,count in ids.items()) or any(v == 1004 and n not in MORPHS for n,v in pairs):
        raise ValueError('unexpected duplicate morph')
    morphs = [dict(name=n, old=1004, current=v, unique=ids[v]==1, proposed=None, approved=False,
                   required=[a for a in animals if a.split()[2:4] == [str(v), n]]) for n,v in pairs if n in MORPHS]
    used_morphs = {v for _,v in pairs} | {int(a.split()[2]) for a in animals}
    if len(morphs) != 2 or {r['name'] for r in morphs} != MORPHS.keys() or any(
            r['current'] not in (1004, MORPHS[r['name']]) or
            len(r['required']) != int(r['name']=='owl') for r in morphs):
        raise ValueError('morph baseline changed')
    skill_candidates = report['unused_candidates']
    manifest = dict(skills=entries, morphs=morphs, numeric=numeric,
        skill_candidates=skill_candidates, morph_candidates=sorted({1012,1014}-used_morphs),
        compatibility='Skill slots 39, 95 and 405-415 implemented. Clean launch without legacy characters. Deploy matching public definitions and executable. Restore old 1004 only with exact saved name. Preserve GrandDream 30 95.',
        compatibility_approved=False)
    return manifest, occupied, used_morphs


def proposal(baseline):
    """Owner review only. Preserve the two current lookup winners; retire ambiguous morph 1004."""
    from copy import deepcopy
    plan = deepcopy(baseline)
    for family, mapping, candidates in [('skills', TARGETS, 'skill_candidates'),
                                        ('morphs', MORPHS, 'morph_candidates')]:
        if {row['name'] for row in plan[family]} != mapping.keys():
            raise ValueError('identity inventory changed')
        for row in plan[family]:
            target = mapping[row['name']]
            if target != row['current'] and target not in plan[candidates]:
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
        taken = set()
        for row, original in zip(rows,baseline[family]):
            if not isinstance(row,dict) or dict(row, proposed=None, approved=False) != original or row.keys()!=original.keys():
                raise ValueError('missing, reordered or changed source identity/reference')
            new = row['proposed']
            expected = (TARGETS if family == 'skills' else MORPHS).get(row['name'])
            if expected is not None and new != expected:
                issues.append(f'{family}: {row["name"]} differs from reviewed destination')
            if new is not None:
                if (type(new) is not int or not 1 <= new <= limit or new in taken or
                        (new in used and new != original.get('current')) or (family == 'morphs' and new == 1004)):
                    raise ValueError(f'{family}: invalid or colliding target for {row["name"]}')
                taken.add(new)
            if new is None or row['approved'] is not True:
                issues.append(f'{family}: {row["name"]} requires approved mapping')
    if len(plan['numeric']) != len(baseline['numeric']): raise ValueError('missing numeric reference')
    for row, old in zip(plan['numeric'],baseline['numeric']):
        if dict(row, resolution=None, approved=False) != old: raise ValueError('changed numeric reference')
        possible = {r['name'] for r in baseline['skills'] if r['old']==old['reference']['stored']}
        if row['resolution'] is not None and row['resolution'] not in possible: raise ValueError('invalid resolution')
        ref = old['reference']
        if row['resolution'] is not None and (ref['file'], ref['identity'], ref['field'], ref['stored'], ref['resolves'], row['resolution']) != ('area/staff.are', 1212, 'A 30', 95, 'reserved', 'reserved'):
            raise ValueError('unreviewed numeric effect')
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
    return dict(group=group, ready=not issues, blockers=issues, affected=candidate, **state(candidate))


def state(plan):
    rows = plan['skills'] + plan['morphs']
    applied = [r['name'] for r in rows if r['current'] == r['proposed']]
    verified = [r['name'] for r in rows if r['unique'] and r['name'] in applied]
    return dict(applied=applied, verified_applied=verified,
                pending=[r['name'] for r in rows if r['name'] not in verified])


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
            print(json.dumps(dict(ready=not blockers, blockers=blockers, affected=plan, **state(plan)), sort_keys=True, indent=2))
            raise SystemExit(1 if blockers else 0)
        except (ValueError, OSError, KeyError, TypeError, AttributeError) as exc:
            parser.error(str(exc))
