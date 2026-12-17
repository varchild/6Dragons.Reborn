"""Offline parser, model and source-contract tests. No engine or socket execution."""
import re
import unittest
from audit_persistent_references import object_fields, audit
from import_socials import prepare
from validate_socials import PRODUCTION, ROOT, command_table, validate, TEMPLATE


def native(name='quietgreeting', message=b'You wave.'):
    return b'#SOCIAL\nName ' + name.encode() + b'~\nCharNoArg ' + message + b'~\nOthersNoArg $n waves.~\nEnd\n#END\n'


class CompatibilityFixtures(unittest.TestCase):
    def test_social_recipients(self):
        rows = {}
        names, errors, _ = validate(PRODUCTION.read_bytes(), commands=command_table(), records=rows, production=True)
        self.assertEqual(len(names), 202)
        self.assertFalse(errors)
        for name in ('eep', 'elaugh', 'muhaha', 'salute', 'tsk'):
            self.assertTrue(rows[name]['charauto'] and rows[name]['othersauto'])
        self.assertTrue(validate(native('beckon'), commands=command_table())[1])
        self.assertTrue(validate(native('gratz'), commands={'gratz': 'changed'}, production=True)[1])

    def test_dry_merge(self):
        old = PRODUCTION.read_bytes()
        candidate = native(message=b'You wave.\r\nYou pause.')
        result = prepare(old, candidate, command_table())
        self.assertEqual(result[1:], (202, 203, []))
        self.assertEqual(result, prepare(old, candidate, command_table()))
        self.assertEqual(prepare(result[0], candidate, command_table()), (result[0], 203, 203, ['quietgreeting']))
        self.assertEqual(PRODUCTION.read_bytes(), old)

    def test_reject_import(self):
        old = native('example')
        prepare(old, native(message=b'x'*TEMPLATE), {})
        for data in (native('EXAMPLE', b'Changed'), native('SAVE'), native()[:-5]+native('QuietGreeting'),
                     native(message=b'$N'), native(message=b'$Q'), native(message=b'$p'), native(message=b'\x1b[2J'),
                     native(message=b'x'*(TEMPLATE+1)), native().replace(b'wave.~', b'wave.'),
                     native().replace(b'OthersNoArg $n waves.~', b''), native().replace(b'End\n', b'')):
            with self.subTest(data=data[:40]), self.assertRaises(ValueError):
                prepare(old, data, {'save': 'do_save'})

    def test_remort_order_and_model(self):
        code = (ROOT/'src/player.c').read_text().split('void do_remort(', 1)[1].split('\n}', 1)[0]
        self.assertLess(code.index('ch->Class = destination'), code.index('ch->level = 2'))
        self.assertLess(code.index('ch->level = 2'), code.index('skill_lookup("common")'))
        self.assertLess(code.index('engine_checks::common'), code.index('grant_abilities('))
        for sn, access, expected in [(-1, True, 0), (0, True, 0), (42, False, 0), (42, True, 100)]:
            bank = {12: 75, 20: 86}
            if 0 < sn < 569 and access:
                bank[sn] = 100
            self.assertEqual(bank.get(42, 0), expected)
            self.assertEqual((bank[12], bank[20]), (75, 86))

    def test_name_authorization_contract(self):
        wizard = (ROOT/'src/act_wiz.c').read_text()
        self.assertNotIn('#define IS_WAITING_FOR_AUTH', wizard)
        self.assertIn('!str_cmp(name, d->character->name)', wizard)
        for state in ('ONLINE', 'OFFLINE', 'LINK_DEAD', 'CHANGE_NAME', 'DENIED', 'AUTHED'):
            for flags in range(16):
                npc, desc, pcdata, pending = [flags & (1 << n) for n in range(4)]
                waiting = not npc and desc and pcdata and pending and state == 'ONLINE'
                self.assertEqual(bool(waiting), state == 'ONLINE' and flags == 14)

    def test_morph_model(self):
        morphs = [(int(num), name) for name, num in re.findall(r'^Morph\s+(\w+)\s+Vnum\s+(\d+)',
                  (ROOT/'system/morph.dat').read_text('latin1'), re.M)]
        required = {(int(parts[2]), parts[3]) for parts in (line.split() for line in (ROOT/'system/animal-forms.dat').read_text().splitlines())}
        self.assertEqual(len(required), 7)
        self.assertTrue(required.issubset(morphs))
        self.assertEqual(len({v for v,n in morphs}), len(morphs))
        self.assertNotIn(1004, {v for v,n in morphs})
        self.assertIn((1012, 'owl'), required)
        self.assertIn((1014, 'merchant'), morphs)
        def blocked(identity, active):
            return identity in required or identity in active
        self.assertTrue(blocked((1012, 'owl'), set()))
        self.assertTrue(blocked((1014, 'merchant'), {(1014, 'merchant')}))
        self.assertFalse(blocked((1014, 'merchant'), set()))

    def test_observed_identity_epochs(self):
        import json
        from audit_persistent_references import ORIGINAL, TARGETS, validate_report
        reports = json.loads((ROOT/'doc/persistent-reference-inventory/public.json').read_text())
        for key, policy in [('historical', ORIGINAL), ('reborn', TARGETS)]:
            report = reports[key]
            report['duplicate_slots'] = {int(k):v for k,v in report['duplicate_slots'].items()}
            validate_report(report, policy)
            with self.assertRaises(ValueError):
                validate_report(report, TARGETS if key == 'historical' else ORIGINAL)
        self.assertIn(405, reports['historical']['unused_candidates'])
        self.assertNotIn(405, reports['reborn']['unused_candidates'])

    def test_slot_fields(self):
        block = 'test~short~long~action~\n10 0 0\n39 95 39 0 0 0 0\n1 2 3\n'
        self.assertEqual(list(object_fields(block, 0, 1))[:2], [('value[1]', 'slot', 95), ('value[2]', 'slot', 39)])
        modern = block + "'kindred strength' 'NONE' 'NONE'\nA\n1 95\nA\n30 95\n"
        fields = list(object_fields(modern, 1, 1))
        self.assertEqual(fields[0], ('value[1]', 'name', 'kindred strength'))
        self.assertEqual([r for r in fields if r[1]=='slot'], [('A 30', 'slot', 95)])
        from audit_persistent_references import TARGETS
        report = audit(ROOT)
        self.assertEqual(report, audit(ROOT))
        self.assertEqual(report['identities'], TARGETS)
        objects = [r for r in report['references'] if r['representation'] == 'name' and r['file'].startswith('area/')]
        self.assertEqual([r['stored'] for r in objects], ['kindred strength'] * 15)
        self.assertEqual(report['named_count'], 20)
        self.assertFalse(report['duplicate_slots'])
        self.assertEqual(report['unused_candidates'], [416,417,418])
        self.assertEqual([r['resolves'] for r in report['references'] if r['representation']=='slot'], ['reserved'])
        self.assertIn('qsort(&skill_table[1]', (ROOT/'src/tables.c').read_text('latin1'))
        self.assertIn('That\'s not a spell!', (ROOT/'src/magic.c').read_text('latin1'))
        self.assertEqual([(r['identity'],r['stored']) for r in report['references'] if r['representation']=='slot'], [(1212,95)])
        self.assertFalse(report['unresolved'])

    def test_output_and_build_contract(self):
        source = (ROOT/'src/comm.c').read_text()
        self.assertIn('descriptor_output::fits', source)
        self.assertIn('d->wire_pending && !drain_wire(d)', source)
        self.assertIn('if(d->wire_pending) return FALSE;', (ROOT/'src/mccp.c').read_text())
        makefile = (ROOT/'src/Makefile').read_text()
        for needed in ('-MMD -MP', '$(CXX)', 'modular-regression: $(REGRESSION_BIN)', 'clean: purge', '-x c++', 'all: ../$(PROG_NAME)'):
            self.assertIn(needed, makefile)
        self.assertNotRegex(makefile, r'\bchmod\b|WRN_FLG|Wuinitialized')
