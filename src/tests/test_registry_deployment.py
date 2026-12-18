"""Offline registry boundaries. Only temporary neutral registries are published."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from convert_xsocials import convert, native_review
from deploy_xsocials import digest, publish, reproduce
from import_socials import prepare
from validate_definitions import animal_relationships
from validate_socials import OUTPUT, ROOT, TEMPLATE, command_table, validate


class RegistryTests(unittest.TestCase):
    def test_malformed_identity_not_skipped(self):
        data = (ROOT/'system/morph.dat').read_text('latin1')
        for number in ('0', '-1', '3x', '2147483648', '1004', '1012', '17\nVnum 18'):
            with patch.object(Path, 'read_text', return_value=data + f'Morph extra\nVnum {number}\nEnd\n'):
                with self.assertRaisesRegex(ValueError, 'morph identity'):
                    animal_relationships(ROOT, {})

    def test_admin_guards(self):
        code = (ROOT/'src/polymorph.c').read_text()
        create = code.split('void do_morphcreate(')[1].split('\n}')[0]
        self.assertLess(create.index('conflict('), create.index('CREATE('))
        self.assertLess(create.index('copy_morph('), create.index('morph->vnum = morph_vnum'))
        self.assertIn('if(!morph || protected_morph(ch, morph)) return;', code)
        for guard in ('required_animal_morph(morph)', 'body->dest_buf == morph', 'in_use(d->original)', 'in_use(body)'):
            self.assertIn(guard, code)
        self.assertNotIn('morph->vnum = ', code.split('void do_morphset(')[1].split('\n}')[0])

    def test_editor_ownership_and_numeric_guards(self):
        code = (ROOT/'src/skills.c').read_text().split('void do_slookup(')[1].split('void do_sset(')
        lookup, edit = code[0], code[1].split('\n}')[0]
        for table, count, herb in (('herb', 'top_herb', 'true'), ('skill', 'top_sn', 'false')):
            call = f'append({table}_table, {count}, skill, {herb})'
            loader = (ROOT/'src/tables.c').read_text('latin1')
            self.assertLess(loader.index(count+' >= MAX_'+table.upper()), loader.index(call))
            if table == 'herb':
                self.assertLess(edit.index('skill->name = STRALLOC(argument)'), edit.index(call))
                self.assertLess(edit.index('top_herb >= MAX_HERB'), edit.index(call))
            else:
                self.assertNotIn(call, edit)
                self.assertLess(edit.index('top_sn >= MAX_SKILL'), edit.index('Stage ordinary definitions offline'))
                self.assertLess(edit.index('Stage ordinary definitions offline'), edit.index('CREATE(skill,'))
        self.assertIn('skill = herb_table[sn]', edit)
        self.assertIn('skill = herb_table[sn]', lookup)
        self.assertNotIn('atoi(', lookup + edit)
        self.assertEqual(edit.count('assignment_value(MAX_LEVEL)'), 2)
        self.assertEqual(edit.count('assignment_value(100)'), 2)

    def test_roll_widths(self):
        import re
        for path, names in [('skills', ['luck','boost','boost']), ('fight', ['wolf','meep','arrow'])]:
            code = (ROOT/f'src/{path}.c').read_text()
            for name in set(names):
                self.assertGreaterEqual(len(re.findall(rf'\bint\s+{name} = number_range\(1, (?:4|10)\);', code)), names.count(name))
                self.assertNotRegex(code, rf'\bshort\s+{name} = number_range')


class DeploymentTests(unittest.TestCase):
    def setUp(self):
        self.source = (Path(__file__).parent/'fixtures/legacy-neutral.txt').read_bytes()
        self.commands = command_table()
        self.original = b'#SOCIAL\nName neutralold~\nCharNoArg A nod.~\nEnd\n#END\n'
        self.report = convert(self.source)
        # Exclusively a synthetic fixture, not an approval file for any collection.
        self.selection = dict(sha256=digest(self.source), names=['quietgreeting'], rights_reviewed=True, metadata_reviewed=True)
        self.candidate = native_review(self.report, self.selection)
        self.merged, before, after, _ = prepare(self.original, self.candidate, self.commands, True)
        self.assertEqual((before, after), (1, 2))

    def test_multiline_and_bytes(self):
        data = self.source.replace(b'smile', b'smil\xe9').replace(b'\n', b'\r\n')
        report = convert(data)
        candidate = native_review(report, dict(self.selection, sha256=digest(data)))
        self.assertIn(b'smil\xe9.\r\nYou wave.', candidate)
        self.assertEqual(validate(candidate, extended=True)[1], [])
        self.assertIn(b'smil\xe9.\nYou wave.', prepare(self.original, candidate, self.commands, True)[0])

    def test_reject_boundaries(self):
        for bad in (self.source+b'trailer', self.source+self.source.split(b'133\n')[1].replace(b'quietgreeting', b'QuietGreeting'),
                    self.source.replace(b'0 0 0 1', b'2147483648 0 0 1'), self.source.replace(b'quietgreeting', b'')):
            with self.assertRaisesRegex(ValueError, 'record [12]'):
                convert(bad)
        for message in (b'', b'x'*(TEMPLATE+1), b'$z', b'$n'*(OUTPUT//64+1), b' leading'):
            data = self.source.replace(b'You smile.\nYou wave.', message)
            with self.assertRaises(ValueError):
                native_review(convert(data), dict(self.selection, sha256=digest(data)))

    def test_binding(self):
        args = [self.original, self.source, self.selection, self.candidate, self.merged, self.commands]
        self.assertEqual(reproduce(*args), self.merged)
        for i in (0, 1, 3, 4):
            changed = args.copy()
            changed[i] += b'\n'
            with self.assertRaises(ValueError):
                reproduce(*changed)
        with self.assertRaises(ValueError):
            reproduce(*args[:-1], {**self.commands, 'quietgreeting': 'fixture'})

    def test_publication_and_rollback(self):
        with TemporaryDirectory() as tmp, redirect_stdout(StringIO()):
            path = Path(tmp).resolve()/'xsocials.dat'
            path.write_bytes(self.original)
            pair = (digest(self.original), digest(self.merged))
            args = (path, self.original, self.merged, self.commands)
            self.assertIsNone(publish(*args, None))
            for bad in (b'not native', b'#SOCIAL\nName wave~\nCharNoArg Hello.~\nEnd\n#END\n'):
                with self.assertRaises(ValueError):
                    publish(path, self.original, bad, self.commands, (digest(self.original), digest(bad)), True)
            with self.assertRaises(ValueError):
                publish(path, b'not native', self.merged, self.commands, None)
            for pins in (None, pair[::-1]):
                with self.assertRaises(ValueError):
                    publish(*args, pins, True)
            self.assertEqual(list(path.parent.iterdir()), [path])
            backup = publish(*args, pair, True)
            self.assertEqual(backup.read_bytes(), self.original)
            self.assertEqual(path.read_bytes(), self.merged)
            undo = publish(path, self.merged, backup.read_bytes(), self.commands, pair[::-1], True)
            self.assertEqual(path.read_bytes(), self.original)
            self.assertEqual(undo.read_bytes(), self.merged)
            with patch('deploy_xsocials.XPRODUCTION', path), patch('sys.argv', ['deploy_xsocials', '--rollback', str(undo)]):
                from deploy_xsocials import main
                main()
            self.assertEqual(path.read_bytes(), self.original)
            with self.assertRaises(FileExistsError):
                publish(*args, pair, True)
            self.assertEqual(path.read_bytes(), self.original)

    def test_replace_failure(self):
        with TemporaryDirectory() as tmp, redirect_stdout(StringIO()):
            path = Path(tmp).resolve()/'xsocials.dat'
            path.write_bytes(self.original)
            with patch('deploy_xsocials.os.replace', side_effect=OSError('fixture')), self.assertRaises(OSError):
                publish(path, self.original, self.merged, self.commands, (digest(self.original), digest(self.merged)), True)
            self.assertEqual(path.read_bytes(), self.original)
            self.assertFalse(list(path.parent.glob('.xsocials-*')))
