#define UNICODE
#define _UNICODE
#include <windows.h>
#include <string>
std::wstring folder(){wchar_t b[32768]{};GetModuleFileNameW(nullptr,b,32768);std::wstring p=b;return p.substr(0,p.find_last_of(L"\\/"));}
void write(const std::wstring &p,const std::string &s){HANDLE f=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);DWORD n=0;WriteFile(f,s.data(),DWORD(s.size()),&n,nullptr);CloseHandle(f);}
int choice=IDOK;
void CALLBACK answer(HWND,UINT,UINT_PTR timer,DWORD) {
 EnumThreadWindows(GetCurrentThreadId(),[](HWND w,LPARAM)->BOOL {wchar_t title[256]{};GetWindowTextW(w,title,256);if(std::wstring(title)==L"Fixture Windows Setup")PostMessageW(w,WM_COMMAND,WPARAM(choice),0);return TRUE;},0);
 KillTimer(nullptr,timer);
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR parameters,int) {
 const auto root=folder();std::wstring args=parameters;std::string simple(args.begin(),args.end());write(root+L"/setup-arguments.txt",simple);
 const auto pos=args.find(L"/D=");if(pos==std::wstring::npos)return 2;
 const auto destination=args.substr(pos+3);
 if(GetFileAttributesW((root+L"/cancel-install.flag").c_str())!=INVALID_FILE_ATTRIBUTES)choice=IDCANCEL;
 SetTimer(nullptr,1,300,answer);
 if(MessageBoxW(nullptr,L"Install the local, disposable update fixture?",L"Fixture Windows Setup",MB_OKCANCEL)!=IDOK)return 1;
 if(!CopyFileW((root+L"/next-app.exe").c_str(),(destination+L"/kriv-qt.exe").c_str(),FALSE))return 2;
 write(destination+L"/version.txt","0.9.0\n");return 0;
}
