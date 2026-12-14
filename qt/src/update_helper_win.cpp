// Detached, system-library-only helper. It never requests elevation or silent Setup.
#define UNICODE
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
namespace {
std::wstring quote(const std::wstring &s) {
    std::wstring out=L"\"";unsigned slashes=0;
    for(wchar_t c:s){if(c==L'\\'){++slashes;continue;}if(c==L'"')out.append(slashes*2+1,L'\\');else out.append(slashes,L'\\');slashes=0;out+=c;}
    out.append(slashes*2,L'\\');return out+L"\"";
}
std::wstring option(const std::map<std::wstring,std::wstring> &args,const wchar_t *name) {
    const auto i=args.find(name);return i==args.end()?L"":i->second;
}
std::string utf8(const std::wstring &s) {
    const int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
    std::string out(n,'\0');WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);return out;
}
std::wstring sha256(const std::wstring &path) {
    const auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return {};
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE)return {};
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    std::wstring result;
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0&&BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)>=0) {
        unsigned char buffer[65536],value[32];DWORD n=0;bool good=true;
        while(ReadFile(file,buffer,sizeof(buffer),&n,nullptr)&&n)if(BCryptHashData(hash,buffer,n,0)<0){good=false;break;}
        if(good&&n==0&&BCryptFinishHash(hash,value,32,0)>=0) {
            const wchar_t hex[]=L"0123456789abcdef";for(auto c:value){result+=hex[c>>4];result+=hex[c&15];}
        }
    }
    if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);CloseHandle(file);return result;
}
bool writeResult(const std::wstring &path,const char *state,const char *detail,const std::wstring &version) {
    const auto tmp=path+L".pending";
    const auto bytes="{\"state\":\""+std::string(state)+"\",\"detail\":\""+detail+"\",\"version\":\""+utf8(version)+"\"}\n";
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;const bool ok=WriteFile(f,bytes.data(),DWORD(bytes.size()),&written,nullptr)&&written==bytes.size();
    FlushFileBuffers(f);CloseHandle(f);
    return ok&&MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
bool openNormally(const std::wstring &file,const std::wstring &parameters,HANDLE *process=nullptr) {
    SHELLEXECUTEINFOW s{};s.cbSize=sizeof(s);s.fMask=SEE_MASK_NOCLOSEPROCESS;
    s.lpVerb=L"open";s.lpFile=file.c_str();s.lpParameters=parameters.empty()?nullptr:parameters.c_str();s.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&s))return false;
    if(process)*process=s.hProcess;else if(s.hProcess)CloseHandle(s.hProcess);
    return true;
}
std::wstring normalize(std::wstring p) {
    std::replace(p.begin(),p.end(),L'/',L'\\');
    wchar_t full[32768]{};if(GetFullPathNameW(p.c_str(),32768,full,nullptr))return full;return p;
}
bool running(const std::wstring &exe) {
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return false;
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);bool found=false;
    if(Process32FirstW(snapshot,&entry))do {
        HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,entry.th32ProcessID);
        if(!process)continue;
        wchar_t path[32768]{};DWORD n=32768;
        if(QueryFullProcessImageNameW(process,0,path,&n)&&_wcsicmp(normalize(path).c_str(),normalize(exe).c_str())==0)found=true;
        CloseHandle(process);if(found)break;
    }while(Process32NextW(snapshot,&entry));
    CloseHandle(snapshot);return found;
}
bool restart(const std::wstring &exe){return running(exe)||openNormally(exe,L"");}
std::wstring installedVersion(const std::wstring &exe) {
    SECURITY_ATTRIBUTES security{sizeof(security),nullptr,TRUE};HANDLE read=nullptr,write=nullptr;
    if(!CreatePipe(&read,&write,&security,0))return {};
    SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
    HANDLE nul=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,0,nullptr);
    STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESTDHANDLES;startup.hStdOutput=write;startup.hStdError=nul;startup.hStdInput=nul;
    PROCESS_INFORMATION process{};
    auto command=quote(exe)+L" --version";
    wchar_t old[1024]{};const auto oldSize=GetEnvironmentVariableW(L"QT_QPA_PLATFORM",old,1024);
    SetEnvironmentVariableW(L"QT_QPA_PLATFORM",L"offscreen");
    const bool started=CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process);
    SetEnvironmentVariableW(L"QT_QPA_PLATFORM",oldSize?old:nullptr);
    CloseHandle(write);std::string output;
    if(started) {
        if(WaitForSingleObject(process.hProcess,15000)!=WAIT_OBJECT_0)TerminateProcess(process.hProcess,2);
        else {
            DWORD code=1;GetExitCodeProcess(process.hProcess,&code);
            if(code==0){char data[1024];DWORD n=0;while(ReadFile(read,data,sizeof(data),&n,nullptr)&&n){output.append(data,n);if(output.size()>4096)break;}}
        }
        CloseHandle(process.hThread);CloseHandle(process.hProcess);
    }
    CloseHandle(read);if(nul!=INVALID_HANDLE_VALUE)CloseHandle(nul);
    while(!output.empty()&&(output.back()=='\r'||output.back()=='\n'))output.pop_back();
    return std::wstring(output.begin(),output.end());
}
bool validSignatureOrUnsigned(const std::wstring &path) {
    WINTRUST_FILE_INFO file{};file.cbStruct=sizeof(file);file.pcwszFilePath=path.c_str();
    WINTRUST_DATA trust{};trust.cbStruct=sizeof(trust);trust.dwUIChoice=WTD_UI_NONE;trust.fdwRevocationChecks=WTD_REVOKE_NONE;
    trust.dwUnionChoice=WTD_CHOICE_FILE;trust.pFile=&file;trust.dwStateAction=WTD_STATEACTION_VERIFY;
    GUID policy=WINTRUST_ACTION_GENERIC_VERIFY_V2;const auto status=WinVerifyTrust(nullptr,&policy,&trust);
    trust.dwStateAction=WTD_STATEACTION_CLOSE;WinVerifyTrust(nullptr,&policy,&trust);
    return status==ERROR_SUCCESS||status==TRUST_E_NOSIGNATURE;
}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int) {
    int count=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&count);
    std::map<std::wstring,std::wstring> args;
    for(int i=1;i+1<count;i+=2)args[argv[i]]=argv[i+1];
    LocalFree(argv);
    const auto package=option(args,L"--package"),expected=option(args,L"--sha256"),version=option(args,L"--version");
    const auto exe=option(args,L"--installed-exe"),result=option(args,L"--result"),parentText=option(args,L"--parent");
    if(package.empty()||exe.empty()||result.empty()||expected.size()!=64||version.empty()||
       version.find_first_not_of(L"0123456789.")!=std::wstring::npos||parentText.empty()||
       parentText.find_first_not_of(L"0123456789")!=std::wstring::npos)return 2;
    const auto report=[&](const char *state,const char *detail){writeResult(result,state,detail,version);};
    unsigned long long key=1469598103934665603ull;for(auto c:normalize(result)){key^=c;key*=1099511628211ull;}
    HANDLE mutex=CreateMutexW(nullptr,TRUE,(L"Local\\kriv-update-"+std::to_wstring(key)).c_str());
    if(!mutex)return 2;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mutex);return 2;}
    struct Guard {HANDLE h;~Guard(){ReleaseMutex(h);CloseHandle(h);}} guard{mutex};
    report("waiting","Waiting for kriv to close before opening the normal Windows Setup wizard.");
    HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,DWORD(wcstoul(parentText.c_str(),nullptr,10)));
    if(!parent&&GetLastError()!=ERROR_INVALID_PARAMETER){report("failed","Cannot wait safely for the current application. Setup was not launched.");return 2;}
    if(parent){const auto waited=WaitForSingleObject(parent,60000);CloseHandle(parent);if(waited!=WAIT_OBJECT_0){report("failed","kriv did not close. Setup was not launched.");return 2;}}
    if(running(exe)){report("failed","Another kriv instance is still running. Close it normally before updating.");return 2;}
    if(sha256(package)!=expected||!validSignatureOrUnsigned(package)){report("failed","Package integrity or publisher signature changed. Setup was not launched.");restart(exe);return 2;}
    const auto slash=exe.find_last_of(L"\\/");
    if(slash==std::wstring::npos){report("failed","Installed application location is invalid.");return 2;}
    const auto folder=exe.substr(0,slash);
    report("installing","Complete the normal Windows Setup wizard in the current installation folder.");
    HANDLE installer=nullptr;
    // /D selects the existing per-user directory. No /S, runas, elevated token or warning bypass.
    if(!openNormally(package,L"/D="+folder,&installer)||!installer) {
        report("failed","Windows did not start Setup, or a security prompt was cancelled. The previous installation was kept.");
        restart(exe);return 2;
    }
    WaitForSingleObject(installer,INFINITE);DWORD code=1;GetExitCodeProcess(installer,&code);CloseHandle(installer);
    if(code!=0){report("cancelled","Windows Setup was cancelled or failed. The previous application will be opened if available.");restart(exe);return 1;}
    if(installedVersion(exe)!=L"kriv "+version) {
        report("failed","Setup did not install the expected version in the current folder. No success was assumed.");
        restart(exe);return 2;
    }
    report("completed","Windows Setup completed and the installed version was verified. Restarting kriv.");
    if(!restart(exe)){
        report("failed","Installation completed, but Windows could not restart kriv.");
        MessageBoxW(nullptr,L"The update installed, but kriv could not restart. Open it from the Start Menu.",L"kriv update",MB_OK|MB_ICONWARNING);return 2;
    }
    return 0;
}
