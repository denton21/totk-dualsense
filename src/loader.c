#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winver.h>
#include <stdio.h>

static HMODULE self,system_version;
static INIT_ONCE once=INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK original(PINIT_ONCE o,PVOID p,PVOID *c){
    (void)o;(void)p;(void)c;
    wchar_t path[MAX_PATH];UINT n=GetSystemDirectoryW(path,MAX_PATH);
    if(n && n+13<MAX_PATH){wcscat(path,L"\\version.dll");system_version=LoadLibraryExW(path,NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);}
    return TRUE;
}
static FARPROC resolve(const char *name){InitOnceExecuteOnce(&once,original,NULL,NULL);return system_version?GetProcAddress(system_version,name):NULL;}
#define FORWARD(ret,name,args,call) ret WINAPI Proxy_##name args {typedef ret (WINAPI *Fn) args;Fn target=(Fn)resolve(#name);if(!target){SetLastError(ERROR_PROC_NOT_FOUND);return 0;}return target call;}
FORWARD(BOOL,GetFileVersionInfoA,(LPCSTR a,DWORD b,DWORD c,LPVOID d),(a,b,c,d))
FORWARD(BOOL,GetFileVersionInfoW,(LPCWSTR a,DWORD b,DWORD c,LPVOID d),(a,b,c,d))
FORWARD(DWORD,GetFileVersionInfoSizeA,(LPCSTR a,LPDWORD b),(a,b))
FORWARD(DWORD,GetFileVersionInfoSizeW,(LPCWSTR a,LPDWORD b),(a,b))
FORWARD(BOOL,GetFileVersionInfoExA,(DWORD a,LPCSTR b,DWORD c,DWORD d,LPVOID e),(a,b,c,d,e))
FORWARD(BOOL,GetFileVersionInfoExW,(DWORD a,LPCWSTR b,DWORD c,DWORD d,LPVOID e),(a,b,c,d,e))
FORWARD(DWORD,GetFileVersionInfoSizeExA,(DWORD a,LPCSTR b,LPDWORD c),(a,b,c))
FORWARD(DWORD,GetFileVersionInfoSizeExW,(DWORD a,LPCWSTR b,LPDWORD c),(a,b,c))
FORWARD(BOOL,VerQueryValueA,(LPCVOID a,LPCSTR b,LPVOID *c,PUINT d),(a,b,c,d))
FORWARD(BOOL,VerQueryValueW,(LPCVOID a,LPCWSTR b,LPVOID *c,PUINT d),(a,b,c,d))
FORWARD(DWORD,VerLanguageNameA,(DWORD a,LPSTR b,DWORD c),(a,b,c))
FORWARD(DWORD,VerLanguageNameW,(DWORD a,LPWSTR b,DWORD c),(a,b,c))
FORWARD(DWORD,VerFindFileA,(DWORD a,LPCSTR b,LPCSTR c,LPCSTR d,LPSTR e,PUINT f,LPSTR g,PUINT h),(a,b,c,d,e,f,g,h))
FORWARD(DWORD,VerFindFileW,(DWORD a,LPCWSTR b,LPCWSTR c,LPCWSTR d,LPWSTR e,PUINT f,LPWSTR g,PUINT h),(a,b,c,d,e,f,g,h))
FORWARD(DWORD,VerInstallFileA,(DWORD a,LPCSTR b,LPCSTR c,LPCSTR d,LPCSTR e,LPCSTR f,LPSTR g,PUINT h),(a,b,c,d,e,f,g,h))
FORWARD(DWORD,VerInstallFileW,(DWORD a,LPCWSTR b,LPCWSTR c,LPCWSTR d,LPCWSTR e,LPCWSTR f,LPWSTR g,PUINT h),(a,b,c,d,e,f,g,h))

static DWORD WINAPI start(void *unused){
    (void)unused;
    wchar_t path[MAX_PATH];DWORD n=GetModuleFileNameW(self,path,MAX_PATH);
    if(!n || n>=MAX_PATH)return 0;
    wchar_t *slash=wcsrchr(path,L'\\');if(!slash)return 0;
    if((slash-path)+40>=MAX_PATH)return 0;
    wcscpy(slash+1,L"ZeldaDualSense\\ZeldaDualSense.dll");
    DWORD previous=0;SetThreadErrorMode(SEM_FAILCRITICALERRORS|SEM_NOOPENFILEERRORBOX,&previous);
    HMODULE core=LoadLibraryExW(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    DWORD error=GetLastError();SetThreadErrorMode(previous,NULL);
    if(core){
        typedef void (*Init)(void);Init init=(Init)GetProcAddress(core,"ZeldaDualSense_Initialize");
        if(init)init();
    }else{
        wcscpy(slash+1,L"ZeldaDualSense\\loader.log");FILE *f=_wfopen(path,L"w");
        if(f){fprintf(f,"Core DLL could not load (Windows error %lu). Game left unchanged.\n",(unsigned long)error);fclose(f);}
    }
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,LPVOID reserved){
    (void)reserved;
    if(reason==DLL_PROCESS_ATTACH){self=module;DisableThreadLibraryCalls(module);HANDLE thread=CreateThread(NULL,0,start,NULL,0,NULL);if(thread)CloseHandle(thread);}
    return TRUE;
}
