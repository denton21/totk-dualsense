"""Build-time PE/COFF inspection; never embeds translated game code in profiles."""
from collections import defaultdict
from pathlib import Path
import bisect
import struct

class PE:
    def __init__(self,path):
        self.data=Path(path).read_bytes()
        self.pe=struct.unpack_from('<I',self.data,0x3c)[0]
        assert self.data[self.pe:self.pe+4]==b'PE\0\0'
        machine,count,_,symbol_offset,symbol_count,optional_size,_=struct.unpack_from('<HHIIIHH',self.data,self.pe+4)
        assert machine==0x8664
        optional=self.pe+24
        assert struct.unpack_from('<H',self.data,optional)[0]==0x20b
        self.image_base=struct.unpack_from('<Q',self.data,optional+24)[0]
        self.image_size=struct.unpack_from('<I',self.data,optional+56)[0]
        self.sections=[]
        for i in range(count):
            at=optional+optional_size+i*40
            name,size,rva,raw_size,raw,_,_,_,_,flags=struct.unpack_from('<8sIIIIIIHHI',self.data,at)
            self.sections.append({'name':name.rstrip(b'\0').decode(),'size':size,'rva':rva,'raw_size':raw_size,'raw':raw,'flags':flags})
        self.symbols=defaultdict(set);self.at=defaultdict(list)
        strings=symbol_offset+symbol_count*18
        i=0
        while i<symbol_count:
            at=symbol_offset+i*18
            name,value,section,kind,storage,aux=struct.unpack_from('<8sIhHBB',self.data,at)
            if name[:4]==b'\0'*4:
                offset=struct.unpack_from('<I',name,4)[0]
                end=self.data.index(b'\0',strings+offset)
                name=self.data[strings+offset:end]
            else:name=name.rstrip(b'\0')
            if 0<section<=count and name:
                name=name.decode('utf-8',errors='replace')
                rva=self.sections[section-1]['rva']+value
                self.symbols[name].add(rva);self.at[rva].append((name,kind,storage))
            i+=1+aux
        unwind_rva,unwind_size=struct.unpack_from('<II',self.data,optional+112+3*8)
        self.functions={}
        if unwind_rva:
            raw=self.offset(unwind_rva)
            for i in range(unwind_size//12):
                start,end,unwind=struct.unpack_from('<III',self.data,raw+i*12)
                self.functions[start]=end
        self.function_starts=sorted(rva for rva,entries in self.at.items() if any(kind==0x20 for _,kind,_ in entries))

    def section(self,rva):
        return next(s for s in self.sections if s['rva']<=rva<s['rva']+max(s['size'],s['raw_size']))

    def offset(self,rva):
        s=self.section(rva)
        assert rva-s['rva']<s['raw_size']
        return s['raw']+rva-s['rva']

    def read(self,rva,size):
        raw=self.offset(rva);return self.data[raw:raw+size]

    def symbol(self,name):
        entries=self.symbols[name]
        assert len(entries)==1,(name,entries)
        return next(iter(entries))

    def extent(self,rva):
        if rva in self.functions:return self.functions[rva]-rva
        index=bisect.bisect_right(self.function_starts,rva)
        return self.function_starts[index]-rva
