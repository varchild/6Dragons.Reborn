"""Offline checks. Never invoke a real build process."""
from contextlib import redirect_stdout, redirect_stderr
from io import BytesIO, StringIO
from pathlib import Path
from unittest import TestCase
from unittest.mock import patch, MagicMock
import build_with_summary as runner
from summarize_build_warnings import summarize, compare, human, error_line

ROOT = Path(__file__).resolve().parents[2]


class RefinementFixtures(TestCase):
    def test_public_numeric_rows(self):
        import re
        from audit_persistent_references import public_list
        for root in (ROOT, ROOT.parent/'6dragons4.4'):
            keepers, mobiles = [], set()
            for path in public_list(root, 'area', 'area.lst', 'are'):
                data = path.read_text('latin1')
                for section in re.findall(r'(?ims)^#MOBILES\s*$(.*?)^#0\s*$', data):
                    mobiles.update(map(int, re.findall(r'(?m)^#(\d+)\s*$', section)))
                for kind, count in [('SHOPS', 10), ('REPAIRS', 8)]:
                    for section in re.findall(r'(?ims)^#'+kind+r'\s*$(.*?)^0\s*$', data):
                        for line in section.splitlines():
                            if not line.strip(): continue
                            values = list(map(int, line.split(';')[0].split()))
                            self.assertEqual(len(values), count)
                            self.assertTrue(all(-32768 <= v <= 32767 for v in values[1:]))
                            keepers.append(values[0])
            self.assertTrue(keepers)
            self.assertFalse(set(keepers) - mobiles)
        source = (ROOT/'src/races.c').read_text()
        keys = set(re.findall(r'KEY\("(\w+)", race->\w+, read_stat\(\)\)', source))
        self.assertEqual(len(keys), 19)
        for path in public_list(ROOT, 'races', 'race.lst', 'race'):
            for line in path.read_text('latin1').splitlines():
                if line.split() and line.split()[0] in keys:
                    self.assertTrue(-32768 <= int(line.split()[1]) <= 32767)

    def test_independent_review(self):
        from preview_identities import inventory, proposal, group_preview
        base, slots, morphs = inventory()
        plan = proposal(base)
        def check(group):
            return group_preview(group, plan, base, slots, morphs)['ready']
        self.assertFalse(check('slot39'))
        plan['compatibility_approved'] = True
        for row in plan['skills']:
            row['approved'] = True
        self.assertTrue(check('slot39'))
        self.assertFalse(check('slot95'))
        self.assertFalse(check('morph1004'))
        for row in plan['morphs']:
            row['approved'] = True
        self.assertTrue(check('morph1004'))
        plan['morphs'][0]['proposed'] = 1004
        with self.assertRaises(ValueError): check('morph1004')
        self.assertTrue(check('slot39'))

    def test_publication_guards(self):
        source = (ROOT/'src/save.c').read_text('latin1').split('PlayerSaveResult save_char_obj_checked(', 1)[1]
        self.assertLess(source.index('if(publishing)'), source.index('de_equip_char(ch)'))
        active = source.split('publishing = true;', 1)[1].split('publishing = false;', 1)[0]
        self.assertIn('re_equip_char(ch)', active)
        self.assertNotIn('return ', active)
        for file, start, action in [('act_wiz', 'static bool prepare_reload(', 'load_char_obj('),
                                    ('new_auth', 'unsigned char account_rename_live_character(', 'begin_account_character_rename(')]:
            body = (ROOT/f'src/{file}.c').read_text('latin1').split(start, 1)[1]
            self.assertLess(body.index('progression_pending'), body.index(action))

    def test_registry_guards(self):
        for file, key in [('classes', 'cl'), ('races', 'ra')]:
            source = (ROOT/f'src/{file}.c').read_text('latin1')
            self.assertEqual(source.count(f'checked_numeric::parse(arg1, {key})'), 2)
        who = (ROOT/'src/whois.c').read_text('latin1')
        self.assertIn('valid_class_id(id) ? class_table[id]', who)
        self.assertIn('valid_race_id(victim->race) ?', who)
        self.assertLess(who.index('if(!dp)'), who.index('readdir(dp)'))

    def test_summary(self):
        note = "a.c:9:2: note: expanded from macro 'TEST'\n"
        report = summarize('a.c:2:3: warning: x [-Wshadow]\n'+note+note+'b.c:2: error: bad\n')
        self.assertEqual(report['macros'], {'TEST': 1})
        self.assertEqual(report['diagnostic_locations'], 2)
        compare(report, summarize('c.c:9: warning: x [-Wconversion]'))
        self.assertEqual(report['new_categories'], ['-Wshadow'])
        self.assertEqual(report['file_delta'], {'a.c': 1, 'c.c': -1})
        self.assertIn('a.c:2:3', human(report, 'sample.log'))
        self.assertEqual(summarize('')['build_status'], 'unknown')
        self.assertNotEqual(summarize('Done Compiling 6dragons')['build_status'], 'succeeded')

    def test_link_and_make_failure(self):
        for line in ['ld: missing.o: undefined reference to `abc`', '/usr/bin/ld: cannot find -lfoo',
                     'collect2: error: ld returned 1 exit status', 'make[1]: *** [Makefile:1: x] Error 2',
                     'ld.lld: error: undefined symbol: test', 'Makefile:22: *** missing separator. Stop.']:
            self.assertTrue(error_line(line), line)
            self.assertEqual(summarize(line)['build_status'], 'failed')

    def test_process_exit(self):
        for exit_code in (0, 2, 17):
            with patch.object(runner.subprocess, 'Popen') as start, patch.object(Path, 'open') as opened, \
                    patch.object(Path, 'read_text', return_value=f'[build-summary] make exit: {exit_code}'), \
                    patch.object(runner.os, 'fsync'), redirect_stdout(StringIO()):
                log = opened.return_value.__enter__.return_value
                log.write.side_effect = len
                process = start.return_value.__enter__.return_value
                process.stdout = [b'  CXX   example.c\n', b'raw\xff bytes\n']
                process.wait.return_value = exit_code
                self.assertEqual(runner.main(['--force','--mode','sanitize','-j','2']), exit_code)
                self.assertEqual(start.call_args.args[0], ['make','-C','src','-j2','MODE=sanitize','-B','all'])
                log.write.assert_any_call(b'raw\xff bytes\n')

    def test_failed_log(self):
        with patch.object(Path, 'open', side_effect=FileExistsError()), patch.object(runner.subprocess, 'Popen') as start, redirect_stderr(StringIO()):
            self.assertEqual(runner.main([]), 1)
            start.assert_not_called()
        mock = MagicMock(stdout=[b'ld: undefined reference to test\n'])
        mock.wait.return_value = 2
        stream = MagicMock()
        stream.write.side_effect = OSError('disk full')
        with redirect_stdout(StringIO()), redirect_stderr(StringIO()):
            code, failure = runner.capture(mock, stream)
        self.assertEqual(code, 2)
        self.assertIsInstance(failure, OSError)
