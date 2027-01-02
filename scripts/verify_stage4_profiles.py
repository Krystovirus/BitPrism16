"""Audit the read-only profile database as packaged, including its link to the source files."""
from pathlib import Path
import json,re,sys,zipfile
base=Path(__file__).resolve().parents[1]/'app/src/main/assets'
def verify(apk):
    with zipfile.ZipFile(apk) as z:
        def get(name):
            body=z.read('assets/'+name)
            assert body==(base/name).read_bytes(),name
            return body.decode('utf-8')
        keys=set()
        ids=set()
        active=set()
        for row in get('db/md_companions.tsv').splitlines():
            if row.startswith('#'):continue
            game,title,enabled,all_keys,*buttons=row.split('\t')
            assert game not in ids and title
            ids.add(game)
            hashes=all_keys.split(',')
            for h in hashes:
                assert re.fullmatch('[a-f0-9]{40}',h) and h not in keys
                keys.add(h)
            if enabled!='-':
                live=set(enabled.split(','))
                assert live<=set(hashes)
                active.update(live)
            else:assert buttons
            for b in buttons:
                assert re.fullmatch('(A|B|C|X|Y|Z|Start|Mode)=.+',b)
        assert (len(ids),len(keys),len(active))==(107,250,20)
        carts=set()
        profiles=set()
        for row in get('db/companion_revisions.tsv').splitlines():
            system,sha,path=row.split('\t')
            assert sha not in carts and re.fullmatch('[a-f0-9]{40}',sha)
            carts.add(sha)
            d=json.loads(get(path))
            assert d['game_id'].startswith(system.lower()+'_')
            assert path=='profiles/read_only/'+d['game_id']+'.json'
            profiles.add(path)
            assert d['layout_mode']=='readonly_deck' and d['safe_write_guard']['allowed_values']==[]
            assert not d['quick_equip_slots'] and d['telemetry_badges']
            assert all(b['key'] in d['memory_bindings'] for b in d['telemetry_badges'])
            for b in d['memory_bindings'].values():
                assert b['domain']=='WRAM' and b['type'] in ('u8','u16_le')
                assert int(b['addr'],16) in range((2048 if system=='NES' else 131072)-(b['type']=='u16_le'))
        assert (len(profiles),len(carts))==(28,32)
        assert not any(n.lower().endswith(('.gen','.sms','.gg','.sav','.srm','.keystore')) for n in z.namelist())
        print('PASS MD 107 profiles / 250 identities / 20 live, NES+SNES 28 profiles / 32 identities')
if __name__=='__main__':verify(sys.argv[1])
