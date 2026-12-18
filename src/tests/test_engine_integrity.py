"""Public definitions and disposable models only; no engine invocation."""
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from unittest import TestCase

from audit_world_integrity import audit as world
from validate_definitions import animal_relationships, records
from validate_socials import ROOT
sys.path.insert(0, str(ROOT/'tools'))
import game_knowledge as knowledge
import plan_clean_launch as launch


class WorldFixtures(TestCase):
    def model(self, room, shops='0', program='', extra=''):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root/'system').mkdir()
            (root/'area').mkdir()
            (root/'system/skills.dat').write_text('#END\n')
            (root/'system/morph.dat').write_text('Morph owl\nVnum 1012\nEnd\n#END\n')
            (root/'area/area.lst').write_text('sample.are\n'+extra+'$\n')
            (root/'area/sample.are').write_text('#VERSION 11\n#MOBILES\n#100\n'+program+'\n#0\n#ROOMS\n'+room+
                '#0\n#SHOPS\n'+shops+'\n#REPAIRS\n0\n#$\n')
            return world(root)

    @staticmethod
    def room(number, body=''):
        return f'#{number}\nName~\n~\nDescription~\n1 0 0\n{body}S\n'

    def test_one_way_and_state_three(self):
        rows = self.room(1,'D0\n~\n~\n1 -1 2\nR D 0 1 0 3\n')+self.room(2)
        report = self.model(rows)
        self.assertEqual(report['findings'], [])
        self.assertEqual(report['counts']['exit'],1)

    def test_duplicate_and_missing_links(self):
        rows = self.room(1,'D0\n~\n~\n0 -1 999\nR M 0 900 1 1\nR D 0 1 2 1\n')+self.room(1)
        report = self.model(rows,'800 0 0 0 0 0 100 50 0 23\n0',extra='absent.are\n')
        for code in ('missing_exit','duplicate_vnum','missing_reset_mobile','missing_door_exit','missing_shops','missing_area'):
            self.assertEqual(report['codes'][code],1)
        self.assertTrue(all('line' in f and 'file' in f for f in report['findings']))

    def test_duplicate_registration_reports_second_location(self):
        result = self.model(self.room(1), extra='\nsample.are\n')
        self.assertEqual(result['findings'][0]['code'], 'duplicate_registration')
        self.assertEqual(result['findings'][0]['line'], 3)
        self.assertEqual(result['counts']['rooms'], 1)

    def test_invalid_nesting_and_dynamics(self):
        r = self.model(self.room(8,'R P -1 99 1 88\nR G 0 19 1\n'),program='>act_prog test~\nmpgoto $n\nmpmorph $n 1004\nmpmorph $n owl\n~\n|')
        for code in ('invalid_nest_index','missing_container','no_preceding_mobile','script_target','script_morph'):
            self.assertEqual(r['codes'][code],1)

    def test_morph_duplicate_name(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp)/'system'
            path.mkdir()
            (path/'morph.dat').write_text('Morph merchant\nVnum 1014\nEnd\nMorph MERCHANT\nVnum 1015\nEnd\n#END\n')
            with self.assertRaisesRegex(ValueError,'morph identity'): animal_relationships(path.parent,{})

    def test_definition_roundtrip_fixture(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp)/'test.class'
            text = "Name Sample~\nClass 72\nSkill 'energy drain' 8 95 grant 0 -1 -1 practice 1\nEnd\n"
            path.write_text(text)
            parsed = next(records(path))
            path.write_text(''.join(f'{k} {v}'+('~' if k=='name' else '')+'\n' for k,v in parsed)+'End\n')
            self.assertEqual(next(records(path)),parsed)


