#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_profile.h"

uint32_t ds_resolved[DS_NAME_COUNT];
uint32_t ds_active_runtime_layout = DS_RUNTIME_LAYOUT_030;
typedef struct {uint32_t rva,next;} Address;
typedef struct {
    HANDLE file,mapping;
    const unsigned char *bytes;
    uint64_t length;
    uintptr_t image;
    const IMAGE_NT_HEADERS64 *nt;
    const IMAGE_SECTION_HEADER *sections;
    uint32_t *table,*heads,*counts,table_size;
    Address *addresses;
    uint32_t address_count,address_capacity;
    BCRYPT_ALG_HANDLE sha;
} View;

static int span(uint64_t at,uint64_t size,uint64_t length){return at<=length && size<=length-at;}
static const void *file_at(const View *v,uint64_t offset,uint64_t size){return span(offset,size,v->length)?v->bytes+offset:NULL;}
static const IMAGE_SECTION_HEADER *section(const View *v,uint32_t rva,uint32_t size){
    for(unsigned i=0;i<v->nt->FileHeader.NumberOfSections;i++){
        const IMAGE_SECTION_HEADER *s=&v->sections[i];
        uint64_t length=s->Misc.VirtualSize>s->SizeOfRawData?s->Misc.VirtualSize:s->SizeOfRawData;
        if(rva>=s->VirtualAddress && span(rva-s->VirtualAddress,size,length))return s;
    }
    return NULL;
}
static const void *rva_at(const View *v,uint32_t rva,uint32_t size){
    const IMAGE_SECTION_HEADER *s=section(v,rva,size);
    if(!s || !span(rva-s->VirtualAddress,size,s->SizeOfRawData))return NULL;
    return file_at(v,(uint64_t)s->PointerToRawData+rva-s->VirtualAddress,size);
}
static int read_at(const View *v,uint32_t rva,void *out,uint32_t size){
    if(!section(v,rva,size))return 0;
    if(v->image){SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void *)(v->image+rva),out,size,&got) && got==size;}
    const void *bytes=rva_at(v,rva,size);if(!bytes)return 0;memcpy(out,bytes,size);return 1;
}
static uint32_t name_hash(const char *name){
    uint32_t hash=2166136261u;for(;*name;name++)hash=(hash^(unsigned char)*name)*16777619u;return hash;
}
static int wanted(const View *v,const char *name){
    uint32_t slot=name_hash(name)&(v->table_size-1);
    for(uint32_t count=0;count<v->table_size;count++,slot=(slot+1)&(v->table_size-1)){
        uint32_t id=v->table[slot];if(!id)return -1;
        if(!strcmp(name,ds_names[id-1]))return (int)id-1;
    }
    return -1;
}
static int has_address(const View *v,uint32_t name,uint32_t rva){
    if(name>=DS_NAME_COUNT)return 0;
    for(uint32_t node=v->heads[name];node;node=v->addresses[node-1].next)if(v->addresses[node-1].rva==rva)return 1;
    return 0;
}
static int resolve_profile_symbol(const View *v,uint32_t name,uint32_t *rva){
    if(v->counts[name]==1){*rva=v->addresses[v->heads[name]-1].rva;return 1;}
#if defined(DS_HAS_G_MENU) && defined(DS_HAS_G_BLOCK)
    if(name==DS_SYM_g_menu && v->counts[DS_SYM_g_block]==1){
        uint32_t block=v->addresses[v->heads[DS_SYM_g_block]-1].rva;
        if(block>=sizeof(uint32_t) && has_address(v,name,block-sizeof(uint32_t))){
            *rva=block-sizeof(uint32_t);return 1;
        }
    }
#endif
    return 0;
}
static int digest(View *v,const void *data,uint32_t size,unsigned char out[32]){
    BCRYPT_HASH_HANDLE hash=NULL;
    if(BCryptCreateHash(v->sha,&hash,NULL,0,NULL,0,0)<0)return 0;
    int ok=BCryptHashData(hash,(PUCHAR)data,size,0)>=0 && BCryptFinishHash(hash,out,32,0)>=0;
    BCryptDestroyHash(hash);return ok;
}

