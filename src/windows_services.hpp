#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#ifdef _MSC_VER
#include <initguid.h>
#endif
#include <oleacc.h>
#ifdef _MSC_VER
#undef INITGUID
#include <guiddef.h>
#endif
#include <dwmapi.h>
#include <wtsapi32.h>
#include <uxtheme.h>
#include <mmsystem.h>
#include <gdiplus.h>
#include <filesystem>
#include <memory>
#include <ctime>
#include "core.hpp"
namespace eye::win {
inline std::wstring wide(const std::string&s){if(s.empty())return{};int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);if(!n)return{};std::wstring out(n,L' ');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),out.data(),n);return out;}
inline std::string utf8(const std::wstring&s){if(s.empty())return{};int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);std::string out(n,' ');WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),out.data(),n,nullptr,nullptr);return out;}
inline std::wstring executable(){std::wstring path(32768,L' ');DWORD n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));if(!n||n==path.size())throw std::runtime_error("Executable path unavailable");path.resize(n);return path;}
#ifdef EYEBREAK_TEST_BUILD
inline constexpr double monotonicScale=10.0;
inline std::wstring dataDirectory(){wchar_t overridePath[32768]{};DWORD length=GetEnvironmentVariableW(L"EBR_GUI_TEST_DATA_DIRECTORY",overridePath,DWORD(std::size(overridePath)));if(length&&length<std::size(overridePath)){std::wstring path(overridePath,length);std::filesystem::create_directories(path);return path;}std::wstring path=executable();const auto slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)throw std::runtime_error("Test executable folder unavailable");path.resize(slash+1);path+=L"test-data";std::filesystem::create_directories(path);return path;}
#elif defined(EYEBREAK_LOCAL_RENDER_BUILD)
inline std::wstring dataDirectory(){
 auto path=std::filesystem::path(executable()).parent_path()/L"local-render-data";
 std::filesystem::create_directories(path);
 return path.wstring();
}
#else
inline std::wstring dataDirectory(){PWSTR raw=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)))throw std::runtime_error("Local data folder unavailable");std::wstring dir=raw;CoTaskMemFree(raw);dir+=L"\\EyeBreakReminder";std::filesystem::create_directories(dir);return dir;}
#endif
inline std::int64_t utc(){return std::int64_t(std::time(nullptr));}
inline double monotonic(){LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);double value=double(t.QuadPart)/double(f.QuadPart);
#ifdef EYEBREAK_TEST_BUILD
 return value*monotonicScale;
#else
 return value;