class KnowledgeFixtures(TestCase):
    @classmethod
    def setUpClass(cls): cls.snapshot = knowledge.build()

    def fact(self,kind,name): return knowledge.select(self.snapshot['entities'][kind],name)

    def test_necromancer_and_distinct_spells(self):
        necro=self.fact('class','NECROMANCER')
        self.assertEqual((necro['id'],necro['starting'],len(necro['assignments'])),(32,True,67))
        grants={r['skill']:(r['level'],r['adept']) for r in necro['assignments']}
        self.assertEqual(grants['energy drain'],(8,95))
        self.assertNotIn('drain',grants)
        self.assertEqual(self.fact('skill','energy drain')['slot'],25)
        self.assertEqual(self.fact('skill','drain')['slot'],346)
        self.assertEqual(self.fact('skill','energy drain')['handler'],'spell_energy_drain')
        self.assertTrue(self.fact('skill','energy drain')['handler_candidates'])
        self.assertEqual(self.fact('class','rogue')['defined']['excludedraces'],'Dragon Lobohian')
        self.assertEqual(necro['defined']['allowedraces'],'Human Elf Dwarf Halfling Pixie Orc Shade Goblin Drow Gnome Centaur')

    def test_advanced_candidates_are_not_unconditional_grants(self):
        classes = self.snapshot['entities']['class']
        self.assertEqual({r['id']:r['progression_grant'] for r in classes if r['progression_grant']},
                         {20:5, 21:5, 22:5})
        candidates = [(r['id'], a['skill']) for r in classes for a in r['assignments'] if a['advanced_candidate']]
        self.assertEqual(len(candidates), 148)
        self.assertEqual({cid for cid, _ in candidates}, {20, 21, 22})

    def test_capabilities_and_weapons(self):
        pixie=self.fact('race','pixie')
        self.assertIn('natural-flight',pixie['capabilities'])
        self.assertNotIn('wings',{r['skill'] for r in pixie['assignments']})
        self.assertIn('natural-bite',self.fact('race','dragon')['capabilities'])
        self.assertEqual(self.fact('skill','katar')['type'],'Weapon')
        talons=self.fact('references','talons')['assignments']
        self.assertTrue({('Hellspawn',1,95),('Vampire',1,95),('Balrog',1,95)} <= {(a['owner'],a['level'],a['adept']) for a in talons})
        self.assertFalse(self.fact('race','felinus')['creation'])
        self.assertFalse(self.fact('race','lobohian')['creation'])

    def test_form_links_and_provenance(self):
        owl=self.fact('morph','owl')
        self.assertEqual((owl['vnum'],owl['animal']['class_id']),(1012,26))
        self.assertEqual(self.fact('morph','merchant')['vnum'],1014)
        self.assertIsNone(self.fact('morph','merchant')['animal'])
        self.assertEqual(len(self.snapshot['entities']['animal']),7)
        fish=self.fact('animal','fish')
        self.assertIn('water-breathing',fish['present'])
        self.assertIn('functional-wings',fish['absent'])
        self.assertEqual(len(owl['source']['sha256']),64)
        self.assertEqual(self.fact('references','reserved')['objects'][0]['id'],1212)

    def test_exact_paged_bounded_json(self):
        with self.assertRaisesRegex(ValueError,'not found'): self.fact('skill','energy dra')
        with self.assertRaisesRegex(ValueError,'ambiguous'): knowledge.select([dict(name='A'),dict(name='a')],'A')
        result=knowledge.query(self.snapshot,'class','necromancer',['assignments'],2,3)
        self.assertEqual(result['totals']['assignments'],67)
        self.assertEqual(len(result['result']['assignments']),3)
        text=knowledge.bounded(result,256)
        self.assertLessEqual(len(text.encode()),256)
        self.assertEqual(json.loads(text)['error'],'overflow')
        self.assertEqual(json.loads(knowledge.bounded(result,4096)),result)


class PlanningFixtures(TestCase):
    def test_reject_unsafe_roots(self):
        for path in ('/', '.', '../synthetic-launch-v1',str(ROOT),'/tmp/../synthetic-launch-v1'):
            with self.assertRaises(ValueError): launch.plan(path)

    def test_no_data_or_links(self):
        with TemporaryDirectory() as tmp:
            root=Path(tmp).resolve()/launch.MARKER
            root.mkdir()
            for key in launch.CATEGORIES: (root/key).mkdir()
            result=launch.plan(root)
            self.assertEqual(result,launch.plan(root))
            self.assertFalse(result['account_reset'] or result['approved'])
            (root/'accounts'/'synthetic').touch()
            with self.assertRaises(ValueError): launch.plan(root)
            (root/'staff').rmdir()
            (root/'staff').symlink_to(root/'operations',target_is_directory=True)
            (root/'accounts'/'synthetic').unlink()
            with self.assertRaises(OSError): launch.plan(root)
