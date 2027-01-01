"""Exercise PE/COFF parsing and ABI checks using tiny synthetic files, not a game dump."""
import argparse
import copy
import hashlib
from pathlib import Path
import struct
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from make_profile import emit

def profile():
    poll=b'\xe8'+b'\0'*4+b'\x48\x8b\x05'+b'\0'*4+b'\xc3'
    audio=b'\xf3\x0f\x10\x05'+b'\0'*4+b'\xc3'
    return {'runtime_layout':'0.5','names':['poll_merged','pad','audio_mixer_render','rt_game_version','helper'],'profiles':[
        {'name':'poll_merged','kind':'function','size':len(poll),'hash':hashlib.sha256(poll).hexdigest(),
         'refs':[{'offset':1,'end':5,'kind':'symbol','symbol':4,'addend':0},
                 {'offset':8,'end':12,'kind':'symbol','symbol':1,'addend':0}]},
        {'name':'pad','kind':'data','size':8},
        {'name':'audio_mixer_render','kind':'function','size':len(audio),'hash':hashlib.sha256(audio).hexdigest(),
         'refs':[{'offset':4,'end':8,'kind':'constant','size':4,'hash':hashlib.sha256(struct.pack('<f',1.25)).hexdigest()}]},
        {'name':'rt_game_version','kind':'constant','size':4}]}

def fixture(relocated=False):
    text,data,ro=(0x6000,0xa000,0x12000) if relocated else (0x1000,0x2000,0x3000)
    helper=0x70 if relocated else 0x40
    b=bytearray(0xa00);b[:2]=b'MZ';struct.pack_into('<I',b,0x3c,0x80);b[0x80:0x84]=b'PE\0\0'
    struct.pack_into('<HHIIIHH',b,0x84,0x8664,3,0x11223344 if relocated else 0,0xa00,5,0xf0,0x22)
    optional=0x98;struct.pack_into('<H',b,optional,0x20b);struct.pack_into('<Q',b,optional+24,0x140000000)
    struct.pack_into('<II',b,optional+32,0x1000,0x200);struct.pack_into('<II',b,optional+56,ro+0x1000,0x400)
    struct.pack_into('<I',b,optional+108,16)
    for i,(name,rva,raw,flags) in enumerate([(b'.text',text,0x400,0x60000020),(b'.data',data,0x600,0xc0000040),(b'.rdata',ro,0x800,0x40000040)]):
        struct.pack_into('<8sIIIIIIHHI',b,optional+0xf0+i*40,name,0x200,rva,0x200,raw,0,0,0,0,flags)
    b[0x400:0x40d]=b'\xe8'+struct.pack('<i',helper-5)+b'\x48\x8b\x05'+struct.pack('<i',data-(text+12))+b'\xc3'
    b[0x420:0x429]=b'\xf3\x0f\x10\x05'+struct.pack('<i',ro+4-(text+0x20+8))+b'\xc3'
    b[0x400+helper]=0xc3;struct.pack_into('<If',b,0x800,143,1.25)
    strings=bytearray(4)
    for name,value,section,kind in [('poll_merged',0,1,0x20),('pad',0,2,0),('audio_mixer_render',0x20,1,0x20),('rt_game_version',0,3,0),('helper',helper,1,0x20)]:
        encoded=name.encode()
        if len(encoded)<=8:field=encoded.ljust(8,b'\0')
        else:field=struct.pack('<II',0,len(strings));strings+=encoded+b'\0'
        b+=struct.pack('<8sIhHBB',field,value,section,kind,2,0)
    struct.pack_into('<I',strings,0,len(strings));b+=strings
    if relocated:b+=b'harmless resource/debug overlay'
    return b

def main():
    p=argparse.ArgumentParser();p.add_argument('--clang',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
    out=a.out.resolve();out.mkdir(parents=True,exist_ok=True);emit(profile(),out/'host_profile.h')
    exe=out/'test-compatibility.exe'
    subprocess.run([str(a.clang),'-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),'-I'+str(out),
                    str(ROOT/'src/compatibility.c'),str(ROOT/'src/test_compatibility.c'),'-lbcrypt','-municode','-o',str(exe)],check=True)
    good=fixture();cases={'original':(good,True),'relocated':(fixture(True),True)}
    def case(name,offset,fmt,value):
        changed=bytearray(good);struct.pack_into(fmt,changed,offset,value);cases[name]=(changed,False)
    case('code-change',0x40c,'B',0xcc)
    case('wrong-call-target',0x401,'i',0x20-5)
    case('wrong-global-target',0x408,'i',0x2001-0x100c)
    case('wrong-constant',0x804,'f',2.0)
    case('wrong-guest',0x800,'I',121)
    case('stripped-symbols',0x8c,'I',0)
    case('bad-string-offset',0xa00+4,'I',0xffffffff)
    case('bad-aux-count',0xa00+17,'B',255)
    case('bad-section-value',0xa00+8,'I',0xffffffff)
    case('bad-section-flags',0x98+0xf0+40+36,'I',0xe0000040)
    case('wrong-machine',0x84,'H',0xaa64)
    case('wrong-image-size',0x98+56,'I',0x100)
    cases['truncated']=(good[:0xa20],False);cases['short-file']=(b'MZ',False)
    for name,(data,expected) in cases.items():
        path=out/(name+'.bin');path.write_bytes(data)
        result=subprocess.run([str(exe),str(path)],text=True,capture_output=True)
        if result.returncode!=(0 if expected else 1):raise AssertionError((name,result.returncode,result.stdout,result.stderr))
        if not expected and 'REJECTED:' not in result.stdout:raise AssertionError(name)
    # Several reviewed runtimes in one DLL: a broken first set must not hide the matching second one.
    wrong=copy.deepcopy(profile());right=copy.deepcopy(profile())
    wrong['label']='wrong';wrong['runtime_commit']='wrong';wrong['runtime_layout']='0.5'
    right['label']='right';right['runtime_commit']='right';right['runtime_layout']='0.6'
    for entry in wrong['profiles']:
        if entry['name']=='poll_merged':entry['hash']='00'*32
    emit([wrong,right],out/'host_profile.h')
    multi=out/'test-compatibility-multi.exe'
    subprocess.run([str(a.clang),'-O2','-Wall','-Wextra','-Werror','-I'+str(ROOT/'src'),'-I'+str(out),
                    str(ROOT/'src/compatibility.c'),str(ROOT/'src/test_compatibility.c'),'-lbcrypt','-municode','-o',str(multi)],check=True)
    for name,data,expected in [('multi-select',fixture(),True),('multi-reject',cases['code-change'][0],False)]:
        path=out/(name+'.bin');path.write_bytes(data)
        result=subprocess.run([str(multi),str(path)],text=True,capture_output=True)
        if result.returncode!=(0 if expected else 1):raise AssertionError((name,result.returncode,result.stdout,result.stderr))
        if expected and ('runtime right' not in result.stdout or 'layout=2' not in result.stdout):raise AssertionError(('selected wrong set',result.stdout))
    print(f'PASS: {len(cases)} PE/COFF cases; relocated code/data, wrong calls/globals/constants, malformed and stripped images; multi-profile selection and layout selection.')

if __name__=='__main__':main()