#endif
}
// Wall time with sub-second precision, used only to place operating-schedule deadlines on their exact second.
inline double preciseUtc(){FILETIME f{};GetSystemTimePreciseAsFileTime(&f);ULARGE_INTEGER u{};u.LowPart=f.dwLowDateTime;u.HighPart=f.dwHighDateTime;return double(u.QuadPart)/1e7-11644473600.0;}
// The Windows local calendar for one instant, read from the current time zone (including its daylight-saving rules for that
// year) on every call, so a time-zone change applies at once. Falls back to the C runtime if the zone cannot be read.
inline LocalTime localTimeInZone(std::int64_t stamp,const DYNAMIC_TIME_ZONE_INFORMATION* zone){
 stamp=std::max<std::int64_t>(0,stamp);ULARGE_INTEGER ticks{};ticks.QuadPart=std::uint64_t(stamp+11644473600LL)*10000000ULL;FILETIME file{ticks.LowPart,ticks.HighPart};
 SYSTEMTIME universal{},local{};
 if(zone&&FileTimeToSystemTime(&file,&universal)&&SystemTimeToTzSpecificLocalTimeEx(zone,&universal,&local))
  return{daysFromCivil(local.wYear,local.wMonth,local.wDay),local.wHour*60+local.wMinute,local.wSecond};
 std::time_t t=std::time_t(stamp);std::tm tm{};localtime_s(&tm,&t);return{daysFromCivil(tm.tm_year+1900,tm.tm_mon+1,tm.tm_mday),tm.tm_hour*60+tm.tm_min,tm.tm_sec};
}
inline LocalTime localTime(std::int64_t stamp){
 DYNAMIC_TIME_ZONE_INFORMATION zone{};
 return localTimeInZone(stamp,GetDynamicTimeZoneInformation(&zone)!=TIME_ZONE_ID_INVALID?&zone:nullptr);
}
enum class FileRead { Ok, Missing, Oversized, Unavailable };
inline FileRead readFile(const std::wstring&path,std::string&out,DWORD limit){
 HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE){
  const DWORD error=GetLastError();
  return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND?FileRead::Missing:FileRead::Unavailable;
 }
 const auto close=[](void* handle){CloseHandle(handle);};
 const std::unique_ptr<void,decltype(close)> file(f,close);
 LARGE_INTEGER n{};
 if(!GetFileSizeEx(f,&n)||n.QuadPart<0)return FileRead::Unavailable;
 if(n.QuadPart>limit)return FileRead::Oversized;
 DWORD got=0;
 out.resize(std::size_t(n.QuadPart));
 if(!ReadFile(f,out.data(),DWORD(out.size()),&got,nullptr)||got!=out.size())return FileRead::Unavailable;
 return FileRead::Ok;
}
inline bool read(const std::wstring&path,std::string&out,DWORD limit=2*1024*1024){
 return readFile(path,out,limit)==FileRead::Ok;
}
inline bool writeAtomic(const std::wstring&path,const std::string&data){
 static unsigned counter=0;std::wstring tmp=path+L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++counter)+L".tmp";
 HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;
 DWORD wrote=0;bool ok=WriteFile(f,data.data(),DWORD(data.size()),&wrote,nullptr)&&wrote==data.size()&&FlushFileBuffers(f);CloseHandle(f);
 if(ok)ok=MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
 if(!ok)DeleteFileW(tmp.c_str());
 return ok;
}
enum class SavedFile { Ready, Recovered, Unavailable };
template<class Decode>
SavedFile loadRecoverable(const std::wstring&path,DWORD limit,Decode decode){
 std::string bytes;
 const auto status=readFile(path,bytes,limit);
 if(status==FileRead::Missing||(status==FileRead::Ok&&decode(bytes)))return SavedFile::Ready;
 if(status==FileRead::Unavailable)return SavedFile::Unavailable;
 const auto backup=path+L".corrupt";
 for(unsigned copy=0;copy<100;++copy){
  const auto destination=copy==0?backup:backup+L"."+std::to_wstring(copy);
  if(MoveFileExW(path.c_str(),destination.c_str(),MOVEFILE_WRITE_THROUGH))return SavedFile::Recovered;
  const DWORD error=GetLastError();
  if(error!=ERROR_ALREADY_EXISTS&&error!=ERROR_FILE_EXISTS)return SavedFile::Unavailable;
 }
 return SavedFile::Unavailable;
}
inline std::wstring startupCommand(){return L"\""+executable()+L"\" --startup";}
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
inline bool startupEnabled(){return false;}
inline bool setStartup(bool){return false;}
#else
inline bool startupEnabled(){HKEY key{};if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
 wchar_t value[32768]{};DWORD type=0,size=sizeof(value);LONG result=RegQueryValueExW(key,L"EyeBreakReminder",nullptr,&type,reinterpret_cast<BYTE*>(value),&size);RegCloseKey(key);return result==ERROR_SUCCESS&&type==REG_SZ&&startupCommand()==value;}
inline bool setStartup(bool on){HKEY key{};if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
 auto command=startupCommand();LONG result=on?RegSetValueExW(key,L"EyeBreakReminder",0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),DWORD((command.size()+1)*sizeof(wchar_t))):RegDeleteValueW(key,L"EyeBreakReminder");RegCloseKey(key);return result==ERROR_SUCCESS||(!on&&result==ERROR_FILE_NOT_FOUND);}
#endif
struct Monitor {HMONITOR handle{};std::wstring device;RECT bounds{},work{};bool primary=false;};
inline std::vector<Monitor> monitors(){std::vector<Monitor> list;EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR h,HDC,LPRECT,LPARAM p)->BOOL{MONITORINFOEXW info{};info.cbSize=sizeof(info);if(GetMonitorInfoW(h,&info))reinterpret_cast<std::vector<Monitor>*>(p)->push_back({h,info.szDevice,info.rcMonitor,info.rcWork,(info.dwFlags&MONITORINFOF_PRIMARY)!=0});return TRUE;},reinterpret_cast<LPARAM>(&list));return list;}
inline Monitor preferred(const Settings&s,HWND active){auto list=monitors();if(list.empty())return{};auto primary=std::find_if(list.begin(),list.end(),[](auto&m){return m.primary;});Monitor fallback=primary!=list.end()?*primary:list[0];
 if(s.monitor==1)return fallback;
 for(auto&m:list)if((s.monitor==2&&utf8(m.device)==s.selectedMonitor)||(s.monitor==0&&m.handle==MonitorFromWindow(active,MONITOR_DEFAULTTONEAREST)))return m;
 return fallback;}
