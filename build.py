"""Build a drop-in DLL from the pinned runtime ABI. Never rewrites the game executable."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import zipfile
from make_profile import emit

VERSION = '5.2.0'
MODULES = ['native_dualsense','dualsense_link','bt_audio','hd_rumble','bow_feedback','game_combat','game_contacts','game_results',
           'glide_feedback','sound_owner','vehicle_feedback','event_haptics','audio_probe',
           'map_gestures','game_map','game_health','hp_light','heal_feedback','heartbeat','effect_report','limiter','haptic_mix']
HOOKS = ['poll_merged','input_rumble','play','ov_vib_permit','audio_mixer_render','plat_exit',
         'f_7001b7b808','f_7002154790','f_70020c7e10','f_70023f96e0','f_70023f9984','f_70023fa4e0']
AUDIO_MIXER_GLOBALS = ['audio_mixer_open','audio_mixer_set_running','audio_mixer_close','audio_mixer_pace_ns',
                         'audio_mixer_update_routing','audio_mixer_update_effects','audio_mixer_effect_result',
                         'audio_mixer_sink_written','audio_mixer_render','audio_device_handler']
KNOWN_LAYOUTS = {'0.3','0.5','0.6'}

def run(command):
    return subprocess.run([str(x) for x in command],check=True,text=True,capture_output=True)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--setup',required=True,type=Path)
    p.add_argument('--game',type=Path,help='Legacy argument; no game executable is needed to build the DLL')
    p.add_argument('--map',type=Path,help='Legacy argument; native addresses are resolved at runtime')
    p.add_argument('--profile',type=Path,action='append',default=None,help='Reviewed runtime ABI profile JSON; repeat to embed several 0.5.x/0.6.x runtimes in one DLL')
    p.add_argument('--out',required=True,type=Path)
    p.add_argument('--zip',action='store_true',help='Also write a release ZIP with version.dll and the ZeldaDualSense folder')
    a=p.parse_args();root=Path(__file__).resolve().parent;setup=a.setup.resolve();out=a.out.resolve()
    out.mkdir(parents=True,exist_ok=True);obj=out/'obj';obj.mkdir(exist_ok=True)
    gen=out/'generated';gen.mkdir(exist_ok=True)
    release=out/'release';assets=release/'ZeldaDualSense';assets.mkdir(parents=True,exist_ok=True)
    clang=setup/'llvm/bin/clang.exe';nm=setup/'llvm/bin/llvm-nm.exe'
    paths=a.profile or [Path('compatibility.json')]
    profiles=[json.loads((path if path.is_absolute() else root/path).read_text(encoding='utf-8')) for path in paths]
    layouts={profile.get('runtime_layout') or ('0.5' if profile.get('runtime_commit')=='889da4e742729f9d810d0e6cafd20884b11e566b' else '0.3') for profile in profiles}
    if not layouts<=KNOWN_LAYOUTS:raise ValueError('Unknown runtime layout: '+str(sorted(layouts)))
    if '0.3' in layouts and layouts!={'0.3'}:raise ValueError('0.3 profiles use a different mixer layout and cannot share one DLL with 0.5/0.6: '+str(sorted(layouts)))
    primary={entry['name'] for profile in profiles for entry in profile['profiles']}
    emit(profiles,gen/'host_profile.h')
    with (gen/'host_profile.h').open('a',encoding='ascii') as header:header.write('#define MOD_VERSION "'+VERSION+'"\n')
    flags=['-O2','-Wall','-Wextra','-Werror','-fno-strict-aliasing','-march=x86-64-v3',
           '-ffile-prefix-map='+str(root)+'=.','-ffile-prefix-map='+str(setup)+'=TotK-Setup',
           '-D_WIN32_WINNT=0x0A00','-DRT_CPU_LEVEL=3','-DDS_DROPIN',
           *['-I'+str(d) for d in [root/'src',root/'src/core',gen,setup/'runtime',setup/'runtime/deps/include',root/'third_party/minhook/include']]]
    objects=[]
    for name in MODULES:
        target=obj/(name+'.o');run([clang,*flags,'-c',root/'src/core'/f'{name}.c','-o',target]);objects.append(target)
    # The runtime Mixer structure differs between 0.5.x and 0.6.x (0.6.0 adds audio_init before rate).
    # Build one copy of the mixer per layout so one DLL can carry profiles of both families.
    variants=[('0.3',[],'ds_030_')] if layouts=={'0.3'} else [('0.5',['-DDS_RUNTIME_051'],'ds_050_'),
                                                               ('0.6',['-DDS_RUNTIME_051','-DDS_RUNTIME_060'],'ds_060_')]
    for layout,variant_flags,prefix in variants:
        renames=[f'-D{name}={prefix}{name}' for name in AUDIO_MIXER_GLOBALS]
        target=obj/f'audio_mixer_{layout}.o'
        run([clang,*flags,*variant_flags,*renames,'-c',root/'src/core/audio_mixer.c','-o',target])
        objects.append(target)
    selector=gen/'audio_mixer_select.c'
    selector_text='#include <stdint.h>\n#include "compatibility.h"\ntypedef struct AudioRenderer AudioRenderer;\n'
    for layout,_,prefix in variants:
        selector_text+=f'extern void {prefix}audio_mixer_render(AudioRenderer *,double);\n'
    if layouts=={'0.3'}:
        selector_text+='void audio_mixer_render(AudioRenderer *r,double seconds){ds_030_audio_mixer_render(r,seconds);}\n'
    else:
        selector_text+='void audio_mixer_render(AudioRenderer *r,double seconds){\n'
        selector_text+='    if(ds_active_runtime_layout==DS_RUNTIME_LAYOUT_060)ds_060_audio_mixer_render(r,seconds);\n'
        selector_text+='    else ds_050_audio_mixer_render(r,seconds);\n}\n'
    selector.write_text(selector_text,encoding='ascii')
    target=obj/'audio_mixer_select.o';run([clang,*flags,'-c',selector,'-o',target]);objects.append(target)
    defined=set();undefined=set()
    for target in objects:
        for line in run([nm,target]).stdout.splitlines():
            match=re.match(r'(?:[0-9a-f]+\s+)?([A-Za-z?])\s+(\S+)$',line.strip())
            if match:
                kind,name=match.groups()
                (undefined if kind=='U' else defined).add(name)
    # Bridge only references that actually exist in this exact runtime. CRT, Win32 and SDL resolve normally.
    external=sorted(name for name in undefined-defined if name.startswith(('audio_','cfg_','ipc_','kern_','rt_')) and name!='rt_trace')
    external=[x for x in external if x not in ['cfg_get','cfg_double']]
    if set(external)-primary:raise ValueError('Unprofiled runtime API: '+str(set(external)-primary))
    (gen/'bridges.S').write_text('.text\n'+''.join(f'.globl {name}\n{name}:\n jmp *ds_host_{name}(%rip)\n' for name in external),encoding='ascii')
    (gen/'bridges.c').write_text('#include <stdint.h>\n#include "host_profile.h"\n'+''.join(f'void *ds_host_{n};\n' for n in external)+
        'void ds_bind_host(uintptr_t base){\n'+''.join(f'ds_host_{n}=(void *)(base+RVA_{n});\n' for n in external)+'}\n',encoding='ascii')
    for source in [root/'src/plugin.c',root/'src/compatibility.c',gen/'bridges.S',gen/'bridges.c',*[root/'third_party/minhook/src'/f for f in ['buffer.c','hook.c','trampoline.c','hde/hde64.c']]]:
        target=obj/(source.name+'.o');run([clang,*flags,*([] if source.suffix=='.S' else ['-Wno-unused-parameter']),'-c',source,'-o',target]);objects.append(target)
    response=out/'core.rsp';response.write_text('\n'.join('"'+x.as_posix()+'"' for x in objects),encoding='utf-8')
    result=run([clang,'-shared','-fuse-ld=lld','@'+str(response),'-L'+str(setup/'runtime/deps/lib'),'-lSDL3','-lbcrypt','-luser32','-o',assets/'ZeldaDualSense.dll'])
    if result.stdout:print(result.stdout)
    names=re.findall(r'(?m)^FORWARD\([^,]+,(\w+),',(root/'src/loader.c').read_text())
    (gen/'version.def').write_text('LIBRARY version\nEXPORTS\n'+''.join(f'{n}=Proxy_{n}\n' for n in names),encoding='ascii')
    run([clang,'-O2','-Wall','-Wextra','-Werror','-shared',root/'src/loader.c',gen/'version.def','-o',release/'version.dll'])
    shutil.copyfile(root/'dualsense-sounds.tsv',assets/'dualsense-sounds.tsv')
    shutil.copyfile(root/'ZeldaDualSense.ini',assets/'ZeldaDualSense.ini')
    for name in ['README.md','README.ru.md','CHANGELOG.md','VALIDATION.md']:
        shutil.copyfile(root/name,assets/name)
    licenses=assets/'licenses';licenses.mkdir(exist_ok=True)
    shutil.copyfile(root/'third_party/licenses/TotK-PC-Recomp-MIT.txt',licenses/'TotK-PC-Recomp-MIT.txt')
    shutil.copyfile(root/'third_party/minhook/LICENSE.txt',licenses/'MinHook.txt')
    shutil.copyfile(root/'LICENSE',licenses/'ZeldaDualSense-MIT.txt')
    for dll in [release/'version.dll',assets/'ZeldaDualSense.dll']:
        run([setup/'llvm/bin/llvm-strip.exe','--strip-debug',dll])
    manifest={'version':VERSION,'compatibility':'COFF symbols and relocation-independent ABI fingerprints','runtime_layout':'+'.join(sorted(layouts)),
              'runtime_layouts':sorted(layouts),'runtime_commits':[profile['runtime_commit'] for profile in profiles],
              'files':{str(x.relative_to(release)).replace('\\','/'):hashlib.sha256(x.read_bytes()).hexdigest() for x in release.rglob('*') if x.is_file()}}
    (out/'build.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    if a.zip:
        labels='-'.join((profile.get('label') or profile['runtime_commit'][:7]) for profile in profiles)
        archive=out/f'ZeldaDualSense-{VERSION}-{labels}-windows.zip'
        with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as package:
            for item in sorted(release.rglob('*')):
                if item.is_file():package.write(item,item.relative_to(release))
            package.write(out/'build.json','build.json')
        print(f'Packaged {archive}')
    print(f'Built {release}; {len(external)} native runtime bridges; {len(HOOKS)} game hooks')

if __name__=='__main__':
    try:main()
    except subprocess.CalledProcessError as e:
        print(e.stdout or '');print(e.stderr or '');raise
