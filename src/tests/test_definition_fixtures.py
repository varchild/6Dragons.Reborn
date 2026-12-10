"""Synthetic fixtures for the definition audit; does not start or load the game."""
import unittest
from unittest.mock import patch
from pathlib import Path

from validate_definitions import (APPROVED, CAPABILITY_ORDER, DEFAULT_GRANT, EXCLUDED, LIMIT, MASK,
                                  animal_relationships, masks, parse_assignment, race_options, records, registry,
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
        files = {}
        with patch.object(Path, 'read_text', lambda p, **kw: files[p]):
            root = Path('synthetic')
            folder = root / 'classes'
            entries = [('First', 0, 'One'), ('DuplicateID', 0, 'Other'), ('DuplicateName', 31, 'one'),
                       ('Bat', 3, 'Bat'), ('Necromancer', 32, 'Necromancer'), ('Negative', -1, 'Negative'),
                       ('Last', LIMIT - 1, 'Last'), ('Overflow', LIMIT, 'Overflow')]
            files[folder / 'class.lst'] = '\n'.join(f'{file}.class' for file, _, _ in entries) + '\n$\n'
            for file, ident, name in entries:
                files[folder / f'{file}.class'] = f'Name {name}~\nClass {ident}\nStarting 1\nRaces 32\nRaceRestrictions 0&1\nEnd\n'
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
                    'natural-bite ' + ' ' * 159):
            with self.assertRaises(ValueError):
                race_options([('capabilities', bad)])
        with self.assertRaises(ValueError):
            race_options([('capabilities', 'natural-bite'), ('capabilities', 'natural-claws')])

    def test_current_body_model(self):
        # Model the precedence, not the compiled resolver. A replacement never
        # inherits the absent property's value from its saved racial identity.
        def resolve(racial, npc=None, replacement=None):
            profile = npc if npc is not None else replacement if replacement is not None else racial
            return profile.get('claws', 'unknown')

        dragon = {'claws': 'present'}
        fish = {'claws': 'absent'}
        self.assertEqual(resolve(dragon), 'present')
        self.assertEqual(resolve(dragon, replacement=fish), 'absent')
        self.assertEqual(resolve(dragon, npc={}), 'unknown')
        self.assertEqual(resolve({}, replacement=dragon), 'present')
        self.assertEqual(resolve({}, replacement={}), 'unknown')
        self.assertEqual(resolve(dragon), 'present')  # restored; no cached fish state

    def test_synthetic_new_class(self):
        files = {'class.lst': 'Scout.class\n$\n', 'Scout.class':
                 "Name Scout~\nClass 33\nStarting 1\nSkill 'aid' 2 80 grant 1 7 0\nSkill 'climb' 3 95\nEnd\n"}
        errors = []
        with patch.object(Path, 'read_text', lambda path, **kw: files[path.name]):
            scout = registry(Path('synthetic'), 'classes', 'class', errors)[33]
        catalog = {'climb', 'aid'}
        self.assertEqual([parse_assignment(v, catalog) for v in scout['assignments']],
                         [('aid', 2, 80, (1, 7, 0)), ('climb', 3, 95, DEFAULT_GRANT)])
        self.assertFalse(errors)
        with self.assertRaises(ValueError):
            parse_assignment("'missing' 1 95", catalog)
        self.assertEqual(resolve_advancement([(True, 0, 80), (True, 1, 35)], 80), (35, True))

    def test_relationship_validation(self):
        root = Path('synthetic')
        names = ('wolf', 'owl', 'fish', 'bear', 'gryphon', 'treant', 'bat')
        ids = (25, 26, 27, 28, 29, 30, 3)
        vnums = (1001, 1004, 1002, 1003, 1006, 1007, 1013)
        rows = [f'{i} {c} {v} {n} +natural-bite' for i, (c, v, n) in enumerate(zip(ids, vnums, names), 1)]
        morphs = 'Morph merchant\nVnum 1004\n' + ''.join(f'Morph {n}\nVnum {v}\n' for n, v in zip(names, vnums))
        files = {'morph.dat': morphs, 'animal-forms.dat': '\n'.join(rows)}
        classes = {i: {'name': n} for i, n in zip(ids, names)}
        with patch.object(Path, 'read_text', lambda path, **kw: files[path.name]):
            self.assertEqual(animal_relationships(root, classes)[1][:4], (2, 26, 1004, 'owl'))
            for invalid in (rows[0], rows[1].replace('26', '159'), rows[1].replace('owl', 'merchant'),
                            rows[1] + ' -natural-bite', rows[1] + ' +unknown'):
                files['animal-forms.dat'] = '\n'.join([rows[0], invalid, *rows[2:]])
                with self.assertRaises(ValueError):
                    animal_relationships(root, classes)
            files['animal-forms.dat'] = '\n'.join(rows)
            files['morph.dat'] += 'Morph owl\nVnum 1004\n'
            with self.assertRaises(ValueError):
                animal_relationships(root, classes)

    def test_water_and_flight_overlap_model(self):
        # Queries don't change accumulated breath debt. Only the timer tick does.
        debt = 12
        for fish, magic, equipment, expected in [(True, False, False, True), (False, True, False, True),
                                                 (False, False, True, True), (False, False, False, False)]:
            self.assertEqual(fish or magic or equipment, expected)
            self.assertEqual(debt, 12)
        sources = {'wings', 'spell', 'equipment'}
        self.assertEqual(sources - {'wings'}, {'spell', 'equipment'})
        self.assertEqual({'wings'} - {'wings'}, set())

    def test_temporary_attack_model(self):
        def effective(state, learned, eligible, morph_grant=False, prohibited=False):
            if prohibited or state == 'absent':
                return 0
            if eligible and learned:
                return min(95, learned)
            if morph_grant:
                return 85
            return 3 if state == 'present' else 0

        stored = 80
        self.assertEqual(effective('present', stored, True), 80)
        self.assertEqual(effective('absent', stored, True, True), 0)
        self.assertEqual(effective('present', 0, False), 3)
        self.assertEqual(effective('present', 0, False, prohibited=True), 0)
        self.assertEqual(effective('unknown', 0, False), 0)
        self.assertEqual(effective('unknown', 0, False, True), 85)
        self.assertEqual(effective('present', stored, True), 80)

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
        data = '#SKILL\nName Mock Spell~\nHitchar First line\n#END\nEnd\nlast line~\nEnd\n#END\n'
        with patch.object(Path, 'read_text', return_value=data):
            path = Path('synthetic/skills.dat')
            result, = records(path, catalog=True)
            self.assertEqual(dict(result)['name'], 'Mock Spell')
            self.assertIn('#END\nEnd', dict(result)['hitchar'])


if __name__ == '__main__':
    unittest.main()
