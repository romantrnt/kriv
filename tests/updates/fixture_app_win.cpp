#define UNICODE
#define _UNICODE
#include <windows.h>
#include <string>
std::wstring folder() {wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);std::wstring p=path;return p.substr(0,p.find_last_of(L"\\/"));}
std::string read(const std::wstring &p){HANDLE f=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);if(f==INVALID_HANDLE_VALUE)return {};char b[256];DWORD n=0;ReadFile(f,b,sizeof(b),&n,nullptr);CloseHandle(f);std::string s(b,n);while(!s.empty()&&(s.back()=='\n'||s.back()=='\r'))s.pop_back();return s;}
void write(const std::wstring &p,const std::string &s){HANDLE f=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);DWORD n=0;WriteFile(f,s.data(),DWORD(s.size()),&n,nullptr);CloseHandle(f);}
LRESULT CALLBACK proc(HWND w,UINT m,WPARAM a,LPARAM b){if(m==WM_TIMER){DestroyWindow(w);return 0;}if(m==WM_DESTROY){PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR command,int) {
 const auto root=folder();const auto version=read(root+L"/version.txt");
 if(std::wstring(command)==L"--version"){const auto out="kriv "+version+"\n";DWORD n=0;WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),out.data(),DWORD(out.size()),&n,nullptr);return 0;}
 WNDCLASSW c{};c.lpfnWndProc=proc;c.hInstance=instance;c.lpszClassName=L"KrivUpdateFixture";RegisterClassW(&c);
 HWND window=CreateWindowExW(0,c.lpszClassName,L"Kriv update fixture",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,640,480,nullptr,nullptr,instance,nullptr);
 if(!window)return 2;ShowWindow(window,SW_SHOW);UpdateWindow(window);write(root+L"/started.txt",version);
 SetTimer(window,1,350,nullptr);MSG message{};while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}return 0;
}
