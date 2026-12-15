"""Neutral parser, source-contract and policy-model fixtures only."""
from copy import deepcopy
import unittest
from pathlib import Path
from convert_xsocials import convert, native_review
from import_socials import prepare
from preview_identities import inventory, preview, proposal
from summarize_build_warnings import summarize
from validate_socials import ROOT, PRODUCTION, XPRODUCTION, command_table, validate

FIX = Path(__file__).parent / 'fixtures'


class ModernizationFixtures(unittest.TestCase):
    def test_diagnostic_grouping(self):
        result = summarize((FIX/'diagnostics.txt').read_text())
        self.assertEqual([result[k] for k in ('warnings','errors','unique_locations','WAIT_STATE')], [3,1,2,2])
        self.assertEqual(result['categories']['-Wconversion'], 2)
        self.assertEqual(result['files']['h/mud.h'], 2)
        self.assertEqual(summarize('Done Compiling 6dragons')['warnings'], 0)

    def test_diagnostics_by_file(self):
        result = summarize((FIX/'diagnostics.txt').read_text())
        self.assertEqual(sum(result['by_file']['h/mud.h'].values()), 2)
        self.assertTrue(summarize('Done Compiling 6dragons')['completion_marker'])
        self.assertFalse(summarize('')['completion_marker'])

    def test_native_review(self):
        report = convert((FIX/'legacy-neutral.txt').read_bytes())
        approval = dict(sha256=report['sha256'], names=['quietgreeting'], rights_reviewed=True, metadata_reviewed=True)
        data = native_review(report, approval)
        self.assertEqual(validate(data, extended=True)[:2], ({'quietgreeting'}, []))
        self.assertNotIn(b'OthersNoArg', data)
        self.assertNotIn(b'gender', data)
        self.assertIn(b'You smile.\nYou wave.~', data)
        for change in (dict(names=[]), dict(names=['absent']), dict(sha256='bad'),
                       dict(metadata_reviewed=False), dict(rights_reviewed=False)):
            with self.assertRaises(ValueError): native_review(report, {**approval, **change})
        for group in ('ordinary', 'commands', 'existing'):
            with self.assertRaises(ValueError): native_review(report, approval, **{group: {'quietgreeting'}})

    def test_damage_namespace(self):
        header = (ROOT/'src/h/damage.h').read_text()
        self.assertNotRegex(header, r'(?m)^\s*#\s*define\s+(nominal|low|medium|mediumhigh|high|extrahigh|ludicrous|insane|maximum)\b')
        for unit, count in [('skills', 92), ('dragon', 36), ('custom', 18), ('magic', 30)]:
            text = (ROOT/f'src/{unit}.c').read_text('latin1')
            self.assertEqual(text.count('damage_roll::'), count)

    def test_proficiency_readers(self):
        source = (ROOT/'src/save.c').read_text()
        self.assertEqual(source.count('checked_numeric::proficiency(fp, value)'), 12)
        self.assertEqual(source.count('if(!read_proficiency_pair('), 5)
        self.assertEqual(source.count('checked_numeric::read(fp, dshow, 0, 1)'), 6)
        self.assertNotIn('skill_level[ch->Class]', source)
        self.assertIn('sn <= 0 || sn >= top_sn || !IS_VALID_SN(sn)', source)

    def test_standalone_rejection_order(self):
        source = (ROOT/'src/save.c').read_text()
        obj = source.split('bool fread_obj(', 1)[1].split('void set_alarm(', 1)[0]
        self.assertLess(obj.index('iNest && !rgObjNest[iNest - 1]'), obj.index('LINK(obj, first_object'))
        self.assertIn('reset_object_nesting();', obj.split('invalid_object:', 1)[1])
        mob = source.split('*fread_mobile(FILE', 1)[1]
        self.assertIn('if(prototype) mob = create_mobile(prototype);', mob)
        self.assertLess(mob.index('UNLINK(mob, first_char'), mob.index('free_char(mob)'))
        self.assertIn('--mob->pIndexData->count;', mob)
        self.assertIn('--nummobsloaded;', mob)
        db = (ROOT/'src/db.c').read_text('latin1').split('void load_storage(char *filename)\n{', 1)[1].split('\n}', 1)[0]
        self.assertLess(db.index('if(!complete)'), db.index('obj_to_room('))
        self.assertNotIn('unlink(buf)', db)

    def test_required_shutdown_and_shop_order(self):
        wiz = (ROOT/'src/act_wiz.c').read_text()
        for cmd in ('do_reboot', 'do_shutdown'):
            body = wiz.split('void '+cmd+'(', 1)[1].split('\n}', 1)[0]
            self.assertLess(body.index('if(!shutdown_ready('), body.index('mud_down = TRUE'))
        shops = (ROOT/'src/shops.c').read_text('latin1')
        for cmd, field in [('do_shopset','pShop'),('do_repairset','rShop')]:
            body = shops.split('void '+cmd+'(', 1)[1].split('\n}', 1)[0]
            start = body.index('mob2 = get_mob_index(value)')
            self.assertLess(start, body.index('can_medit(ch, mob2)'))
            self.assertLess(body.index('shop_checks::keeper('), body.index('mob->'+field+' = NULL'))
        buy = shops.split('void do_buy(', 1)[1].split('\n}', 1)[0]
        self.assertLess(buy.index('shop_checks::quote('), buy.index('if(!buy_obj('))
        self.assertLess(buy.index('create_object(bag_index'), buy.index('if(!buy_obj('))

    def test_account_only_entry_points(self):
        def body(unit, signature):
            return (ROOT/f'src/{unit}.c').read_text('latin1').split(signature, 1)[1].split('\n}', 1)[0]
        rename = body('act_wiz', 'void do_pcrename(')
        self.assertIn('LOGIN_OWNERSHIP_COMPLETE', rename)
        self.assertIn('account_rename_live_character(', rename)
        self.assertNotIn('remove(', rename)
        self.assertNotIn('sha256_crypt', body('act_info', 'void do_password('))
        reconnect = body('comm', 'bool check_reconnect(')
        self.assertEqual(reconnect.count('login_account_character_access('), 2)
        self.assertNotIn('->pwd', reconnect)
        self.assertNotIn('close_socket(', body('comm', 'bool check_playing('))
        self.assertIn('PLAYER_LOAD_ACCOUNT', body('account_menu', 'static void select_character('))

    def test_account_transitions(self):
        source = (ROOT/'src/account.c').read_text()
        rename = source.split('AccountResult begin_account_character_rename(', 1)[1].split('\n}', 1)[0]
        self.assertLess(rename.index('login_account_character_access('), rename.index('write_private('))
        deletion = source.split('AccountResult delete_character_record(', 1)[1].split('\n}', 1)[0]
        self.assertIn('if(!associated)', deletion)
        auth = (ROOT/'src/new_auth.c').read_text()
        for function in ['check_auth_state','do_authorize']:
            body = auth.split('void '+function+'(',1)[1].split('\n}',1)[0]
            self.assertNotIn('extract_char(', body)
            self.assertNotIn('remove(buf)', body)
        creation = (ROOT/'src/genesis.c').read_text().split('static bool commit_new_account_character(',1)[1].split('\n}',1)[0]
        self.assertLess(creation.index('begin_login_character_creation'), creation.index('save_char_obj_checked'))
        self.assertLess(creation.index('case PLAYER_SAVE_UNCERTAIN'), creation.index('finish_login_character_creation'))
        self.assertIn('valid_race_id', creation)
        self.assertIn('valid_class_id', creation)
        wiz = (ROOT/'src/act_wiz.c').read_text()
        self.assertNotIn('remove(', wiz.split('void do_mortalize(',1)[1].split('\n}',1)[0])
        self.assertIn('PLAYER_LOAD_ACCOUNT', wiz.split('static bool prepare_reload(',1)[1].split('\n}',1)[0])
        copy = (ROOT/'src/copyover.c').read_text('latin1')
        self.assertIn('PLAYER_LOAD_ACCOUNT', copy)
        self.assertIn('login_account_character_access(', copy)

    def test_modern_reader_and_transactions(self):
        save = (ROOT/'src/save.c').read_text()
        self.assertIn('version_seen || !checked_numeric::read(fp, file_ver, 0, SAVEVERSION)', save)
        self.assertIn('if(class_seen || !read_player_registry_id', save)
        self.assertIn('if(race_seen || !read_player_registry_id', save)
        corpse = save.split('void load_corpses(void)', 1)[1].split('\n}', 1)[0]
        self.assertLess(corpse.index('while((de = readdir'), corpse.index('std::vector<CorpseRoot> roots'))
        self.assertLess(corpse.index('FileClose(fpArea)'), corpse.index('if(complete)'))
        self.assertLess(corpse.index('if(complete)'), corpse.index('obj_to_room(root.object'))
        self.assertIn('root.object->first_content', corpse)
        self.assertIn('else extract_obj(root.object)', corpse)
        self.assertIn('rejected_corpse_files.count', save)
        glory = (ROOT/'src/player.c').read_text().split('void do_glory(', 1)[1].split('\n}', 1)[0]
        self.assertEqual(glory.count('if(!confirm_glory())'), 11)
        self.assertIn('progression_snapshot::rollback(result)', glory)
        companion = (ROOT/'src/companion.c').read_text()
        self.assertEqual(companion.count('confirm_transition(prior, banks,'), 2)
        self.assertIn('banks.restore(*ch->pcdata)', companion)
        for code in (glory, companion): self.assertIn('progression_pending', code)

    def test_sparse_registry_consumers(self):
        build = (ROOT/'src/build.c').read_text('latin1')
        self.assertIn('valid_race_id(i) && !str_cmp(type, race_table[i]->race_name)', build)
        morph = (ROOT/'src/polymorph.c').read_text()
        edit = morph.split('void do_morphset(', 1)[1].split('\n}', 1)[0]
        self.assertIn('valid_class_id(i) && !str_cmp(class_table[i]->who_name', edit)
        for family, bank in [('class','classes'), ('race','races')]:
            self.assertLess(edit.index('!valid_'+family+'_id(value)'), edit.index('xTOGGLE_BIT(morph->'+bank))
        self.assertIn('i = get_pc_race(temp);', morph)
        self.assertIn('IS_IMMORTAL(ch) ? iRace : counter', (ROOT/'src/races.c').read_text())

    def test_fire_guard(self):
        source = (ROOT/'src/fight.c').read_text('latin1').split('int ris_damage(', 1)[1]
        self.assertRegex(source, r'if\(IS_AFFECTED\(ch, AFF_UNSEARING_SKIN\) && ris == RIS_FIRE\)\s*\{')
        self.assertIn('modifier = (dam / 5);', source.split('if(dam <= 0)', 1)[0])

    def test_quit_publication_order(self):
        body = (ROOT/'src/act_comm.c').read_text('latin1').split('static void quit_character(', 1)[1].split('void do_quit(', 1)[0]
        self.assertEqual(body.count('save_char_obj_checked('), 1)
        for step in ('remove_from_auth(', 'extract_char(', 'has left the game.'):
            self.assertLess(body.index('saved != PLAYER_SAVE_OK'), body.index(step))

    def test_wait_contract(self):
        header = (ROOT/'src/h/mud.h').read_text()
        self.assertNotIn('#define WAIT_STATE(', header)
        self.assertEqual(header.count('get_char_area args'), 1)
        self.assertIn('delay::calculate', (ROOT/'src/comm.c').read_text())
        def model(current, request, npc=False, immortal=False, flags=4, power=0):
            if not npc and flags > 4: request += flags - 4 + power
            elif not npc and immortal: request = 0
            return min(32767, max(0, current, request))
        self.assertEqual(model(7, 5), 7)
        self.assertEqual(model(0, 5, True, True, 9, 10), 5)
        self.assertEqual(model(0, 5, False, True, 5, 10), 16)
        self.assertEqual(model(0, 5, False, True), 0)
        self.assertEqual(model(0, 2147483647, flags=2147483647), 32767)

    def test_legacy_fields(self):
        raw = (FIX/'legacy-neutral.txt').read_bytes()
        report = convert(raw)
        row = report['records'][0]
        self.assertEqual((report['declared'],report['actual']), (133,1))
        self.assertEqual(row['fields']['CharNoArg'], 'You smile.\nYou wave.')
        self.assertEqual(row['fields']['OthersAuto'], '')
        self.assertEqual(row['lines']['Name'], 4)
        self.assertEqual(row['metadata']['self'], 1)
        self.assertEqual((report['preamble']+report['source_table']).encode('latin1'),raw)
        self.assertEqual(report, convert(raw))
        self.assertTrue(any('unsupported' in x for x in convert(raw.replace(b'$N', b'$z'))['records'][0]['review']))

    def test_legacy_corruption(self):
        raw = (FIX/'legacy-neutral.txt').read_bytes()
        for bad in (raw.replace(b'0 0 0 1', b'0 x 0 1'), raw.replace(b'wave.~', b'wave.'),
                    raw + raw.split(b'133\n')[-1], raw.replace(b'data-file', b'unknown'), raw[:-4]):
            with self.assertRaises(ValueError): convert(bad)

    def test_separate_registry_roundtrip(self):
        empty = b'#END\n'
        sample = (FIX/'neutral-social.dat').read_bytes().replace(b'OthersNoArg $n waves quietly.~\n', b'')
        self.assertTrue(validate(sample)[1])
        self.assertFalse(validate(sample, extended=True)[1])
        self.assertFalse(validate(empty, extended=True)[1])
        merged, before, after, _ = prepare(empty, sample, command_table(), True)
        self.assertEqual((before,after),(0,1))
        self.assertEqual(prepare(merged, sample, command_table(), True)[0], merged)
        with self.assertRaises(ValueError): prepare(empty, sample.replace(b'quietgreeting', b'wave'), {}, True)
        self.assertEqual(len(validate(PRODUCTION.read_bytes())[0]),202)
        self.assertNotEqual(XPRODUCTION,PRODUCTION)

    def test_private_recipients_model(self):
        def recipients(a,b,peer,back,age=18,ignored=False,npc=False,switch=False):
            return {a,b} if a and b and a!=b and peer==b and back==a and age>=18 and not (ignored or npc or switch) else set()
        self.assertEqual(recipients(1,2,2,1),{1,2})
        for case in (dict(age=17),dict(ignored=True),dict(npc=True),dict(switch=True)):
            self.assertFalse(recipients(1,2,2,1,**case))
        self.assertFalse(recipients(1,2,2,0))
        self.assertFalse(recipients(1,3,2,1))
        self.assertNotIn(3, recipients(1,2,2,1))

    def test_private_boundaries(self):
        for file in ('src/channels.c','src/i3.c'):
            self.assertNotIn('find_xsocial(', (ROOT/file).read_text())
        interp = (ROOT/'src/interp.c').read_text()
        self.assertIn('!player_input || invocation_is_forwarded()',interp)
        self.assertIn('d->xsocial_session = d->xsocial_partner = 0',interp)
        edit = (ROOT/'src/act_wiz.c').read_text()
        self.assertIn('draft->extended != extended',edit)
        self.assertIn('draft->revision != social->revision',edit)
        send = (ROOT/'src/comm.c').read_text().split('void private_social(',1)[1].split('\n}',1)[0]
        self.assertNotIn('mprog_act_trigger(',send)
        self.assertIn('snoop_by',send)

    def test_affect_identity_model(self):
        slots = [95,39,39,77,95]
        def encode(location, value):
            if location not in {30,56,57,60,68}: return value
            if not 0 < value < len(slots) or slots.count(slots[value]) != 1: raise ValueError
            return slots[value]
        self.assertEqual(encode(1,95),95)
        self.assertEqual(slots.index(encode(30,3)),3)
        for invalid in (-1,0,1,2,4,5):
            with self.assertRaises(ValueError): encode(30,invalid)
        source = (ROOT/'src/save.c').read_text()
        self.assertIn('if(!strcmp(word, "AffectL"))',source)
        self.assertIn('affect_identity::unique_slot',source)

    def test_unapproved_launch_mapping(self):
        import json
        base, slots, morphs = inventory()
        plan = proposal(base)
        from preview_identities import state
        approved = json.loads((ROOT/'doc/stage-launch4-identity-proposal.json').read_text())
        self.assertFalse(preview(approved, base, slots, morphs))
        self.assertEqual(state(approved)['pending'], [])
        self.assertEqual(len(state(approved)['verified_applied']), 15)
        self.assertEqual(state(approved), state(proposal(inventory()[0])))
        self.assertEqual(len(preview(plan, base, slots, morphs)), 17)
        self.assertTrue(all(not row['approved'] for family in ('skills','morphs','numeric') for row in plan[family]))
        self.assertIsNone(plan['numeric'][0]['resolution'])
        self.assertEqual(len({row['proposed'] for row in plan['skills']}), 13)
        self.assertIn(405, slots)
        self.assertNotIn(405, base['skill_candidates'])
        bad = deepcopy(plan)
        bad['skills'][0]['proposed'] = 405
        with self.assertRaises(ValueError): preview(bad, base, slots, morphs)
        bad = deepcopy(plan)
        bad['skills'][1]['proposed'] = 416
        with self.assertRaises(ValueError): preview(bad, base, slots | {416}, morphs)

    def test_mapping_validation(self):
        base, slots, morphs = inventory()
        self.assertTrue(preview(base,base,slots,morphs))
        plan = deepcopy(base)
        for group, start in [('skills',10000), ('morphs',20000)]:
            for i,row in enumerate(plan[group]): row.update(approved=True, proposed=start+i)
        self.assertTrue(preview(plan,base,slots,morphs))
        for target in (0,32768,10001,next(iter(slots-{0}))):
            bad=deepcopy(plan); bad['skills'][0]['proposed']=target
            with self.assertRaises(ValueError): preview(bad,base,slots,morphs)
        bad=deepcopy(plan);bad['skills'].pop()
        with self.assertRaises(ValueError): preview(bad,base,slots,morphs)
        synthetic = dict(skills=[dict(name='test',old=12,proposed=None,approved=False)],morphs=[],numeric=[],
                         skill_candidates=[],morph_candidates=[],compatibility='fixture',compatibility_approved=False)
        approved=deepcopy(synthetic);approved['skills'][0].update(proposed=13,approved=True);approved['compatibility_approved']=True
        self.assertFalse(preview(approved,synthetic,set(),set()))

    def test_required_item_publication(self):
        source = (ROOT/'src/player.c').read_text().split('void glory_add(',1)[1].split('void do_glory(',1)[0]
        self.assertLess(source.index('strchr(argument'), source.index('ch->quest_curr -= cost'))
        self.assertLess(source.index('progression_snapshot::rollback(result)'), source.index('undo_charge(live)'))
        self.assertIn('progression_snapshot::charged_item', source)
        self.assertIn('if(new_owner) STRFREE(live->owner)', source)
        self.assertIn('confirm_item(previous, -1)', source)
        self.assertIn('confirm_item(NULL, value)', source)
        save = (ROOT/'src/save.c').read_text()
        self.assertIn('if(ch && !IS_NPC(ch) && file_ver > 1 && wear_loc', save)

    def test_disabled_demotion_and_manual_affects(self):
        wiz = (ROOT/'src/act_wiz.c').read_text()
        body = wiz.split('void do_mortalize(',1)[1].split('\n}',1)[0]
        self.assertIn('Mortalization refused', body)
        for operation in ('save_char', 'extract_obj', 'rename(', 'remove(', 'victim->', 'fold_area'):
            self.assertNotIn(operation, body)
        freeze = wiz.split('void do_afreeze(',1)[1].split('\n}',1)[0]
        self.assertLess(freeze.index('get_trust(victim)'), freeze.index('xTOGGLE_BIT'))
        self.assertIn('progression_snapshot::rollback(result)', freeze)
        rating = (ROOT/'src/player.c').read_text().split('void do_addaffects(',1)[1].split('\n}',1)[0]
        for guard in ('!IS_IMMORTAL(ch)', '|| *argument', 'ITEM_PROTOTYPE'):
            self.assertLess(rating.index(guard), rating.index('assign(pObjIndex->rating'))
        self.assertNotIn('first_affect', rating)
        self.assertNotIn('UNLINK', rating)
        build = (ROOT/'src/build.c').read_text('latin1')
        for action in ('affect', 'rmaffect'):
            self.assertIn('!can_omodify(ch, obj)', build.split(f'if(!str_cmp(arg2, "{action}"))',1)[1][:300])

    def test_sparse_ban_and_morph_consumers(self):
        source = (ROOT/'src/ban.c').read_text()
        for kind in ('class','race'):
            self.assertIn(f'!valid_{kind}_id(value)', source)
            self.assertGreaterEqual(source.count(f'valid_{kind}_id(i)'), 2)
        self.assertNotIn('atoi(', source)
        self.assertIn('checked_numeric::assign(expires, mktime(&date))', source)
        self.assertIn('valid_race_id(iRace)', (ROOT/'src/genesis.c').read_text())
        self.assertIn('valid_class_id(x)', (ROOT/'src/polymorph.c').read_text())

    def test_build_modes(self):
        make=(ROOT/'src/Makefile').read_text()
        for token in ('o/debug','o/sanitize','-fsanitize=address,undefined','-Wconversion','xsocials.c','$(OBJDIR)/%.o'):
            self.assertIn(token,make)
        self.assertNotIn('-g -O $(W_FLAGS)',make)
