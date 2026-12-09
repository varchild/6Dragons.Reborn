"""Synthetic fixtures for the definition audit; does not start or load the game."""
import tempfile
import unittest
from pathlib import Path

from validate_definitions import APPROVED, EXCLUDED, LIMIT, MASK, masks, records, registry


class DefinitionFixtures(unittest.TestCase):
    def test_boundary_masks(self):
        for bit in (31, 32, 63, 64, 127, 128, 159):
            vector = ['0'] * (bit // 32 + 1)
            vector[-1] = str(-(1 << 31) if bit % 32 == 31 else 1 << (bit % 32))
            self.assertEqual(masks('&'.join(vector)), 1 << bit)
        for bad in ('1&&0', '0&0&0&0&0&1', '2147483648', 'bogus'):
            with self.assertRaises(ValueError):
                masks(bad)

    def test_current_races(self):
        self.assertEqual(sum(1 << ident for ident in EXCLUDED), MASK)
        self.assertEqual({ident for ident in APPROVED if MASK & (1 << ident)}, EXCLUDED)
        self.assertEqual(len(set(APPROVED) - EXCLUDED), 11)

    def test_synthetic_registry(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            folder = root / 'classes'
            folder.mkdir()
            entries = [('First', 0, 'One'), ('DuplicateID', 0, 'Other'), ('DuplicateName', 31, 'one'),
                       ('Bat', 3, 'Bat'), ('Necromancer', 32, 'Necromancer'), ('Negative', -1, 'Negative'),
                       ('Last', LIMIT - 1, 'Last'), ('Overflow', LIMIT, 'Overflow')]
            (folder / 'class.lst').write_text('\n'.join(f'{file}.class' for file, _, _ in entries) + '\n$\n')
            for file, ident, name in entries:
                (folder / f'{file}.class').write_text(f'Name {name}~\nClass {ident}\nStarting 1\nRaces 32\nRaceRestrictions 0&1\nEnd\n')
            errors = []
            result = registry(root, 'classes', 'class', errors)
            self.assertEqual(sorted(result), [0, 3, 32, 159])
            self.assertEqual(result[32]['mask'], (1 << 5) | (1 << 32))
            self.assertEqual(len(errors), 4)
            self.assertNotIn(64, result)  # Numerically valid does not mean registered.

    def test_multiline_field_does_not_create_catalog_record(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'skills.dat'
            path.write_text('#SKILL\nName Mock Spell~\nHitchar First line\n#END\nEnd\nlast line~\nEnd\n#END\n')
            result, = records(path, catalog=True)
            self.assertEqual(dict(result)['name'], 'Mock Spell')
            self.assertIn('#END\nEnd', dict(result)['hitchar'])


if __name__ == '__main__':
    unittest.main()