static int open_view(View *v,const wchar_t *path,char *reason,size_t capacity){
    v->file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(v->file==INVALID_HANDLE_VALUE){snprintf(reason,capacity,"Cannot read the running executable.");return 0;}
    LARGE_INTEGER size;
    if(!GetFileSizeEx(v->file,&size) || size.QuadPart<(LONGLONG)sizeof(IMAGE_DOS_HEADER) || size.QuadPart>UINT32_MAX)goto malformed;
    v->length=(uint64_t)size.QuadPart;
    v->mapping=CreateFileMappingW(v->file,NULL,PAGE_READONLY,0,0,NULL);
    if(!v->mapping)goto malformed;
    v->bytes=MapViewOfFile(v->mapping,FILE_MAP_READ,0,0,0);if(!v->bytes)goto malformed;
    const IMAGE_DOS_HEADER *dos=file_at(v,0,sizeof *dos);
    if(!dos || dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0)goto malformed;
    v->nt=file_at(v,(uint32_t)dos->e_lfanew,sizeof *v->nt);
    if(!v->nt || v->nt->Signature!=IMAGE_NT_SIGNATURE || v->nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 ||
       v->nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC || v->nt->FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER64) ||
       !v->nt->FileHeader.NumberOfSections || v->nt->FileHeader.NumberOfSections>96 ||
       v->nt->OptionalHeader.NumberOfRvaAndSizes<IMAGE_DIRECTORY_ENTRY_EXCEPTION+1)goto malformed;
    uint64_t sections=(uint64_t)dos->e_lfanew+24+v->nt->FileHeader.SizeOfOptionalHeader;
    v->sections=file_at(v,sections,(uint64_t)v->nt->FileHeader.NumberOfSections*sizeof *v->sections);
    if(!v->sections)goto malformed;
    for(unsigned i=0;i<v->nt->FileHeader.NumberOfSections;i++){
        const IMAGE_SECTION_HEADER *s=&v->sections[i];
        if(!span(s->VirtualAddress,s->Misc.VirtualSize,v->nt->OptionalHeader.SizeOfImage) ||
           !span(s->PointerToRawData,s->SizeOfRawData,v->length))goto malformed;
    }
    if(!v->nt->FileHeader.PointerToSymbolTable || !v->nt->FileHeader.NumberOfSymbols){
        snprintf(reason,capacity,"COFF symbol table missing (stripped executable). No fixed addresses will be used.");return 0;
    }
    uint32_t count=v->nt->FileHeader.NumberOfSymbols;
    uint64_t symbol_at=v->nt->FileHeader.PointerToSymbolTable,string_at=symbol_at+(uint64_t)count*sizeof(IMAGE_SYMBOL);
    const IMAGE_SYMBOL *symbols=file_at(v,symbol_at,(uint64_t)count*sizeof *symbols);
    const uint32_t *string_size=file_at(v,string_at,4);
    if(!symbols || !string_size || *string_size<4 || !file_at(v,string_at,*string_size))goto malformed;
    const char *strings=(const char *)v->bytes+string_at;
    uint32_t names=DS_NAME_COUNT;
    v->table_size=1;while(v->table_size<names*2)v->table_size*=2;
    v->table=calloc(v->table_size,sizeof *v->table);v->heads=calloc(names,sizeof *v->heads);v->counts=calloc(names,sizeof *v->counts);
    v->address_capacity=count;v->addresses=calloc(count,sizeof *v->addresses);
    if(!v->table||!v->heads||!v->counts||!v->addresses)goto malformed;
    for(uint32_t i=0;i<names;i++){
        uint32_t slot=name_hash(ds_names[i])&(v->table_size-1);
        while(v->table[slot])slot=(slot+1)&(v->table_size-1);
        v->table[slot]=i+1;
    }
    for(uint32_t i=0;i<count;){
        const IMAGE_SYMBOL *symbol=&symbols[i];
        if(symbol->NumberOfAuxSymbols>=count-i)goto malformed;
        char short_name[9];const char *name;
        if(symbol->N.Name.Short){memcpy(short_name,symbol->N.ShortName,8);short_name[8]=0;name=short_name;}
        else{
            uint32_t offset=symbol->N.Name.Long;
            if(offset<4||offset>=*string_size||!memchr(strings+offset,0,*string_size-offset))goto malformed;
            name=strings+offset;
        }
        int id=wanted(v,name);
        if(id>=0 && symbol->SectionNumber>0 && symbol->SectionNumber<=v->nt->FileHeader.NumberOfSections){
            const IMAGE_SECTION_HEADER *s=&v->sections[symbol->SectionNumber-1];
            uint64_t rva=(uint64_t)s->VirtualAddress+symbol->Value;
            if(rva>UINT32_MAX || !section(v,(uint32_t)rva,1))goto malformed;
            if(!has_address(v,(uint32_t)id,(uint32_t)rva)){
                uint32_t node=v->address_count++;
                if(node>=v->address_capacity)goto malformed;
                v->addresses[node]=(Address){(uint32_t)rva,v->heads[id]};v->heads[id]=node+1;v->counts[id]++;
            }
        }
        i+=1+symbol->NumberOfAuxSymbols;
    }
    if(BCryptOpenAlgorithmProvider(&v->sha,BCRYPT_SHA256_ALGORITHM,NULL,0)<0)goto malformed;
    return 1;
