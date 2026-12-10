"""Synthetic fixtures for the definition audit; does not start or load the game."""
import tempfile
import unittest
from pathlib import Path

from validate_definitions import (APPROVED, CAPABILITY_ORDER, DEFAULT_GRANT, EXCLUDED, LIMIT, MASK,
                                  masks, parse_assignment, race_options, records, registry,
                                  resolve_advancement)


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

    def test_legacy_and_explicit_grants(self):
        self.assertEqual(parse_assignment("'wings' 1 95"), ('wings', 1, 95, DEFAULT_GRANT))
        self.assertEqual(parse_assignment("'wings' 1 95 grant 1 0 0")[3], (1, 0, 0))
        self.assertEqual(parse_assignment('"quoted skill" 9 40 grant 1 25 -1')[3], (1, 25, -1))
        self.assertEqual(parse_assignment('sense 1 5 grant -1 -1 -1')[3], DEFAULT_GRANT)
        self.assertEqual(parse_assignment('sense 0 5 grant 1 5 1')[1:], (0, 5, (1, 5, 1)))
        for value in ('1 95 grant 2 0 0', '1 95 grant 1 101 0', '1 101 grant 1 0 0',
                      '1 95 grant 1 0', '1 95 grant 1 0 0 grant 0 0 1', '65536 95',
                      '1 40 grant 0 25 -1', '1 40 grant -1 25 -1', '1 40 grant 1 41 1'):
            with self.assertRaises(ValueError):
                parse_assignment('wings ' + value)

    def test_advancement_metadata_and_resolution_model(self):
        self.assertEqual(parse_assignment("'claw' 1 95 grant 1 3 0")[3], (1, 3, 0))
        self.assertEqual(parse_assignment("'claw' 1 95 grant 1 3 1")[3], (1, 3, 1))
        self.assertEqual(parse_assignment("'claw' 1 95 grant 1 3 -1")[3], (1, 3, -1))
        self.assertEqual(resolve_advancement([(True, -1, 95)], 95), (95, False))
        self.assertEqual(resolve_advancement([(True, 0, 95)], 95), (0, True))
        self.assertEqual(resolve_advancement([(True, 0, 95), (True, 1, 50)], 95), (50, True))
        self.assertEqual(resolve_advancement([(False, 1, 95), (True, 1, 50)], 95), (50, True))
        self.assertEqual(resolve_advancement([(True, 1, 50), (True, 1, 75)], 95), (75, True))
        self.assertEqual(resolve_advancement([(False, 0, 95), (True, -1, 50)], 50), (50, False))

    def test_assignment_replacement_and_removal_model(self):
        assignments = {}
        assignments['claw'] = parse_assignment("'claw' 1 95 grant 1 3 1")
        assignments['claw'] = parse_assignment("'claw' 2 90 grant 1 5 0")
        self.assertEqual(assignments['claw'][1:], (2, 90, (1, 5, 0)))
        del assignments['claw']
        self.assertNotIn('claw', assignments)

    def test_race_options(self):
        self.assertEqual(race_options([('flags', '1')]), (True, ''))
        self.assertEqual(race_options([('creation', '1')]), (True, ''))
        self.assertEqual(race_options([('creation', '0')]), (False, ''))
        self.assertEqual(race_options([('capabilities', 'natural-flight')]), (True, 'natural-flight'))
        for fields in ([('creation', '-1')], [('creation', '1'), ('creation', '0')],
                       [('capabilities', 'swim')], [('capabilities', 'natural-flight natural-flight')],
                       [('capabilities', 'natural-flight')] * 2):
            with self.assertRaises(ValueError):
                race_options(fields)

    def test_multiple_capability_model(self):
        for token in CAPABILITY_ORDER:
            self.assertEqual(race_options([('capabilities', token)])[1], token)
        self.assertEqual(race_options([('capabilities', ' natural-bite  NATURAL-CLAWS\t')])[1],
                         'natural-claws natural-bite')
        self.assertEqual(race_options([('capabilities', 'natural-claws natural-bite')])[1],
                         race_options([('capabilities', 'natural-bite natural-claws')])[1])
        self.assertEqual(race_options([('creation', '0'), ('capabilities', 'natural-bite')]),
                         (False, 'natural-bite'))
        for bad in ('', 'natural-flight NATURAL-FLIGHT', 'natural-claw!', 'natural-beak',
                    'natural-bite ' + ' ' * 79):
            with self.assertRaises(ValueError):
                race_options([('capabilities', bad)])
        with self.assertRaises(ValueError):
            race_options([('capabilities', 'natural-bite'), ('capabilities', 'natural-claws')])

    def test_anatomy_grant_independence_model(self):
        self.assertEqual(race_options([('capabilities', 'natural-claws')])[1], 'natural-claws')
        self.assertEqual(race_options([('capabilities', 'natural-bite')])[1], 'natural-bite')
        self.assertEqual(parse_assignment("'claw' 1 95 grant 1 3 1")[3], (1, 3, 1))
        self.assertEqual(parse_assignment("'bite' 1 95 grant 1 3 1")[3], (1, 3, 1))
        self.assertEqual(race_options([])[1], '')
        self.assertEqual(parse_assignment("'claw' 1 95")[3], DEFAULT_GRANT)

    def test_capability_and_grant_are_independent(self):
        self.assertEqual(race_options([('capabilities', 'natural-flight')]), (True, 'natural-flight'))
        self.assertEqual(parse_assignment("'wings' 1 95")[0], 'wings')
        self.assertEqual(race_options([]), (True, ''))

    def test_multiline_field_does_not_create_catalog_record(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'skills.dat'
            path.write_text('#SKILL\nName Mock Spell~\nHitchar First line\n#END\nEnd\nlast line~\nEnd\n#END\n')
            result, = records(path, catalog=True)
            self.assertEqual(dict(result)['name'], 'Mock Spell')
            self.assertIn('#END\nEnd', dict(result)['hitchar'])


if __name__ == '__main__':
    unittest.main()
