#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winver.h>
#include <assert.h>
#include <stdio.h>
int main(void){
    HMODULE proxy=LoadLibraryW(L".\\version.dll");assert(proxy);
    typedef DWORD (WINAPI *Size)(LPCWSTR,LPDWORD);
    typedef BOOL (WINAPI *Info)(LPCWSTR,DWORD,DWORD,LPVOID);
    typedef BOOL (WINAPI *Query)(LPCVOID,LPCWSTR,LPVOID *,PUINT);
    Size size=(Size)GetProcAddress(proxy,"GetFileVersionInfoSizeW");
    Info info=(Info)GetProcAddress(proxy,"GetFileVersionInfoW");
    Query query=(Query)GetProcAddress(proxy,"VerQueryValueW");assert(size&&info&&query);
    DWORD ignored=0,n=size(L"SDL3.dll",&ignored);assert(n);
    void *buffer=HeapAlloc(GetProcessHeap(),0,n);assert(buffer);assert(info(L"SDL3.dll",0,n,buffer));
    VS_FIXEDFILEINFO *version=NULL;UINT bytes=0;assert(query(buffer,L"\\",(void **)&version,&bytes));
    assert(bytes>=sizeof *version && version->dwSignature==0xfeef04bd);
    printf("PASS: version proxy forwards real SDL version %u.%u.%u.%u\n",HIWORD(version->dwFileVersionMS),LOWORD(version->dwFileVersionMS),HIWORD(version->dwFileVersionLS),LOWORD(version->dwFileVersionLS));
    HeapFree(GetProcessHeap(),0,buffer);Sleep(1500);return 0;
}