malformed:
    snprintf(reason,capacity,"Invalid or unreadable PE/COFF metadata. No hooks installed.");return 0;
}
static void close_view(View *v){
    if(v->sha)BCryptCloseAlgorithmProvider(v->sha,0);
    free(v->table);free(v->heads);free(v->counts);free(v->addresses);
    if(v->bytes)UnmapViewOfFile(v->bytes);
    if(v->mapping)CloseHandle(v->mapping);
    if(v->file && v->file!=INVALID_HANDLE_VALUE)CloseHandle(v->file);
}

// When one DLL carries several reviewed runtimes, a failed set must not hide which one it was.
static void reasonf(char *reason,size_t capacity,const char *label,const char *format,...){
    int n=0;
    if(label)n=snprintf(reason,capacity,"[%s] ",label);
    if(n<0 || (size_t)n>=capacity)return;
    va_list ap;va_start(ap,format);vsnprintf(reason+n,capacity-(size_t)n,format,ap);va_end(ap);
}

// One reviewed runtime ABI: resolve its symbols, then check every function and reference fingerprint.
static int check_set(View *v,const DsProfileSet *set,uint32_t *resolved,unsigned char *scratch,char *reason,size_t capacity){
    const char *label=DS_PROFILE_SET_COUNT>1 && set->label && set->label[0]?set->label:NULL;
    memset(resolved,0,DS_NAME_COUNT*sizeof *resolved);
    for(uint32_t i=0;i<set->count;i++){
        const DsProfile *p=&ds_profiles[set->first+i];
        if(!resolve_profile_symbol(v,p->symbol,&resolved[p->symbol])){
            reasonf(reason,capacity,label,"Required symbol missing or ambiguous: %s",ds_names[p->symbol]);return 0;
        }
        const IMAGE_SECTION_HEADER *s=section(v,resolved[p->symbol],p->size);
        if(!s || !(s->Characteristics&IMAGE_SCN_MEM_READ) ||
           (p->kind==1 && !(s->Characteristics&IMAGE_SCN_MEM_EXECUTE)) ||
           (p->kind==2 && (!(s->Characteristics&IMAGE_SCN_MEM_WRITE) || (s->Characteristics&IMAGE_SCN_MEM_EXECUTE))) ||
           (p->kind==3 && (s->Characteristics&(IMAGE_SCN_MEM_WRITE|IMAGE_SCN_MEM_EXECUTE)))){
            reasonf(reason,capacity,label,"Invalid section for symbol: %s",ds_names[p->symbol]);return 0;
        }
    }
    uint32_t game_version=0;
    if(!read_at(v,resolved[DS_SYM_rt_game_version],&game_version,4) || game_version!=143){
        reasonf(reason,capacity,label,"Unsupported guest version; this ABI profile requires TotK 1.4.3.");return 0;
    }
    for(uint32_t i=0;i<set->count;i++){
        const DsProfile *p=&ds_profiles[set->first+i];if(p->kind!=1)continue;
        if(!read_at(v,resolved[p->symbol],scratch,p->size)){
            reasonf(reason,capacity,label,"Cannot read function: %s",ds_names[p->symbol]);return 0;
        }
        for(uint32_t j=0;j<p->count;j++){
            const DsReference *r=&ds_refs[p->first+j];
            int32_t delta=0;memcpy(&delta,scratch+r->offset,4);
            int64_t target=(int64_t)resolved[p->symbol]+r->end+delta;
            if(target<0 || target>UINT32_MAX || !section(v,(uint32_t)target,r->size?r->size:1))goto reference_failed;
            if(r->kind==1){
                int64_t symbol=target-r->addend;
                if(symbol<0 || symbol>UINT32_MAX || !has_address(v,r->symbol,(uint32_t)symbol))goto reference_failed;
            }else{
                const IMAGE_SECTION_HEADER *s=section(v,(uint32_t)target,r->size);
                if(!s || (s->Characteristics&(IMAGE_SCN_MEM_WRITE|IMAGE_SCN_MEM_EXECUTE)))goto reference_failed;
                if(r->kind==2){
                    unsigned char constant[32],hash[32];
                    if(r->size>sizeof constant || !read_at(v,(uint32_t)target,constant,r->size) ||
                       !digest(v,constant,r->size,hash) || memcmp(hash,r->hash,32))goto reference_failed;
                }
            }
            memset(scratch+r->offset,0,4);
            continue;
reference_failed:
            reasonf(reason,capacity,label,"ABI reference mismatch: %s +0x%x",ds_names[p->symbol],r->offset);return 0;
        }
        unsigned char hash[32];
        if(!digest(v,scratch,p->size,hash) || memcmp(hash,p->hash,32)){
            reasonf(reason,capacity,label,"ABI code mismatch: %s (no hooks installed)",ds_names[p->symbol]);return 0;
        }
    }
    return 1;
}

