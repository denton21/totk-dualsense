"""Generate relocation-independent function fingerprints from a reviewed reference.

The output contains hashes, symbol names and operand offsets, never game instructions.
"""
import argparse
import bisect
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
from pe_profile import PE

REFERENCE_SHA='fcf9acd58d940c6c70a0ade0c77075470267ee24ccd9170757a2b360e23d5aeb'
REFERENCE_RUNTIME='ab1dee5bdb9089399b2000880eaa8f702a846f89'
DATA={'pad':8,'g_block':4,'g_menu':4,'vib_allowed':4,'rt_game_version':4}

def profile_symbol(pe,name):
    entries=pe.symbols.get(name,set())
    if len(entries)==1:return next(iter(entries))
    if name=='g_menu':
        # Recomp 0.5.1 adds a second game-state symbol with this name. The runtime
        # menu latch is the word immediately before the unique g_block symbol.
        candidate=pe.symbol('g_block')-4
        if candidate in entries:return candidate
    raise ValueError(f'Expected one reviewed symbol {name}, found {len(entries)}')

def generate(exe,llvm,names,reference_sha=REFERENCE_SHA,runtime_commit=REFERENCE_RUNTIME):
    pe=PE(exe)
    if hashlib.sha256(pe.data).hexdigest()!=reference_sha:raise ValueError('Reference executable SHA-256 does not match --reference-sha256')
    if int.from_bytes(pe.read(pe.symbol('rt_game_version'),4),'little')!=143:raise ValueError('Wrong guest version')
    functions=[name for name in names if name not in DATA]
    command=[str(llvm/'llvm-objdump.exe'),'-d','--x86-asm-syntax=intel','--disassemble-symbols='+','.join(functions),str(exe)]
    dump=subprocess.run(command,check=True,text=True,capture_output=True).stdout
    instructions={name:[] for name in functions};current=None
    for line in dump.splitlines():
        header=re.match(r'^([0-9a-f]+) <([^>]+)>:',line)
        if header:current=header[2] if header[2] in instructions else None
        parts=line.split('\t',1)
        match=re.match(r'^([0-9a-f]+):\s+([0-9a-f ]+)$',parts[0])
        if match and current and len(parts)==2:instructions[current].append((int(match[1],16)-pe.image_base,bytes.fromhex(match[2]),parts[1].strip()))
    addresses=sorted(pe.at)
    all_names=list(names)
    def name_id(name):
        if name not in all_names:all_names.append(name)
        return all_names.index(name)
    def named_target(target):
        entries=pe.at.get(target,[]);addend=0
        if not entries:
            before=addresses[bisect.bisect_right(addresses,target)-1]
            if pe.section(before)['rva']!=pe.section(target)['rva'] or target-before>256:return None
            entries=pe.at[before];addend=target-before
        entries=sorted(entries,key=lambda item:(len(pe.symbols[item[0]])!=1,item[0].startswith('.'),item[0]))
        return name_id(entries[0][0]),addend
    profiles=[]
    for name in names:
        rva=profile_symbol(pe,name)
        if name in DATA:
            profiles.append({'name':name,'size':DATA[name],'kind':'constant' if name=='rt_game_version' else 'data'})
            continue
        length=pe.extent(rva);code=bytearray(pe.read(rva,length));refs=[];covered=0
        for address,raw,asm in instructions[name]:
            offset=address-rva
            if offset>=length:break
            if offset!=covered or offset+len(raw)>length:raise ValueError(f'Incomplete instruction coverage: {name} + {offset:x}')
            covered+=len(raw)
            target=None;kind=''
            if '[rip' in asm:
                operand=re.search(r'\[rip(?: ([+-]) (0x[0-9a-f]+|[0-9]+))?\]',asm)
                if not operand:raise ValueError(f'Unsupported RIP operand: {asm}')
                delta=int(operand[2],0) if operand[2] else 0
                if operand[1]=='-':delta=-delta
                needle=struct.pack('<i',delta)
                positions=[i for i in range(len(raw)-3) if raw[i:i+4]==needle]
                if len(positions)!=1:raise ValueError(f'Ambiguous RIP displacement: {asm}')
                at=positions[0];target=address+len(raw)+delta;kind='rip'
            elif re.match(r'(call|j[a-z]+)\s+0x',asm):
                target=int(re.search(r'0x([a-f0-9]+)',asm)[1],16)-pe.image_base
                if rva<=target<rva+length:continue
                if raw[0] in (0xe8,0xe9):at=1
                elif raw[:1]==b'\x0f' and 0x80<=raw[1]<=0x8f:at=2
                else:raise ValueError(f'Unsupported external branch: {asm}')
                kind='branch'
            if target is None:continue
            if len(raw)-at<4:raise ValueError('Short relocation')
            ref={'offset':offset+at,'end':offset+len(raw)}
            section=pe.section(target);named=named_target(target)
            # Anonymous read-only constants use their values; anonymous LEA targets may be diagnostic strings/tables.
            if kind=='rip' and not section['flags']&0xa0000000 and not pe.at.get(target):
                if asm.startswith('lea'):
                    ref.update(kind='readonly',size=1)
                else:
                    width=re.search(r'\b(ymmword|xmmword|qword|dword|word|byte) ptr',asm)
                    if not width:raise ValueError(f'Unknown constant width: {asm}')
                    size={'ymmword':32,'xmmword':16,'qword':8,'dword':4,'word':2,'byte':1}[width[1]]
                    ref.update(kind='constant',size=size,hash=hashlib.sha256(pe.read(target,size)).hexdigest())
            elif named:
                ref.update(kind='symbol',symbol=named[0],addend=named[1])
            else:raise ValueError(f'Unidentified external target: {name}: {asm}')
            code[offset+at:offset+at+4]=b'\0'*4
            refs.append(ref)
        if covered!=length:raise ValueError(f'Incomplete function {name}: {covered}/{length}')
        profiles.append({'name':name,'size':length,'kind':'function','hash':hashlib.sha256(code).hexdigest(),'refs':refs})
    return {'schema':1,'runtime_commit':runtime_commit,'guest_version':143,
            'reference_sha256':REFERENCE_SHA,'names':all_names,'profiles':profiles}

