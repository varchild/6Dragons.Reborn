"""Versioned, read-only definition queries. No game, player data or external services."""
import argparse
from collections import defaultdict
from functools import lru_cache
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'src/tests'))
from validate_definitions import audit, records, parse_assignment, split_practice, race_options
from audit_persistent_references import public_list
from audit_world_integrity import audit as world_audit

SCHEMA = '6dr-knowledge/1'


def encoded(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'), ensure_ascii=True)


def bounded(result, limit):
    text = encoded(result)
    if len(text) <= limit: return text
    return encoded(dict(schema=SCHEMA, error='overflow', required_bytes=len(text), limit=limit, hint='use --fields or --page-size'))


def select(rows, name):
    matches = [row for row in rows if row['name'].casefold() == name.casefold()]
    if len(matches) != 1: raise ValueError('ambiguous name' if matches else 'not found')
    return matches[0]


def build(root=ROOT):
    coverage, tables, errors, warnings = audit(root)
    if errors: raise ValueError('definition validation failed: '+str(errors[:2]))
    revision = subprocess.check_output(['git','rev-parse','HEAD'], cwd=root, text=True).strip()
    @lru_cache(None)
    def fingerprint(path): return sha256(path.read_bytes()).hexdigest()
    def source(path, line):
        return dict(file=str(path.relative_to(root)), line=line, sha256=fingerprint(path))
    def lines(path, pattern):
        return [i for i, s in enumerate(path.read_text('latin1').splitlines(),1) if re.match(pattern,s,re.I)]
    def facts(fields):
        skip = {'name','skill','wherename','affect','code','slot','type'}
        return {k:v for k,v in fields if k not in skip}
    database = {key:[] for key in ('skill','class','race','morph','animal','references')}
    path = root/'system/skills.dat'
    catalog = list(records(path,True))
    starts = lines(path,r'^#SKILL\s*$')
    if len(starts)!=len(catalog): raise ValueError('uncertain catalog provenance')
    handlers = defaultdict(list)
    symbols = {dict(fields).get('code') for fields in catalog}
    # A textual definition candidate is not proof of linkage or a call graph.
    pattern = re.compile(r'^(?:static\s+)?(?:void|ch_ret)\s+(\w+)\s*\([^;{}]*\)\s*(?:\{.*)?$')
    for unit in sorted((root/'src').glob('*.c')):
        if unit.is_symlink() or unit.name=='symref.c': continue
        for i,line in enumerate(unit.read_text('latin1').splitlines(),1):
            m = pattern.match(line)
            if m and m[1] in symbols: handlers[m[1]].append(source(unit,i))
    refs = {}
    for fields,line in zip(catalog,starts):
        d = dict(fields)
        name = d['name']
        code = d.get('code')
        candidates = handlers.get(code,[])
        ref = dict(name=name,assignments=[],objects=[],source=source(path,line))
        refs[name.casefold()] = ref
        database['skill'].append(dict(name=name,type=d['type'],slot=int(d.get('slot',0)),handler=code,
            handler_candidates=candidates,handler_status='candidate' if len(candidates)==1 else 'unresolved',
            defined=facts(fields),affects=[v for k,v in fields if k=='affect'],**{k:ref[k] for k in ('source','assignments','objects')}))
    advanced = {(cid, skill) for cid, _, skill, *_ in tables['advanced_progression'][1]}
    for kind,folder in [('class','classes'),('race','races')]:
        for path in public_list(root,folder,kind+'.lst',kind):
            fields = next(records(path)); d = dict(fields)
            row = dict(id=int(d[kind]),name=d['name'],source=source(path,lines(path,r'^Name\s')[0]),
                       defined=facts(fields),assignments=[])
            if kind=='race':
                allowed, caps = race_options(fields)
                row.update(creation=allowed,capabilities=caps.split())
                row['named_class_rules'] = [dict(class_id=cid,allowlist=allow,listed=str(row['id']) in ids.split())
                    for cid,family,allow,ids in tables['named_restrictions'][1] if family=='races']
            else:
                row.update(starting=d.get('starting')=='1', progression_grant=int(d.get('progressiongrant', 0)))
            positions = lines(path,r'^\s*Skill\s')
            grants = [v for k,v in fields if k=='skill']
            if len(grants)!=len(positions): raise ValueError('uncertain assignment provenance')
            for raw,line in zip(grants,positions):
                skill,level,adept,(auto,start,advance) = parse_assignment(raw)
                grant = dict(skill=skill,level=level,adept=adept,automatic=auto,start=start,advancement=advance,
                             practice=split_practice(raw)[1],line=line)
                if kind == 'class':
                    grant['advanced_candidate'] = (row['id'], skill) in advanced
                row['assignments'].append(grant)
                refs[skill]['assignments'].append(dict(**grant,owner_kind=kind,owner_id=row['id'],owner=row['name'],file=row['source']['file']))
            database[kind].append(row)
    path = root/'system/animal-forms.dat'
    for choice,cid,vnum,name,positive,negative in tables['transformation_relationships'][1]:
        database['animal'].append(dict(name=name,choice=choice,class_id=cid,vnum=vnum,present=positive.split(),
                                       absent=negative.split(),source=source(path,lines(path,rf'^{choice}\s')[0])))
    for row in database['class']:
        row['animal'] = [f for f in database['animal'] if f['class_id']==row['id']]
    path = root/'system/morph.dat'
    text = path.read_text('latin1')
    for match in re.finditer(r'(?im)^Morph\s+(\S+)\s+Vnum\s+(\d+)',text):
        name,vnum = match[1],int(match[2])
        form = next((r for r in database['animal'] if r['vnum']==vnum and r['name'].casefold()==name.casefold()),None)
        database['morph'].append(dict(name=name,vnum=vnum,animal=form,source=source(path,text.count('\n',0,match.start())+1)))
    for obj in world_audit(root)['object_spells']:
        if obj['skill'] in refs:
            refs[obj['skill']]['objects'].append(dict(**obj,sha256=fingerprint(root/obj['file'])))
    database['references'] = list(refs.values())
    return dict(schema=SCHEMA,revision=revision,coverage=coverage,warnings=warnings,entities=database)


def query(snapshot, kind, name, fields=None, page=1, size=10):
    row = select(snapshot['entities'][kind],name)
    if fields and not set(fields)<=row.keys(): raise ValueError('unknown field')
    selected = {key:row[key] for key in fields} if fields else dict(row)
    totals = {}
    for key,value in selected.items():
        if isinstance(value,list):
            totals[key]=len(value)
            selected[key]=value[(page-1)*size:page*size]
    return dict(schema=SCHEMA,revision=snapshot['revision'],kind=kind,name=row['name'],result=selected,
                totals=totals,page=page,page_size=size)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('kind',choices=['skill','class','race','morph','animal','references','export'])
    p.add_argument('name',nargs='?')
    p.add_argument('--fields',help='comma-separated top-level fields')
    p.add_argument('--page',type=int,default=1)
    p.add_argument('--page-size',type=int,default=10)
    p.add_argument('--bytes',type=int)
    p.add_argument('--compact',action='store_true',help='4096 ASCII bytes, not a token count')
    p.add_argument('--human',action='store_true')
    args=p.parse_args()
    limit=args.bytes if args.bytes is not None else (4096 if args.compact else 16777216 if args.kind=='export' else 32768)
    if not 256<=limit<=33554432 or not 1<=args.page_size<=100 or args.page<1: p.error('invalid limit or page')
    if args.kind!='export' and not args.name: p.error('exact name required')
    try:
        snapshot=build()
        result=snapshot if args.kind=='export' else query(snapshot,args.kind,args.name,args.fields.split(',') if args.fields else None,args.page,args.page_size)
        text=bounded(result,limit)
        if args.human and len(encoded(result))<=limit:
            pretty=json.dumps(result,sort_keys=True,indent=2)
            if len(pretty)<=limit: text=pretty
        print(text)
        return int(len(encoded(result))>limit)
    except (OSError,ValueError,subprocess.CalledProcessError) as exc:
        print(bounded(dict(schema=SCHEMA,error=str(exc)),limit))
        return 1


if __name__=='__main__': raise SystemExit(main())
