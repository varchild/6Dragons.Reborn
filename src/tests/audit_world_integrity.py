"""Static public-area graph. Neither run programs nor open player-owned files."""
import argparse
from collections import Counter, defaultdict
from itertools import combinations
import json
from pathlib import Path
import re
from audit_persistent_references import object_fields, public_list
from validate_definitions import records

ROOT = Path(__file__).resolve().parents[2]
SECTIONS = re.compile(r'(?im)^#(ROOMS|MOBILES|OBJECTS|RESETS|SHOPS|REPAIRS)[ \t]*$')
BLOCK = re.compile(r'(?m)^#(\d+)[ \t]*$')
SCRIPT = re.compile(r'(?im)^[ \t]*(mpmload|mpoload|mpgoto|mpat|mptransfer|mpmorph)[ \t]+([^\n~]*)')


def audit(root=ROOT):
    registry = {kind: {} for kind in ('room', 'mobile', 'object')}
    findings, edges, spell_refs = [], [], []
    ranges = defaultdict(list)
    counts = Counter()
    directions = defaultdict(set)
    doors = []
    skills = [dict(fields) for fields in records(root/'system/skills.dat', True)]
    names = {s['name'].lower() for s in skills}
    slots = {int(s['slot']): s['name'].lower() for s in skills if int(s.get('slot', 0)) > 0}
    morphs = {int(i): n.lower() for n, i in re.findall(r'(?im)^Morph\s+(\S+)\s+Vnum\s+(\d+)', (root/'system/morph.dat').read_text('latin1'))}

    def note(category, code, where, **detail):
        findings.append(dict(category=category, code=code, **where, **detail))

    def link(where, code, kind, target, script=False):
        edges.append((where, code, kind, target, script))
        counts[code] += 1

    def resets(rows, owner):
        mobile, containers = False, []
        for where, text in rows:
            tokens = text.split()
            if not tokens or tokens[0].startswith('*'): continue
            op = tokens[0]
            n = 3 if op in ('G', 'R') else 4
            try:
                if len(tokens) < n+1: raise ValueError
                depth, a, b, dest = list(map(int, tokens[1:n+1])) + ([0] if n == 3 else [])
            except ValueError:
                note('unsupported', 'reset_syntax', where)
                continue
            counts['resets'] += 1
            if op in ('M', 'O'):
                mobile = op == 'M'
                containers = [] if mobile else [a]
                link(where, 'reset_room', 'room', dest)
                if owner is not None and dest != owner:
                    note('review', 'different_reset_room', where, target=dest)
            if op == 'M': link(where, 'reset_mobile', 'mobile', a)
            elif op in ('G', 'E', 'O', 'P'):
                link(where, 'reset_object', 'object', a)
                if op in ('G','E'):
                    if not mobile: note('review', 'no_preceding_mobile', where)
                    containers = [a]
                if op == 'P':
                    if dest <= 0 or dest == 2:
                        note('special', 'money_container_fallback', where, target=dest)
                    else: link(where, 'container', 'object', dest)
                    if not 0 <= depth < 100:
                        note('defect', 'invalid_nest_index', where, depth=depth)
                    elif depth >= len(containers):
                        note('review', 'missing_nest_parent', where, depth=depth)
                    else:
                        if dest > 2 and dest != containers[depth]:
                            note('review', 'container_context', where, target=dest, preceding=containers[depth])
                        containers[depth+1:] = [a]
            elif op in ('D', 'R'):
                link(where, 'door_room' if op == 'D' else 'random_room', 'room', a)
                if op == 'D':
                    # Embedded room resets support the extra state 3 (reset.c).
                    if not 0 <= b <= 10 or not 0 <= dest <= (3 if owner is not None else 2):
                        note('defect', 'door_parameters', where, direction=b, state=dest)
                    doors.append((where, owner if owner is not None else a, b))
            elif op in ('T','H'): note('special', 'trap_or_hide', where)
            else: note('unsupported', 'reset_opcode', where, opcode=op)

    def room_body(body, version, origin):
        parts = body.split('~', 3 if version >= 9 else 2)
        if len(parts) != (4 if version >= 9 else 3): raise ValueError
        pos = len(body)-len(parts[-1])
        line = body.index('\n', pos + len(parts[-1])-len(parts[-1].lstrip()))
        pos = line+1
        rows = []
        while pos < len(body):
            start = pos
            stop = body.find('\n', pos)
            if stop < 0: stop = len(body)
            text = body[pos:stop].strip()
            pos = stop+1
            if not text: continue
            where = dict(origin, line=origin['line'] + body.count('\n',0,start))
            if text == 'S': break
            if text.startswith(('E','D','>')):
                pos = body.index('~',body.index('~',pos-1 if not text.startswith('>') else start)+1)+1
                if text.startswith('D'):
                    direction = int(text[1:])
                    directions[origin['id']].add(direction)
                    if not 0 <= direction <= 11: note('defect','bad_direction',where,direction=direction)
                    end = body.index('\n', pos+len(body[pos:])-len(body[pos:].lstrip()))
                    fields = body[pos:end].split()
                    target = int(fields[2])
                    pos = end+1
                    if target <= 0: note('special','nonpositive_exit',where,target=target)
                    else: link(where,'exit','room',target)
            elif text.startswith('R '): rows.append((where,text[1:]))
            elif text != '|': note('unsupported','room_field',where)
        resets(rows, origin['id'])

    if (root/'area').is_symlink(): raise ValueError('redirected area directory')
    listing = root/'area/area.lst'
    if listing.is_symlink(): raise ValueError('redirected area list')
    paths = list(public_list(root,'area','area.lst','are'))
    registrations = (i for i, row in enumerate(listing.read_text('latin1').splitlines(), 1)
                     for token in row.split() if token != '$')
    seen = set()
    for path, line in zip(paths, registrations):
        file = str(path.relative_to(root))
        if path in seen or not path.is_file():
            note('defect','duplicate_registration' if path in seen else 'missing_area',dict(file='area/area.lst',line=line,id=file))
            continue
        seen.add(path)
        data = path.read_text('latin1')
        counts['areas'] += 1
        ver = re.search(r'(?im)^#VERSION\s+(\d+)',data)
        version = int(ver[1]) if ver else 0
        headers = list(SECTIONS.finditer(data))
        if not headers and '#HELPS' not in data: note('unsupported','no_world_sections',dict(file=file,line=1,id=None))
        for header in headers:
            section = header[1].upper()
            offset = header.end()
            base = data.count('\n',0,offset)+1
            end = re.search(r'(?m)^#(?:[A-Za-z]+|\$)',data[offset:])
            content = data[offset:offset+end.start()] if end else data[offset:]
            if section in ('SHOPS','REPAIRS','RESETS'):
                rows = []
                for line, row in enumerate(content.splitlines(),base):
                    row = row.partition(';')[0].strip()
                    if not row or row.startswith('*'): continue
                    if row.split()[0] in ('0','S'): break
                    where = dict(file=file,line=line,id=section)
                    if section == 'RESETS': rows.append((where,row))
                    elif row.split()[0].isdigit(): link(where,section.lower(),'mobile',int(row.split()[0]))
                    else: note('unsupported','keeper_syntax',where)
                resets(rows,None)
                continue
            kind = section[:-1].lower()
            blocks = list(BLOCK.finditer(content))
            ids = []
            if not blocks or blocks[-1][1] != '0': note('defect','missing_terminator',dict(file=file,line=base,id=section))
            for index, match in enumerate(blocks):
                identity = int(match[1])
                if not identity: break
                ids.append(identity)
                where = dict(file=file,line=base+content.count('\n',0,match.start()),id=identity,kind=kind)
                previous = registry[kind].setdefault(identity,where)
                if previous is not where: note('defect','duplicate_vnum',where,previous=previous)
                body = content[match.end():blocks[index+1].start() if index+1<len(blocks) else None]
                try:
                    if kind == 'room': room_body(body,version,where)
                    if kind == 'object':
                        for key,mode,value in object_fields(body,version,identity):
                            if (mode=='name' and value=='none') or (mode=='slot' and value<=0):
                                counts['empty_spell_fields'] += 1
                                continue
                            name = value if mode=='name' else slots.get(value)
                            spell_refs.append(dict(**where,field=key,mode=mode,value=value,skill=name))
                            if name not in names:
                                prefix = mode=='name' and any(s.startswith(value) for s in names)
                                note('review' if prefix else 'defect','object_spell',where,field=key,target=value)
                            elif name=='reserved': note('historical','reserved_spell',where,field=key,target=value)
                except (ValueError,IndexError): note('unsupported','record_syntax',where)
                for script in SCRIPT.finditer(body):
                    command = script[1].lower()
                    args = script[2].split()
                    i = int(command in ('mptransfer','mpmorph'))
                    target = args[i] if i<len(args) else ''
                    loc = dict(where,line=where['line']+body.count('\n',0,script.start()))
                    if command=='mpmorph' and target and '$' not in target:
                        if target.lower() not in {key for k,n in morphs.items() for key in (str(k),n,f'{k}:{n}')}:
                            note('review','script_morph',loc,target=target)
                    elif target.isdecimal():
                        link(loc,command,{'mpmload':'mobile','mpoload':'object'}.get(command,'room'),int(target),True)
                    else: note('dynamic','script_target',loc,command=command)
            if ids: ranges[kind].append((min(ids),max(ids),file,base))
    for where, room, direction in doors:
        if direction not in directions[room]: note('defect','missing_door_exit',where,target=room,direction=direction)
    for where,code,kind,target,script in edges:
        if target not in registry[kind]: note('review' if script else 'defect','missing_'+code,where,target=target,target_kind=kind)
    for kind, spans in ranges.items():
        for (a,b,f,line),(c,d,g,other) in combinations(spans,2):
            if max(a,c)<=min(b,d):
                note('review','inferred_span_overlap',dict(file=f,line=line,id=kind),other=g,other_line=other,intersection=[max(a,c),min(b,d)])
    counts.update({kind+'s':len(ids) for kind,ids in registry.items()})
    return dict(schema=1,counts=dict(counts),categories=dict(Counter(f['category'] for f in findings)),
                codes=dict(Counter(f['code'] for f in findings)),findings=findings,object_spells=spell_refs)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--human',action='store_true')
    parser.add_argument('--strict',action='store_true')
    options = parser.parse_args()
    result = audit()
    if options.human:
        for key in ('counts','categories','codes'): print(key,json.dumps(result[key],sort_keys=True))
        for f in [v for v in result['findings'] if v['category']=='defect'][:12]: print(f)
    else: print(json.dumps(result,sort_keys=True,separators=(',',':')))
    raise SystemExit(int(options.strict and bool(result['categories'].get('defect') or result['categories'].get('unsupported'))))