def emit(profile,out):
    names=profile['names'];rows=[];refs=[]
    for entry in profile['profiles']:
        start=len(refs)
        for ref in entry.get('refs',[]):
            digest=ref.get('hash','00'*32)
            refs.append('{%d,%d,%d,%d,%d,%d,{%s}}' % (ref['offset'],ref['end'],
                {'symbol':1,'constant':2,'readonly':3}[ref['kind']],ref.get('symbol',0),ref.get('addend',0),ref.get('size',0),
                ','.join('0x'+digest[i:i+2] for i in range(0,64,2))))
        digest=entry.get('hash','00'*32)
        rows.append('{%d,%d,%d,%d,%d,{%s}}' % (names.index(entry['name']),entry['size'],
            {'function':1,'data':2,'constant':3}[entry['kind']],start,len(refs)-start,
            ','.join('0x'+digest[i:i+2] for i in range(0,64,2))))
    text='#pragma once\n#include "compatibility.h"\n'
    text+='enum {'+','.join('DS_SYM_'+name for name in names[:len(profile['profiles'])])+',DS_PRIMARY_COUNT};\n'
    text+='extern uint32_t ds_resolved[DS_PRIMARY_COUNT];\n'
    for name in names[:len(profile['profiles'])]:text+=f'#define RVA_{name} ds_resolved[DS_SYM_{name}]\n'
    text+='static const char *const ds_names[]={'+','.join(json.dumps(n) for n in names)+'};\n'
    text+='static const DsReference ds_refs[]={\n'+',\n'.join(refs)+'\n};\n'
    text+='static const DsProfile ds_profiles[]={\n'+',\n'.join(rows)+'\n};\n'
    out.write_text(text,encoding='ascii')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--reference',required=True,type=Path);p.add_argument('--llvm',required=True,type=Path)
    p.add_argument('--reference-sha256',default=REFERENCE_SHA);p.add_argument('--runtime-commit',default=REFERENCE_RUNTIME)
    p.add_argument('--old-header',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
    names=re.findall(r'#define RVA_(\w+) ',a.old_header.read_text())
    names.extend(name for name in ['audio_mixer_open','rt_game_version'] if name not in names)
    profile=generate(a.reference,a.llvm,names,a.reference_sha256,a.runtime_commit)
    a.out.write_text(json.dumps(profile,indent=2)+'\n',encoding='utf-8')
    print(f'Generated {len(profile["profiles"])} ABI profiles, {len(profile["names"])} referenced symbol names.')
