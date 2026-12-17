"""Run existing core regression tests without game files or a controller."""
import argparse
from pathlib import Path
import subprocess
import sys

CASES={
    'hd':('hd_rumble','test_hd'),
    'health':('game_health','test_health'),
    'heal':('heal_feedback','test_heal_feedback'),
    'heart':('heartbeat','test_heartbeat'),
    'lightbar':('hp_light','test_hp_light'),
    'effect':('effect_report','test_effect_report'),
    'limiter':('limiter','test_limiter'),
    'bow':('bow_feedback','test_bow_feedback'),
    'combat':('game_combat','test_combat'),
    'contacts':('game_contacts','test_contacts'),
    'results':('game_results','test_results'),
    'glide':('glide_feedback','test_glide'),
    'owners':('sound_owner','test_sound_owner'),
    'vehicle':('vehicle_feedback','test_vehicle'),
    'hmix':('haptic_mix+limiter','test_haptic_mix'),
    'events':('event_haptics','test_event_haptics'),
    'link':('dualsense_link','test_link'),
    'bt':('bt_audio','test_bt_audio'),
    'gestures':('map_gestures','test_map_gestures'),
    'map':('game_map','test_game_map'),
    'catalog':('audio_probe','test_audio_probe'),
}

def main():
    p=argparse.ArgumentParser();p.add_argument('--clang',required=True,type=Path)
    p.add_argument('--out',type=Path,default=Path('build/tests'));args=p.parse_args()
    root=Path(__file__).resolve().parent;out=args.out.resolve();out.mkdir(parents=True,exist_ok=True)
    for name,(modules,test) in CASES.items():
        exe=out/f'test-{name}.exe'
        sources=[str(root/'src/core'/f'{module}.c') for module in modules.split('+')]
        subprocess.run([str(args.clang),'-O2','-Wall','-Wextra','-Werror','-DDS_DROPIN',
                        '-I'+str(root/'src/core'),'-I'+str(root/'tests/stubs'),*sources,str(root/'tests'/f'{test}.c'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
        if name=='catalog':
            for flag in ['--crlf','--bad-schema']:subprocess.run([str(exe),flag],check=True)
    print(f'PASS: {len(CASES)} core test executables; catalog LF/CRLF/schema checks.')
    subprocess.run([sys.executable,str(root/'tests/test_compatibility.py'),'--clang',str(args.clang),'--out',str(out/'compatibility')],check=True)

if __name__=='__main__':main()