inline std::wstring formatDate(std::int64_t stamp){std::time_t t=std::time_t(stamp);std::tm tm{};localtime_s(&tm,&t);wchar_t text[100]{};std::wcsftime(text,100,L"%x %H:%M",&tm);return text;}
inline std::wstring timeText(double remaining){int n=int(std::ceil(remaining));wchar_t text[32]{};swprintf(text,32,L"%02d:%02d",n/60,n%60);return text;}
inline HRESULT CALLBACK taskDialogAppearance(HWND dialog,UINT notification,WPARAM,LPARAM,LONG_PTR appearance){
 // Common Controls' TaskDialog ignores child contrast colors and UIA role annotations on supported Windows builds.
 // Keep simple error/confirmation dialogs in the system's high-contrast or light palette for reliable readability.
 if(notification==TDN_CREATED&&(appearance&2)==0){BOOL dark=FALSE;DwmSetWindowAttribute(dialog,20,&dark,sizeof(dark));SetWindowTheme(dialog,nullptr,nullptr);}
 return S_OK;
}
inline bool confirm(HWND parent,const wchar_t*title,const wchar_t*message,bool dark=false,bool forcedColors=false){TASKDIALOGCONFIG cfg{};cfg.cbSize=sizeof(cfg);cfg.hwndParent=parent;cfg.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION|TDF_SIZE_TO_CONTENT;cfg.pszWindowTitle=L"Eye Break Reminder";cfg.pszMainInstruction=title;cfg.pszContent=message;cfg.dwCommonButtons=TDCBF_YES_BUTTON|TDCBF_CANCEL_BUTTON;cfg.nDefaultButton=IDCANCEL;cfg.pfCallback=taskDialogAppearance;cfg.lpCallbackData=(dark?1:0)|(forcedColors?2:0);int result=0;return SUCCEEDED(TaskDialogIndirect(&cfg,&result,nullptr,nullptr))&&result==IDYES;}
inline void inform(HWND parent,const wchar_t*title,const wchar_t*message,bool dark=false,bool forcedColors=false){TASKDIALOGCONFIG cfg{};cfg.cbSize=sizeof(cfg);cfg.hwndParent=parent;cfg.dwFlags=TDF_SIZE_TO_CONTENT;cfg.pszWindowTitle=L"Eye Break Reminder";cfg.pszMainInstruction=title;cfg.pszContent=message;cfg.dwCommonButtons=TDCBF_OK_BUTTON;cfg.pfCallback=taskDialogAppearance;cfg.lpCallbackData=(dark?1:0)|(forcedColors?2:0);TaskDialogIndirect(&cfg,nullptr,nullptr,nullptr);}
class Audio {
 HWAVEOUT device=nullptr;WAVEHDR header{};std::vector<BYTE> pcm;bool prepared=false;HWND window=nullptr;
public:
 bool playing=false,preview=false;std::function<void()> changed; // notified when playback starts or stops
 explicit Audio(HWND hwnd):window(hwnd){}
 void stop(){playing=false;if(device){waveOutReset(device);if(prepared)waveOutUnprepareHeader(device,&header,sizeof(header));waveOutClose(device);device=nullptr;}prepared=false;pcm.clear();header={};if(changed)changed();}
 bool play(const Settings&s,bool isPreview=false){
  stop();preview=isPreview;if(!s.alarm&&!preview)return true;
  auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(101+s.sound),RT_RCDATA);if(!resource)return false;auto loaded=LoadResource(nullptr,resource);if(!loaded)return false;auto bytes=static_cast<const BYTE*>(LockResource(loaded));DWORD length=SizeofResource(nullptr,resource);
  if(!bytes||length<44||memcmp(bytes,"RIFF",4)||memcmp(bytes+8,"WAVE",4))return false;
  WAVEFORMATEX format{};const BYTE*data=nullptr;DWORD dataSize=0;
  for(DWORD p=12;p+8<=length;){DWORD n=0;memcpy(&n,bytes+p+4,4);if(n>length-p-8)return false;
   if(!memcmp(bytes+p,"fmt ",4)&&n>=16){memcpy(&format,bytes+p+8,16);format.cbSize=0;}
   if(!memcmp(bytes+p,"data",4)){data=bytes+p+8;dataSize=n;}DWORD jump=8+n+(n&1);if(jump>length-p)break;p+=jump;}
  if(!data||format.wFormatTag!=WAVE_FORMAT_PCM||format.wBitsPerSample!=16||format.nChannels!=1||dataSize%2)return false;
  pcm.assign(data,data+dataSize);for(std::size_t i=0;i<pcm.size();i+=2){std::int16_t sample=0;memcpy(&sample,pcm.data()+i,2);sample=std::int16_t(int(sample)*s.volume/100);memcpy(pcm.data()+i,&sample,2);}
  if(waveOutOpen(&device,WAVE_MAPPER,&format,reinterpret_cast<DWORD_PTR>(window),0,CALLBACK_WINDOW)!=MMSYSERR_NOERROR){device=nullptr;return false;}
  header.lpData=reinterpret_cast<LPSTR>(pcm.data());header.dwBufferLength=DWORD(pcm.size());
  if(waveOutPrepareHeader(device,&header,sizeof(header))!=MMSYSERR_NOERROR){stop();return false;}prepared=true;
  if(waveOutWrite(device,&header,sizeof(header))!=MMSYSERR_NOERROR){stop();return false;}playing=true;if(changed)changed();return true;
 }
 bool done(WPARAM handle,LPARAM buffer){if(reinterpret_cast<HWAVEOUT>(handle)!=device||reinterpret_cast<WAVEHDR*>(buffer)!=&header||!(header.dwFlags&WHDR_DONE))return false;playing=false;if(changed)changed();return true;}
 ~Audio(){changed=nullptr;stop();}
};
}