int ds_compat_resolve(const wchar_t *path,uintptr_t image,char *reason,size_t capacity){
    View v={0};v.image=image;int ok=0;unsigned char *scratch=NULL;
    uint32_t resolved[DS_NAME_COUNT]={0};
    memset(ds_resolved,0,sizeof ds_resolved);
    if(!open_view(&v,path,reason,capacity))goto done;
    uint32_t largest=0;
    for(uint32_t s=0;s<DS_PROFILE_SET_COUNT;s++)
        for(uint32_t i=0;i<ds_profile_sets[s].count;i++){
            const DsProfile *p=&ds_profiles[ds_profile_sets[s].first+i];
            if(p->size>largest)largest=p->size;
        }
    scratch=malloc(largest);if(!scratch){snprintf(reason,capacity,"Cannot allocate ABI validation buffer.");goto done;}
    for(uint32_t s=0;s<DS_PROFILE_SET_COUNT;s++){
        const DsProfileSet *set=&ds_profile_sets[s];
        if(!check_set(&v,set,resolved,scratch,reason,capacity))continue;
        memcpy(ds_resolved,resolved,sizeof ds_resolved);
        ds_active_runtime_layout=set->layout;
        snprintf(reason,capacity,"Symbol lookup and all %u ABI profiles verified for runtime %s; executable SHA is not used.",
                 (unsigned)set->count,set->label && set->label[0]?set->label:set->runtime_commit);
        ok=1;break;
    }
done:
    free(scratch);close_view(&v);return ok;
}
