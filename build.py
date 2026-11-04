"""Build a drop-in DLL from the pinned runtime ABI. Never rewrites the game executable."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess

VERSION = '3.3.0-beta.1'
STOCK_SHA = 'fcf9acd58d940c6c70a0ade0c77075470267ee24ccd9170757a2b360e23d5aeb'
MODULES = ['native_dualsense','hd_rumble','bow_feedback','game_combat','game_contacts','game_results',
           'glide_feedback','sound_owner','vehicle_feedback','background_mix','event_haptics','audio_probe',
           'map_gestures','game_map','game_health','audio_mixer']
HOOKS = ['poll_merged','input_rumble','play','ov_vib_permit','audio_mixer_render','plat_exit',
         'f_7001b7b808','f_7002154790','f_70020c7e10','f_70023f96e0','f_70023f9984','f_70023fa4e0']

def run(command):
    return subprocess.run([str(x) for x in command],check=True,text=True,capture_output=True)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--setup',required=True,type=Path)
    p.add_argument('--game',required=True,type=Path)
    p.add_argument('--map',required=True,type=Path)
    p.add_argument('--out',required=True,type=Path)
    a=p.parse_args();root=Path(__file__).resolve().parent;setup=a.setup.resolve();out=a.out.resolve()
    if hashlib.sha256(a.game.read_bytes()).hexdigest()!=STOCK_SHA:raise ValueError('Unverified executable: refusing to generate a compatibility profile')
    out.mkdir(parents=True,exist_ok=True);obj=out/'obj';obj.mkdir(exist_ok=True)
    gen=out/'generated';gen.mkdir(exist_ok=True)
    release=out/'release';assets=release/'ZeldaDualSense';assets.mkdir(parents=True,exist_ok=True)
    clang=setup/'llvm/bin/clang.exe';nm=setup/'llvm/bin/llvm-nm.exe'
    symbols={}
    for line in a.map.read_text(encoding='utf-8').splitlines():
        parts=line.split()
        if len(parts)==4 and re.fullmatch('[0-9a-f]+',parts[0]):
            symbols.setdefault(parts[3],set()).add(int(parts[0],16))
    def rva(name):
        hits=symbols.get(name,set())
        if len(hits)!=1:raise ValueError(f'Expected a unique stock symbol: {name}: {hits}')
        return next(iter(hits))
    # The generated layout only describes guest addresses; no translated game object is linked or distributed.
    cache=a.map.resolve().parent
    flags=['-O2','-Wall','-Wextra','-Werror','-fno-strict-aliasing','-march=x86-64-v3',
           '-ffile-prefix-map='+str(root)+'=.','-ffile-prefix-map='+str(setup)+'=TotK-Setup',
           '-D_WIN32_WINNT=0x0A00','-DRT_CPU_LEVEL=3','-DDS_DROPIN',
           *['-I'+str(d) for d in [root/'src',root/'src/core',gen,setup/'runtime',cache.parent/'gen',cache,setup/'runtime/deps/include',root/'third_party/minhook/include']]]
    objects=[]
    for name in MODULES:
        target=obj/(name+'.o');run([clang,*flags,'-c',root/'src/core'/f'{name}.c','-o',target]);objects.append(target)
    defined=set();undefined=set()
    for target in objects:
        for line in run([nm,target]).stdout.splitlines():
            match=re.match(r'(?:[0-9a-f]+\s+)?([A-Za-z?])\s+(\S+)$',line.strip())
            if match:
                kind,name=match.groups()
                (undefined if kind=='U' else defined).add(name)
    # Bridge only references that actually exist in this exact runtime. CRT, Win32 and SDL resolve normally.
    external=sorted(name for name in undefined-defined if name in symbols and name.startswith(('audio_','cfg_','ipc_','kern_','rt_')) and name!='rt_trace')
    external=[x for x in external if x not in ['cfg_get','cfg_double']]
    table=external+['cfg_get','cfg_double','pad','g_block','g_menu','vib_allowed']+HOOKS
    (gen/'host_profile.h').write_text('#pragma once\n#define MOD_VERSION "'+VERSION+'"\n#define STOCK_SHA "'+STOCK_SHA+'"\n'+
        '\n'.join(f'#define RVA_{name} 0x{rva(name):x}u' for name in table)+'\n'+
        'static const unsigned char stock_hash[32]={'+','.join('0x'+STOCK_SHA[i:i+2] for i in range(0,64,2))+'};\n',encoding='ascii')
    (gen/'bridges.S').write_text('.text\n'+''.join(f'.globl {name}\n{name}:\n jmp *ds_host_{name}(%rip)\n' for name in external),encoding='ascii')
    (gen/'bridges.c').write_text('#include <stdint.h>\n#include "host_profile.h"\n'+''.join(f'void *ds_host_{n};\n' for n in external)+
        'void ds_bind_host(uintptr_t base){\n'+''.join(f'ds_host_{n}=(void *)(base+RVA_{n});\n' for n in external)+'}\n',encoding='ascii')
    for source in [root/'src/plugin.c',gen/'bridges.S',gen/'bridges.c',*[root/'third_party/minhook/src'/f for f in ['buffer.c','hook.c','trampoline.c','hde/hde64.c']]]:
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
    manifest={'version':VERSION,'stock_exe_sha256':STOCK_SHA,'runtime_commit':'ab1dee5bdb9089399b2000880eaa8f702a846f89',
              'files':{str(x.relative_to(release)).replace('\\','/'):hashlib.sha256(x.read_bytes()).hexdigest() for x in release.rglob('*') if x.is_file()}}
    (out/'build.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'Built {release}; {len(external)} native runtime bridges; {len(HOOKS)} game hooks')

if __name__=='__main__':
    try:main()
    except subprocess.CalledProcessError as e:
        print(e.stdout or '');print(e.stderr or '');raise
