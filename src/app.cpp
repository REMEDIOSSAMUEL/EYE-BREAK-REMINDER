#include "windows_services.hpp"
#include "fullscreen.hpp"
#include "input_idle.hpp"
#include "theme.hpp"
#include "update_checker.hpp"
#include "update_client.hpp"
#include "update_coordinator.hpp"
#include "update_accessibility.hpp"
#include "update_presentation.hpp"
#include "core.hpp"
#include "tray_icon.hpp"
#include "statistics.hpp"
#include "fluent.hpp"
#include "direct_text.hpp"
#ifdef EYEBREAK_WEBVIEW2
#include "web_surface.hpp"
#include "web_surface_model.hpp"
#include "webview2_runtime.hpp"
#endif
#include <chrono>
#include <array>
#include <atomic>
#include <commdlg.h>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>
#include <winhttp.h>
#include <winver.h>
using namespace eye;
using namespace eye::win;
namespace {
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
constexpr wchar_t CLASS[]=L"EyeBreakReminder.LocalRender.Native";
#ifdef EYEBREAK_DISPLAY_BATCH
constexpr wchar_t INSTANCE_MUTEX[]=L"Local\\EyeBreakReminder.DisplayBatch.1";
constexpr wchar_t ACTIVATE_MESSAGE[]=L"EyeBreakReminder.DisplayBatch.Activate.1";
constexpr wchar_t EXIT_MESSAGE[]=L"EyeBreakReminder.DisplayBatch.Exit.1";
constexpr wchar_t MAIN_TITLE[]=L"Eye Break Reminder (Display Validation)";
#else
constexpr wchar_t INSTANCE_MUTEX[]=L"Local\\EyeBreakReminder.LocalRender.Native.1";
constexpr wchar_t ACTIVATE_MESSAGE[]=L"EyeBreakReminder.LocalRender.Activate.1";
constexpr wchar_t EXIT_MESSAGE[]=L"EyeBreakReminder.LocalRender.Exit.1";
constexpr wchar_t MAIN_TITLE[]=L"Eye Break Reminder (Local Rendering Test)";
#endif
#else
constexpr wchar_t CLASS[]=L"EyeBreakReminder.Native";
#ifdef EYEBREAK_TEST_BUILD
constexpr wchar_t INSTANCE_MUTEX[]=L"Local\\EyeBreakReminder.GuiAcceptance.Native.1";
#else
constexpr wchar_t INSTANCE_MUTEX[]=L"Local\\EyeBreakReminder.Native.1";
#endif
constexpr wchar_t ACTIVATE_MESSAGE[]=L"EyeBreakReminder.Activate.Native.1";
constexpr wchar_t EXIT_MESSAGE[]=L"EyeBreakReminder.Exit.Native.1";
constexpr wchar_t MAIN_TITLE[]=L"Eye Break Reminder";
#endif
constexpr wchar_t BREAK_CLASS[]=L"EyeBreakReminder.Break";
constexpr wchar_t TRAY_MENU_CLASS[]=L"EyeBreakReminder.TrayMenu";
constexpr UINT TRAY_MESSAGE=WM_APP+1, ENGINE_MESSAGE=WM_APP+2, PREVIEW_REFRESH=WM_APP+5, RESIZE_REFRESH=WM_APP+6;
#ifdef EYEBREAK_WEBVIEW2
constexpr UINT WEB_REFRESH=WM_APP+10, WEB_ACTION=WM_APP+11, WEB_FAILED=WM_APP+12, WEB_FOCUS=WM_APP+16, WEB_PREPARED=WM_APP+17, WEB_SIDEBAR=WM_APP+18;
constexpr UINT_PTR WEB_PREPARE_TIMER=8;
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
constexpr UINT WEB_TEST_CAPTURE=WM_APP+13;
constexpr UINT WEB_TEST_INPUT=WM_APP+14, WEB_TEST_SCROLL=WM_APP+15;
constexpr int UPDATE_TEST_PREVIEW=172;
#endif
#endif
constexpr UINT UPDATE_RESULT=WM_APP+7, DEFERRED_UPDATE=WM_APP+8, HISTORY_SAVE_FAILED=WM_APP+9;
constexpr int NAV_TIMER=10,NAV_HISTORY=11,NAV_SETTINGS=12,PAUSE=20,RESET=21,TAKE_BREAK=22,COMPLETE=23,SKIP=24,SNOOZE1=25,SNOOZE3=26,SNOOZE5=27;
constexpr int NAV_ABOUT=13,OVERVIEW_TITLE=46,OVERVIEW_TODAY=47,OVERVIEW_TOTAL=48,OVERVIEW_RATE=49;
constexpr int OVERVIEW_REMINDERS=50,OVERVIEW_REMINDER_STATUS=51,OVERVIEW_HISTORY=52,OVERVIEW_SETTINGS=53,OVERVIEW_TOTAL_LABEL=54;
constexpr int COUNTDOWN=40,TIMER_STATE=41,COUNT_CAPTION=42,BREAK_TITLE=43,BREAK_INSTRUCTION=44,BREAK_GUIDANCE=45,HISTORY_TOGGLE=30,CLEAR_HISTORY=31,ALARM_TOGGLE=32,WORK=100,BREAK_SECONDS=101,SOUND=102,VOLUME=103,MODE=104,MONITOR=105,THEME=106,REPEAT=107,NOTIFY=108,SNOOZE=109,AUTO_START=110,STARTUP=111,TRAY=112,RESTORE=113,PAUSE_LOCK=114,SELECT_MONITOR=115,PREVIEW=116,STOP_AUDIO=117,RESET_SETTINGS=118,VOLUME_VALUE=119;
constexpr int SCHEDULE_TOGGLE=120,PRESET_WEEKDAYS=121,PRESET_EVERYDAY=122,SCHEDULE_STATUS=123,BREAK_COLORS=124;
constexpr int WORK_ACCENT_SWATCH=125,BREAK_ACCENT_SWATCH=126,CHOOSE_WORK_ACCENT=127,CHOOSE_BREAK_ACCENT=128,RESET_ACCENT_COLORS=129;
constexpr int IDLE_DETECTION=140,IDLE_THRESHOLD=141,FULLSCREEN_DETECTION=142,TRAY_APPEARANCE=143,TRAY_PREVIEW=144;
constexpr int UPDATE_CHECK=160,UPDATE_OPEN=161,UPDATE_STATUS=162,UPDATE_LATEST=163,UPDATE_INSTALLED=164,UPDATE_AUTO_CHECK=165,UPDATE_AUTO_DOWNLOAD=166,UPDATE_LAST_CHECK=167;
constexpr int ABOUT_ICON=168,ABOUT_REPOSITORY=169,ABOUT_RELEASE_NOTES=170,ABOUT_LICENSES=171;
constexpr int UPDATE_MODAL_TEMPLATE=200;
constexpr int UPDATE_MODAL_HEADING=12320,UPDATE_MODAL_BODY=12321,UPDATE_MODAL_OPTIONS=12322,UPDATE_MODAL_NOTES_LABEL=12323,UPDATE_MODAL_NOTES_TEXT=12324,UPDATE_MODAL_HISTORY=12325,UPDATE_CONFIRM_BUTTON=12326,UPDATE_CONFIRM_CANCEL=12327,UPDATE_MODAL_PROGRESS=12328;
constexpr UINT_PTR UPDATE_MODAL_BREAK_TIMER=23, UPDATE_MODAL_SCROLL_TIMER=24;
// Weekly hours: one check box per day (DAY_BASE + day). Period controls are PERIOD_BASE + day*10 + period*3 + {0 start, 1 end,
// 2 Remove}; PERIOD_BASE + day*10 + 9 is the day's Add period button.
constexpr int DAY_BASE=280,PERIOD_BASE=300,PERIOD_END=PERIOD_BASE+70;
constexpr UINT_PTR RENDER=1,CHECKPOINT=2,SCROLL=3;
constexpr int SECTION_BASE=130,SECTION_COUNT=6,SECTION_PICKER=136,INTERVALS_SECTION=0,SCHEDULE_SECTION=1;
constexpr const wchar_t* DAY_NAMES[7]={L"Monday",L"Tuesday",L"Wednesday",L"Thursday",L"Friday",L"Saturday",L"Sunday"};
// Settings controls are typed so one layout engine can place them on a shared grid.
using Kind=geometry::FormKind;
// `group` is the weekday a schedule row control belongs to (-1 otherwise); `keep` wraps an inline label with the field after it.
struct Control {HWND handle{};int id=0;int page=0;Kind kind=Kind::Plain;HWND buddySpin{};int x=0,y=0,w=0,h=0,spinWidth=0,rowHeight=0,section=0,group=-1;bool sameRow=false,indent=false,keep=false;};
struct Placement {HWND handle{};int x=0,y=0,w=0,h=0;};
struct TimerGeometry {int left=0,top=0,diameter=0,ringX=0,ringY=0,ringDiameter=0;};
enum class TimerStatus { Running, Paused, Idle, Deferred, Break, Schedule, Snooze };
struct TimerPresentation {std::wstring countdown,caption,status;double progress=0;TimerStatus kind=TimerStatus::Running;};
struct Colors {
 COLORREF background{},surface{},hover{},foreground{},secondary{},line{};
 COLORREF defaultWorkAccent{},defaultBreakAccent{},workAccent{},breakAccent{},focus{},workButtonText{},breakButtonText{};
 bool dark=true,contrast=false,systemContrast=false;
};
struct UpdateMessage {updates::CheckResult result;updates::ReleaseDetails release;bool automatic=false;};
struct UpdateDispatch {std::mutex mutex;HWND target{};std::optional<UpdateMessage> pending;};
struct DownloadDialogState {std::atomic_bool cancelled{false},done{false};mutable std::mutex mutex;updates::DownloadProgress progress;updates::DownloadResult result;std::wstring phase=L"Downloading";};
struct UpdateChoiceResult {bool install=false,clean=false,deferred=false;};
class Application;
enum class UpdateModalKind {Choice,CleanInstall,Download,Notice,Confirm};
enum class UpdatePhase {Idle,Checking,Offering,Downloading,Installing};
struct UpdateModalState {
 Application* owner=nullptr;UpdateModalKind kind=UpdateModalKind::Choice;DownloadDialogState* download=nullptr;HWND window{},heading{},body{},options{},preserve{},clean{},notesLabel{},notesText{},deleteHistory{},primary{},secondary{},notesButton{},progressBar{};
#ifdef EYEBREAK_WEBVIEW2
 web::Surface web;
 web::Model model;
 std::vector<std::wstring> requests;
#endif
 bool changingDpi=false,layingOut=false,scrollTimer=false;
 ScrollModel scroller;
 std::vector<Placement> items;
 std::chrono::steady_clock::time_point scrollClock{};
 double fontScale=0;
 int paintedOffset=-1;
 std::wstring headingText,bodyText,releaseNotes,releaseUrl,primaryText;HFONT normalFont{},headingFont{};UINT dpi=96;bool ready=false,install=false,cleanInstall=false,removeHistory=false,finished=false,deferred=false,breakHidden=false;int result=IDCANCEL;
};
std::wstring startupUpdateNonce,startupCleanupDirectory;DWORD startupCoordinatorPid=0;
void testUpdateDiagnostic(const char*event){
#ifdef EYEBREAK_TEST_BUILD
 wchar_t module[32768]{};const DWORD length=GetModuleFileNameW(nullptr,module,DWORD(std::size(module)));if(!length||length>=std::size(module))return;std::wstring path(module,length);const auto slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos)return;path.resize(slash+1);path+=L"test-update-modal-diagnostic.txt";HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(file==INVALID_HANDLE_VALUE)return;DWORD written=0;WriteFile(file,event,DWORD(std::strlen(event)),&written,nullptr);CloseHandle(file);
#else
 (void)event;
#endif
}
class Application {
public:
 HINSTANCE instance{};HWND main{},breakWindow{},trayMenuOwner{},navTooltip{},pageHeading{};HICON icon{},smallIcon{};HFONT normalFont{},headingFont{},tabFont{},smallFont{},titleFont{},numberFont{},countFont{},breakFont{},breakTitleFont{},breakCountFont{};int countSize=0;direct_text::Renderer directText;HBRUSH backgroundBrush{},surfaceBrush{};
 Settings settings;std::unique_ptr<Engine> engine;std::unique_ptr<Audio> audio;std::vector<Record> history;bool historyUnavailable=false,historyWriteFailed=false;
 std::array<COLORREF,16> pickerCustomColors{{RGB(255,255,255),RGB(192,192,192),RGB(128,128,128),RGB(0,0,0),RGB(255,0,0),RGB(128,0,0),RGB(255,255,0),RGB(128,128,0),RGB(0,255,0),RGB(0,128,0),RGB(0,255,255),RGB(0,128,128),RGB(0,0,255),RGB(0,0,128),RGB(255,0,255),RGB(128,0,128)}};
 std::vector<Control> controls;std::array<HWND,4> nav{};std::array<HWND,SECTION_COUNT> sectionNav{};int settingsSection=0,previousSettingsSection=0,buildSection=0;HWND settingsPane{},sectionPicker{};std::vector<Monitor> displays;
 Colors colors;std::wstring directory;UINT dpi=96,breakDpi=96;double textScale=1;bool hidden=false,locked=false,sleeping=false,quitting=false,quietBreak=false,loading=false,trayAdded=false,dirtySettings=false;SaveWarningState settingsSaveWarning,timerSaveWarning;
 int page=0,settingsHeight=0,breakHeight=0,settingsApplied=INT_MIN,breakApplied=INT_MIN;TimerPresentation timerPresentation;UINT renderTimerInterval=0;std::uint64_t notifiedCycle=0,alarmedCycle=0;NOTIFYICONDATAW trayData{};HICON trayDynamicIcon{},trayPreviewNumber{},trayPreviewRing{};std::wstring trayTooltipCache,trayIconCache,trayPreviewOriginalData,trayPreviewNumberData,trayPreviewRingData;int trayPreviewDpi=0;COLORREF trayPreviewAccent=0;double trayIconRetryAt=0;
 ScrollModel settingsScroller,breakScroller;
 std::array<double,SECTION_COUNT> settingsScrollDips{};
 bool restoreSectionScroll=false;
 std::vector<Placement> settingsItems,breakItems;bool scrollTimer=false,previewRefreshPosted=false;
 std::chrono::steady_clock::time_point scrollClock;
 HANDLE dueEvent{},stopEvent{};HANDLE worker{};volatile LONG interactiveResize=0,resizeRefreshPosted=0,resizeVisualInterval=250;UINT activateMessage=RegisterWindowMessageW(ACTIVATE_MESSAGE);UINT quitMessage=RegisterWindowMessageW(EXIT_MESSAGE);UINT explorerMessage=RegisterWindowMessageW(L"TaskbarCreated");
 double deadline=0;CRITICAL_SECTION deadlineLock{};RECT normalBounds{};bool haveNormalBounds=false,breakSnooze=false;
 InputIdleClock inputIdleClock;
 double nextEnvironmentPoll=0,nextScheduleCheck=0;
 std::optional<std::uint64_t> fullscreenExitSince;
 // Dynamic Annotation gives schedule fields full accessible names ("Monday, period 1, start time") beyond their short visible labels.
 IAccPropServices* accessibility{};std::vector<HWND> annotated;
 UpdatePhase updatePhase=UpdatePhase::Idle;HWND activeUpdateDialog{};
 std::thread updateCheckWorker;std::shared_ptr<UpdateDispatch> updateDispatch;std::wstring updateReleaseUrl;std::string dismissedUpdateVersion;std::optional<UpdateMessage> deferredAutomaticUpdate;bool updateExitPending=false;
 static Application* app;
 UINT mainFontDpi{};
 double mainFontScale=0;
 bool applyingMainDpi=false,applyingBreakDpi=false;
 int px(double value)const{return geometry::scaled(value,int(dpi));}
 int fontHeight(int points)const{return -int(std::round(points*dpi/72.0*textScale));}
 static COLORREF nativeColor(theme::Color value){return RGB((value>>16)&0xffu,(value>>8)&0xffu,value&0xffu);}
 static theme::Color themeColor(COLORREF value){return theme::rgb(GetRValue(value),GetGValue(value),GetBValue(value));}
 bool breakAccentActive()const{return engine&&engine->snapshot().phase==Phase::Break&&(settings.breakModeColors||colors.contrast);}
 COLORREF activeAccent()const{return breakAccentActive()?colors.breakAccent:colors.workAccent;}
 COLORREF activeButtonText()const{return breakAccentActive()?colors.breakButtonText:colors.workButtonText;}
 COLORREF accentSwatch(bool work)const{
  if(work)return settings.customWorkAccent?nativeColor(settings.workAccentColor):colors.defaultWorkAccent;
  return settings.customBreakAccent?nativeColor(settings.breakAccentColor):colors.defaultBreakAccent;
 }
 COLORREF accentText()const{return colors.contrast?activeAccent():nativeColor(theme::readableAccentText(themeColor(activeAccent()),themeColor(colors.background)));}
 void updateAccentSwatches(){
  for(auto item:{std::pair<int,bool>{WORK_ACCENT_SWATCH,true},std::pair<int,bool>{BREAK_ACCENT_SWATCH,false}}){
   if(HWND h=find(item.first)){SetWindowTextW(h,wide(theme::formatHexColor(themeColor(accentSwatch(item.second)))).c_str());InvalidateRect(h,nullptr,TRUE);}
  }
 }
 void paintUpdateProgress(HWND bar,UpdateModalState&modal){PAINTSTRUCT paint{};HDC dc=BeginPaint(bar,&paint);if(!dc)return;RECT rect{};GetClientRect(bar,&rect);FillRect(dc,&rect,formCardBrush);const int inset=std::max(1,MulDiv(1,int(modal.dpi),96));InflateRect(&rect,-inset,-inset);const int width=rect.right-rect.left,height=rect.bottom-rect.top;if(width>0&&height>0){PBRANGE range{};SendMessageW(bar,PBM_GETRANGE,TRUE,reinterpret_cast<LPARAM>(&range));const int maximum=std::max(1,range.iHigh-range.iLow),position=std::clamp(int(SendMessageW(bar,PBM_GETPOS,0,0))-range.iLow,0,maximum);bool complete=false;if(modal.download){std::lock_guard<std::mutex>lock(modal.download->mutex);complete=modal.download->done.load()&&modal.download->result.ok;}auto rgba=[](COLORREF color){return Gdiplus::Color(255,GetRValue(color),GetGValue(color),GetBValue(color));};Gdiplus::Graphics graphics(dc);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);const float x=float(rect.left),y=float(rect.top),w=float(width),h=float(height);Gdiplus::GraphicsPath track;roundedRect(track,x,y,w,h,std::min(w,h));Gdiplus::SolidBrush trackBrush(rgba(colors.hover));Gdiplus::Pen border(rgba(colors.line),std::max(1.0f,float(modal.dpi)/96.0f));graphics.FillPath(&trackBrush,&track);const float fillWidth=w*float(position)/float(maximum);if(fillWidth>0){Gdiplus::GraphicsPath fill;roundedRect(fill,x,y,fillWidth,h,std::min(fillWidth,h));Gdiplus::SolidBrush fillBrush(rgba(complete?(colors.dark?RGB(100,211,148):RGB(32,126,69)):activeAccent()));graphics.FillPath(&fillBrush,&fill);}graphics.DrawPath(&border,&track);}EndPaint(bar,&paint);}
 static LRESULT CALLBACK updateProgressProc(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR subclass,DWORD_PTR reference){auto*modal=reinterpret_cast<UpdateModalState*>(reference);const bool themed=modal&&modal->owner&&!modal->owner->colors.systemContrast;if(message==WM_ERASEBKGND&&themed)return 1;if(message==WM_PAINT&&themed){modal->owner->paintUpdateProgress(hwnd,*modal);return 0;}if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,updateProgressProc,subclass);return DefSubclassProc(hwnd,message,w,l);}
 bool messageDialog(const wchar_t* heading,const wchar_t* body,bool confirmation=false){
  if(colors.systemContrast||!main||!IsWindowEnabled(main)){
   if(confirmation)return confirm(main,heading,body,colors.dark,colors.systemContrast);
   inform(main,heading,body,colors.dark,colors.systemContrast);
   return false;
  }
  UpdateModalState state;
  state.owner=this;
  state.kind=confirmation?UpdateModalKind::Confirm:UpdateModalKind::Notice;
  state.headingText=heading;
  state.bodyText=body;
  runUpdateModal(state);
  return state.result==IDYES;
 }
 void error(const wchar_t* message){messageDialog(L"Eye Break Reminder",message);}
 LRESULT drawButton(NMHDR* notification,HBRUSH backdrop=nullptr,std::optional<fluent::Icon> glyph={}){
  if(!notification||notification->code!=NM_CUSTOMDRAW||colors.systemContrast)return CDRF_DODEFAULT;
  HWND button=notification->hwndFrom;wchar_t name[32]{};GetClassNameW(button,name,32);if(wcscmp(name,TRACKBAR_CLASSW)==0)return drawTrackbar(reinterpret_cast<NMCUSTOMDRAW*>(notification));if(wcscmp(name,L"Button")!=0)return CDRF_DODEFAULT;
  auto draw=reinterpret_cast<NMCUSTOMDRAW*>(notification);if(draw->dwDrawStage!=CDDS_PREPAINT)return CDRF_DODEFAULT;
  DWORD style=DWORD(GetWindowLongPtrW(button,GWL_STYLE)),type=style&BS_TYPEMASK;
  bool checkbox=type==BS_AUTOCHECKBOX,radio=type==BS_AUTORADIOBUTTON||type==BS_RADIOBUTTON;
  if(!checkbox&&!radio&&type!=BS_PUSHBUTTON&&type!=BS_DEFPUSHBUTTON&&!(style&BS_PUSHLIKE))return CDRF_DODEFAULT;
  int id=GetDlgCtrlID(button),scale=int(GetDpiForWindow(button));auto bpx=[&](int n){return std::max(1,n*scale/96);};
  bool enabled=IsWindowEnabled(button)!=FALSE,pressed=(draw->uItemState&CDIS_SELECTED)!=0;
  bool selected=SendMessageW(button,BM_GETCHECK,0,0)==BST_CHECKED,hot=(draw->uItemState&CDIS_HOT)!=0;
#ifdef EYEBREAK_WEBVIEW2
  if(id>=NAV_TIMER&&id<=NAV_ABOUT&&IsWindowVisible(sidebarVisual)){
   const UINT state=draw->uItemState&(CDIS_FOCUS|CDIS_HOT|CDIS_SELECTED);
   if(sidebarStates[id-NAV_TIMER]!=state){
    sidebarStates[id-NAV_TIMER]=state;
    queueSidebarPaint();
   }
   return CDRF_SKIPDEFAULT;
  }
#endif
  if((id>=NAV_TIMER&&id<=NAV_ABOUT)||(id>=SECTION_BASE&&id<SECTION_BASE+SECTION_COUNT))return drawTab(draw,button,id,selected,hot,pressed);
  const HWND parent=GetParent(button);
  const bool switchStyle=checkbox&&parent==settingsPane&&!colors.contrast&&id!=UPDATE_MODAL_HISTORY;
  const bool onCard=parent==settingsPane||parent==breakWindow||(parent==main&&page==0);
  const bool manualPause=parent==main&&page==0&&engine->snapshot().paused;
  bool primary=(id==TAKE_BREAK&&!manualPause)||(id==PAUSE&&manualPause)||id==COMPLETE||id==PREVIEW||id==UPDATE_INSTALL_BUTTON||id==UPDATE_CONFIRM_BUTTON||id==IDYES||id==IDOK;
  COLORREF accent=activeAccent();
  COLORREF fill=(checkbox||radio)?colors.background:(primary&&enabled?accent:(selected||hot?colors.hover:colors.surface));
  COLORREF ink=enabled?colors.foreground:colors.secondary;if(primary&&enabled)ink=activeButtonText();
  COLORREF buttonBorder=(primary&&enabled)||selected?accent:cardBorderColor();
  if(id==UPDATE_INSTALL_BUTTON&&!enabled){
   fill=mix(colors.surface,colors.foreground,colors.dark?8:6);
   buttonBorder=fill;
  }
  if(primary&&enabled&&theme::contrastRatio(themeColor(accent),themeColor(colors.background))<3.0)buttonBorder=colors.foreground;
  if(pressed&&!checkbox)fill=colors.hover;
  if(pressed&&primary)ink=colors.foreground;
  RECT rect=draw->rc;FillRect(draw->hdc,&rect,backdrop?backdrop:onCard?formCardBrush:backgroundBrush);
  auto rgba=[](COLORREF color){return Gdiplus::Color(255,GetRValue(color),GetGValue(color),GetBValue(color));};
  {Gdiplus::Graphics graphics(draw->hdc);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
   if(switchStyle){
    const int width=bpx(39),height=bpx(20),x=rect.right-width-bpx(3),y=(rect.bottom-height)/2;
    const auto trackColor=!enabled?colors.hover:selected?accent:hot?colors.hover:colors.background;
    Gdiplus::GraphicsPath track;
    roundedRect(track,float(x),float(y),float(width),float(height),float(height));
    Gdiplus::SolidBrush trackFill(rgba(trackColor));
    Gdiplus::Pen trackEdge(rgba(selected&&enabled?accentText():colors.line));
    graphics.FillPath(&trackFill,&track);
    graphics.DrawPath(&trackEdge,&track);
    const int dot=bpx(12),offset=bpx(4),knobX=selected?x+width-offset-dot:x+offset;
    Gdiplus::SolidBrush knob(rgba(!enabled?colors.secondary:selected?activeButtonText():colors.secondary));
    graphics.FillEllipse(&knob,knobX,y+offset,dot,dot);
   }else if(checkbox||radio){
    const bool updateChoice=radio&&(id==UPDATE_PRESERVE_RADIO||id==UPDATE_CLEAN_RADIO);
    if(updateChoice){
     Gdiplus::GraphicsPath choice;
     roundedRect(choice,float(rect.left+1),float(rect.top+1),
      float(rect.right-rect.left-2),float(rect.bottom-rect.top-2),float(bpx(12)));
     Gdiplus::SolidBrush choiceFill(rgba(selected?mix(colors.surface,accent,8):colors.surface));
     Gdiplus::Pen choiceBorder(rgba(selected?accentText():cardBorderColor()));
     graphics.FillPath(&choiceFill,&choice);graphics.DrawPath(&choiceBorder,&choice);
    }
    int side=bpx(18),x=rect.left+bpx(updateChoice?10:2),y=rect.top+(rect.bottom-rect.top-side)/2;Gdiplus::SolidBrush brush(rgba(selected?accent:colors.surface));Gdiplus::Pen border(rgba(selected?accent:colors.line),float(bpx(colors.contrast?2:1)));
    if(radio){graphics.FillEllipse(&brush,x,y,side,side);graphics.DrawEllipse(&border,x,y,side,side);if(selected){Gdiplus::SolidBrush dot(rgba(activeButtonText()));graphics.FillEllipse(&dot,x+bpx(5),y+bpx(5),side-bpx(10),side-bpx(10));}}
    else{graphics.FillRectangle(&brush,x,y,side,side);graphics.DrawRectangle(&border,x,y,side,side);if(selected){Gdiplus::Pen tick(rgba(activeButtonText()),float(bpx(2)));graphics.DrawLine(&tick,x+bpx(4),y+bpx(9),x+bpx(8),y+bpx(13));graphics.DrawLine(&tick,x+bpx(8),y+bpx(13),x+bpx(15),y+bpx(5));}}
   }else{
    float x=float(rect.left+1),y=float(rect.top+1),w=float(rect.right-rect.left-2),h=float(rect.bottom-rect.top-2);
    if(w>0&&h>0){Gdiplus::SolidBrush brush(rgba(fill));Gdiplus::Pen border(rgba(buttonBorder),float(bpx(colors.contrast?2:1)));
     if(colors.contrast){graphics.FillRectangle(&brush,x,y,w,h);graphics.DrawRectangle(&border,x,y,w,h);}
     else {float corner=float(std::min(bpx(14),int(h)));Gdiplus::GraphicsPath path;path.AddArc(x,y,corner,corner,180,90);path.AddArc(x+w-corner,y,corner,corner,270,90);path.AddArc(x+w-corner,y+h-corner,corner,corner,0,90);path.AddArc(x,y+h-corner,corner,corner,90,90);path.CloseFigure();graphics.FillPath(&brush,&path);graphics.DrawPath(&border,&path);}}
   }
  }
  if(glyph&&!checkbox&&!radio){
   Gdiplus::Graphics graphics(draw->hdc);
   graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
   fluent::icon(graphics,*glyph,float(rect.left+bpx(11)),float((rect.bottom-bpx(17))/2),float(bpx(17)),ink);
  }
  wchar_t caption[512]{};GetWindowTextW(button,caption,512);RECT textRect=rect;InflateRect(&textRect,-bpx(12),-bpx(4));if(switchStyle){textRect.left=rect.left;textRect.right=rect.right-bpx(52);}else if(checkbox||radio)textRect.left=rect.left+bpx(radio&&(id==UPDATE_PRESERVE_RADIO||id==UPDATE_CLEAN_RADIO)?40:32);
  if(glyph&&!checkbox&&!radio)textRect.left+=bpx(19);
  int saved=SaveDC(draw->hdc);
  const auto buttonFont=primary&&parent==main&&tabFont?tabFont:
   reinterpret_cast<HFONT>(SendMessageW(button,WM_GETFONT,0,0));
  SelectObject(draw->hdc,buttonFont);
  const bool wraps=checkbox||radio||(style&BS_MULTILINE)!=0;
  UINT flags=wraps?DT_WORDBREAK|(checkbox||radio?DT_LEFT:DT_CENTER):DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS;LRESULT cues=SendMessageW(button,WM_QUERYUISTATE,0,0);if(cues&UISF_HIDEACCEL)flags|=DT_HIDEPREFIX;
  if(wraps){RECT measured=textRect;DrawTextW(draw->hdc,caption,-1,&measured,flags|DT_CALCRECT);int height=measured.bottom-measured.top;textRect.top=rect.top+std::max(0,(int(rect.bottom-rect.top)-height)/2);}
  SetTextColor(draw->hdc,ink);SetBkMode(draw->hdc,TRANSPARENT);DrawTextW(draw->hdc,caption,-1,&textRect,flags);
  if((draw->uItemState&CDIS_FOCUS)&&!(cues&UISF_HIDEFOCUS))
   fluent::focusOutline(draw->hdc,rect,scale,primary&&enabled&&!pressed?ink:colors.focus,colors.contrast);
  RestoreDC(draw->hdc,saved);
  return CDRF_SKIPDEFAULT;
 }
 bool drawAccentSwatch(DRAWITEMSTRUCT*draw){
  if(!draw||draw->CtlType!=ODT_STATIC||(draw->CtlID!=WORK_ACCENT_SWATCH&&draw->CtlID!=BREAK_ACCENT_SWATCH))return false;
  const bool work=draw->CtlID==WORK_ACCENT_SWATCH;RECT rect=draw->rcItem;FillRect(draw->hDC,&rect,formCardBrush);
  const int side=std::max(1,std::min(px(22),int(rect.bottom-rect.top)-px(8)));
  RECT sample{rect.left+px(2),rect.top+(int(rect.bottom-rect.top)-side)/2,rect.left+px(2)+side,rect.top+(int(rect.bottom-rect.top)+side)/2};
  {
   Gdiplus::Graphics graphics(draw->hDC);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
   const auto rgba=[](COLORREF color){return Gdiplus::Color(255,GetRValue(color),GetGValue(color),GetBValue(color));};
   Gdiplus::GraphicsPath path;
   roundedRect(path,float(sample.left),float(sample.top),float(side),float(side),float(px(8)));
   Gdiplus::SolidBrush fill(rgba(accentSwatch(work)));Gdiplus::Pen border(rgba(colors.line));
   graphics.FillPath(&fill,&path);graphics.DrawPath(&border,&path);
  }
  RECT text{sample.right+px(8),rect.top,rect.right-px(2),rect.bottom};
  int saved=SaveDC(draw->hDC);SelectObject(draw->hDC,normalFont);SetTextColor(draw->hDC,colors.foreground);SetBkMode(draw->hDC,TRANSPARENT);
  const std::wstring value=wide(theme::formatHexColor(themeColor(accentSwatch(work))));DrawTextW(draw->hDC,value.c_str(),-1,&text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  RestoreDC(draw->hDC,saved);return true;
 }
 bool saveFile(const wchar_t* name,const std::string&content,SaveWarningState&warning){if(writeAtomic(directory+L"\\"+name,content)){warning.succeeded();return true;}if(warning.failed(!locked&&!sleeping&&!quitting))error(L"Your changes couldn't be saved. Check that your device has free space and try again.");return false;}
 bool settingsUnavailable=false,timerUnavailable=false;
 void saveSettings(){captureBounds();dirtySettings=!settingsUnavailable&&!saveFile(L"settings.ini",encodeSettings(settings),settingsSaveWarning);}
 void saveTimer(){if(!timerUnavailable)saveFile(L"timer.dat",encodeTimer(engine->save()),timerSaveWarning);}
 void saveHistory(){
  if(writeAtomic(directory+L"\\history.dat",encodeHistory(history))){
   historyWriteFailed=false;
   return;
  }
  // The engine is still finishing the event. Present the warning after that transition returns.
  const bool notify=!historyWriteFailed&&!locked&&!sleeping&&!quitting;
  historyWriteFailed=true;
  if(notify)PostMessageW(main,HISTORY_SAVE_FAILED,0,0);
 }
 void clearHistory(){
  if(!messageDialog(L"Clear all history?",L"This removes every eye break recorded on this device.",true))return;
  if(!writeAtomic(directory+L"\\history.dat",{})){
   error(L"History couldn't be cleared. Your recorded history is still available if the file can be read.");
   return;
  }
  history.clear();
  historyUnavailable=false;
  historyWriteFailed=false;
  updateHistory();
 }
 std::vector<insights::Event> projectStatisticsHistory() const {
  DYNAMIC_TIME_ZONE_INFORMATION zone{};
  const bool known=GetDynamicTimeZoneInformation(&zone)!=TIME_ZONE_ID_INVALID;
  return insights::project(history,[&](std::int64_t stamp){return localTimeInZone(stamp,known?&zone:nullptr);});
 }
 void exportStatisticsCsv(insights::Range range){
  if(historyUnavailable)return;
  // Snapshot the range when the user invokes Export, before the native dialog pumps messages.
  const auto csv=insights::exportCsv(projectStatisticsHistory(),range);
  wchar_t path[32768]=L"EyeBreakReminder-History.csv";
  OPENFILENAMEW dialog{};
  dialog.lStructSize=sizeof(dialog);
  dialog.hwndOwner=main;
  dialog.lpstrFilter=L"CSV files (*.csv)\0*.csv\0\0";
  dialog.lpstrFile=path;
  dialog.nMaxFile=DWORD(std::size(path));
  dialog.lpstrDefExt=L"csv";
  dialog.lpstrTitle=L"Export recorded eye breaks";
  dialog.Flags=OFN_EXPLORER|OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_NOREADONLYRETURN;
  if(!GetSaveFileNameW(&dialog)){
   if(CommDlgExtendedError())error(L"Windows couldn't open the CSV save dialog.");
   return;
  }
  const std::wstring destination(path);
  if(destination.size()<4||_wcsicmp(destination.c_str()+destination.size()-4,L".csv")!=0){
   error(L"Choose a filename ending in .csv to export this history.");
   return;
  }
  if(!writeAtomic(destination,csv))error(L"History couldn't be exported. Check the destination and its permissions.");
 }
 #include "statistics_dashboard.inc"
 #include "statistics_calendar.inc"
#ifdef EYEBREAK_WEBVIEW2
 #include "web_application.inc"
#endif
 #include "fluent_overview.inc"
 void load(){
  directory=dataDirectory();
  const auto settingsStatus=loadRecoverable(directory+L"\\settings.ini",65536,[&](const std::string&bytes){return decodeSettings(bytes,settings);});
  settingsUnavailable=settingsStatus==SavedFile::Unavailable;
  settings.validate();for(std::size_t i=0;i<pickerCustomColors.size();++i){auto color=settings.pickerCustomColors[i];pickerCustomColors[i]=RGB((color>>16)&0xff,(color>>8)&0xff,color&0xff);}settings.startup=startupEnabled();
  engine=std::make_unique<Engine>(settings,monotonic,utc,localTime);
  auto timerStatus=SavedFile::Ready;
  if(settings.restore){
   timerStatus=loadRecoverable(directory+L"\\timer.dat",1024,[&](const std::string&bytes){
    Saved saved;return decodeTimer(bytes,saved)&&engine->restore(saved);
   });
  }
  timerUnavailable=settingsUnavailable||timerStatus==SavedFile::Unavailable;
  observeEnvironment(true,false);
  std::string text;
  const auto historyStatus=readFile(directory+L"\\history.dat",text,2*1024*1024);
  historyUnavailable=historyStatus!=FileRead::Missing&&(historyStatus!=FileRead::Ok||!decodeHistory(text,history,utc()));
  if(settingsStatus!=SavedFile::Ready||timerStatus!=SavedFile::Ready)PostMessageW(main,WM_APP+3,0,0);
 }
 static double systemTextScale(){
  DWORD scale=100,size=sizeof(scale);
  if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Accessibility",L"TextScaleFactor",
      RRF_RT_REG_DWORD,nullptr,&scale,&size)!=ERROR_SUCCESS)scale=100;
  return std::clamp(scale/100.0,1.0,2.25);
 }
 void createFonts(){
  textScale=systemTextScale();
  if(mainFontDpi==dpi&&mainFontScale==textScale)return;
  auto make=[&](int points,int weight,const wchar_t*face,DWORD quality=DEFAULT_QUALITY){
   return CreateFontW(fontHeight(points),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
    OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,quality,DEFAULT_PITCH,face);
  };
  constexpr auto face=L"Segoe UI Variable";
  std::array<HFONT,6> next{make(11,FW_NORMAL,face),make(13,FW_SEMIBOLD,face),
   make(11,FW_SEMIBOLD,face),make(10,FW_NORMAL,face),make(24,FW_SEMIBOLD,face),
   make(25,FW_SEMIBOLD,L"Segoe UI")};
  if(std::any_of(next.begin(),next.end(),[](HFONT font){return !font;})){
   for(HFONT font:next)if(font)DeleteObject(font);
   return;
  }
  const auto previous=std::array<HFONT,6>{normalFont,headingFont,tabFont,smallFont,titleFont,numberFont};
  normalFont=next[0];headingFont=next[1];tabFont=next[2];smallFont=next[3];titleFont=next[4];numberFont=next[5];
  mainFontDpi=dpi;mainFontScale=textScale;
  for(auto& c:controls){
   HFONT selected=reinterpret_cast<HFONT>(SendMessageW(c.handle,WM_GETFONT,0,0));
   if(selected)for(std::size_t i=0;i<previous.size();++i)if(selected==previous[i]){selected=next[i];break;}
   if(!selected)selected=c.kind==Kind::Heading?headingFont:normalFont;
   SendMessageW(c.handle,WM_SETFONT,reinterpret_cast<WPARAM>(selected),FALSE);
  }
  for(auto h:nav)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(tabFont),FALSE);
  for(auto h:sectionNav)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),FALSE);
  if(pageHeading)SendMessageW(pageHeading,WM_SETFONT,reinterpret_cast<WPARAM>(titleFont),FALSE);
  if(sectionPicker)SendMessageW(sectionPicker,WM_SETFONT,reinterpret_cast<WPARAM>(normalFont),FALSE);
  dashboardTheme();
  themeStatisticsCalendar();
  for(HFONT font:previous)if(font)DeleteObject(font);
 }
 void applyTheme(){
#ifdef EYEBREAK_WEBVIEW2
  queueWebRefresh();
#endif
  HIGHCONTRASTW high{};high.cbSize=sizeof(high);SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(high),&high,0);colors.systemContrast=(high.dwFlags&HCF_HIGHCONTRASTON)!=0;
  DWORD light=1,size=sizeof(light);RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size);
  auto palette=theme::resolve(static_cast<theme::Mode>(settings.theme),light==0);
  colors.dark=palette.dark;colors.contrast=palette.highContrast||colors.systemContrast;
  colors.background=nativeColor(palette.background);colors.surface=nativeColor(palette.surface);colors.hover=nativeColor(palette.hover);
  colors.foreground=nativeColor(palette.foreground);colors.secondary=nativeColor(palette.secondary);colors.line=nativeColor(palette.line);
  colors.defaultWorkAccent=nativeColor(palette.workAccent);colors.defaultBreakAccent=nativeColor(palette.breakAccent);
  colors.workAccent=colors.defaultWorkAccent;colors.breakAccent=colors.defaultBreakAccent;colors.focus=nativeColor(palette.focus);
  colors.workButtonText=nativeColor(palette.workButtonText);colors.breakButtonText=nativeColor(palette.breakButtonText);
  if(!colors.contrast){
   if(settings.customWorkAccent){
    const auto display=theme::readableAccentText(settings.workAccentColor,palette.surface,theme::accentDisplayContrast(settings.workAccentColor));
    colors.workAccent=nativeColor(display);
    colors.workButtonText=nativeColor(theme::readableButtonText(display));
   }
   if(settings.customBreakAccent){
    const auto display=theme::readableAccentText(settings.breakAccentColor,palette.surface,theme::accentDisplayContrast(settings.breakAccentColor));
    colors.breakAccent=nativeColor(display);
    colors.breakButtonText=nativeColor(theme::readableButtonText(display));
   }
  }
  if(colors.systemContrast){
   colors.background=colors.surface=GetSysColor(COLOR_WINDOW);colors.hover=GetSysColor(COLOR_BTNFACE);colors.foreground=GetSysColor(COLOR_WINDOWTEXT);
   colors.secondary=GetSysColor(COLOR_GRAYTEXT);colors.line=GetSysColor(COLOR_WINDOWTEXT);colors.workAccent=GetSysColor(COLOR_HIGHLIGHT);
   colors.breakAccent=GetSysColor(COLOR_HOTLIGHT);colors.focus=GetSysColor(COLOR_HIGHLIGHT);colors.workButtonText=colors.breakButtonText=GetSysColor(COLOR_HIGHLIGHTTEXT);
   colors.dark=theme::luminance(theme::rgb(GetRValue(colors.background),GetGValue(colors.background),GetBValue(colors.background)))<0.5;
  }
  if(backgroundBrush)DeleteObject(backgroundBrush);
  backgroundBrush=CreateSolidBrush(colors.background);
  if(surfaceBrush)DeleteObject(surfaceBrush);
  surfaceBrush=CreateSolidBrush(colors.surface);
  formCardBrush=surfaceBrush;
  fluent::windowFrame(main,colors.dark,colors.systemContrast);
  fluent::windowFrame(breakWindow,colors.dark,colors.systemContrast);
  for(auto&c:controls){themeControl(c.handle);if(c.buddySpin)themeControl(c.buddySpin);InvalidateRect(c.handle,nullptr,TRUE);}
  {bool darkUi=colors.dark&&!colors.systemContrast;if(settingsPane)SetWindowTheme(settingsPane,darkUi?L"DarkMode_Explorer":nullptr,nullptr);if(overviewBar)SetWindowTheme(overviewBar,darkUi?L"DarkMode_Explorer":nullptr,nullptr);}
  for(auto h:nav)if(h)InvalidateRect(h,nullptr,TRUE);
#ifdef EYEBREAK_WEBVIEW2
  queueSidebarPaint();
#endif
  for(auto h:sectionNav)if(h)InvalidateRect(h,nullptr,TRUE);
  if(sectionPicker){themeControl(sectionPicker);InvalidateRect(sectionPicker,nullptr,FALSE);}
  dashboardTheme();
  themeStatisticsCalendar();
  updateAccentSwatches();
  InvalidateRect(main,nullptr,TRUE);if(settingsPane)InvalidateRect(settingsPane,nullptr,TRUE);if(breakWindow)InvalidateRect(breakWindow,nullptr,TRUE);
 }
// ---- measuring and metrics ------------------------------------------------------------------------------------
 static std::wstring windowText(HWND h){wchar_t text[1024]{};GetWindowTextW(h,text,1024);return text;}
 int measureWidth(HWND h,const std::wstring&text,HFONT font=nullptr){HDC dc=GetDC(h);HFONT selected=font?font:reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));auto previous=SelectObject(dc,selected);RECT r{0,0,0,0};DrawTextW(dc,text.c_str(),-1,&r,DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX);SelectObject(dc,previous);ReleaseDC(h,dc);return int(r.right-r.left);}
 int measureHeight(HWND h,const std::wstring&text,int width){HDC dc=GetDC(h);auto previous=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0)));RECT r{0,0,std::max(1,width),0};DrawTextW(dc,text.c_str(),-1,&r,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);SelectObject(dc,previous);ReleaseDC(h,dc);return int(r.bottom-r.top);}
 int tabHeight()const{return px(std::max(40.0,31.0*textScale));}
 int pillHeight()const{return px(std::max(28.0,21.0*textScale));}
 int fieldHeight()const{return px(std::max(32.0,25.0*textScale));}
 int timerLabelWidth(const TimerGeometry&ring,int top,int height)const{
  const double stroke=(geometry::timerRingStrokeDip+geometry::timerRingOutlineDip)*dpi/96.0;
  return geometry::circleLabelWidth(ring.ringDiameter,stroke,top-ring.ringY,height);
 }
 void drawTimerRing(Gdiplus::Graphics&graphics,const TimerGeometry&ring,double progress)const{
  auto rgba=[](COLORREF color){return Gdiplus::Color(255,GetRValue(color),GetGValue(color),GetBValue(color));};
  const auto trackColor=colors.contrast?colors.line:mix(colors.surface,colors.line,27);
  const float scale=float(dpi)/96.0f;
  const float weight=float(geometry::timerRingStrokeDip)*scale;
  Gdiplus::Pen track(rgba(trackColor),weight),accent(rgba(activeAccent()),weight);
  accent.SetStartCap(Gdiplus::LineCapRound);accent.SetEndCap(Gdiplus::LineCapRound);
  const float x=float(ring.ringX),y=float(ring.ringY),diameter=float(ring.ringDiameter);
  graphics.DrawEllipse(&track,x,y,diameter,diameter);
  progress=std::clamp(progress,0.0,1.0);
  const bool needsOutline=theme::contrastRatio(themeColor(activeAccent()),themeColor(colors.surface))<3.0;
  Gdiplus::Pen outline(rgba(colors.foreground),weight+float(geometry::timerRingOutlineDip)*scale);
  outline.SetStartCap(Gdiplus::LineCapRound);outline.SetEndCap(Gdiplus::LineCapRound);
  auto stroke=[&](Gdiplus::Pen&pen){
   if(progress>=1.0)graphics.DrawEllipse(&pen,x,y,diameter,diameter);
   else if(progress>0.0)graphics.DrawArc(&pen,x,y,diameter,diameter,float(geometry::timerProgressStartDegrees),float(geometry::timerProgressSweep(progress)));
  };
  if(needsOutline)stroke(outline);
  stroke(accent);
  if(progress==0&&!colors.contrast){
   Gdiplus::SolidBrush start(rgba(activeAccent()));
   graphics.FillEllipse(&start,float(ring.ringX)+float(ring.ringDiameter)/2.f-weight/2.f,
    float(ring.ringY)-weight/2.f,weight,weight);
  }
 }
 // One content column (the Settings shell) shared by the tab bar, the section row, the page heading, the scroll viewport and the
 // History list. The settings scroll bar lives inside this column, at its right edge.
 using Column=geometry::Column;
 Column column(int clientWidth)const{return geometry::contentColumn(clientWidth,int(dpi));}
 static COLORREF mix(COLORREF base,COLORREF tint,int tintPercent){auto channel=[&](int b,int t){return (b*(100-tintPercent)+t*tintPercent)/100;};return RGB(channel(GetRValue(base),GetRValue(tint)),channel(GetGValue(base),GetGValue(tint)),channel(GetBValue(base),GetBValue(tint)));}
 static void roundedRect(Gdiplus::GraphicsPath&path,float x,float y,float w,float h,float d){fluent::roundedPath(path,x,y,w,h,d);}
 LRESULT drawTab(NMCUSTOMDRAW* draw,HWND button,int id,bool selected,bool hot,bool pressed){
  const int scale=int(GetDpiForWindow(button));
  const auto dp=[&](int distance){return std::max(1,MulDiv(distance,scale,96));};
  const bool primary=id<=NAV_ABOUT;
  RECT bounds=draw->rc;
  HBRUSH backdrop=primary?CreateSolidBrush(sidebarColor()):backgroundBrush;
  FillRect(draw->hdc,&bounds,backdrop);
  if(primary)DeleteObject(backdrop);
  const auto ink=selected||hot?colors.foreground:colors.secondary;
  const bool compact=primary&&bounds.right-bounds.left<=dp(52);
  const bool focused=(draw->uItemState&CDIS_FOCUS)&&!(SendMessageW(button,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);
  {
   Gdiplus::Graphics graphics(draw->hdc);
   graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
   if(selected||hot||pressed||!primary){
    Gdiplus::GraphicsPath path;
    roundedRect(path,float(bounds.left+1),float(bounds.top+1),
     float(bounds.right-bounds.left-2),float(bounds.bottom-bounds.top-2),float(dp(12)));
    Gdiplus::SolidBrush fill(fluent::color(selected?mix(colors.surface,activeAccent(),10):
     pressed||hot?colors.hover:colors.surface));
    graphics.FillPath(&fill,&path);
    if(!primary||colors.contrast){
     Gdiplus::Pen border(fluent::color(selected?accentText():cardBorderColor()));
     graphics.DrawPath(&border,&path);
    }
   }
   if(primary){
    if(selected){
     Gdiplus::SolidBrush rail(fluent::color(accentText()));
     graphics.FillRectangle(&rail,dp(3),(bounds.bottom-dp(18))/2,dp(3),dp(18));
    }
    fluent::icon(graphics,static_cast<fluent::Icon>(id-NAV_TIMER),
     float(compact?(bounds.right-dp(20))/2:dp(13)),float((bounds.bottom-dp(20))/2),float(dp(20)),ink);
   }
  }
  if(!compact){
   auto area=bounds;
   area.left+=dp(primary?42:8);
   area.right-=dp(6);
   UINT flags=DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|(primary?DT_LEFT:DT_CENTER);
   if(SendMessageW(button,WM_QUERYUISTATE,0,0)&UISF_HIDEACCEL)flags|=DT_HIDEPREFIX;
   const int saved=SaveDC(draw->hdc);
   text(draw->hdc,windowText(button),area,reinterpret_cast<HFONT>(SendMessageW(button,WM_GETFONT,0,0)),ink,flags);
   RestoreDC(draw->hdc,saved);
  }
  if(focused)fluent::focusOutline(draw->hdc,bounds,scale,colors.focus,colors.contrast);
  return CDRF_SKIPDEFAULT;
 }
 // The volume slider is custom drawn so it matches the rest of the page: a thin track with an accent fill and a round thumb.
 LRESULT drawTrackbar(NMCUSTOMDRAW*draw){
  if(draw->dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
  if(draw->dwDrawStage!=CDDS_ITEMPREPAINT)return CDRF_DODEFAULT;
  HWND bar=draw->hdr.hwndFrom;int scale=int(GetDpiForWindow(bar));auto bpx=[&](int n){return std::max(1,n*scale/96);};
  RECT thumb{};SendMessageW(bar,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));int thumbX=(thumb.left+thumb.right)/2;
  const COLORREF accent=colors.contrast?activeAccent():nativeColor(theme::readableAccentText(themeColor(activeAccent()),themeColor(formCardColor()),3.0));
  Gdiplus::Graphics g(draw->hdc);g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  if(draw->dwItemSpec==TBCD_CHANNEL){
   RECT channel=draw->rc;
   const float thickness=float(bpx(4)),y=float((channel.top+channel.bottom)/2)-thickness/2;
   const float start=float(channel.left),end=float(channel.right);
   if(end>start){
    const float filledWidth=std::clamp(float(thumbX),start,end)-start;
    Gdiplus::GraphicsPath track;
    roundedRect(track,start,y,end-start,thickness,thickness);
    Gdiplus::SolidBrush line(fluent::color(cardBorderColor()));
    g.FillPath(&line,&track);
    if(filledWidth>0){
     Gdiplus::GraphicsPath filled;
     roundedRect(filled,start,y,filledWidth,thickness,thickness);
     Gdiplus::SolidBrush selected(fluent::color(accent));
     g.FillPath(&selected,&filled);
    }
   }
  }
  if(draw->dwItemSpec==TBCD_THUMB){
   const float diameter=float(bpx(18)),x=float(thumbX)-diameter/2,y=float((thumb.top+thumb.bottom)/2)-diameter/2;
   const bool focused=GetFocus()==bar;
   const float inset=float(bpx((draw->uItemState&(CDIS_HOT|CDIS_SELECTED))?3:5));
   Gdiplus::SolidBrush outer(fluent::color(colors.background)),inner(fluent::color(accent));
   Gdiplus::Pen outline(fluent::color(focused?colors.focus:cardBorderColor()),float(bpx(focused?2:1)));
   g.FillEllipse(&outer,x,y,diameter,diameter);
   g.DrawEllipse(&outline,x,y,diameter,diameter);
   g.FillEllipse(&inner,x+inset,y+inset,diameter-2*inset,diameter-2*inset);
  }
  return CDRF_SKIPDEFAULT;
 }
 void themeControl(HWND h){
  wchar_t name[32]{};GetClassNameW(h,name,32);bool dark=colors.dark&&!colors.systemContrast;
  if(wcscmp(name,L"Button")==0)SetWindowTheme(h,nullptr,nullptr);
  else if(wcscmp(name,L"ComboBox")==0)SetWindowTheme(h,dark?L"DarkMode_CFD":nullptr,nullptr);
  else if(wcscmp(name,UPDOWN_CLASSW)==0)SetWindowTheme(h,dark?L"DarkMode_Explorer":nullptr,nullptr);
 }
 // Number fields draw their own 1 px frame and centre the text vertically; the native client edge is light and top-aligned.
 // Disabled native Edit controls fall back to COLOR_GRAYTEXT on Windows, so their saved values need a themed client paint.
 static bool disabledScheduleTimeField(HWND h){const int id=GetDlgCtrlID(h);return !IsWindowEnabled(h)&&id>=PERIOD_BASE&&id<PERIOD_END;}
 static void paintDisabledScheduleTime(HWND h,HDC dc){
  auto&a=*app;RECT client{};GetClientRect(h,&client);FillRect(dc,&client,a.surfaceBrush);int saved=SaveDC(dc);
  SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0)));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,a.colors.secondary);
  wchar_t value[32]{};GetWindowTextW(h,value,int(std::size(value)));DrawTextW(dc,value,-1,&client,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);RestoreDC(dc,saved);
 }
 static LRESULT CALLBACK editProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR spinRef){
  auto&a=*app;
  const auto spin=reinterpret_cast<HWND>(spinRef);
  switch(msg){
   case WM_PAINT:if(disabledScheduleTimeField(h)){PAINTSTRUCT paint{};HDC dc=BeginPaint(h,&paint);paintDisabledScheduleTime(h,dc);EndPaint(h,&paint);return 0;}break;
   case WM_PRINTCLIENT:if(disabledScheduleTimeField(h)){paintDisabledScheduleTime(h,reinterpret_cast<HDC>(w));return 0;}break;
   case WM_NCCALCSIZE:if(w){auto*params=reinterpret_cast<NCCALCSIZE_PARAMS*>(l);RECT&r=params->rgrc[0];int border=std::max(1,a.px(1));
     HDC dc=GetDC(h);auto previous=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0)));TEXTMETRICW tm{};GetTextMetricsW(dc,&tm);SelectObject(dc,previous);ReleaseDC(h,dc);
     int vertical=std::max(border,int((r.bottom-r.top-tm.tmHeight)/2));r.left+=border;r.right-=border;r.top+=vertical;r.bottom-=vertical;return 0;}break;
   case WM_NCPAINT:{HDC dc=GetWindowDC(h);RECT window{};GetWindowRect(h,&window);int border=std::max(1,a.px(1));bool focused=GetFocus()==h;
     // A window DC also covers the client area. Scrolling moves fields with copied bits and repaints only their frame, so
     // painting over the client here erased the text with nothing to redraw it; the frame is painted around the client.
     RECT client{};GetClientRect(h,&client);MapWindowPoints(h,nullptr,reinterpret_cast<POINT*>(&client),2);OffsetRect(&client,-window.left,-window.top);
     OffsetRect(&window,-window.left,-window.top);ExcludeClipRect(dc,client.left,client.top,client.right,client.bottom);
     FillRect(dc,&window,a.surfaceBrush);HPEN pen=CreatePen(PS_SOLID,focused?a.px(2):border,focused?a.colors.focus:a.colors.line);auto oldPen=SelectObject(dc,pen);auto oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));
     if(a.colors.contrast)Rectangle(dc,window.left,window.top,window.right,window.bottom);
     else {
      const int radius=a.px(8);
      // The adjacent stepper supplies the numeric field's right edge.
      RoundRect(dc,window.left,window.top,window.right+(spin?radius:0),window.bottom,radius,radius);
     }
     SelectObject(dc,oldBrush);SelectObject(dc,oldPen);DeleteObject(pen);ReleaseDC(h,dc);return 0;}
   case WM_SETFOCUS:case WM_KILLFOCUS:{
    LRESULT result=DefSubclassProc(h,msg,w,l);
    RedrawWindow(h,nullptr,nullptr,RDW_FRAME|RDW_INVALIDATE);
    if(spin)InvalidateRect(spin,nullptr,FALSE);
    return result;
   }
   case WM_DPICHANGED_AFTERPARENT:{
    const auto result=DefSubclassProc(h,msg,w,l);
    const int id=GetDlgCtrlID(h);
    const int margin=spin?a.px(10):id>=PERIOD_BASE&&id<PERIOD_END?a.px(6):0;
    if(margin)SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(margin,margin));
    SetWindowPos(h,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    return result;
   }
   case WM_NCDESTROY:RemoveWindowSubclass(h,editProc,1);break;
  }
  return DefSubclassProc(h,msg,w,l);
 }
 // Keep the native up-down control and draw the right half of the compound field.
 static void paintSpin(HWND h,HDC dc,HWND buddy){
  auto& a=*app;
  RECT bounds{};GetClientRect(h,&bounds);
  const int saved=SaveDC(dc);
  if(!saved)return;
  FillRect(dc,&bounds,a.surfaceBrush);
  const int border=std::max(1,a.px(1)),radius=a.px(8);
  const bool focused=GetFocus()==buddy;
  const int middle=(bounds.top+bounds.bottom)/2;
  HPEN frame=CreatePen(PS_SOLID,focused?a.px(2):border,focused?a.colors.focus:a.colors.line);
  HPEN divider=CreatePen(PS_SOLID,border,a.cardBorderColor());
  HPEN arrow=CreatePen(PS_SOLID,a.px(2),IsWindowEnabled(h)?a.colors.foreground:a.colors.secondary);
  SelectObject(dc,GetStockObject(NULL_BRUSH));
  SelectObject(dc,frame);
  RoundRect(dc,bounds.left-radius,bounds.top,bounds.right,bounds.bottom,radius,radius);
  SelectObject(dc,divider);
  MoveToEx(dc,bounds.left,bounds.top+border,nullptr);LineTo(dc,bounds.left,bounds.bottom-border);
  MoveToEx(dc,bounds.left,middle,nullptr);LineTo(dc,bounds.right-border,middle);
  SelectObject(dc,arrow);
  const int x=(bounds.left+bounds.right)/2;
  const int top=(bounds.top+middle)/2,bottom=(middle+bounds.bottom)/2;
  const int halfArrow=a.px(4);
  MoveToEx(dc,x-halfArrow,top+border,nullptr);LineTo(dc,x,top-a.px(2));LineTo(dc,x+halfArrow,top+border);
  MoveToEx(dc,x-halfArrow,bottom-border,nullptr);LineTo(dc,x,bottom+a.px(2));LineTo(dc,x+halfArrow,bottom-border);
  RestoreDC(dc,saved);DeleteObject(frame);DeleteObject(divider);DeleteObject(arrow);
 }
 static LRESULT CALLBACK spinProc(HWND h,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR buddyRef){
  if((message==WM_PAINT||message==WM_PRINTCLIENT)&&!app->colors.contrast){
   PAINTSTRUCT paint{};
   HDC dc=message==WM_PAINT?BeginPaint(h,&paint):reinterpret_cast<HDC>(w);
   paintSpin(h,dc,reinterpret_cast<HWND>(buddyRef));
   if(message==WM_PAINT)EndPaint(h,&paint);
   return 0;
  }
  if(message==WM_ERASEBKGND&&!app->colors.contrast)return 1;
  if(message==WM_NCDESTROY)RemoveWindowSubclass(h,spinProc,id);
  return DefSubclassProc(h,message,w,l);
 }
 // Draw the closed face while retaining the standard native drop-down list.
 static LRESULT CALLBACK comboFaceProc(HWND h,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
  auto& a=*app;
  if(message==WM_PAINT&&!a.colors.contrast){
   PAINTSTRUCT paint{};HDC dc=BeginPaint(h,&paint);
   RECT bounds{};GetClientRect(h,&bounds);
   const int scale=int(GetDpiForWindow(h));
   const auto dp=[&](int value){return std::max(1,MulDiv(value,scale,96));};
   FillRect(dc,&bounds,a.surfaceBrush);
   const bool enabled=IsWindowEnabled(h)!=FALSE,focused=GetFocus()==h;
   {
    Gdiplus::Graphics graphics(dc);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath shape;
    roundedRect(shape,0.5f,0.5f,float(bounds.right-1),float(bounds.bottom-1),float(dp(10)));
    Gdiplus::SolidBrush fill(fluent::color(enabled?a.colors.surface:a.colors.hover));
    Gdiplus::Pen border(fluent::color(focused?a.colors.focus:a.cardBorderColor()),float(dp(1)));
    graphics.FillPath(&fill,&shape);graphics.DrawPath(&border,&shape);
    Gdiplus::Pen arrow(fluent::color(enabled?a.colors.foreground:a.colors.secondary),float(dp(1)));
    const float x=float(bounds.right-dp(16)),y=float(bounds.bottom)/2.f;
    graphics.DrawLine(&arrow,x-float(dp(4)),y-float(dp(2)),x,y+float(dp(2)));
    graphics.DrawLine(&arrow,x,y+float(dp(2)),x+float(dp(4)),y-float(dp(2)));
   }
   const int index=int(SendMessageW(h,CB_GETCURSEL,0,0));
   const int length=index>=0?int(SendMessageW(h,CB_GETLBTEXTLEN,index,0)):0;
   if(length>0){
    std::wstring value(std::size_t(length)+1,L'\0');
    SendMessageW(h,CB_GETLBTEXT,index,reinterpret_cast<LPARAM>(value.data()));
    value.resize(std::size_t(length));
    RECT label{dp(10),0,bounds.right-dp(30),bounds.bottom};
    const int saved=SaveDC(dc);
    a.text(dc,value,label,reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0)),
     enabled?a.colors.foreground:a.colors.secondary,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    RestoreDC(dc,saved);
   }
   EndPaint(h,&paint);return 0;
  }
  if(message==WM_SETFOCUS||message==WM_KILLFOCUS||message==CB_SETCURSEL||message==WM_ENABLE){
   const LRESULT result=DefSubclassProc(h,message,w,l);InvalidateRect(h,nullptr,FALSE);return result;
  }
  if(message==WM_DPICHANGED_AFTERPARENT){
   const auto result=DefSubclassProc(h,message,w,l);
   if(IsWindowVisible(h))a.sizeSettingsCombo(h);
   return result;
  }
  if(message==WM_NCDESTROY)RemoveWindowSubclass(h,comboFaceProc,id);
  return DefSubclassProc(h,message,w,l);
 }
 static LRESULT CALLBACK headingTextProc(HWND h,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
  auto& a=*app;
  if((message==WM_PAINT||message==WM_PRINTCLIENT)&&!a.colors.systemContrast){
   PAINTSTRUCT paint{};
   HDC dc=message==WM_PAINT?BeginPaint(h,&paint):reinterpret_cast<HDC>(w);
   if(dc){
    RECT bounds{};GetClientRect(h,&bounds);
    const auto label=windowText(h);
    const auto font=reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));
    if(!a.directText.heading(dc,bounds,label,font,a.colors.foreground,a.colors.background)){
     FillRect(dc,&bounds,a.backgroundBrush);
     const int saved=SaveDC(dc);
     a.text(dc,label,bounds,font,a.colors.foreground,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
     RestoreDC(dc,saved);
    }
   }
   if(message==WM_PAINT)EndPaint(h,&paint);
   return 0;
  }
  if(message==WM_SETTEXT&&!a.colors.systemContrast){
   // Native STATIC paints the new text synchronously. Repaint this child
   // through DirectWrite even when the shared heading has not moved.
   const auto result=DefSubclassProc(h,message,w,l);
   if(result&&IsWindow(h))InvalidateRect(h,nullptr,FALSE);
   return result;
  }
  if(message==WM_ERASEBKGND&&!a.colors.systemContrast)return 1;
  if(message==WM_NCDESTROY)RemoveWindowSubclass(h,headingTextProc,id);
  return DefSubclassProc(h,message,w,l);
 }
 // ---- settings content ----------------------------------------------------------------------------------------------
 HWND control(const wchar_t*cls,const wchar_t*text,DWORD style,int id,int onPage,Kind kind=Kind::Plain,HWND parent=nullptr,const wchar_t*accessibleLabel=nullptr){
  // The settings pane controls inherit page visibility from their parent.
  HWND h=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|(wcscmp(cls,L"STATIC")==0?0:WS_TABSTOP)|style,0,0,1,1,parent?parent:main,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
  if(!h)throw std::runtime_error("Could not create native control");
  if(wcscmp(cls,L"EDIT")==0)SetWindowSubclass(h,editProc,1,0);else if(wcscmp(cls,L"BUTTON")==0)update_accessibility::attachButton(h,accessibleLabel);else if(wcscmp(cls,WC_COMBOBOXW)==0)SetWindowSubclass(h,comboFaceProc,1,0);
  SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(normalFont),TRUE);Control c;c.handle=h;c.id=id;c.page=onPage;c.kind=kind;c.section=buildSection;controls.push_back(c);themeControl(h);return h;
 }
 HWND label(const wchar_t*text,Kind kind=Kind::Plain,bool indent=false,int id=-1){
  DWORD style=(kind==Kind::Value?SS_RIGHT:SS_LEFT)|SS_NOPREFIX|(kind==Kind::Caption||kind==Kind::Value||kind==Kind::Inline?SS_CENTERIMAGE:0); // the value readout is right-aligned so it ends on the column edge
  HWND h=control(L"STATIC",text,style,id,2,kind,settingsPane);controls.back().indent=indent;if(kind==Kind::Hint)SetWindowLongPtrW(h,GWLP_USERDATA,1);
  SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(kind==Kind::Heading?headingFont:normalFont),TRUE);return h;
 }
 void hint(const wchar_t*text,bool indent=false){label(text,Kind::Hint,indent);}
 void checkbox(const wchar_t*text,int id,int onPage,bool checked,HWND parent){HWND h=control(L"BUTTON",text,BS_AUTOCHECKBOX|BS_MULTILINE,id,onPage,Kind::Check,parent);SendMessageW(h,BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);}
 void combo(const wchar_t*labelText,int id,const std::vector<std::wstring>&items,int selected){
  label(labelText,Kind::Caption);HWND h=control(WC_COMBOBOXW,L"",CBS_DROPDOWNLIST|WS_VSCROLL,id,2,Kind::Field,settingsPane);for(auto&s:items)SendMessageW(h,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s.c_str()));
  SendMessageW(h,CB_SETMINVISIBLE,8,0);SendMessageW(h,CB_SETCURSEL,selected,0);
  accessibleName(h,labelText);
 }
 void sizeSettingsCombo(HWND combo){
  const int height=fieldHeight()-px(6);
  if(SendMessageW(combo,CB_GETITEMHEIGHT,WPARAM(-1),0)!=height)SendMessageW(combo,CB_SETITEMHEIGHT,WPARAM(-1),height);
  int widest=0;
  const int count=int(SendMessageW(combo,CB_GETCOUNT,0,0));
  for(int index=0;index<count;++index){
   const int length=int(SendMessageW(combo,CB_GETLBTEXTLEN,index,0));
   if(length<=0)continue;
   std::wstring text(std::size_t(length)+1,L'\0');
   SendMessageW(combo,CB_GETLBTEXT,index,reinterpret_cast<LPARAM>(text.data()));
   text.resize(std::size_t(length));
   widest=std::max(widest,measureWidth(combo,text));
  }
  SendMessageW(combo,CB_SETDROPPEDWIDTH,widest+px(36),0);
 }
 void number(const wchar_t*labelText,int id,int value,int low,int high){label(labelText,Kind::Caption);HWND h=control(L"EDIT",std::to_wstring(value).c_str(),ES_NUMBER|ES_AUTOHSCROLL,id,2,Kind::Field,settingsPane);SendMessageW(h,EM_SETLIMITTEXT,3,0);SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(10),px(10)));
  accessibleName(h,labelText);
  HWND spin=CreateWindowExW(0,UPDOWN_CLASSW,L"",WS_CHILD|WS_VISIBLE|UDS_ALIGNRIGHT|UDS_SETBUDDYINT|UDS_ARROWKEYS,0,0,0,0,settingsPane,nullptr,instance,nullptr);if(!spin)throw std::runtime_error("Could not create number control");controls.back().buddySpin=spin;themeControl(spin);
  SetWindowSubclass(h,editProc,1,reinterpret_cast<DWORD_PTR>(spin));
  SetWindowSubclass(spin,spinProc,1,reinterpret_cast<DWORD_PTR>(h));
  SendMessageW(spin,UDM_SETBUDDY,reinterpret_cast<WPARAM>(h),0);SendMessageW(spin,UDM_SETRANGE32,low,high);SendMessageW(spin,UDM_SETPOS32,0,value);}
 void accessibleName(HWND h,const std::wstring&name){
  if(!accessibility&&FAILED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_IAccPropServices,reinterpret_cast<void**>(&accessibility))))accessibility=nullptr;
  if(accessibility&&SUCCEEDED(accessibility->SetHwndPropStr(h,DWORD(OBJID_CLIENT),DWORD(CHILDID_SELF),PROPID_ACC_NAME,name.c_str())))annotated.push_back(h);
 }
  void clearAccessibleNames(){if(accessibility){for(HWND h:annotated){MSAAPROPID name=PROPID_ACC_NAME;accessibility->ClearHwndProps(h,DWORD(OBJID_CLIENT),DWORD(CHILDID_SELF),&name,1);}}annotated.clear();}
 // Inline row parts for the weekly hours. A row starts with an indented label; the label is kept on the same line as its field.
 void rowLabel(const wchar_t*text,int day,bool first){label(text,Kind::Inline);auto&c=controls.back();c.sameRow=!first;c.indent=first;c.keep=true;c.group=day;}
 void timeField(int id,int minutes,int day,const std::wstring&name){
  HWND h=control(L"EDIT",wide(formatClock(minutes)).c_str(),ES_CENTER|ES_AUTOHSCROLL,id,2,Kind::Inline,settingsPane);auto&c=controls.back();c.sameRow=true;c.group=day;
  SendMessageW(h,EM_SETLIMITTEXT,5,0);SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(6),px(6)));accessibleName(h,name+L", 24-hour");
 }
 void rowButton(const wchar_t*text,int id,int day,const std::wstring&name){HWND h=control(L"BUTTON",text,BS_PUSHBUTTON,id,2,Kind::Inline,settingsPane,name.c_str());auto&c=controls.back();c.sameRow=true;c.group=day;accessibleName(h,name);}
 void accentRow(const wchar_t*caption,int swatchId,int buttonId,const wchar_t*accessible){
  label(caption,Kind::Inline);controls.back().keep=true;
  control(L"STATIC",L"#000000",SS_OWNERDRAW|SS_NOPREFIX|SS_CENTERIMAGE,swatchId,2,Kind::Inline,settingsPane);controls.back().sameRow=true;
  HWND choose=control(L"BUTTON",L"Choose Colour...",BS_PUSHBUTTON,buttonId,2,Kind::Inline,settingsPane,accessible);controls.back().sameRow=true;accessibleName(choose,accessible);
 }
 // One day of the weekly hours: its check box, then one row per period ("From [start] to [end] [Remove]") with Add on the last row.
 void scheduleDay(int d){
  const auto&s=settings.schedule;checkbox(DAY_NAMES[d],DAY_BASE+d,2,s.days[d],settingsPane);
  for(int i=0;i<s.counts[d];++i){
   const Period&p=s.periods[d][i];int base=PERIOD_BASE+d*10+i*3;std::wstring which=std::wstring(DAY_NAMES[d])+L", period "+std::to_wstring(i+1);
   rowLabel(L"From",d,true);timeField(base,p.start,d,which+L", start time");rowLabel(L"to",d,false);timeField(base+1,p.end,d,which+L", end time");
   if(s.counts[d]>1)rowButton(L"Remove",base+2,d,L"Remove "+which);
   if(i==s.counts[d]-1&&s.counts[d]<Schedule::maxPeriods)rowButton(L"Add period",PERIOD_BASE+d*10+9,d,std::wstring(L"Add a period to ")+DAY_NAMES[d]);
  }
  enableDay(d);
 }
 // An unselected day keeps its hours but greys them out; its labels use the secondary text colour.
 void enableDay(int d){bool on=settings.schedule.days[d];for(auto&c:controls)if(c.group==d){if(c.kind==Kind::Inline&&c.id<0)SetWindowLongPtrW(c.handle,GWLP_USERDATA,on?0:1);else EnableWindow(c.handle,on?TRUE:FALSE);InvalidateRect(c.handle,nullptr,TRUE);}}
 HWND find(int id){for(auto&c:controls)if(c.id==id)return c.handle;return nullptr;}
 void updateVolumeLabel(){HWND v=find(VOLUME_VALUE);if(v)SetWindowTextW(v,(std::to_wstring(settings.volume)+L"%").c_str());}
 std::wstring installedVersion()const{
  const auto path=executable();DWORD ignored=0,size=GetFileVersionInfoSizeW(path.c_str(),&ignored);if(!size)return{};
  std::vector<unsigned char> data(size);if(!GetFileVersionInfoW(path.c_str(),0,size,data.data()))return{};
  VS_FIXEDFILEINFO* info=nullptr;UINT length=0;if(!VerQueryValueW(data.data(),L"\\",reinterpret_cast<void**>(&info),&length)||!info||length<sizeof(*info))return{};
  return std::to_wstring(HIWORD(info->dwProductVersionMS))+L"."+std::to_wstring(LOWORD(info->dwProductVersionMS))+L"."+std::to_wstring(HIWORD(info->dwProductVersionLS));
 }
#ifdef EYEBREAK_TEST_BUILD
 static bool waitForUpdateTestBarrier(){
  wchar_t startedName[256]{},releaseName[256]{};
  const DWORD startedLength=GetEnvironmentVariableW(L"EBR_GUI_TEST_UPDATE_STARTED",startedName,DWORD(std::size(startedName)));
  const DWORD releaseLength=GetEnvironmentVariableW(L"EBR_GUI_TEST_UPDATE_RELEASE",releaseName,DWORD(std::size(releaseName)));
  if(!startedLength||startedLength>=std::size(startedName)||!releaseLength||releaseLength>=std::size(releaseName))return false;
  HANDLE started=OpenEventW(EVENT_MODIFY_STATE,FALSE,startedName);
  HANDLE release=OpenEventW(SYNCHRONIZE,FALSE,releaseName);
  if(!started||!release){if(started)CloseHandle(started);if(release)CloseHandle(release);return false;}
  const bool signalled=SetEvent(started)!=FALSE;
  const DWORD result=signalled?WaitForSingleObject(release,30000):WAIT_FAILED;
  CloseHandle(started);CloseHandle(release);
  return result==WAIT_OBJECT_0;
 }
#endif
 static updates::HttpResponse latestReleaseResponse(){
#ifdef EYEBREAK_TEST_BUILD
  std::wstring fixturePath=executable();const auto slash=fixturePath.find_last_of(L"\\/");if(slash!=std::wstring::npos)fixturePath.resize(slash+1);fixturePath+=L"test-update-response.txt";
  std::string fixture;
   if(read(fixturePath,fixture,1100000)){
   updates::HttpResponse response;response.status=200;auto separator=fixture.find("\r\n\r\n");std::size_t bodyStart=separator==std::string::npos?std::string::npos:separator+4;
   if(separator==std::string::npos){separator=fixture.find("\n\n");if(separator!=std::string::npos)bodyStart=separator+2;}
   if(separator==std::string::npos){response.body=std::move(fixture);return response;}
   std::istringstream headers(fixture.substr(0,separator));std::string line;bool dnsFailure=false;
   while(std::getline(headers,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();const auto equals=line.find('=');if(equals==std::string::npos)continue;const auto key=line.substr(0,equals),value=line.substr(equals+1);
    if(key=="status")response.status=std::clamp(std::atoi(value.c_str()),0,999);
    else if(key=="failure"){if(value=="offline")response.failure=updates::Failure::Offline;else if(value=="timeout")response.failure=updates::Failure::Timeout;else if(value=="tls")response.failure=updates::Failure::SecureConnection;else if(value=="other")response.failure=updates::Failure::Other;else if(value=="dns")dnsFailure=true;}
    else if(key=="error")response.errorCode=std::strtoul(value.c_str(),nullptr,10);
    else if(key=="barrier"&&value=="1"){if(!waitForUpdateTestBarrier()){response.failure=updates::Failure::Timeout;response.errorCode=WAIT_TIMEOUT;return response;}}
    else if(key=="delay_ms")Sleep(std::min<DWORD>(30000,DWORD(std::strtoul(value.c_str(),nullptr,10))));
   }
   if(dnsFailure){
    wchar_t previous[16]{};const DWORD previousLength=GetEnvironmentVariableW(L"EBR_GUI_TEST_DNS_FAILURE",previous,DWORD(std::size(previous)));
    if(previousLength>=std::size(previous)||!SetEnvironmentVariableW(L"EBR_GUI_TEST_DNS_FAILURE",L"1")){response.failure=updates::Failure::Other;response.errorCode=GetLastError();return response;}
    response=updates::latestStableReleaseResponse();const BOOL restored=previousLength?SetEnvironmentVariableW(L"EBR_GUI_TEST_DNS_FAILURE",std::wstring(previous,previousLength).c_str()):SetEnvironmentVariableW(L"EBR_GUI_TEST_DNS_FAILURE",nullptr);
    if(!restored){response.failure=updates::Failure::Other;response.errorCode=GetLastError();response.body.clear();}
    return response;
   }
   response.body=fixture.substr(bodyStart);return response;
  }
#endif
  return updates::latestStableReleaseResponse();
 }
 void setUpdateLabel(int id,const std::wstring&value){if(HWND h=find(id))SetWindowTextW(h,value.c_str());if(page==2&&settingsSection==5)layoutSettings();}
 const wchar_t* updateButtonText()const{
  switch(updatePhase){
   case UpdatePhase::Checking:return L"Checking…";
   case UpdatePhase::Offering:return L"Update options open";
   case UpdatePhase::Downloading:return L"Update in progress";
   case UpdatePhase::Installing:return L"Installing update…";
   default:return L"Check for Updates";
  }
 }
 void setUpdatePhase(UpdatePhase phase){
  const bool checkingChanged=(updatePhase==UpdatePhase::Checking)!=(phase==UpdatePhase::Checking);
  updatePhase=phase;
  if(checkingChanged){
   updateResultPoll=phase==UpdatePhase::Checking?monotonic()+2*schedulerClockScale():0;
   schedule(false);
  }
  if(HWND button=find(UPDATE_CHECK)){
   SetWindowTextW(button,updateButtonText());
   EnableWindow(button,phase==UpdatePhase::Idle);
   InvalidateRect(button,nullptr,TRUE);
  }
  if(page==2&&settingsSection==5)layoutSettings();
 }
  static constexpr int UPDATE_INSTALL_BUTTON=12001,UPDATE_LATER_BUTTON=12002,UPDATE_NOTES_BUTTON=12003,UPDATE_PRESERVE_RADIO=12101,UPDATE_CLEAN_RADIO=12102;
  static constexpr int DOWNLOAD_INSTALL_BUTTON=12201,DOWNLOAD_CANCEL_BUTTON=12202;
  static int modalDpiPx(const UpdateModalState&state,int value){return std::max(1,MulDiv(value,int(state.dpi),96));}
  static int modalMeasureText(const UpdateModalState&state,HFONT font,const std::wstring&value,int width){if(value.empty())return 0;HDC dc=GetDC(state.owner->main);if(!dc)return modalDpiPx(state,24);HGDIOBJ previous=SelectObject(dc,font);RECT bounds{0,0,width,0};DrawTextW(dc,value.c_str(),-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL);SelectObject(dc,previous);ReleaseDC(state.owner->main,dc);return std::max(modalDpiPx(state,20),int(bounds.bottom-bounds.top)+modalDpiPx(state,5));}
  static void modalCreateFonts(UpdateModalState&state){
   const double scale=systemTextScale();
   auto create=[&](double points,int weight){
    const int height=-std::max(1,int(std::lround(points*double(state.dpi)/72.0*scale)));
    return CreateFontW(height,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
     OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,L"Segoe UI Variable");
   };
   HFONT normal=create(11,FW_NORMAL),heading=create(18,FW_SEMIBOLD);
   if(!normal||!heading){if(normal)DeleteObject(normal);if(heading)DeleteObject(heading);return;}
   for(HWND child:{state.heading,state.body,state.options,state.preserve,state.clean,state.notesLabel,
       state.notesText,state.deleteHistory,state.primary,state.secondary,state.notesButton,state.progressBar})
    if(child)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(child==state.heading?heading:normal),FALSE);
   if(state.normalFont)DeleteObject(state.normalFont);
   if(state.headingFont)DeleteObject(state.headingFont);
   state.normalFont=normal;
   state.headingFont=heading;
   state.fontScale=scale;
  }
  static HWND modalControl(UpdateModalState&state,const wchar_t*cls,const wchar_t*text,DWORD style,int id,HFONT font){HWND h=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,state.window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),state.owner->instance,nullptr);if(!h)return nullptr;if(font)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);bool accessible=true;if(_wcsicmp(cls,L"BUTTON")==0){state.owner->themeControl(h);accessible=update_accessibility::attachButton(h);}else if(_wcsicmp(cls,L"STATIC")==0||_wcsicmp(cls,L"EDIT")==0)accessible=update_accessibility::attach(h,update_accessibility::Kind::Text);else if(_wcsicmp(cls,PROGRESS_CLASSW)==0)accessible=update_accessibility::attach(h,update_accessibility::Kind::Progress,false,text);if(!accessible){DestroyWindow(h);return nullptr;}return h;}
  struct ModalMetrics {int width=0,height=0,contentHeight=0,pad=0,gap=0,headingHeight=0,bodyHeight=0,sectionHeight=0,preserveHeight=0,cleanHeight=0,notesLabelHeight=0,notesHeight=0,progressHeight=0,buttonHeight=0;};
  static ModalMetrics modalMetrics(UpdateModalState&state,int width,int maxHeight){ModalMetrics m;m.width=width;m.pad=modalDpiPx(state,24);m.gap=modalDpiPx(state,9);const int inner=std::max(100,width-2*m.pad);m.headingHeight=std::max(modalDpiPx(state,30),modalMeasureText(state,state.headingFont,state.headingText,inner));m.bodyHeight=modalMeasureText(state,state.normalFont,state.bodyText,inner);m.buttonHeight=std::max(modalDpiPx(state,36),int(std::lround(modalDpiPx(state,30)*std::max(1.0,state.fontScale))));int fixed=m.pad+m.headingHeight+m.gap+m.bodyHeight+m.gap+m.buttonHeight+m.pad;
   if(state.kind==UpdateModalKind::Choice){m.sectionHeight=std::max(modalDpiPx(state,22),modalMeasureText(state,state.normalFont,L"Installation options",inner)+modalDpiPx(state,4));const int radioWidth=std::max(80,inner-modalDpiPx(state,34));m.preserveHeight=std::max(modalDpiPx(state,30),modalMeasureText(state,state.normalFont,L"Preserve my settings (Recommended)",radioWidth)+modalDpiPx(state,8));m.cleanHeight=std::max(modalDpiPx(state,30),modalMeasureText(state,state.normalFont,L"Clean install — reset previous settings",radioWidth)+modalDpiPx(state,8));fixed+=m.sectionHeight+m.preserveHeight+m.cleanHeight+m.gap;
    if(!state.releaseNotes.empty()){m.notesLabelHeight=std::max(modalDpiPx(state,22),modalMeasureText(state,state.normalFont,L"Release notes",inner)+modalDpiPx(state,4));fixed+=m.notesLabelHeight+m.gap;m.notesHeight=std::clamp(maxHeight-fixed,modalDpiPx(state,70),modalDpiPx(state,170));fixed+=m.notesHeight;}
    }else if(state.kind==UpdateModalKind::CleanInstall){const int checkboxWidth=std::max(80,inner-modalDpiPx(state,34));m.cleanHeight=std::max(modalDpiPx(state,36),modalMeasureText(state,state.normalFont,L"Also delete existing history and statistics",checkboxWidth)+modalDpiPx(state,10));fixed+=m.cleanHeight+m.gap;
    }else if(state.kind==UpdateModalKind::Download){const std::wstring readyLayoutSample=L"The package is verified. Its SHA-256 digest matches GitHub.\r\n\r\nDownloaded: 100.0 MB / 100.0 MB (100%)\r\n\r\nSelect Install Update to continue, or Cancel to leave the current version unchanged.";const int previousBodyHeight=m.bodyHeight;m.bodyHeight=std::max({m.bodyHeight,modalDpiPx(state,78),modalMeasureText(state,state.normalFont,readyLayoutSample,inner)});fixed+=m.bodyHeight-previousBodyHeight;m.progressHeight=modalDpiPx(state,14);fixed+=m.progressHeight+m.gap;}
   m.contentHeight=fixed;m.height=std::min(std::max(fixed,modalDpiPx(state,180)),std::max(1,maxHeight));return m;
  }
  static void positionModal(UpdateModalState&state,bool resize=false){
   const int offset=state.scroller.pixel();
   if(!resize&&offset==state.paintedOffset)return;
   state.paintedOffset=offset;
   moveAll(state.items,resize,offset,!resize);
   SetScrollPos(state.window,SB_VERT,offset,TRUE);
   if(resize)InvalidateRect(state.window,nullptr,TRUE);
  }
#ifdef EYEBREAK_WEBVIEW2
  #include "web_updater.inc"
#endif
  static void layoutModal(UpdateModalState&state){
#ifdef EYEBREAK_WEBVIEW2
   if(state.web.ready()){publishModalWeb(state);return;}
#endif
   if(!state.window||state.layingOut)return;
   state.layingOut=true;
   RECT client{};
   GetClientRect(state.window,&client);
   const bool hadBar=(GetWindowLongPtrW(state.window,GWL_STYLE)&WS_VSCROLL)!=0;
   const int barWidth=GetSystemMetricsForDpi(SM_CXVSCROLL,state.dpi);
   const int fullWidth=client.right+(hadBar?barWidth:0);
   const auto full=modalMetrics(state,fullWidth,client.bottom);
   const bool needsBar=full.contentHeight>client.bottom;
   if(needsBar!=hadBar){
    ShowScrollBar(state.window,SB_VERT,needsBar);
    GetClientRect(state.window,&client);
   }
   const int width=client.right,pad=modalDpiPx(state,24),gap=modalDpiPx(state,9),inner=std::max(100,width-2*pad);
   const ModalMetrics m=modalMetrics(state,width,client.bottom);
   state.scroller.setRange(std::max(0,m.contentHeight-int(client.bottom)));
   if(needsBar){
    SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,m.contentHeight-1,
     UINT(std::max(1L,client.bottom)),state.scroller.pixel(),0};
    SetScrollInfo(state.window,SB_VERT,&info,TRUE);
   }
   state.items.clear();
   const auto move=[&](HWND child,int x,int y,int w,int h){
    if(child)state.items.push_back({child,x,y,w,h});
   };
   int y=pad;move(state.heading,pad,y,inner,m.headingHeight);y+=m.headingHeight+gap;move(state.body,pad,y,inner,m.bodyHeight);y+=m.bodyHeight+gap;
   if(state.kind==UpdateModalKind::Choice){move(state.options,pad,y,inner,m.sectionHeight);y+=m.sectionHeight;move(state.preserve,pad,y,inner,m.preserveHeight);y+=m.preserveHeight;move(state.clean,pad,y,inner,m.cleanHeight);y+=m.cleanHeight+gap;if(state.notesLabel){move(state.notesLabel,pad,y,inner,m.notesLabelHeight);y+=m.notesLabelHeight;move(state.notesText,pad,y,inner,m.notesHeight);}}
    else if(state.kind==UpdateModalKind::CleanInstall){move(state.deleteHistory,pad,y,inner,m.cleanHeight);}
    else if(state.kind==UpdateModalKind::Download){move(state.progressBar,pad,y,inner,m.progressHeight);}
   const int buttonY=std::max(int(client.bottom),m.contentHeight)-pad-m.buttonHeight;if(state.kind==UpdateModalKind::Choice){const int gap2=modalDpiPx(state,10),buttonWidth=(inner-2*gap2)/3;move(state.primary,pad,buttonY,buttonWidth,m.buttonHeight);move(state.secondary,pad+buttonWidth+gap2,buttonY,buttonWidth,m.buttonHeight);move(state.notesButton,pad+2*(buttonWidth+gap2),buttonY,inner-2*(buttonWidth+gap2),m.buttonHeight);}
   else if(state.kind==UpdateModalKind::Notice||state.kind==UpdateModalKind::Confirm){
    const int buttonWidth=std::min(inner/3,modalDpiPx(state,124)),gap2=modalDpiPx(state,10);
    move(state.primary,pad+inner-buttonWidth-(state.secondary?buttonWidth+gap2:0),buttonY,buttonWidth,m.buttonHeight);
    if(state.secondary)move(state.secondary,pad+inner-buttonWidth,buttonY,buttonWidth,m.buttonHeight);
   }else{const int gap2=modalDpiPx(state,12),buttonWidth=(inner-gap2)/2;move(state.primary,pad,buttonY,buttonWidth,m.buttonHeight);move(state.secondary,pad+buttonWidth+gap2,buttonY,inner-buttonWidth-gap2,m.buttonHeight);}
   positionModal(state,true);
   state.layingOut=false;
  }
  static void modalScroll(UpdateModalState&state){
   positionModal(state);
   if(state.scroller.animating()&&!state.scrollTimer){
    state.scrollClock=std::chrono::steady_clock::now();
    state.scrollTimer=SetTimer(state.window,UPDATE_MODAL_SCROLL_TIMER,16,nullptr)!=0;
    if(!state.scrollTimer){state.scroller.finish();positionModal(state);}
   }
  }
  static void revealModalFocus(UpdateModalState&state){
   if(!state.window||state.scroller.maximum()==0)return;
   const HWND focus=GetFocus();
   for(const auto& item:state.items)if(item.handle==focus){
    RECT bounds{};GetClientRect(state.window,&bounds);
    const int offset=state.scroller.pixel();
    if(item.y<offset)state.scroller.jump(item.y);
    else if(item.y+item.h>offset+bounds.bottom)state.scroller.jump(item.y+item.h-bounds.bottom);
    positionModal(state);
    break;
   }
  }
  static void setModalBounds(UpdateModalState&state,RECT requested,HMONITOR monitor){
   MONITORINFO info{};info.cbSize=sizeof(info);
   if(GetMonitorInfoW(monitor,&info)){
    const auto work=info.rcWork;
    const int width=std::min(requested.right-requested.left,work.right-work.left);
    const int height=std::min(requested.bottom-requested.top,work.bottom-work.top);
    requested.left=std::clamp(requested.left,work.left,work.right-width);
    requested.top=std::clamp(requested.top,work.top,work.bottom-height);
    requested.right=requested.left+width;
    requested.bottom=requested.top+height;
   }
   SetWindowPos(state.window,nullptr,requested.left,requested.top,requested.right-requested.left,
    requested.bottom-requested.top,SWP_NOZORDER|SWP_NOACTIVATE);
  }
  static void finishModal(UpdateModalState&state,int result){state.result=result;state.finished=true;if(state.window)DestroyWindow(state.window);}
  static bool createModalControls(UpdateModalState&state){state.headingText=updates::presentation::nativeLines(state.headingText);state.bodyText=updates::presentation::nativeLines(state.bodyText);state.releaseNotes=updates::presentation::nativeLines(state.releaseNotes);modalCreateFonts(state);auto make=[&](const wchar_t*cls,const wchar_t*text,DWORD style,int id,HFONT font){return modalControl(state,cls,text,style,id,font);};state.heading=make(L"STATIC",state.headingText.c_str(),SS_LEFT|SS_NOPREFIX,UPDATE_MODAL_HEADING,state.headingFont);state.body=make(L"STATIC",state.bodyText.c_str(),SS_LEFT|SS_NOPREFIX|SS_EDITCONTROL,UPDATE_MODAL_BODY,state.normalFont);
   if(state.kind==UpdateModalKind::Choice){state.options=make(L"STATIC",L"Installation options",SS_LEFT|SS_NOPREFIX,UPDATE_MODAL_OPTIONS,state.normalFont);state.preserve=make(L"BUTTON",L"&Preserve my settings (Recommended)",BS_AUTORADIOBUTTON|BS_MULTILINE|WS_TABSTOP|WS_GROUP,UPDATE_PRESERVE_RADIO,state.normalFont);state.clean=make(L"BUTTON",L"Clean &install — reset previous settings",BS_AUTORADIOBUTTON|BS_MULTILINE|WS_TABSTOP,UPDATE_CLEAN_RADIO,state.normalFont);SendMessageW(state.preserve,BM_SETCHECK,BST_CHECKED,0);if(!state.releaseNotes.empty()){state.notesLabel=make(L"STATIC",L"Release notes",SS_LEFT|SS_NOPREFIX,UPDATE_MODAL_NOTES_LABEL,state.normalFont);state.notesText=make(L"EDIT",state.releaseNotes.c_str(),ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP|ES_NOHIDESEL,UPDATE_MODAL_NOTES_TEXT,state.normalFont);}}
   else if(state.kind==UpdateModalKind::CleanInstall)state.deleteHistory=make(L"BUTTON",L"Also delete existing history and statistics",BS_AUTOCHECKBOX|BS_MULTILINE|WS_TABSTOP,UPDATE_MODAL_HISTORY,state.normalFont);
   if(state.kind==UpdateModalKind::Choice){state.primary=make(L"BUTTON",state.primaryText.c_str(),BS_DEFPUSHBUTTON|BS_MULTILINE|WS_TABSTOP,UPDATE_INSTALL_BUTTON,state.normalFont);state.secondary=make(L"BUTTON",L"Remind Me Later",BS_PUSHBUTTON|BS_MULTILINE|WS_TABSTOP|WS_GROUP,UPDATE_LATER_BUTTON,state.normalFont);state.notesButton=make(L"BUTTON",L"View Release Notes",BS_PUSHBUTTON|BS_MULTILINE|WS_TABSTOP,UPDATE_NOTES_BUTTON,state.normalFont);}
   else if(state.kind==UpdateModalKind::CleanInstall){state.primary=make(L"BUTTON",L"Confirm Clean Install",BS_PUSHBUTTON|BS_MULTILINE|WS_TABSTOP,UPDATE_CONFIRM_BUTTON,state.normalFont);state.secondary=make(L"BUTTON",L"Cancel",BS_DEFPUSHBUTTON|WS_TABSTOP|WS_GROUP,UPDATE_CONFIRM_CANCEL,state.normalFont);}
   else if(state.kind==UpdateModalKind::Notice){
    state.primary=make(L"BUTTON",L"OK",BS_DEFPUSHBUTTON|WS_TABSTOP,IDOK,state.normalFont);
   }else if(state.kind==UpdateModalKind::Confirm){
    state.primary=make(L"BUTTON",L"Yes",BS_PUSHBUTTON|WS_TABSTOP,IDYES,state.normalFont);
    state.secondary=make(L"BUTTON",L"Cancel",BS_DEFPUSHBUTTON|WS_TABSTOP,IDCANCEL,state.normalFont);
   }else{state.progressBar=make(PROGRESS_CLASSW,L"Download progress",PBS_SMOOTH,UPDATE_MODAL_PROGRESS,state.normalFont);if(state.progressBar)SetWindowSubclass(state.progressBar,updateProgressProc,0xEB1421,reinterpret_cast<DWORD_PTR>(&state));state.primary=make(L"BUTTON",L"Install Update",BS_DEFPUSHBUTTON|WS_TABSTOP,UPDATE_INSTALL_BUTTON,state.normalFont);state.secondary=make(L"BUTTON",L"Cancel",BS_PUSHBUTTON|WS_TABSTOP|WS_GROUP,DOWNLOAD_CANCEL_BUTTON,state.normalFont);SendMessageW(state.progressBar,PBM_SETRANGE32,0,1000);EnableWindow(state.primary,FALSE);}
   if(!state.heading||!state.body||!state.primary||(state.kind!=UpdateModalKind::Notice&&!state.secondary)||(state.kind==UpdateModalKind::Choice&&(!state.options||!state.preserve||!state.clean||!state.notesButton||(!state.releaseNotes.empty()&&(!state.notesLabel||!state.notesText))))||(state.kind==UpdateModalKind::CleanInstall&&!state.deleteHistory)||(state.kind==UpdateModalKind::Download&&(!state.download||!state.progressBar)))return false;
   {const bool dark=state.owner->colors.dark&&!state.owner->colors.systemContrast;if(state.notesText)SetWindowTheme(state.notesText,dark?L"DarkMode_Explorer":nullptr,nullptr);}
   if(state.notesText)SendMessageW(state.notesText,EM_SETSEL,0,0);
   if(state.kind==UpdateModalKind::Choice||state.kind==UpdateModalKind::CleanInstall||state.kind==UpdateModalKind::Download)
    SetTimer(state.window,UPDATE_MODAL_BREAK_TIMER,250,nullptr);
   return true;
  }
  static void ownModalDpiLayout(HWND dialog){
   // Older MinGW import libraries omit this Windows 11 system export.
   static const auto setBehavior=[]{
    const auto address=GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetDialogDpiChangeBehavior");
    decltype(&SetDialogDpiChangeBehavior) procedure=nullptr;
    static_assert(sizeof(procedure)==sizeof(address));
    std::memcpy(&procedure,&address,sizeof(procedure));
    return procedure;
   }();
   if(setBehavior)setBehavior(dialog,DDC_DISABLE_ALL,DDC_DISABLE_ALL);
  }
  static void refreshDownloadModal(UpdateModalState& state,bool breaking){
   if(breaking!=state.breakHidden){
    state.breakHidden=breaking;
    ShowWindow(state.window,breaking?SW_HIDE:SW_SHOWNORMAL);
    if(!breaking)SetForegroundWindow(state.window);
   }

   updates::DownloadProgress progress;
   bool done=false,ok=false;
   {
    std::lock_guard<std::mutex> lock(state.download->mutex);
    progress=state.download->progress;
    done=state.download->done.load();
    ok=state.download->result.ok;
   }
   const bool cancelled=state.download->cancelled.load();
   const auto position=progress.total?std::min<std::uint64_t>(1000,progress.received*1000/progress.total):0;
   const auto displayed=done?(ok?1000:0):position;
   if(displayed!=std::uint64_t(SendMessageW(state.progressBar,PBM_GETPOS,0,0)))
    SendMessageW(state.progressBar,PBM_SETPOS,WPARAM(displayed),0);
   if(done){
    const wchar_t* heading=ok?L"Ready to install.":cancelled?L"Download cancelled":L"Download failed.";
    if(state.headingText!=heading){state.headingText=heading;SetWindowTextW(state.heading,heading);}
    if(!ok&&IsWindowVisible(state.progressBar))ShowWindow(state.progressBar,SW_HIDE);
   }
   auto status=updates::presentation::nativeLines(progressText(*state.download));
   if(state.bodyText!=status){
    state.bodyText=std::move(status);
    SetWindowTextW(state.body,state.bodyText.c_str());
    layoutModal(state);
   }
   EnableWindow(state.primary,done&&ok&&!breaking);
   EnableWindow(state.secondary,done||!cancelled);

   std::wstring summary;
   if(breaking)summary=L"The update dialog will return when your eye break ends.";
   else if(done)summary=ok?L"Download verified. Choose Install Update in the update dialog.":state.headingText;
   else if(cancelled)summary=L"Cancelling the update download…";
   else if(progress.verifying)summary=L"Verifying the downloaded package…";
   else if(progress.total)summary=L"Downloading the verified update… "+std::to_wstring(position/10)+L"%";
   else summary=L"Downloading the verified update…";
   if(HWND label=state.owner->find(UPDATE_STATUS);label&&windowText(label)!=summary)
    state.owner->setUpdateLabel(UPDATE_STATUS,summary);
  }
  static INT_PTR CALLBACK updateModalProc(HWND hwnd,UINT message,WPARAM w,LPARAM l){UpdateModalState*state=reinterpret_cast<UpdateModalState*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));if(message==WM_INITDIALOG){state=reinterpret_cast<UpdateModalState*>(l);if(!state)return FALSE;state->window=hwnd;ownModalDpiLayout(hwnd);state->dpi=GetDpiForWindow(hwnd);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(state));if(!createModalControls(*state)){state->result=IDCANCEL;state->finished=true;return FALSE;}
#ifdef EYEBREAK_WEBVIEW2
   // Keep the update controls and their focus stable throughout each decision.
   if(state->kind==UpdateModalKind::Notice||state->kind==UpdateModalKind::Confirm)openModalWeb(*state);
#endif
   return TRUE;}if(!state)return FALSE;
   switch(message){
#ifdef EYEBREAK_WEBVIEW2
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
#ifdef EYEBREAK_DISPLAY_BATCH
    case WEB_TEST_SCROLL:
     state->web.testScroll(int(w),state->owner->directory);return TRUE;
#endif
    case WEB_TEST_CAPTURE:
     state->web.capture(state->owner->directory+L"\\updater-web.png");return TRUE;
#endif
    case WEB_REFRESH:publishModalWeb(*state);return TRUE;
    case WEB_ACTION:{
     auto requests=std::move(state->requests);state->requests.clear();
     for(const auto& request:requests){if(state->finished)break;state->model.receive(request);}
     if(!state->finished)publishModalWeb(*state);
     return TRUE;
    }
    case WEB_FAILED:
     state->web.close();state->model.clear();
     for(const auto& item:state->items)ShowWindow(item.handle,SW_SHOWNA);
     layoutModal(*state);return TRUE;
    case WM_MOVE:state->web.geometryChanged();break;
#endif
    case WM_SIZE:if(!state->changingDpi)layoutModal(*state);return TRUE;
    case WM_DPICHANGED:{
     state->changingDpi=true;
     state->scroller.rescale(double(HIWORD(w))/state->dpi);
     state->dpi=HIWORD(w);
     modalCreateFonts(*state);
     const auto*r=reinterpret_cast<const RECT*>(l);
     setModalBounds(*state,*r,MonitorFromRect(r,MONITOR_DEFAULTTONEAREST));
     state->changingDpi=false;
     layoutModal(*state);
     RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
     return TRUE;
    }
    case WM_MOUSEWHEEL:{
     const int delta=GET_WHEEL_DELTA_WPARAM(w);
     RECT bounds{};GetClientRect(hwnd,&bounds);
     state->scroller.wheel(delta,wheelAmount(bounds.bottom*.9,modalDpiPx(*state,20)),animateWheel(delta));
     modalScroll(*state);
     return TRUE;
    }
    case WM_VSCROLL:
     if(!l&&state->owner->barScroll(state->scroller,hwnd,LOWORD(w),modalDpiPx(*state,36)))modalScroll(*state);
     return TRUE;
    case WM_TIMER:
     if(w==UPDATE_MODAL_SCROLL_TIMER){
      const auto now=std::chrono::steady_clock::now();
      if(IsWindowVisible(hwnd)&&animationsOn()){
       state->scroller.step(std::chrono::duration<double>(now-state->scrollClock).count());
       state->scrollClock=now;
      }else state->scroller.finish();
      positionModal(*state);
      if(!state->scroller.animating()){KillTimer(hwnd,UPDATE_MODAL_SCROLL_TIMER);state->scrollTimer=false;}
      return TRUE;
     }
     if(w==UPDATE_MODAL_BREAK_TIMER){
      const bool breaking=state->owner->engine&&state->owner->engine->snapshot().phase==Phase::Break;
      if(state->kind==UpdateModalKind::Download)refreshDownloadModal(*state,breaking);
      else if(breaking){state->deferred=true;finishModal(*state,IDCANCEL);}
      return TRUE;
     }
     return FALSE;
    case WM_NOTIFY:SetWindowLongPtrW(hwnd,DWLP_MSGRESULT,state->owner->drawButton(reinterpret_cast<NMHDR*>(l),state->owner->formCardBrush));return TRUE;
    case WM_ERASEBKGND:{RECT r{};GetClientRect(hwnd,&r);HDC dc=reinterpret_cast<HDC>(w);FillRect(dc,&r,state->owner->backgroundBrush);
     InflateRect(&r,-modalDpiPx(*state,9),-modalDpiPx(*state,9));
     state->owner->paintCard(dc,r,state->dpi);SetWindowLongPtrW(hwnd,DWLP_MSGRESULT,1);return TRUE;}
    // Dialog procedures must return the control-color brush directly. Setting
    // DWLP_MSGRESULT is ignored for WM_CTLCOLOR* and leaves default grey fills.
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:return state->owner->color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),false,true,true);
    case WM_CTLCOLOREDIT:return state->owner->color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),true,false);
     case WM_SETTINGCHANGE:case WM_THEMECHANGED:case WM_SYSCOLORCHANGE:{state->owner->applyTheme();if(state->fontScale!=systemTextScale()){modalCreateFonts(*state);layoutModal(*state);revealModalFocus(*state);}BOOL dark=state->owner->colors.dark&&!state->owner->colors.systemContrast;fluent::windowFrame(hwnd,state->owner->colors.dark,state->owner->colors.systemContrast);if(state->notesText)SetWindowTheme(state->notesText,dark?L"DarkMode_Explorer":nullptr,nullptr);InvalidateRect(hwnd,nullptr,TRUE);for(HWND child:{state->heading,state->body,state->options,state->preserve,state->clean,state->notesLabel,state->notesText,state->deleteHistory,state->primary,state->secondary,state->notesButton,state->progressBar})if(child)InvalidateRect(child,nullptr,TRUE);return TRUE;}
    case WM_COMMAND:{const int id=LOWORD(w);
     if((state->kind==UpdateModalKind::Notice&&id==IDOK)||(state->kind==UpdateModalKind::Confirm&&id==IDYES)){
      finishModal(*state,id);
      return TRUE;
     }
     if(id==IDCANCEL){if(state->kind==UpdateModalKind::Download&&state->download&&!state->download->done.load()){state->download->cancelled=true;EnableWindow(state->secondary,FALSE);return TRUE;}finishModal(*state,IDCANCEL);return TRUE;}if(state->kind==UpdateModalKind::Choice){if(id==UPDATE_NOTES_BUTTON){if(!state->releaseUrl.empty())ShellExecuteW(hwnd,L"open",state->releaseUrl.c_str(),nullptr,nullptr,SW_SHOWNORMAL);return TRUE;}if(id==UPDATE_INSTALL_BUTTON){if(state->owner->engine&&state->owner->engine->snapshot().phase==Phase::Break){state->deferred=true;finishModal(*state,IDCANCEL);return TRUE;}state->install=true;state->cleanInstall=SendMessageW(state->clean,BM_GETCHECK,0,0)==BST_CHECKED;finishModal(*state,UPDATE_INSTALL_BUTTON);return TRUE;}if(id==UPDATE_LATER_BUTTON){finishModal(*state,UPDATE_LATER_BUTTON);return TRUE;}}
     else if(state->kind==UpdateModalKind::CleanInstall&&id==UPDATE_MODAL_HISTORY){const bool remove=SendMessageW(state->deleteHistory,BM_GETCHECK,0,0)==BST_CHECKED;state->bodyText=remove?L"This will reset your previous Eye Break Reminder settings. Existing history and statistics will also be deleted from this Windows profile. The previous settings remain recoverable until the new version starts successfully.":L"This will reset your previous Eye Break Reminder settings. Your history and statistics will be preserved unless you select their removal. The previous settings remain recoverable until the new version starts successfully.";SetWindowTextW(state->body,state->bodyText.c_str());layoutModal(*state);revealModalFocus(*state);return TRUE;}
     else if(id==UPDATE_CONFIRM_BUTTON){if(state->owner->engine&&state->owner->engine->snapshot().phase==Phase::Break){state->deferred=true;finishModal(*state,IDCANCEL);return TRUE;}state->removeHistory=SendMessageW(state->deleteHistory,BM_GETCHECK,0,0)==BST_CHECKED;finishModal(*state,UPDATE_CONFIRM_BUTTON);return TRUE;}
     else if(id==UPDATE_CONFIRM_CANCEL){finishModal(*state,IDCANCEL);return TRUE;}
     else if(state->kind==UpdateModalKind::Download&&id==DOWNLOAD_CANCEL_BUTTON){if(!state->download->done.load()){state->download->cancelled=true;EnableWindow(state->secondary,FALSE);}else finishModal(*state,IDCANCEL);return TRUE;}
     else if(state->kind==UpdateModalKind::Download&&id==UPDATE_INSTALL_BUTTON&&state->download->done.load()&&
             state->download->result.ok&&state->owner->engine->snapshot().phase!=Phase::Break){
      state->install=true;finishModal(*state,UPDATE_INSTALL_BUTTON);return TRUE;
     }
     return FALSE;}
    case WM_CLOSE:if(state->kind==UpdateModalKind::Download&&state->download&&!state->download->done.load()){state->download->cancelled=true;EnableWindow(state->secondary,FALSE);return TRUE;}finishModal(*state,IDCANCEL);return TRUE;
    case WM_DESTROY:
#ifdef EYEBREAK_WEBVIEW2
     state->web.close();
#endif
     KillTimer(hwnd,UPDATE_MODAL_BREAK_TIMER);KillTimer(hwnd,UPDATE_MODAL_SCROLL_TIMER);return TRUE;
    case WM_NCDESTROY:if(state->normalFont)DeleteObject(state->normalFont);if(state->headingFont)DeleteObject(state->headingFont);state->normalFont=state->headingFont=nullptr;state->window=nullptr;SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);return FALSE;
   }
   return FALSE;
  }
  static bool runUpdateModal(UpdateModalState&state){HWND owner=state.owner->main;const bool ownerEnabled=owner&&IsWindowEnabled(owner);if(ownerEnabled)EnableWindow(owner,FALSE);HWND dialog=CreateDialogParamW(state.owner->instance,MAKEINTRESOURCEW(UPDATE_MODAL_TEMPLATE),owner,updateModalProc,reinterpret_cast<LPARAM>(&state));if(!dialog||state.finished){testUpdateDiagnostic(dialog?"modal-initialization-failed\n":"modal-creation-failed\n");if(dialog&&IsWindow(dialog))DestroyWindow(dialog);if(ownerEnabled)EnableWindow(owner,TRUE);return false;}
   SendMessageW(dialog,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(state.owner->icon));
   fluent::setCaptionIcon(dialog,GetDpiForWindow(dialog));
   const int corners=2;DwmSetWindowAttribute(dialog,33,&corners,sizeof(corners));
   const bool simple=state.kind==UpdateModalKind::Notice||state.kind==UpdateModalKind::Confirm;
   if(simple)SetWindowTextW(dialog,L"Eye Break Reminder");
   fluent::windowFrame(dialog,state.owner->colors.dark,state.owner->colors.systemContrast);
   const auto display=MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST);
   MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
   if(!GetMonitorInfoW(display,&monitor)){DestroyWindow(dialog);if(ownerEnabled)EnableWindow(owner,TRUE);return false;}
   const auto work=monitor.rcWork;
   DWORD style=DWORD(GetWindowLongPtrW(dialog,GWL_STYLE)),exstyle=DWORD(GetWindowLongPtrW(dialog,GWL_EXSTYLE));
   RECT nonClient{};
   AdjustWindowRectExForDpi(&nonClient,style,FALSE,exstyle,state.dpi);
   const int frameW=nonClient.right-nonClient.left,frameH=nonClient.bottom-nonClient.top;
   const int desiredWidth=std::min(modalDpiPx(state,int(std::round((simple?490:620)*std::sqrt(state.owner->textScale)))),
    std::max(1,int(work.right-work.left)-frameW-modalDpiPx(state,16)));
   const auto metrics=modalMetrics(state,desiredWidth,std::max(1,int(work.bottom-work.top)-frameH-modalDpiPx(state,16)));
   const int outerWidth=metrics.width+frameW,outerHeight=metrics.height+frameH;
   RECT parent{};GetWindowRect(owner,&parent);
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
   const int x=work.right-outerWidth-modalDpiPx(state,24),y=work.top+modalDpiPx(state,24);
#else
   const int x=parent.left+(parent.right-parent.left-outerWidth)/2,y=parent.top+(parent.bottom-parent.top-outerHeight)/2;
#endif
   state.changingDpi=true;
   setModalBounds(state,RECT{x,y,x+outerWidth,y+outerHeight},display);
   state.changingDpi=false;
   layoutModal(state);
   const bool updateDialog=state.kind==UpdateModalKind::Choice||state.kind==UpdateModalKind::CleanInstall||state.kind==UpdateModalKind::Download;
   if(updateDialog)state.owner->activeUpdateDialog=dialog;
   ShowWindow(dialog,SW_SHOWNORMAL);
   SetForegroundWindow(dialog);
   SetActiveWindow(dialog);
   HWND focus=state.kind==UpdateModalKind::Choice||state.kind==UpdateModalKind::Notice?state.primary:state.secondary;
   if(state.scroller.maximum()>0){
    if(state.preserve)focus=state.preserve;
    else if(state.deleteHistory)focus=state.deleteHistory;
   }
   SetFocus(focus);
   MSG message{};
   while(!state.finished){
    const BOOL received=GetMessageW(&message,nullptr,0,0);
    if(received<=0){if(received==0)PostQuitMessage(int(message.wParam));finishModal(state,IDCANCEL);break;}
    const HWND before=GetFocus();
    const bool inDialog=message.hwnd==dialog||IsChild(dialog,message.hwnd);
#ifdef EYEBREAK_WEBVIEW2
    if(inDialog&&state.web.ready()){
     if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE)SendMessageW(dialog,WM_CLOSE,0,0);
     else {TranslateMessage(&message);DispatchMessageW(&message);}
     continue;
    }
#endif
    if(inDialog&&message.message==WM_MOUSEWHEEL&&state.notesText){
     POINT pt{GET_X_LPARAM(message.lParam),GET_Y_LPARAM(message.lParam)};
     if(WindowFromPoint(pt)==state.notesText)message.hwnd=state.notesText;
     else if(message.hwnd==state.notesText)message.hwnd=dialog;
    }
    if(inDialog&&message.message==WM_KEYDOWN&&before!=state.notesText&&state.scroller.maximum()>0){
     WORD code=SB_ENDSCROLL;
     switch(message.wParam){
      case VK_PRIOR:code=SB_PAGEUP;break;
      case VK_NEXT:code=SB_PAGEDOWN;break;
      case VK_HOME:code=SB_TOP;break;
      case VK_END:code=SB_BOTTOM;break;
     }
     if(code!=SB_ENDSCROLL){SendMessageW(dialog,WM_VSCROLL,code,0);continue;}
    }
    if(!IsDialogMessageW(dialog,&message)){TranslateMessage(&message);DispatchMessageW(&message);}
    if(before!=GetFocus())revealModalFocus(state);
    if(owner&&!IsWindow(owner)&&!state.finished)finishModal(state,IDCANCEL);
   }
   if(state.window)DestroyWindow(state.window);
   if(updateDialog)state.owner->activeUpdateDialog=nullptr;
   if(state.result==IDCANCEL)testUpdateDiagnostic("modal-ended-cancelled\n");
   if(ownerEnabled&&owner&&IsWindow(owner))EnableWindow(owner,TRUE);
   if(owner&&IsWindow(owner))SetForegroundWindow(owner);
   return state.result!=IDCANCEL;
  }  static std::wstring progressText(const DownloadDialogState&state){
   std::lock_guard<std::mutex>lock(state.mutex);if(state.done.load()){
    if(state.result.ok)return L"The package is verified. Its SHA-256 digest matches GitHub.\n\nDownloaded: "+updates::presentation::formatDataSize(state.progress.received)+L" / "+updates::presentation::formatDataSize(state.progress.total)+L" (100%)\n\nSelect Install Update to continue, or Cancel to leave the current version unchanged.";
    const auto reason=state.result.error.empty()?L"The download was stopped before verification.":wide(state.result.error);
    return reason+L"\n\nThe currently installed application and its settings are unchanged.";
   }
    const auto p=state.progress;std::wstring text=state.cancelled.load()?L"Cancelling download…":state.phase+L"…";text+=L"\n\nDownloaded: "+updates::presentation::formatDataSize(p.received)+L" / "+updates::presentation::formatDataSize(p.total);
   if(p.total)text+=L" ("+std::to_wstring(std::min<std::uint64_t>(100,p.received*100/p.total))+L"%)";
   if(p.verifying)text+=L"\n\nChecking the downloaded file against GitHub's SHA-256 digest…";
   return text;
  }
  std::wstring releaseNotes(const std::string&notes){return updates::presentation::markdownPlainText(wide(notes));}
   UpdateChoiceResult showUpdateChoice(const updates::ReleaseDetails&release,const updates::SelectedAsset&asset,bool ready){
    UpdateModalState state;state.owner=this;state.kind=UpdateModalKind::Choice;state.ready=ready;state.headingText=L"Eye Break Reminder Update Available";state.bodyText=L"Current version: "+installedVersion()+L"\nAvailable version: "+wide(release.tag)+L"\nDownload size: "+updates::presentation::formatDataSize(asset.asset.size);
    if(ready)state.bodyText+=L"\n\nThe update has already been downloaded and verified.";
    state.releaseNotes=releaseNotes(release.notes);state.releaseUrl=wide(release.releaseUrl);state.primaryText=ready?L"Install Update":L"Download && Install";
    if(!runUpdateModal(state)){
     testUpdateDiagnostic(state.deferred?"choice-deferred-for-break\n":"choice-dismissed-or-cancelled\n");
     if(state.deferred)return{false,false,true};
     return{};
    }
    if(state.result==UPDATE_LATER_BUTTON){dismissedUpdateVersion=release.tag;return{};}
    return{state.install,state.cleanInstall,false};
   }
   bool confirmCleanInstall(bool&deleteHistory,bool&deferred){
    UpdateModalState state;state.owner=this;state.kind=UpdateModalKind::CleanInstall;state.headingText=L"Clean Installation";state.bodyText=L"This will reset your previous Eye Break Reminder settings. Your history and statistics will be preserved unless you select their removal. The previous settings remain recoverable until the new version starts successfully.";
    const bool confirmed=runUpdateModal(state)&&state.result==UPDATE_CONFIRM_BUTTON;deleteHistory=confirmed&&state.removeHistory;deferred=state.deferred;return confirmed;
   }
  void cleanupStage(const std::wstring&stage){
   const wchar_t*files[]={L"EyeBreakReminder-Setup-x64.exe",L"EyeBreakReminder.exe",L"EyeBreakReminder-Setup-x64.exe.part",L"EyeBreakReminder.exe.part",L"EyeBreakReminder-UpdateManifest.json",L"EyeBreakReminder-UpdateManifest.sig",L"transaction.ini",L"transaction-state.ini",L"transaction-state.ini.tmp",L"previous.exe",L"coordinator.exe",L"backup-0.dat",L"backup-1.dat",L"backup-2.dat",L"previous-owned-0.dat",L"previous-owned-1.dat",L"previous-owned-2.dat",L"previous-owned-3.dat"};
   if(!updates::safeStagingDirectory(stage))return;
   for(auto name:files)DeleteFileW((stage+L"\\"+name).c_str());
   RemoveDirectoryW(stage.c_str());
  }
  bool downloadUpdate(const updates::ReleaseAsset&asset,const std::wstring&stage,std::wstring&path){
   path=stage+L"\\"+(asset.name=="EyeBreakReminder-Setup-x64.exe"?L"EyeBreakReminder-Setup-x64.exe":L"EyeBreakReminder.exe");DownloadDialogState state;
#ifdef EYEBREAK_TEST_BUILD
   wchar_t fixtureBuffer[32768]{};DWORD fixtureLength=GetEnvironmentVariableW(L"EBR_GUI_TEST_UPDATE_ASSET_PATH",fixtureBuffer,DWORD(std::size(fixtureBuffer)));const std::wstring fixturePath=fixtureLength&&fixtureLength<std::size(fixtureBuffer)?std::wstring(fixtureBuffer,fixtureLength):std::wstring{};
#endif
   std::thread worker;try{std::thread task([&state,asset,stage,path
#ifdef EYEBREAK_TEST_BUILD
    ,fixturePath
#endif
   ]{updates::DownloadResult result;try{
#ifdef EYEBREAK_TEST_BUILD
     if(!fixturePath.empty())result=updates::downloadVerifiedFixture(asset,fixturePath,stage,path.substr(path.find_last_of(L"\\")+1),state.cancelled,[&state](updates::DownloadProgress p){std::lock_guard<std::mutex>lock(state.mutex);state.progress=p;state.phase=p.verifying?L"Verifying":L"Downloading";});else
#endif
     result=updates::downloadVerified(asset,stage,path.substr(path.find_last_of(L"\\")+1),state.cancelled,[&state](updates::DownloadProgress p){std::lock_guard<std::mutex>lock(state.mutex);state.progress=p;state.phase=p.verifying?L"Verifying":L"Downloading";});}catch(...){result.error="The update download could not be completed.";}{std::lock_guard<std::mutex>lock(state.mutex);state.result=std::move(result);state.phase=state.result.ok?L"Ready to install":state.result.cancelled?L"Cancelled":L"Failed";state.done=true;}});worker=std::move(task);}catch(...){error(L"Windows could not start the update download.");return false;}
    UpdateModalState dialog;dialog.owner=this;dialog.kind=UpdateModalKind::Download;dialog.download=&state;dialog.headingText=L"Downloading Eye Break Reminder";dialog.bodyText=L"Starting secure download…";const bool shown=runUpdateModal(dialog);if(!shown&&!state.done.load())state.cancelled=true;if(worker.joinable())worker.join();return shown&&dialog.install&&dialog.result==UPDATE_INSTALL_BUTTON&&state.result.ok;
  }
  bool launchUpdateCoordinator(const updates::ReleaseDetails&release,const updates::SelectedAsset&asset,const updates::SelectedAsset&applicationAsset,const std::wstring&stage,const std::wstring&artifact,bool clean,bool deleteHistory){
#ifdef EYEBREAK_WEBVIEW2
   if(!web::runtimeAvailable()){cleanupStage(stage);web::offerRuntimeDownload(main);return false;}
#endif
   if(engine->snapshot().phase==Phase::Break){inform(main,L"Finish your active break first",L"Eye Break Reminder will not close during an active eye break. You can install this verified update after the break.",colors.dark,colors.systemContrast);return false;}
   updates::ManifestAuthorization authorization;
#ifdef EYEBREAK_TEST_BUILD
   updates::TrustedPublicKey testKey;const bool testTrust=updates::readTestPublicKey(updates::parentPath(executable()),testKey);
   authorization=testTrust?updates::verifyManifestWithKey(release.signedManifestBytes,release.signedManifestSignature,release.tag,utf8(installedVersion()),std::time(nullptr),testKey):
    updates::verifyProductionManifest(release.signedManifestBytes,release.signedManifestSignature,release.tag,utf8(installedVersion()),std::time(nullptr));
#else
   authorization=updates::verifyProductionManifest(release.signedManifestBytes,release.signedManifestSignature,release.tag,utf8(installedVersion()),std::time(nullptr));
#endif
   if(!release.manifestVerified||!authorization.ok){const std::wstring message=wide(authorization.ok?"The update lost its verified publisher metadata.":authorization.error);error(message.c_str());return false;}
   const std::wstring manifestPath=stage+L"\\EyeBreakReminder-UpdateManifest.json",signaturePath=stage+L"\\EyeBreakReminder-UpdateManifest.sig";
   if(!eye::win::writeAtomic(manifestPath,release.signedManifestBytes)||!eye::win::writeAtomic(signaturePath,release.signedManifestSignature)){
    DeleteFileW(manifestPath.c_str());DeleteFileW(signaturePath.c_str());error(L"The verified publisher metadata could not be saved for the installation boundary. The current application and settings are unchanged.");return false;
   }
#ifdef EYEBREAK_TEST_BUILD
   if(testTrust&&!CopyFileW((updates::parentPath(executable())+L"\\test-update-public-key.bin").c_str(),(stage+L"\\test-update-public-key.bin").c_str(),TRUE)){
    DeleteFileW(manifestPath.c_str());DeleteFileW(signaturePath.c_str());error(L"The isolated test verification key could not be carried to the update coordinator. The current application and settings are unchanged.");return false;
   }
#endif
   std::wstring coordinator=stage+L"\\coordinator.exe";if(!CopyFileW(executable().c_str(),coordinator.c_str(),TRUE)){error(L"Windows could not prepare the separate update coordinator. The current application was not changed.");return false;}
   GUID guid{};wchar_t raw[40]{};if(FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,raw,40)){error(L"Windows could not create an update transaction identifier.");return false;}std::wstring nonce(raw);nonce=nonce.substr(1,36);
   updates::Transaction t;t.stagingDirectory=stage;t.artifactPath=artifact;t.targetExecutable=executable();t.dataDirectory=directory;
   updates::Version parsed;if(!updates::detail::parseVersion(release.tag,parsed)){error(L"The release version could not be verified.");return false;}t.version=wide(parsed.normalized);t.previousVersion=installedVersion();t.nonce=nonce;
   std::wstring installDir;t.kind=updates::registeredInstallDirectory(installDir)&&updates::samePath(installDir,updates::parentPath(t.targetExecutable))?"installed":"portable";
   t.artifactName=asset.asset.name;t.sha256=updates::client_detail::lower(asset.asset.digest.substr(asset.asset.digest.find(':')+1));t.expectedApplicationSha256=updates::client_detail::lower(applicationAsset.asset.digest.substr(applicationAsset.asset.digest.find(':')+1));t.expectedSize=asset.asset.size;t.ownerPid=GetCurrentProcessId();t.clean=clean;t.deleteHistory=deleteHistory;t.dark=colors.dark;t.forcedColors=colors.systemContrast;t.previousStartup=startupEnabled();
   if(!updates::hashFile(t.targetExecutable,t.previousSha256)){error(L"The current application could not be hashed for recovery. It was not changed.");return false;}
   if(!updates::writeTransaction(t)){error(L"The update recovery record could not be written. The current application was not changed.");return false;}
   std::wstring args=L"--update-coordinator "+updates::quoteArgument(stage+L"\\transaction.ini");std::wstring command=updates::quoteArgument(coordinator)+L" "+args;STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
   if(!CreateProcessW(coordinator.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_UNICODE_ENVIRONMENT,nullptr,stage.c_str(),&startup,&process)){error(L"Windows could not start the verified update coordinator. The current application and settings are unchanged.");return false;}
   CloseHandle(process.hThread);CloseHandle(process.hProcess);updateExitPending=true;PostMessageW(main,quitMessage,0,0);return true;
  }
  void handleAvailableUpdate(const UpdateMessage&message){
   if(message.automatic&&dismissedUpdateVersion==message.release.tag){testUpdateDiagnostic("available-update-skipped-dismissed-version\n");return;}
    if(engine->snapshot().phase==Phase::Break){testUpdateDiagnostic("available-update-deferred-active-break\n");deferredAutomaticUpdate=message;setUpdateLabel(UPDATE_STATUS,L"An update is available. Eye Break Reminder will wait until your active break ends before showing update options.");return;}
   std::wstring installDir;const bool installed=updates::registeredInstallDirectory(installDir)&&updates::samePath(installDir,updates::parentPath(executable()));
   const auto selected=updates::selectAuthenticatedAsset(message.release,installed?updates::PackageKind::Installed:updates::PackageKind::Portable);
   if(!selected.ok){setUpdateLabel(UPDATE_STATUS,wide(selected.error));return;}
   const auto applicationAsset=updates::selectAuthenticatedAsset(message.release,updates::PackageKind::Portable);
   if(!applicationAsset.ok){setUpdateLabel(UPDATE_STATUS,wide(applicationAsset.error));return;}
   std::wstring stage,artifact;bool ready=false;
   if(message.automatic&&settings.autoDownloadUpdates){
    if(engine->snapshot().phase==Phase::Break){setUpdateLabel(UPDATE_STATUS,L"An update is available. Automatic download is waiting until your active break ends.");return;}
    if(!updates::createStagingDirectory(directory,stage)){setUpdateLabel(UPDATE_STATUS,L"There is not enough space or permission to prepare the automatic download.");return;}
    setUpdatePhase(UpdatePhase::Downloading);
    setUpdateLabel(UPDATE_STATUS,L"Downloading the verified update…");if(!downloadUpdate(selected.asset,stage,artifact)){cleanupStage(stage);setUpdateLabel(UPDATE_STATUS,L"The update was not installed. Your current version and data are unchanged.");return;}ready=true;
   }
    setUpdatePhase(UpdatePhase::Offering);
    setUpdateLabel(UPDATE_STATUS,ready?L"Download verified. Choose your installation options in the update dialog.":L"An update is available. Choose your installation options in the update dialog.");
    testUpdateDiagnostic("update-choice-requested\n");
    const auto choice=showUpdateChoice(message.release,selected,ready);
    if(choice.deferred){deferredAutomaticUpdate=message;if(ready)cleanupStage(stage);setUpdateLabel(UPDATE_STATUS,L"An update is available. Installation is waiting until your active break ends.");return;}
    if(!choice.install){if(ready)cleanupStage(stage);setUpdateLabel(UPDATE_STATUS,L"An update is available. Use Check for Updates to open the update options again.");return;}
    bool deleteHistory=false,confirmationDeferred=false;if(choice.clean&&!confirmCleanInstall(deleteHistory,confirmationDeferred)){if(ready)cleanupStage(stage);if(confirmationDeferred){deferredAutomaticUpdate=message;setUpdateLabel(UPDATE_STATUS,L"An update is available. Installation is waiting until your active break ends.");}else setUpdateLabel(UPDATE_STATUS,L"Installation cancelled. Use Check for Updates to reopen the update options.");return;}
   if(!ready){if(!updates::createStagingDirectory(directory,stage)){setUpdateLabel(UPDATE_STATUS,L"Windows could not prepare a private update download folder.");return;}
    setUpdatePhase(UpdatePhase::Downloading);
    setUpdateLabel(UPDATE_STATUS,L"Downloading the verified update…");if(!downloadUpdate(selected.asset,stage,artifact)){cleanupStage(stage);setUpdateLabel(UPDATE_STATUS,L"The update was not installed. Your current version and data are unchanged.");return;}}
   setUpdatePhase(UpdatePhase::Installing);
   setUpdateLabel(UPDATE_STATUS,L"Ready to install. The current application will close and restart automatically.");
   if(!launchUpdateCoordinator(message.release,selected,applicationAsset,stage,artifact,choice.clean,deleteHistory)){cleanupStage(stage);setUpdateLabel(UPDATE_STATUS,L"Installation did not start. Use Check for Updates to try again.");}
  }
  void dispatchDeferredAutomaticUpdate(){
   if(updatePhase!=UpdatePhase::Idle||!deferredAutomaticUpdate||!engine||engine->snapshot().phase==Phase::Break||updates::coordinatorActive())return;
   testUpdateDiagnostic("deferred-update-dispatch\n");
   UpdateMessage deferred=std::move(*deferredAutomaticUpdate);deferredAutomaticUpdate.reset();
   setUpdatePhase(UpdatePhase::Offering);
   handleAvailableUpdate(deferred);
   if(!updateExitPending)setUpdatePhase(UpdatePhase::Idle);
  }
  void queueDeferredAutomaticUpdate(){
   if(updatePhase==UpdatePhase::Idle&&deferredAutomaticUpdate&&engine&&engine->snapshot().phase!=Phase::Break&&main&&!quitting)PostMessageW(main,DEFERRED_UPDATE,0,0);
  }
  void applyUpdateResult(UpdateMessage message){
   if(updateCheckWorker.joinable())updateCheckWorker.join();
   if(updates::coordinatorActive()){
    setUpdateLabel(UPDATE_STATUS,L"An update is being installed. Check again after it finishes.");
    setUpdatePhase(UpdatePhase::Idle);
    return;
   }
   const auto&result=message.result;updateReleaseUrl.clear();
   if(result.state==updates::State::Failed){setUpdateLabel(UPDATE_LATEST,L"Latest stable version: unavailable");setUpdateLabel(UPDATE_STATUS,wide(result.error));EnableWindow(find(UPDATE_OPEN),FALSE);}
   else{
    settings.updateLastCheck=std::int64_t(std::time(nullptr));saveSettings();setUpdateLabel(UPDATE_LATEST,L"Latest stable version: "+wide(result.latestVersion));setUpdateLabel(UPDATE_LAST_CHECK,L"Last successful check: "+formatDate(settings.updateLastCheck));
    updateReleaseUrl=wide(result.releaseUrl);EnableWindow(find(UPDATE_OPEN),TRUE);
    if(result.state==updates::State::UpdateAvailable){setUpdatePhase(UpdatePhase::Offering);handleAvailableUpdate(message);}
    else if(result.state==updates::State::InstalledNewer)setUpdateLabel(UPDATE_STATUS,L"The installed version is newer than the latest stable release.");
    else setUpdateLabel(UPDATE_STATUS,L"Eye Break Reminder is up to date.");
   }
   if(!updateExitPending){setUpdatePhase(UpdatePhase::Idle);queueDeferredAutomaticUpdate();}
   if(HWND h=find(UPDATE_OPEN))InvalidateRect(h,nullptr,TRUE);
  }
  void takeUpdateResult(){
   if(!updateDispatch)return;
   std::optional<UpdateMessage> pending;
   {
    std::lock_guard<std::mutex> lock(updateDispatch->mutex);
    pending.swap(updateDispatch->pending);
   }
   if(pending)applyUpdateResult(std::move(*pending));
  }
  void startUpdateCheck(bool automatic=false){
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
   return;
#endif
   if(updatePhase!=UpdatePhase::Idle||quitting)return;
   if(updates::coordinatorActive()){
    setUpdateLabel(UPDATE_STATUS,L"An update is being installed. Check again after it finishes.");
    return;
   }
   deferredAutomaticUpdate.reset();
   setUpdatePhase(UpdatePhase::Checking);
   setUpdateLabel(UPDATE_STATUS,L"Checking the official stable release on GitHub…");setUpdateLabel(UPDATE_LATEST,L"Latest stable version: checking…");EnableWindow(find(UPDATE_OPEN),FALSE);updateReleaseUrl.clear();
   const std::wstring installed=installedVersion();auto dispatch=updateDispatch;
   try{updateCheckWorker=std::thread([dispatch,installed,automatic]{
     updates::CheckResult result;updates::ReleaseDetails release;
     try{result=updates::evaluate(latestReleaseResponse(),utf8(installed),&release);if(result.state==updates::State::UpdateAvailable){std::string authenticationError;if(!updates::authenticateReleaseMetadata(release,utf8(installed),authenticationError)){result.state=updates::State::Failed;result.error=std::move(authenticationError);}}}
     catch(...){result.error="The update check could not be completed.";}
     std::lock_guard<std::mutex> lock(dispatch->mutex);
     if(!dispatch->target)return;
     dispatch->pending.emplace(UpdateMessage{std::move(result),std::move(release),automatic});
#ifdef EYEBREAK_TEST_BUILD
     if(updates::client_detail::testFailureEnabled(L"EBR_GUI_TEST_DROP_UPDATE_NOTIFICATION"))return;
#endif
     // The scheduler polls the mailbox while a check is active if the queue rejects this wakeup.
     PostMessageW(dispatch->target,UPDATE_RESULT,0,0);
    });}
   catch(...){setUpdateLabel(UPDATE_STATUS,L"Windows could not start the update check.");setUpdatePhase(UpdatePhase::Idle);}
  }
 void openOfficialRelease(){if(updateReleaseUrl.empty())return;auto result=reinterpret_cast<INT_PTR>(ShellExecuteW(main,L"open",updateReleaseUrl.c_str(),nullptr,nullptr,SW_SHOWNORMAL));if(result<=32)error(L"The official release page couldn't be opened. Check your default browser settings.");}
  void confirmUpdateStartup(){
   bool testSuppressConfirmation=false;
#ifdef EYEBREAK_TEST_BUILD
   wchar_t suppressedVersion[64]{};DWORD suppressedLength=GetEnvironmentVariableW(L"EBR_GUI_TEST_SKIP_UPDATE_CONFIRM_VERSION",suppressedVersion,DWORD(std::size(suppressedVersion)));
   if(suppressedLength&&suppressedLength<std::size(suppressedVersion))testSuppressConfirmation=installedVersion()==suppressedVersion;
#endif
    HANDLE helper=nullptr;const auto stage=startupCleanupDirectory;
    if(!stage.empty()&&startupCoordinatorPid){
     helper=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,startupCoordinatorPid);
     if(helper){wchar_t helperPath[32768]{};DWORD length=DWORD(std::size(helperPath));const bool correctHelper=QueryFullProcessImageNameW(helper,0,helperPath,&length)&&updates::samePath(helperPath,stage+L"\\coordinator.exe");if(!correctHelper){CloseHandle(helper);helper=nullptr;}}
    }
    if(helper){
     const auto application=eye::win::executable();
     try{std::thread([stage,application,helper]{const DWORD wait=WaitForSingleObject(helper,INFINITE);CloseHandle(helper);if(wait!=WAIT_OBJECT_0)return;for(unsigned attempt=0;attempt<120&&!updates::recoveryRegistrationAbsent();++attempt)Sleep(1000);if(!updates::recoveryRegistrationAbsent()||!updates::cleanupTransactionIsCurrent(stage,application))return;const wchar_t*files[]={L"EyeBreakReminder-Setup-x64.exe",L"EyeBreakReminder.exe",L"EyeBreakReminder-Setup-x64.exe.part",L"EyeBreakReminder.exe.part",L"EyeBreakReminder-UpdateManifest.json",L"EyeBreakReminder-UpdateManifest.sig",L"test-update-public-key.bin",L"transaction.ini",L"transaction-state.ini",L"transaction-state.ini.tmp",L"previous.exe",L"coordinator.exe",L"backup-0.dat",L"backup-1.dat",L"backup-2.dat",L"previous-owned-0.dat",L"previous-owned-1.dat",L"previous-owned-2.dat",L"previous-owned-3.dat"};for(auto name:files)DeleteFileW((stage+L"\\"+name).c_str());RemoveDirectoryW(stage.c_str());}).detach();helper=nullptr;}catch(...){if(helper)CloseHandle(helper);}
    }
    if(!testSuppressConfirmation&&!startupUpdateNonce.empty()){const std::wstring name=L"Local\\EyeBreakReminder.UpdateConfirm."+startupUpdateNonce;HANDLE event=OpenEventW(EVENT_MODIFY_STATE,FALSE,name.c_str());if(event){SetEvent(event);CloseHandle(event);}}
  }
 // Stop is only useful while something is playing. The audio object only posts a request (never touches the UI itself), so
 // alarm playback never runs UI code; the request is coalesced and evaluated once the audio call has returned.
 void postPreviewRefresh(){if(previewRefreshPosted||!main)return;previewRefreshPosted=true;PostMessageW(main,PREVIEW_REFRESH,0,0);}
 void refreshPreview(){
  HWND stop=find(STOP_AUDIO);if(!stop||!IsWindow(stop))return;
  bool playing=audio&&audio->playing;if((IsWindowEnabled(stop)!=FALSE)==playing)return;
  if(!playing&&GetFocus()==stop){HWND preview=find(PREVIEW);if(preview)SetFocus(preview);}
  EnableWindow(stop,playing?TRUE:FALSE);InvalidateRect(stop,nullptr,TRUE);
 }
#ifndef _MSC_VER
#pragma GCC diagnostic push
#endif
// GCC 15 reports a false "free-nonheap-object" for the temporary string vectors passed to combo() below.
#ifndef _MSC_VER
#pragma GCC diagnostic ignored "-Wfree-nonheap-object"
#endif
 void buildSettings(){
  auto existingText=[this](int id,const std::wstring& initial){HWND h=find(id);return h?windowText(h):initial;};
  const auto latest=existingText(UPDATE_LATEST,L"Latest stable version: not checked");
  const auto updateStatus=existingText(UPDATE_STATUS,L"Check for Updates queries the official public GitHub Releases API.");
  loading=true;
  buildSection=0;
  clearAccessibleNames();
  for(auto it=controls.begin();it!=controls.end();){
   if(it->page!=2){++it;continue;}
   if(it->buddySpin)DestroyWindow(it->buddySpin);
   DestroyWindow(it->handle);
   it=controls.erase(it);
  }
  label(L"Work and break intervals",Kind::Heading);number(L"Work interval (minutes)",WORK,settings.workMinutes,1,180);number(L"Break duration (seconds)",BREAK_SECONDS,settings.breakSeconds,5,300);
  hint(L"Changes apply to the next cycle. Reset starts a fresh work interval.");
  buildSection=SCHEDULE_SECTION;label(L"Operating schedule",Kind::Heading);checkbox(L"Enable operating schedule",SCHEDULE_TOGGLE,2,settings.schedule.enabled,settingsPane);
  hint(L"Automatic eye-break reminders only run during the selected days and hours. Outside them the countdown waits; Pause, Reset and Take a break now still work.");
  label(L"Quick setup",Kind::Heading);control(L"BUTTON",L"Weekdays 09:00–17:00",BS_PUSHBUTTON,PRESET_WEEKDAYS,2,Kind::Button,settingsPane);control(L"BUTTON",L"Every day 09:00–17:00",BS_PUSHBUTTON,PRESET_EVERYDAY,2,Kind::Button,settingsPane);controls.back().sameRow=true;
  hint(L"For a custom schedule, choose the days and hours below.");
  label(L"Weekly hours",Kind::Heading);
  hint(L"24-hour local time, up to three periods a day. A period that ends earlier than it starts continues past midnight, even into a day that is off. Use 00:00 to 24:00 for a whole day. Overlapping or touching periods count as one.");
  for(int d=0;d<7;++d)scheduleDay(d);
  label(L"Status",Kind::Heading);label(scheduleStatus().c_str(),Kind::Plain,false,SCHEDULE_STATUS);
  hint(L"Eye Break Reminder must be running, in a window or in the tray, for the schedule to apply. It does not start the app; use Start with Windows for that.");
  buildSection=2;label(L"Alarm",Kind::Heading);checkbox(L"Alarm enabled",ALARM_TOGGLE,2,settings.alarm,settingsPane);
  combo(L"Alarm sound",SOUND,{L"Gentle",L"Bell",L"Chime",L"Clear",L"Soft"},settings.sound);
  label(L"Alarm volume",Kind::Caption);HWND volume=control(TRACKBAR_CLASSW,L"",TBS_NOTICKS|TBS_BOTH,VOLUME,2,Kind::Slider,settingsPane);SendMessageW(volume,TBM_SETRANGE,TRUE,MAKELONG(0,100));SendMessageW(volume,TBM_SETPOS,TRUE,settings.volume);SetWindowTextW(volume,L"Alarm volume, percent");
  label((std::to_wstring(settings.volume)+L"%").c_str(),Kind::Value,false,VOLUME_VALUE);controls.back().sameRow=true;
  checkbox(L"Repeat until the break ends or is acknowledged",REPEAT,2,settings.repeat,settingsPane);
  control(L"BUTTON",L"Preview alarm",BS_PUSHBUTTON,PREVIEW,2,Kind::Button,settingsPane);control(L"BUTTON",L"Stop preview",BS_PUSHBUTTON,STOP_AUDIO,2,Kind::Button,settingsPane);controls.back().sameRow=true;
  buildSection=3;label(L"Break reminders",Kind::Heading);checkbox(L"Windows notifications",NOTIFY,2,settings.notifications,settingsPane);checkbox(L"Allow snooze (1, 3 or 5 minutes)",SNOOZE,2,settings.snooze,settingsPane);
  label(L"Intelligent reminders",Kind::Heading);
  checkbox(L"Intelligent idle detection",IDLE_DETECTION,2,settings.idleDetection,settingsPane);
  hint(L"Pauses the work timer after the selected period of input inactivity.",true);
  std::vector<std::wstring> idleThresholdLabels;
  for(int minutes:idleThresholdChoices)idleThresholdLabels.push_back(std::to_wstring(minutes)+(minutes==1?L" minute":L" minutes"));
  auto idleThreshold=std::find(idleThresholdChoices.begin(),idleThresholdChoices.end(),settings.idleThresholdMinutes);
  constexpr wchar_t idleThresholdLabel[]=L"Pause after inactivity";
  combo(idleThresholdLabel,IDLE_THRESHOLD,idleThresholdLabels,int(idleThreshold-idleThresholdChoices.begin()));
  HWND idleThresholdControl=find(IDLE_THRESHOLD);
  update_accessibility::attach(idleThresholdControl,update_accessibility::Kind::NamedComboBox,false,idleThresholdLabel);
  checkbox(L"Full-screen application detection",FULLSCREEN_DETECTION,2,settings.fullscreenDetection,settingsPane);
  hint(L"The work timer continues during full-screen use. A due reminder waits until you leave full-screen mode and can receive it.",true);
  label(L"Break window",Kind::Heading);
  combo(L"Break presentation",MODE,{L"Normal window",L"Compact reminder",L"Fullscreen reminder (opt in)"},settings.mode);combo(L"Preferred monitor",MONITOR,{L"Active display",L"Primary display",L"Selected display"},settings.monitor);
  combo(L"Selected display",SELECT_MONITOR,{},0);
  refreshDisplays();
  buildSection=4;label(L"Appearance",Kind::Heading);combo(L"Theme",THEME,{L"Follow Windows Theme",L"Light",L"Dark",L"High Contrast Dark",L"High Contrast Light"},settings.theme);
  combo(L"System tray appearance",TRAY_APPEARANCE,{L"Original icon (Default)",L"Numerical countdown",L"Circular progress indicator"},settings.trayAppearance);
  update_accessibility::attach(find(TRAY_APPEARANCE),update_accessibility::Kind::NamedComboBox,false,L"System tray appearance");
  hint(L"Original keeps the existing tray icon and is the default.",true);
  hint(L"Numerical shows rounded-up minutes; its tooltip shows exact seconds.",true);
  hint(L"Circular progress follows the current timer.",true);
  label(L"Tray icon previews",Kind::Caption);control(L"STATIC",L"",SS_OWNERDRAW|SS_NOPREFIX,TRAY_PREVIEW,2,Kind::Inline,settingsPane);
  hint(L"Windows controls whether the icon appears in the notification area or inside the hidden-icons menu.",true);
  checkbox(L"Use a distinct accent during eye breaks",BREAK_COLORS,2,settings.breakModeColors,settingsPane);
  label(L"Custom accent colours",Kind::Heading);
  accentRow(L"Work Mode colour",WORK_ACCENT_SWATCH,CHOOSE_WORK_ACCENT,L"Choose Work Mode colour");
  accentRow(L"Break Mode colour",BREAK_ACCENT_SWATCH,CHOOSE_BREAK_ACCENT,L"Choose Break Mode colour");
  control(L"BUTTON",L"Reset to Default Colours",BS_PUSHBUTTON,RESET_ACCENT_COLORS,2,Kind::Button,settingsPane);
  hint(L"High contrast themes and Windows Forced Colors always use their accessible system colours.",true);
  label(L"Behaviour",Kind::Heading);checkbox(L"Start timer automatically on launch",AUTO_START,2,settings.autoStart,settingsPane);checkbox(L"Start with Windows",STARTUP,2,settings.startup,settingsPane);
  hint(L"Open Eye Break Reminder automatically when you sign in.",true);checkbox(L"Minimize to system tray",TRAY,2,settings.tray,settingsPane);hint(L"Closing keeps reminders active. Choose Exit in the tray menu to quit.",true);
  checkbox(L"Resume countdown when reopening the app",RESTORE,2,settings.restore,settingsPane);hint(L"Reinstalling after uninstall starts a fresh work interval. Preferences and history are kept.",true);checkbox(L"Pause while workstation is locked",PAUSE_LOCK,2,settings.pauseLocked,settingsPane);
  hint(L"Sleep counts as elapsed work time. Wake shows at most one reminder. Paused timers stay paused.",true);
  buildSection=5;
  label(L"Eye Break Reminder",Kind::Heading);
  control(L"STATIC",L"",SS_OWNERDRAW,ABOUT_ICON,2,Kind::Inline,settingsPane);
  label((L"Installed version: "+installedVersion()).c_str(),Kind::Inline,false,UPDATE_INSTALLED);controls.back().sameRow=true;
  control(L"BUTTON",L"Project on GitHub",BS_PUSHBUTTON,ABOUT_REPOSITORY,2,Kind::Button,settingsPane);
  control(L"BUTTON",L"Published releases",BS_PUSHBUTTON,ABOUT_RELEASE_NOTES,2,Kind::Button,settingsPane);controls.back().sameRow=true;
  label(L"Software updates",Kind::Heading);
  label(latest.c_str(),Kind::Plain,false,UPDATE_LATEST);
  label(updateStatus.c_str(),Kind::Hint,false,UPDATE_STATUS);
  const std::wstring lastCheck=settings.updateLastCheck?L"Last successful check: "+formatDate(settings.updateLastCheck):L"Last successful check: Never";
  label(lastCheck.c_str(),Kind::Hint,false,UPDATE_LAST_CHECK);
  EnableWindow(control(L"BUTTON",updateButtonText(),BS_PUSHBUTTON,UPDATE_CHECK,2,Kind::Button,settingsPane),updatePhase==UpdatePhase::Idle);
  control(L"BUTTON",L"View Release Notes",BS_PUSHBUTTON,UPDATE_OPEN,2,Kind::Button,settingsPane);controls.back().sameRow=true;EnableWindow(find(UPDATE_OPEN),!updateReleaseUrl.empty());
#if defined(EYEBREAK_WEBVIEW2) && defined(EYEBREAK_LOCAL_RENDER_BUILD)
  control(L"BUTTON",L"Preview update dialog (test fixture)",BS_PUSHBUTTON,UPDATE_TEST_PREVIEW,2,Kind::Button,settingsPane);
#endif
  checkbox(L"Automatically check for updates",UPDATE_AUTO_CHECK,2,settings.autoCheckUpdates,settingsPane);
  checkbox(L"Automatically download updates (installation always asks first)",UPDATE_AUTO_DOWNLOAD,2,settings.autoDownloadUpdates,settingsPane);EnableWindow(find(UPDATE_AUTO_DOWNLOAD),settings.autoCheckUpdates?TRUE:FALSE);
  hint(L"Automatic checks run at most once a day. Updates are authenticated before installation. You'll always be asked before an update is installed.",true);
  label(L"Privacy",Kind::Heading);
  hint(L"Settings and history stay on this device. Eye Break Reminder runs offline and connects to GitHub for updates. It does not require an account or collect telemetry.");
  label(L"Accessibility",Kind::Heading);hint(L"Uses Windows text scaling, high contrast and keyboard focus.");
  hint(L"Ctrl+R: Reset · Ctrl+Shift+B: Take break · Ctrl+comma: Settings");
  label(L"Third-party licences",Kind::Heading);
  control(L"BUTTON",L"View third-party notices",BS_PUSHBUTTON,ABOUT_LICENSES,2,Kind::Button,settingsPane);
  label(L"Restore defaults",Kind::Heading);
  control(L"BUTTON",L"Reset all settings",BS_PUSHBUTTON,RESET_SETTINGS,2,Kind::Button,settingsPane);loading=false;refreshPreview();layout();
 }
#ifndef _MSC_VER
#pragma GCC diagnostic pop
#endif
 void refreshDisplays(){
  displays=monitors();
  const HWND picker=find(SELECT_MONITOR);
  if(!picker)return;
  SendMessageW(picker,CB_RESETCONTENT,0,0);
  int selectedDisplay=0;
  for(std::size_t i=0;i<displays.size();++i){
   const auto name=L"Display "+std::to_wstring(i+1)+(displays[i].primary?L" (primary)":L"");
   SendMessageW(picker,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
   if(utf8(displays[i].device)==settings.selectedMonitor)selectedDisplay=int(i);
  }
  SendMessageW(picker,CB_SETCURSEL,selectedDisplay,0);
  if(IsWindowVisible(picker))sizeSettingsCombo(picker);
 }
 HWND sidebarReceivingFocus{};
 static LRESULT CALLBACK sidebarFocusProc(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR owner){
  auto& a=*reinterpret_cast<Application*>(owner);
  if(message==WM_SETFOCUS){
   // The native radio button emits BN_CLICKED synchronously when it receives focus.
   // Only a separate activation should navigate; preserve the radio's focus and accessibility state.
   const HWND previous=std::exchange(a.sidebarReceivingFocus,hwnd);
   const LRESULT result=DefSubclassProc(hwnd,message,w,l);
   a.sidebarReceivingFocus=previous;
   return result;
  }
  if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,sidebarFocusProc,id);
  return DefSubclassProc(hwnd,message,w,l);
 }
 void createControls(){
  dpi=GetDpiForWindow(main);createFonts();
  static constexpr const wchar_t* navNames[]={L"&Overview",L"&History and insights",L"&Settings",L"&About"};
  static constexpr const wchar_t* toolNames[]={L"Overview",L"History and insights",L"Settings",L"About"};
  navTooltip=CreateWindowExW(WS_EX_TOOLWINDOW,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
    CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,main,nullptr,instance,nullptr);
  for(int i=0;i<int(nav.size());++i){nav[i]=CreateWindowExW(0,L"BUTTON",navNames[i],WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_RADIOBUTTON|BS_PUSHLIKE|(i==0?WS_GROUP:0),0,0,0,0,main,reinterpret_cast<HMENU>(static_cast<INT_PTR>(NAV_TIMER+i)),instance,nullptr);update_accessibility::attachButton(nav[i]);if(!SetWindowSubclass(nav[i],sidebarFocusProc,2,reinterpret_cast<DWORD_PTR>(this)))throw std::runtime_error("Could not configure sidebar keyboard focus");SendMessageW(nav[i],WM_SETFONT,reinterpret_cast<WPARAM>(tabFont),TRUE);}
  if(navTooltip)for(int i=0;i<int(nav.size());++i){
   TOOLINFOW tool{};
   tool.cbSize=sizeof(tool);tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;tool.hwnd=main;
   tool.uId=reinterpret_cast<UINT_PTR>(nav[i]);tool.lpszText=const_cast<LPWSTR>(toolNames[i]);
   SendMessageW(navTooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool));
  }
  control(L"STATIC",L"",SS_CENTER|SS_NOPREFIX,TIMER_STATE,0);control(L"STATIC",L"Next eye break",SS_CENTER|SS_CENTERIMAGE|SS_ENDELLIPSIS,COUNT_CAPTION,0);control(L"STATIC",L"20:00",SS_CENTER|SS_CENTERIMAGE|SS_ENDELLIPSIS,COUNTDOWN,0);
  control(L"BUTTON",L"Take a break now",BS_DEFPUSHBUTTON,TAKE_BREAK,0);control(L"BUTTON",L"Pause",BS_PUSHBUTTON,PAUSE,0);control(L"BUTTON",L"Reset",BS_PUSHBUTTON,RESET,0);
  SetWindowSubclass(find(COUNTDOWN),timerLabelProc,1,0);
  SetWindowSubclass(find(TIMER_STATE),timerLabelProc,1,0);
  createOverview();
  SetWindowSubclass(find(OVERVIEW_TITLE),headingTextProc,1,0);
  pageHeading=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|SS_LEFT|SS_NOPREFIX|SS_CENTERIMAGE,
    0,0,1,1,main,nullptr,instance,nullptr);
  if(!pageHeading)throw std::runtime_error("Page heading unavailable");
  SetWindowSubclass(pageHeading,headingTextProc,1,0);
  refreshOverviewToday();
  checkbox(L"Save history on this device",HISTORY_TOGGLE,1,settings.history,main);control(L"BUTTON",L"Clear history",BS_PUSHBUTTON,CLEAR_HISTORY,1);
  {const wchar_t*names[SECTION_COUNT]={L"Intervals",L"Schedule",L"Alarm",L"Reminders",L"General",L"About"};
   for(int i=0;i<SECTION_COUNT;++i){sectionNav[i]=CreateWindowExW(0,L"BUTTON",names[i],WS_CHILD|WS_TABSTOP|BS_AUTORADIOBUTTON|BS_PUSHLIKE|(i==0?WS_GROUP:0),0,0,0,0,main,reinterpret_cast<HMENU>(static_cast<INT_PTR>(SECTION_BASE+i)),instance,nullptr);update_accessibility::attachButton(sectionNav[i]);SendMessageW(sectionNav[i],WM_SETFONT,reinterpret_cast<WPARAM>(smallFont),TRUE);}
   sectionPicker=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_GROUP|WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST,
    0,0,1,1,main,reinterpret_cast<HMENU>(static_cast<INT_PTR>(SECTION_PICKER)),instance,nullptr);
   if(!sectionPicker)throw std::runtime_error("Settings category picker unavailable");
   SetWindowSubclass(sectionPicker,comboFaceProc,1,0);
   update_accessibility::attach(sectionPicker,update_accessibility::Kind::NamedComboBox,false,L"Settings category");
   SendMessageW(sectionPicker,WM_SETFONT,reinterpret_cast<WPARAM>(normalFont),FALSE);
   for(int i=0;i<SECTION_COUNT-1;++i)SendMessageW(sectionPicker,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(names[i]));
  }
  settingsPane=CreateWindowExW(WS_EX_CONTROLPARENT,L"EyeBreakReminder.Settings",L"Settings",WS_CHILD|WS_VSCROLL|WS_CLIPCHILDREN|WS_GROUP,0,0,1,1,main,nullptr,instance,nullptr);buildSettings();selectSection(0);switchPage(0);
 }
 // Sidebar selection follows the committed page. Arrow keys move focus and request a destination.
 bool handleSidebarArrow(const MSG& message){
  if(message.message!=WM_KEYDOWN||message.wParam<VK_LEFT||message.wParam>VK_DOWN)return false;
  const auto from=std::find(nav.begin(),nav.end(),message.hwnd);
  if(from==nav.end())return false;
  const int count=int(nav.size());
  const int step=message.wParam==VK_LEFT||message.wParam==VK_UP?-1:1;
  const int next=(int(from-nav.begin())+step+count)%count;
  SetFocus(nav[next]);
  command(NAV_TIMER+next,BN_CLICKED);
  return true;
 }
 int navigationSelection()const{return page==2&&settingsSection==SECTION_COUNT-1?3:page;}
 void updateNavigationSelection(){
  const int selected=navigationSelection();
  for(int i=0;i<int(nav.size());++i){
   const auto checked=i==selected?BST_CHECKED:BST_UNCHECKED;
   if(SendMessageW(nav[i],BM_GETCHECK,0,0)!=checked){
    SendMessageW(nav[i],BM_SETCHECK,checked,0);
    InvalidateRect(nav[i],nullptr,TRUE);
   }
  }
 }
 // Each Settings category retains its own scroll position.
 void selectSection(int index,bool relayout=true){
  const int section=std::clamp(index,0,SECTION_COUNT-1);
  if(section!=settingsSection){
   if(!restoreSectionScroll)settingsScrollDips[settingsSection]=settingsScroller.position()*96.0/dpi;
   settingsSection=section;
   restoreSectionScroll=true;
   settingsScroller.jump(0);
  }
  if(settingsSection!=SECTION_COUNT-1){
   previousSettingsSection=settingsSection;
   SendMessageW(sectionPicker,CB_SETCURSEL,settingsSection,0);
  }
  for(int i=0;i<SECTION_COUNT;++i){SendMessageW(sectionNav[i],BM_SETCHECK,i==settingsSection?BST_CHECKED:BST_UNCHECKED,0);InvalidateRect(sectionNav[i],nullptr,TRUE);}
  if(relayout){
#ifdef EYEBREAK_WEBVIEW2
   if(page==2)publishWebContent();
   if(!pagePresentation)updateNavigationSelection();
#else
   updateNavigationSelection();
#endif
   if(page==2)layout();
  }
 }
 void ensureDashboard(){
  if(!dashboardWindow){
   dashboardCreate();
   SetWindowPos(dashboardWindow,nav.back(),0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
  }
 }
 void switchPage(int next,int section=-1){
#ifdef EYEBREAK_WEBVIEW2
  if(section<0) section=settingsSection;
  if(pagePresentation){
   queuedPage=next;
   queuedSection=section;
   return;
  }
  if(page==next&&settingsSection==section&&IsWindowVisible(main))return;
  beginPagePresentation();
#endif
  commitPage(next,section);
 }
 void commitPage(int next,int section){
  if(section>=0)selectSection(section,false);
  page=next;
  if(page==1)ensureDashboard();
#ifdef EYEBREAK_WEBVIEW2
  if(page==1)dashboardRefresh();
#endif
  settleScroll();
#ifdef EYEBREAK_WEBVIEW2
  if(!pagePresentation)updateNavigationSelection();
#else
  updateNavigationSelection();
#endif
  for(auto&c:controls)if(c.page!=2)ShowWindow(c.handle,c.page==page?SW_SHOW:SW_HIDE);
  if(page==0){
   if(overviewDay!=localTime(utc()).day)refreshOverviewToday();
   updateAccessibleTimer();
  }
#ifndef EYEBREAK_WEBVIEW2
  ShowWindow(settingsPane,page==2?SW_SHOW:SW_HIDE);
  if(dashboardWindow)ShowWindow(dashboardWindow,page==1?SW_SHOW:SW_HIDE);
  if(page==1)dashboardRefresh();
#endif
  layout();
#ifdef EYEBREAK_WEBVIEW2
  if(pagePresentation){
   if(page==0||mainWebFailed)endPagePresentation();
   else publishWebSurface();
  }else publishWebContent();
#endif
  updateRenderTimer();
 }
 void layout(){
  if(!main||!settingsPane)return;
  std::vector<Placement> moves;
  auto move=[&](HWND window,int x,int y,int w,int h){if(window)moves.push_back({window,x,y,std::max(1,w),std::max(1,h)});};
  RECT client{};
  GetClientRect(main,&client);
  const int w=client.right,h=client.bottom,gap=px(12),bh=px(std::max(36.0,25.0*textScale));
  const Column col=pageColumn(w);
  const int rail=railWidth(w);
  const int navGap=px(5);
  const int row=std::min(tabHeight(),std::max(px(31),(h-px(52)-3*navGap)/4));
  const int navTop=std::clamp(h-4*row-3*navGap-px(12),px(46),px(62));
  for(int i=0;i<int(nav.size());++i)
   move(nav[i],px(8),i==3?std::max(navTop+3*(row+navGap),h-row-px(12)):navTop+i*(row+navGap),rail-px(16),row);
  if(navTooltip)SendMessageW(navTooltip,TTM_ACTIVATE,rail<=px(62)||
   (colors.systemContrast&&rail<px(214*std::min(textScale,1.65))),0);
  if(page==0)layoutOverview(w,h,bh,move);
  else{
   ShowWindow(overviewBar,SW_HIDE);
   const wchar_t* heading=page==1?L"History and insights":settingsSection==SECTION_COUNT-1?L"About":L"Settings";
   if(windowText(pageHeading)!=heading)SetWindowTextW(pageHeading,heading);
   SendMessageW(pageHeading,WM_SETFONT,reinterpret_cast<WPARAM>(titleFont),FALSE);
   move(pageHeading,col.x,px(12),col.width,pageContentTop()-px(18));
  }
  ShowWindow(pageHeading,page==0?SW_HIDE:SW_SHOW);
  if(page==1){
   const int footerTop=h-px(12)-bh;
   const int clearWidth=std::max(px(116),measureWidth(find(CLEAR_HISTORY),L"Clear history")+px(32));
   const int saveWidth=measureWidth(find(HISTORY_TOGGLE),L"Save history on this device")+px(36);
   const bool stack=clearWidth+saveWidth+gap>col.width;
   const int controlsTop=stack?footerTop-bh-px(4):footerTop;
   dashboardLayout(col.x,pageContentTop(),col.width,std::max(px(40),controlsTop-pageContentTop()-px(8)));
   move(find(HISTORY_TOGGLE),col.x,controlsTop,stack?col.width:col.width-clearWidth-gap,bh);
   move(find(CLEAR_HISTORY),col.x+col.width-clearWidth,footerTop,clearWidth,bh);
  }
  const bool settingsVisible=page==2&&settingsSection!=SECTION_COUNT-1;
  bool compactSections=false;
  int paneTop=pageContentTop();
  if(settingsVisible){
   const int pillHeightNow=pillHeight(),pillGap=px(4);
   std::vector<int> natural;
   for(int i=0;i<SECTION_COUNT-1;++i)
    natural.push_back(std::min(col.width,measureWidth(sectionNav[i],windowText(sectionNav[i]))+px(22)));
   const auto segments=geometry::segmentRows(natural,col.x,col.width,pillGap,px(40));
   const int rows=segments.back().row+1;
   const int pillBottom=paneTop+rows*(pillHeightNow+pillGap)-pillGap;
   compactSections=h-pillBottom<px(100)&&rows>1;
   if(compactSections){
    sizeSettingsCombo(sectionPicker);
    move(sectionPicker,col.x,paneTop,col.width,fieldHeight()+px(160));
    paneTop+=fieldHeight()+px(8);
   }else{
    for(const auto& segment:segments)
     move(sectionNav[segment.index],segment.x,paneTop+segment.row*(pillHeightNow+pillGap),segment.width,pillHeightNow);
    paneTop=pillBottom+px(8);
   }
  }
  const HWND sectionFocus=GetFocus();
  const bool hadSectionFocus=std::find(sectionNav.begin(),sectionNav.end(),sectionFocus)!=sectionNav.end();
  ShowWindow(sectionPicker,compactSections?SW_SHOWNA:SW_HIDE);
  for(int i=0;i<SECTION_COUNT;++i)
   ShowWindow(sectionNav[i],settingsVisible&&!compactSections&&i<SECTION_COUNT-1?SW_SHOWNA:SW_HIDE);
  if(compactSections&&hadSectionFocus)SetFocus(sectionPicker);
  if(settingsVisible&&!compactSections&&sectionFocus==sectionPicker)SetFocus(sectionNav[settingsSection]);
  if(page==2)move(settingsPane,col.x,paneTop,col.width,std::max(1,h-paneTop-px(12)));
  moveAll(moves,true);
#ifdef EYEBREAK_WEBVIEW2
  queueSidebarPaint();
  if(page!=0)openMainWeb();
  showWebSurface(page==2?settingsPane:page==1?dashboardWindow:nullptr);
  queueWebRefresh();
#endif
  if(page==2)layoutSettings();
  InvalidateRect(main,nullptr,FALSE);
 }
 // Computes content-space geometry once per layout; scrolling only re-applies the offset (positionSettings).
 std::vector<RECT> settingsCards;
 RECT settingsHeadingIcon{};
 geometry::Form layoutSettingsCards(const std::vector<geometry::FormItem>& form,int width){
  geometry::Form result;
  result.boxes.resize(form.size());
  settingsCards.clear();
  settingsHeadingIcon={};
  if(settingsSection==INTERVALS_SECTION)width=std::min(width,px(556+80*(textScale-1)));
  const int outer=px(4),inner=px(16),cardWidth=width-outer*2;
  int top=px(4);
  for(std::size_t first=0;first<form.size();){
   if(form[first].kind==Kind::Heading){
    const bool leading=first==0&&settingsSection!=SECTION_COUNT-1;
    const int offset=px(leading?32:4),iconSize=px(20);
    const int height=std::max(leading?iconSize:0,form[first].textHeight(cardWidth-offset)+px(4));
    if(leading)settingsHeadingIcon={outer+px(4),top+(height-iconSize)/2,outer+px(4)+iconSize,top+(height+iconSize)/2};
    result.boxes[first++]={outer+offset,top,cardWidth-offset,height,0};
    top+=height+px(8);
   }
   std::size_t end=first;
   while(end<form.size()&&form[end].kind!=Kind::Heading)++end;
   if(first==end)continue;
   const std::vector<geometry::FormItem> group(form.begin()+first,form.begin()+end);
   auto card=geometry::layoutForm(group,cardWidth-inner*2,outer+inner,int(dpi),textScale);
   for(std::size_t i=0;i<card.boxes.size();++i){
    auto box=card.boxes[i];
    box.y+=top+px(10);
    result.boxes[first+i]=box;
   }
   const int bottom=top+card.height+px(26);
   settingsCards.push_back({outer,top,width-outer,bottom});
   top=bottom+px(20);
   first=end;
  }
  result.height=top;
  return result;
 }
 void layoutSettings(){
  if(!settingsPane)return;
#ifdef EYEBREAK_WEBVIEW2
  if(mainWeb.ready()){queueWebRefresh();return;}
#endif
  RECT paneWindow{},pane{};GetWindowRect(settingsPane,&paneWindow);GetClientRect(settingsPane,&pane);
  const int shellWidth=int(paneWindow.right-paneWindow.left);
  std::vector<Control*> items;
  for(auto&c:controls)if(c.page==2){bool inSection=c.section==settingsSection;ShowWindow(c.handle,inSection?SW_SHOW:SW_HIDE);if(c.buddySpin)ShowWindow(c.buddySpin,inSection?SW_SHOW:SW_HIDE);if(inSection)items.push_back(&c);}
  std::vector<geometry::FormItem> form;
  for(auto*item:items){geometry::FormItem f;f.kind=item->kind;std::wstring text=windowText(item->handle);bool accentSwatch=item->id==WORK_ACCENT_SWATCH||item->id==BREAK_ACCENT_SWATCH;f.textWidth=measureWidth(accentSwatch?settingsPane:item->handle,text,accentSwatch?normalFont:nullptr);
   const int switchPadding=item->kind==Kind::Check&&!colors.contrast?px(18):0;
   f.textHeight=[this,handle=item->handle,text,switchPadding](int width){return measureHeight(handle,text,width-switchPadding);};f.sameRow=item->sameRow;f.indent=item->indent;f.spin=item->buddySpin!=nullptr;f.keep=item->keep;
   // Inline rows: time fields fit "00:00" plus their margins and frame, buttons fit their caption, labels their text.
   if(f.kind==Kind::Inline){wchar_t cls[16]{};GetClassNameW(item->handle,cls,16);if(item->id==ABOUT_ICON)f.width=px(48);else if(item->id==TRAY_PREVIEW){f.width=px(204);f.textHeight=[this](int){return px(68);};}else if(_wcsicmp(cls,L"Edit")==0)f.width=measureWidth(item->handle,L"00:00")+px(30);else if(accentSwatch)f.width=std::max(px(106),f.textWidth+px(36));else if(_wcsicmp(cls,L"Button")==0)f.width=std::max(px(76),f.textWidth+px(32));else f.width=f.textWidth+px(2);}
   if(f.kind==Kind::Field&&!f.spin){wchar_t cls[16]{};GetClassNameW(item->handle,cls,16);if(_wcsicmp(cls,L"ComboBox")==0)sizeSettingsCombo(item->handle);}
   form.push_back(std::move(f));}
  // Pass 1 lays the form out across the whole shell. Only if it is taller than the viewport does a scroll bar appear (inside the
  // shell, at its right edge) and the form is laid out again in the narrower client area. A taller form can never need less, so
  // there is no flip-flop.
  auto placed=layoutSettingsCards(form,std::max(px(200),shellWidth));
  int y=placed.height;
  {SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE,0,std::max(0,y-1),UINT(std::max(1L,pane.bottom)),0,0};SetScrollInfo(settingsPane,SB_VERT,&info,TRUE);}
  RECT afterBar{};GetClientRect(settingsPane,&afterBar);
  if(afterBar.right!=shellWidth){placed=layoutSettingsCards(form,std::max(px(200),int(afterBar.right)));y=placed.height;}
  for(std::size_t i=0;i<items.size();++i){auto&c=*items[i];auto&b=placed.boxes[i];c.x=b.x;c.y=b.y;c.w=b.w;c.h=b.h;c.rowHeight=b.h;c.spinWidth=b.spinWidth;}
  settingsItems.clear();
  for(const auto& c:controls)if(c.page==2&&c.section==settingsSection){
   settingsItems.push_back({c.handle,c.x,c.y,c.w,c.h});
   if(c.buddySpin)settingsItems.push_back({c.buddySpin,c.x+c.w,c.y,c.spinWidth,c.rowHeight});
  }
  settingsHeight=y;
  settingsScroller.setRange(std::max(0,settingsHeight-int(pane.bottom)));
  if(restoreSectionScroll){
   settingsScroller.jump(settingsScrollDips[settingsSection]*dpi/96.0);
   restoreSectionScroll=false;
  }
  positionSettings(true);
 }
 // Moves every settings control to its cached position minus the scroll offset in one batch and syncs the scroll bar.
 void positionSettings(bool force=false){
  if(!settingsPane)return;
  int offset=settingsScroller.pixel();if(!force&&offset==settingsApplied)return;settingsApplied=offset;
  if(force){
   moveAll(settingsItems,true,offset);
   RECT pane{};GetClientRect(settingsPane,&pane);
   SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,std::max(0,settingsHeight-1),UINT(std::max(1L,pane.bottom)),offset,0};
   SetScrollInfo(settingsPane,SB_VERT,&info,TRUE);
   InvalidateRect(settingsPane,nullptr,FALSE);
   return;
  }
  // Place all children before queuing one redraw of the viewport and scrollbar.
  // Discard saved pixels from the old offset to avoid stale copies between rows.
  moveAll(settingsItems,true,offset,true,SWP_NOREDRAW);
  SetScrollPos(settingsPane,SB_VERT,offset,FALSE);
  RedrawWindow(settingsPane,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_FRAME|RDW_ALLCHILDREN);
 }
 // `fresh` = a real layout change (size or position changed): the windows are repainted completely at their new places. Scrolling passes
 // keep the cheaper copy-bits behaviour.
 static void moveAll(const std::vector<Placement>&items,bool fresh=false,int offset=0,bool positionOnly=false,UINT extraFlags=0){
  if(items.empty())return;
  const UINT flags=extraFlags|SWP_NOZORDER|SWP_NOACTIVATE|(fresh?SWP_NOCOPYBITS:0)|(positionOnly?SWP_NOSIZE:0);
  HDWP batch=BeginDeferWindowPos(int(items.size()));
  for(const auto& i:items){if(!batch)break;batch=DeferWindowPos(batch,i.handle,nullptr,i.x,i.y-offset,i.w,i.h,flags);}
  if(batch&&EndDeferWindowPos(batch))return;
  for(const auto& i:items)SetWindowPos(i.handle,nullptr,i.x,i.y-offset,i.w,i.h,flags);
 }
 static bool animationsOn(){BOOL on=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&on,0);return on!=FALSE;}
 // Windows' "lines per wheel notch" setting; WHEEL_PAGESCROLL means one page per notch.
 static double wheelAmount(double pageAmount,double unit){UINT lines=3;SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);return lines==WHEEL_PAGESCROLL?pageAmount:double(lines)*unit;}
 // Fractional wheel input and precision touchpad input already provide intermediate positions.
 static bool animateWheel(int delta){
  INPUT_MESSAGE_SOURCE source{};
  if(delta%WHEEL_DELTA!=0)return false;
  if(GetCurrentInputMessageSource(&source)&&
     (source.deviceType==IMDT_TOUCHPAD||source.deviceType==IMDT_TOUCH))return false;
  return animationsOn();
 }
 static bool scrollVisible(HWND window){
  return window&&IsWindowVisible(window)&&!IsIconic(GetAncestor(window,GA_ROOT));
 }
 void startScroll(){
  if(scrollTimer||!main)return;
  scrollClock=std::chrono::steady_clock::now();
  // Only the active scroll timer opts out of system timer coalescing.
  scrollTimer=SetCoalescableTimer(main,SCROLL,16,nullptr,TIMERV_NO_COALESCING)!=0;
  if(!scrollTimer)settleScroll();
 }
 void rescalePageScroll(double ratio){
  settingsScroller.rescale(ratio);
  overviewScroll.rescale(ratio);
  dashboardScroller.rescale(ratio);
 }
 // No frame work is scheduled once all visible viewports have settled.
 void stepScroll(){
  const auto now=std::chrono::steady_clock::now();
  const double elapsed=std::chrono::duration<double>(now-scrollClock).count();
  scrollClock=now;
  bool more=false;
  const bool animate=animationsOn();
  auto frame=[&](ScrollModel& model,HWND window,auto position){
   if(!model.animating())return;
   if(!scrollVisible(window)){model.jump(model.position());return;}
   if(animate)more=model.step(elapsed)||more;
   else model.finish();
   position();
  };
  frame(settingsScroller,settingsPane,[&]{positionSettings();});
  frame(breakScroller,breakWindow,[&]{positionBreak();});
  frame(overviewScroll,page==0?main:nullptr,[&]{positionOverviewScroll();});
  frame(dashboardScroller,dashboardWindow,[&]{dashboardPosition();});
  frame(calendar.scroller,calendar.window,[&]{positionCalendar();});
  if(!more){KillTimer(main,SCROLL);scrollTimer=false;}
 }
 void settleScroll(){
  settingsScroller.finish();positionSettings();
  breakScroller.finish();positionBreak();
  overviewScroll.finish();if(page==0)positionOverviewScroll();
  dashboardScroller.finish();if(page==1)dashboardPosition();
  calendar.scroller.finish();positionCalendar();
  if(scrollTimer){KillTimer(main,SCROLL);scrollTimer=false;}
 }
 void settingsMoved(){positionSettings();if(settingsScroller.animating())startScroll();}
 void breakMoved(){positionBreak();if(breakScroller.animating())startScroll();}
 // Native scrollbar dragging follows the pointer immediately.
 bool barScroll(ScrollModel&model,HWND hwnd,WORD code,int line,int bar=SB_VERT){
  SCROLLINFO info{sizeof(info),SIF_PAGE|SIF_TRACKPOS,0,0,0,0,0};
  if(!GetScrollInfo(hwnd,bar,&info))return false;
  const bool animate=animationsOn();
  switch(code){
   case SB_LINEUP:model.scrollBy(-line,animate);break;
   case SB_LINEDOWN:model.scrollBy(line,animate);break;
   case SB_PAGEUP:model.scrollBy(-double(info.nPage),animate);break;
   case SB_PAGEDOWN:model.scrollBy(double(info.nPage),animate);break;
   case SB_TOP:model.jump(0);break;
   case SB_BOTTOM:model.jump(model.maximum());break;
   case SB_THUMBTRACK:case SB_THUMBPOSITION:model.jump(info.nTrackPos);break;
   default:return false;
  }
  return true;
 }
 void wheelSettings(int delta){
  RECT r{};GetClientRect(settingsPane,&r);
  settingsScroller.wheel(delta,wheelAmount(r.bottom*0.9,px(20)),animateWheel(delta));
  settingsMoved();
 }
 void wheelBreak(int delta){
  if(!breakWindow)return;
  RECT r{};GetClientRect(breakWindow,&r);
  const int unit=MulDiv(20,int(GetDpiForWindow(breakWindow)),96);
  breakScroller.wheel(delta,wheelAmount(r.bottom*0.9,unit),animateWheel(delta));
  breakMoved();
 }
 // True when the wheel message was consumed. Windows delivers wheel input to the focused window, so the target is chosen by
 // pointer position; an open drop-down list keeps its own wheel handling.
 bool handleWheel(const MSG&m){
  int delta=GET_WHEEL_DELTA_WPARAM(m.wParam);
  if(!delta||!m.hwnd)return false;
  wchar_t name[32]{};GetClassNameW(m.hwnd,name,32);
  if(_wcsicmp(name,L"ComboBox")==0&&SendMessageW(m.hwnd,CB_GETDROPPEDSTATE,0,0))return false;
  const POINT point{GET_X_LPARAM(m.lParam),GET_Y_LPARAM(m.lParam)};
  auto over=[&](HWND window){RECT r{};return scrollVisible(window)&&GetWindowRect(window,&r)&&PtInRect(&r,point);};
  if((_wcsicmp(name,TRACKBAR_CLASSW)==0||_wcsicmp(name,UPDOWN_CLASSW)==0)&&over(m.hwnd))return false;
  if(breakWindow&&(m.hwnd==breakWindow||IsChild(breakWindow,m.hwnd))){wheelBreak(delta);return true;}
  if(m.hwnd!=main&&!IsChild(main,m.hwnd))return false;
  if(page==2&&over(settingsPane)){wheelSettings(delta);return true;}
  if(page==1&&over(dashboardWindow)){dashboardWheel(delta);return true;}
  if(page==0&&overviewMaximum>0&&over(main)){
   overviewScroll.wheel(delta,wheelAmount(overviewViewport*.9,px(22)),animateWheel(delta));
   positionOverviewScroll();if(overviewScroll.animating())startScroll();return true;
  }
  return false;
 }
 static std::optional<WORD> scrollKey(const MSG& m){
  if(m.message!=WM_KEYDOWN||!m.hwnd||GetKeyState(VK_SHIFT)<0||
     GetKeyState(VK_CONTROL)<0||GetKeyState(VK_MENU)<0)return {};
  switch(m.wParam){
   case VK_PRIOR:case VK_NEXT:case VK_HOME:case VK_END:break;
   default:return {};
  }
  wchar_t name[32]{};GetClassNameW(m.hwnd,name,32);
  if(_wcsicmp(name,L"Edit")==0||_wcsicmp(name,L"ComboBox")==0||
     _wcsicmp(name,WC_LISTVIEWW)==0||_wcsicmp(name,TRACKBAR_CLASSW)==0||
     _wcsicmp(name,UPDOWN_CLASSW)==0||_wcsicmp(name,L"ScrollBar")==0)return {};
  switch(m.wParam){
   case VK_PRIOR:return SB_PAGEUP;
   case VK_NEXT:return SB_PAGEDOWN;
   case VK_HOME:return SB_TOP;
   default:return SB_BOTTOM;
  }
 }
 bool handleScrollKey(const MSG& m){
  auto code=scrollKey(m);
  if(!code)return false;
  if(breakWindow&&GetAncestor(m.hwnd,GA_ROOT)==breakWindow&&breakScroller.maximum()>0){
   SendMessageW(breakWindow,WM_VSCROLL,*code,0);return true;
  }
  if(GetAncestor(m.hwnd,GA_ROOT)!=main)return false;
  if(page==2&&IsWindowVisible(settingsPane)&&settingsScroller.maximum()>0)SendMessageW(settingsPane,WM_VSCROLL,*code,0);
  else if(page==1&&IsWindowVisible(dashboardWindow)&&dashboardScroller.maximum()>0)SendMessageW(dashboardWindow,WM_VSCROLL,*code,0);
  else if(page==0&&overviewScroll.maximum()>0)scrollOverview(*code);
  else return false;
  return true;
 }
 // Focus traversal brings the destination into view immediately.
 void ensureFocused(HWND h){
  if(page==0){ensureOverviewVisible(h);return;}
  if(page!=2||!h||!settingsPane)return;
  RECT client{};GetClientRect(settingsPane,&client);
  for(auto&c:controls)if(c.page==2&&(c.handle==h||c.buddySpin==h||IsChild(c.handle,h))){
   double top=c.y-px(8),bottom=c.y+c.rowHeight+px(8),view=client.bottom;
   if(top<settingsScroller.position()||top<settingsScroller.target())settingsScroller.jump(top);
   else if(bottom>settingsScroller.position()+view||bottom>settingsScroller.target()+view)
    settingsScroller.jump(std::min(top,bottom-view));
   else return;
   settingsMoved();return;}
 }
 void ensureBreakVisible(HWND h){
  if(!breakWindow||!h||!IsChild(breakWindow,h))return;
  RECT client{};GetClientRect(breakWindow,&client);int margin=MulDiv(8,int(GetDpiForWindow(breakWindow)),96);
  for(auto&i:breakItems)if(i.handle==h){
   double top=i.y-margin,bottom=i.y+i.h+margin,view=client.bottom;
   if(top<breakScroller.position()||top<breakScroller.target())breakScroller.jump(top);
   else if(bottom>breakScroller.position()+view||bottom>breakScroller.target()+view)
    breakScroller.jump(std::min(top,bottom-view));
   else return;
   breakMoved();return;}
 }
 void text(HDC dc,const std::wstring&str,RECT area,HFONT font,COLORREF color,UINT flags=DT_LEFT|DT_WORDBREAK){SelectObject(dc,font);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);DrawTextW(dc,str.c_str(),int(str.size()),&area,flags);}
 std::wstring overviewSchedule() const {
  return L"Your schedule · "+std::to_wstring(settings.workMinutes)+L" min work · "+
   std::to_wstring(settings.breakSeconds)+L" sec rest";
 }
 static constexpr auto overviewAdvice=L"20-20-20 · Every 20 min, look 20 ft away for 20 sec.";
 double minimumTimerLogicalHeight() const {return 365+91*std::min(textScale,1.5);}
 static RECT fitMainBounds(RECT bounds,const RECT&work){
  const LONG width=std::clamp(bounds.right-bounds.left,1L,std::max(1L,work.right-work.left));
  const LONG height=std::clamp(bounds.bottom-bounds.top,1L,std::max(1L,work.bottom-work.top));
  const LONG x=std::clamp(bounds.left,work.left,std::max(work.left,work.right-width));
  const LONG y=std::clamp(bounds.top,work.top,std::max(work.top,work.bottom-height));
  return {x,y,x+width,y+height};
 }
 RECT ringBounds() const {
  const auto& ring=overview.ring;
  return {ring.left,ring.top,ring.left+ring.diameter,ring.top+ring.diameter};
 }
 void paintOverviewRing(HDC dc,const TimerGeometry& ring) const {
  Gdiplus::Graphics graphics(dc);
  graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias8x8);
  drawTimerRing(graphics,ring,timerPresentation.progress);
 }
 bool paintRingUpdate(HDC target,const RECT& invalid){
  const RECT ringRect=ringBounds();
  RECT overlap{};
  if(!IntersectRect(&overlap,&invalid,&ringRect)||!EqualRect(&overlap,&invalid))return false;
  const int width=invalid.right-invalid.left,height=invalid.bottom-invalid.top;
  HDC buffer=ringBuffer.acquire(target,width,height);
  if(!buffer){
   FillRect(target,&invalid,formCardBrush);
   paintOverviewRing(target,overview.ring);
   return true;
  }
  RECT local{0,0,width,height};
  FillRect(buffer,&local,formCardBrush);
  auto ring=overview.ring;
  ring.ringX-=invalid.left;
  ring.ringY-=invalid.top;
  paintOverviewRing(buffer,ring);
  BitBlt(target,invalid.left,invalid.top,width,height,buffer,0,0,SRCCOPY);
  return true;
 }
 void paintBreakPresentation(HDC dc,RECT client){
  if(breakItems.empty())return;
  const int dpiNow=int(GetDpiForWindow(breakWindow));
  const auto dp=[&](int n){return MulDiv(n,dpiNow,96);};
  const int scroll=breakScroller.pixel();
  const auto& first=breakItems.front();
  const int cardWidth=settings.mode==2?std::min(int(client.right)-2*dp(12),first.w+2*dp(28)):int(client.right)-2*dp(12);
  const int cardX=(client.right-cardWidth)/2;
  RECT card{cardX,first.y-dp(16)-scroll,cardX+cardWidth,breakHeight-dp(12)-scroll};
  paintCard(dc,card,UINT(dpiNow));
  const auto& countdown=breakItems[2];
  const int width=std::min(countdown.w,dp(196));
  RECT track{(client.right-width)/2,countdown.y+countdown.h+dp(1)-scroll,
   (client.right+width)/2,countdown.y+countdown.h+dp(8)-scroll};
  Gdiplus::Graphics graphics(dc);
  graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  const auto progress=std::clamp(timerPresentation.progress,0.0,1.0);
  Gdiplus::SolidBrush base(fluent::color(cardBorderColor()));
  Gdiplus::SolidBrush fill(fluent::color(colors.contrast?activeAccent():
   nativeColor(theme::readableAccentText(themeColor(activeAccent()),themeColor(formCardColor()),3.0))));
  const float x=float(track.left),y=float(track.top),h=float(track.bottom-track.top);
  Gdiplus::GraphicsPath background;
  roundedRect(background,x,y,float(width),h,h);
  graphics.FillPath(&base,&background);
  if(progress>0){
   Gdiplus::GraphicsPath active;
   roundedRect(active,x,y,float(width*progress),h,h);
   graphics.FillPath(&fill,&active);
  }
 }
 void paintSidebar(HDC dc,const RECT& rail){
  HBRUSH railBrush=CreateSolidBrush(sidebarColor());
  FillRect(dc,&rail,railBrush);
  DeleteObject(railBrush);
  RECT divider{rail.right-1,0,rail.right,rail.bottom};
  HBRUSH edge=CreateSolidBrush(cardBorderColor());
  FillRect(dc,&divider,edge);
  DeleteObject(edge);
  fluent::appMark(dc,float(px(17)),float(px(16)),26.0f*float(dpi)/96.0f);
  if(rail.right>px(76)){
   RECT brand{px(51),px(13),rail.right-px(8),px(50)};
   text(dc,L"Eye Break\nReminder",brand,smallFont,colors.foreground);
  }
 }
 void paint(HWND hwnd,bool isBreak){
  PAINTSTRUCT ps{};
  HDC target=BeginPaint(hwnd,&ps);
  RECT client{};
  GetClientRect(hwnd,&client);
  const int width=ps.rcPaint.right-ps.rcPaint.left,height=ps.rcPaint.bottom-ps.rcPaint.top;
  if(width<=0||height<=0){EndPaint(hwnd,&ps);return;}
  if(!isBreak&&page==0&&paintRingUpdate(target,ps.rcPaint)){EndPaint(hwnd,&ps);return;}
  HDC dc=CreateCompatibleDC(target);
  HBITMAP bitmap=dc?CreateCompatibleBitmap(target,client.right,client.bottom):nullptr;
  HGDIOBJ previous=bitmap?SelectObject(dc,bitmap):nullptr;
  if(!bitmap){if(dc)DeleteDC(dc);dc=target;}
  if(bitmap)IntersectClipRect(dc,ps.rcPaint.left,ps.rcPaint.top,ps.rcPaint.right,ps.rcPaint.bottom);
  FillRect(dc,&ps.rcPaint,backgroundBrush);
  if(isBreak){
   paintBreakPresentation(dc,client);
  }else{
   paintSidebar(dc,{0,0,railWidth(client.right),client.bottom});
   if(page==0){
    paintCard(dc,overview.timer);
    paintCard(dc,overview.today);
    paintCard(dc,overview.reminders);
    paintOverviewRing(dc,overview.ring);
    paintOverviewDetails(dc);
   }
  }
  if(bitmap){
   BitBlt(target,ps.rcPaint.left,ps.rcPaint.top,width,height,dc,ps.rcPaint.left,ps.rcPaint.top,SRCCOPY);
   SelectObject(dc,previous);
   DeleteObject(bitmap);
   DeleteDC(dc);
  }
  EndPaint(hwnd,&ps);
 }
 // "today at 17:00", "tomorrow at 09:00" or "Monday at 09:00", in the Windows local calendar.
 std::wstring scheduleTime(std::int64_t stamp){auto at=localTime(stamp),today=localTime(utc());std::wstring day=at.day==today.day?L"today":at.day==today.day+1?L"tomorrow":DAY_NAMES[at.weekday()];return day+L" at "+wide(formatClock(at.minute));}
 std::wstring scheduleStatus(){
  if(!settings.schedule.enabled)return L"The operating schedule is off. Reminders run whenever the timer is running.";
  if(!settings.schedule.anyDay())return L"No days are selected, so no automatic reminders will occur.";
  std::int64_t change=engine->scheduleBoundary();
  if(engine->scheduleOpen())return change?L"Active now. Operating hours end "+scheduleTime(change)+L".":std::wstring(L"Active now, around the clock.");
  return change?L"Outside operating hours. Next operating period: "+scheduleTime(change)+L".":std::wstring(L"Outside operating hours.");
 }
 const wchar_t* environmentalStatus(const Snapshot&s,bool tray=false)const{
  if(s.pending&&s.fullscreen)return tray?L"Reminder deferred — full-screen application":L"Deferred — full screen · Reminder pending";
  if(s.pending&&s.idle)return tray?L"Reminder pending — computer inactive":L"Pending — computer inactive";
  if(s.pending)return L"Break reminder pending";
  return s.idle?L"Paused — computer inactive":nullptr;
 }
 std::wstring stateText(const Snapshot&s){
  if(s.paused)return s.held?L"Paused — outside scheduled hours":L"Paused";
  if(s.phase==Phase::Break)return L"Taking an eye break";
  if(s.held){std::int64_t next=engine->scheduleBoundary();return next?L"Outside scheduled hours — next period "+scheduleTime(next):std::wstring(L"Outside scheduled hours");}
  if(auto status=environmentalStatus(s))return status;
  if(s.phase==Phase::Snooze)return L"Snoozed — next reminder below";
  return engine->scheduled()?L"Running — within scheduled hours":L"Running";
 }
 static const wchar_t* captionText(const Snapshot&s){return s.phase==Phase::Break?L"Break time remaining":s.held?L"On hold":L"Next eye break";}
  bool updateAccessibleTimer(){auto snap=engine->snapshot();refreshOverviewReminders(snap);
   const auto progress=snap.pending?std::min(0.985,snap.progress()):snap.progress();
   const auto kind=snap.paused?TimerStatus::Paused:snap.phase==Phase::Break?TimerStatus::Break:
    snap.held?TimerStatus::Schedule:snap.pending?TimerStatus::Deferred:snap.idle?TimerStatus::Idle:
    snap.phase==Phase::Snooze?TimerStatus::Snooze:TimerStatus::Running;
   TimerPresentation next{timeText(snap.remaining),captionText(snap),stateText(snap),progress,kind};
   bool changed=next.countdown!=timerPresentation.countdown||next.caption!=timerPresentation.caption||next.status!=timerPresentation.status||next.progress!=timerPresentation.progress;timerPresentation=std::move(next);
   auto set=[&](int id,const std::wstring&value){HWND h=find(id);if(!h)return;wchar_t old[160]{};GetWindowTextW(h,old,160);if(value!=old){SetWindowTextW(h,value.c_str());InvalidateRect(h,nullptr,FALSE);}};
   set(COUNTDOWN,timerPresentation.countdown);set(COUNT_CAPTION,timerPresentation.caption);set(TIMER_STATE,timerPresentation.status);return changed;}
  void refreshTimerDisplay(bool tickEngine=true){
   if(!engine||quitting)return;
   if(tickEngine)tickTimer();
   if(settings.trayAppearance!=0)updateTray();
   bool changed=updateAccessibleTimer();
   if(changed&&!hidden&&page==0){const RECT ring=ringBounds();InvalidateRect(main,&ring,FALSE);}
   if(const HWND reminder=breakWindow){
    if(HWND count=GetDlgItem(reminder,COUNTDOWN)){
     wchar_t previous[32]{};GetWindowTextW(count,previous,32);
     if(timerPresentation.countdown!=previous&&SetWindowTextW(count,timerPresentation.countdown.c_str())&&IsWindow(count))
      InvalidateRect(count,nullptr,FALSE);
     if(IsWindow(reminder))InvalidateRect(reminder,nullptr,FALSE);
    }
   }
  }
 void updateScheduleStatus(){HWND h=find(SCHEDULE_STATUS);if(!h)return;auto text=scheduleStatus();if(text==windowText(h))return;SetWindowTextW(h,text.c_str());if(page==2&&settingsSection==SCHEDULE_SECTION)layoutSettings();}
 // Wall-clock or time-zone change (announced by Windows, or found by the once-a-minute check): re-evaluate the schedule.
 void timeChanged(){if(!engine||quitting)return;tickTimer();schedule();updateAccessibleTimer();updateScheduleStatus();updateTray();updateHistory();if(!hidden&&page==0)InvalidateRect(main,nullptr,FALSE);}
 void updateHistory(){
  refreshOverviewToday();
  dashboardRefresh();
  refreshStatisticsCalendar();
 }
 void refreshHistoryDate(){
  const bool dashboardOpen=page==1&&!hidden;
  const bool overviewOpen=page==0&&!hidden;
  if(!dashboardOpen&&!overviewOpen&&!statisticsCalendarWindow())return;
  const auto now=localTime(utc());
  const int hour=now.minute/60;
  if(historyRefreshDay!=now.day){
   historyRefreshDay=now.day;
   updateHistory();
  }else if(dashboardOpen&&historyRefreshHour!=hour&&
           dashboardSummary.interval==insights::Interval::Hour&&dashboardSummary.dates.last==now.day){
   dashboardRefresh();
  }
  historyRefreshHour=hour;
 }
 std::int64_t historyRefreshDay=-1;
 int historyRefreshHour=-1;
 HICON originalTrayIcon()const{return smallIcon?smallIcon:icon;}
 void releaseTrayIcons(){
  if(trayDynamicIcon){DestroyIcon(trayDynamicIcon);trayDynamicIcon=nullptr;}
  if(trayPreviewNumber){DestroyIcon(trayPreviewNumber);trayPreviewNumber=nullptr;}
  if(trayPreviewRing){DestroyIcon(trayPreviewRing);trayPreviewRing=nullptr;}
  trayPreviewOriginalData.clear();trayPreviewNumberData.clear();trayPreviewRingData.clear();
  trayPreviewDpi=0;trayPreviewAccent=0;trayIconCache.clear();trayTooltipCache.clear();
 }
 void ensureTrayPreviewIcons(){
  const int currentDpi=int(GetDpiForWindow(settingsPane?settingsPane:main));
  if(trayPreviewDpi==currentDpi&&trayPreviewAccent==colors.workAccent&&trayPreviewNumber&&trayPreviewRing)return;
  if(trayPreviewNumber){DestroyIcon(trayPreviewNumber);trayPreviewNumber=nullptr;}
  if(trayPreviewRing){DestroyIcon(trayPreviewRing);trayPreviewRing=nullptr;}
  trayPreviewOriginalData.clear();trayPreviewNumberData.clear();trayPreviewRingData.clear();
  trayPreviewDpi=currentDpi;trayPreviewAccent=colors.workAccent;
  tray::Presentation sample;sample.state=tray::State::Running;sample.remaining=1200;sample.duration=1200;
  trayPreviewNumber=tray::createIcon(tray::Appearance::Numerical,sample,32,colors.workAccent,colors.breakAccent);
  trayPreviewRing=tray::createIcon(tray::Appearance::Circular,sample,32,colors.workAccent,colors.breakAccent);
 }
 bool paintTrayPreviews(DRAWITEMSTRUCT&item){
  if(item.CtlID!=TRAY_PREVIEW)return false;
  const RECT rect=item.rcItem;FillRect(item.hDC,&rect,formCardBrush);ensureTrayPreviewIcons();
  const HICON icons[]={originalTrayIcon(),trayPreviewNumber,trayPreviewRing};const wchar_t* labels[]={L"Original",L"20 min",L"Progress"};
  const int width=std::max(1,int(rect.right-rect.left)),cell=width/3;const int iconSize=std::min(px(28),int(rect.bottom-rect.top)-px(22));
  const int labelHeight=px(18);SetBkMode(item.hDC,TRANSPARENT);SetTextColor(item.hDC,colors.secondary);HFONT oldFont=static_cast<HFONT>(SelectObject(item.hDC,smallFont?smallFont:normalFont));
  for(int i=0;i<3;++i){const int x=rect.left+i*cell+(cell-iconSize)/2,y=rect.top+px(3);if(icons[i]&&iconSize>0)DrawIconEx(item.hDC,x,y,icons[i],iconSize,iconSize,0,nullptr,DI_NORMAL);RECT text{rect.left+i*cell,y+iconSize+px(2),rect.left+(i+1)*cell,y+iconSize+labelHeight+px(2)};DrawTextW(item.hDC,labels[i],-1,&text,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);}
  SelectObject(item.hDC,oldFont);return true;
 }
 void addTray(){
  // Explorer has discarded its notification-area icons after TaskbarCreated. Release only our generated handle.
  if(trayDynamicIcon){DestroyIcon(trayDynamicIcon);trayDynamicIcon=nullptr;}
  trayData={};trayData.cbSize=sizeof(trayData);trayData.hWnd=main;trayData.uID=1;trayData.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP|NIF_SHOWTIP;trayData.uCallbackMessage=TRAY_MESSAGE;trayData.hIcon=originalTrayIcon();wcscpy_s(trayData.szTip,L"Eye Break Reminder");trayAdded=Shell_NotifyIconW(NIM_ADD,&trayData)!=0;
  if(trayAdded){trayData.uVersion=NOTIFYICON_VERSION_4;Shell_NotifyIconW(NIM_SETVERSION,&trayData);trayIconCache=L"original";trayTooltipCache=L"Eye Break Reminder";}
 }
 void updateTray(){
  if(!engine||!trayAdded)return;
  const auto snapshot=engine->snapshot();const auto appearance=static_cast<tray::Appearance>(tray::safeAppearance(settings.trayAppearance));
  const auto presentation=tray::present(snapshot,engine->isSuspended());
  std::wstring tip;
  if(appearance==tray::Appearance::Original){
   auto environment=environmentalStatus(snapshot,true);auto status=snapshot.paused?(snapshot.held?L"Paused, outside scheduled hours":L"Paused"):snapshot.phase==Phase::Break?L"Taking an eye break":snapshot.held?L"Outside scheduled hours":environment?environment:snapshot.phase==Phase::Snooze?L"Snoozed":L"Running";
   tip=L"Eye Break Reminder — "+std::wstring(status);
  }else tip=tray::tooltip(snapshot,engine->isSuspended(),locked?L"workstation locked":sleeping?L"computer asleep":L"");
  const bool tooltipChanged=tip!=trayTooltipCache;HICON nextIcon=nullptr;bool iconChanged=false,generated=false,generationFailed=false;std::wstring nextIconKey;
  if(appearance==tray::Appearance::Original){nextIcon=originalTrayIcon();nextIconKey=L"original";iconChanged=trayData.hIcon!=nextIcon;if(!iconChanged)trayIconCache=nextIconKey;}
  else{
   UINT dpiNow=GetDpiForWindow(main);int size=GetSystemMetricsForDpi(SM_CXSMICON,dpiNow);if(size<=0)size=GetSystemMetrics(SM_CXSMICON);size=std::clamp(size,16,48);
   int progressBucket=appearance==tray::Appearance::Circular?int(std::lround(presentation.remainingFraction()*100.0)):-1;
   nextIconKey=std::to_wstring(int(appearance))+L":"+std::to_wstring(int(presentation.state))+L":"+tray::displayText(appearance,presentation)+L":"+std::to_wstring(progressBucket)+L":"+std::to_wstring(size)+L":"+std::to_wstring(colors.workAccent)+L":"+std::to_wstring(colors.breakAccent);
   if(nextIconKey!=trayIconCache&&monotonic()>=trayIconRetryAt){
    const auto selected=tray::createIconOrFallback(appearance,presentation,size,colors.workAccent,colors.breakAccent,originalTrayIcon());
    nextIcon=selected.icon;generated=selected.owned;
    if(generated)iconChanged=true;
    else if(selected.fallback){generationFailed=true;trayIconRetryAt=monotonic()+30.0;nextIconKey=L"original";iconChanged=trayData.hIcon!=nextIcon;}
   }
  }
  if(!iconChanged&&!tooltipChanged)return;
  NOTIFYICONDATAW update=trayData;update.uFlags=0;
  if(iconChanged){update.hIcon=nextIcon;update.uFlags|=NIF_ICON;}
  if(tooltipChanged){wcsncpy_s(update.szTip,tip.c_str(),_TRUNCATE);update.uFlags|=NIF_TIP|NIF_SHOWTIP;}
  if(Shell_NotifyIconW(NIM_MODIFY,&update)){
   HICON previous=trayDynamicIcon;
   if(iconChanged){trayData.hIcon=nextIcon;trayDynamicIcon=generated?nextIcon:nullptr;trayIconCache=nextIconKey;if(!generationFailed)trayIconRetryAt=0;}
   if(tooltipChanged){wcsncpy_s(trayData.szTip,tip.c_str(),_TRUNCATE);trayTooltipCache=tip;}
   trayData.uFlags=update.uFlags;if(previous&&previous!=trayDynamicIcon)DestroyIcon(previous);return;
  }
  if(generated)DestroyIcon(nextIcon);
  if(iconChanged)trayIconRetryAt=monotonic()+30.0;
  if(!iconChanged||nextIcon==originalTrayIcon())return;
  // A failed dynamic icon update must not leave a borrowed or stale handle in our cache.
  NOTIFYICONDATAW fallback=trayData;fallback.hIcon=originalTrayIcon();fallback.uFlags=NIF_ICON;
  if(tooltipChanged){wcsncpy_s(fallback.szTip,tip.c_str(),_TRUNCATE);fallback.uFlags|=NIF_TIP|NIF_SHOWTIP;}
  if(Shell_NotifyIconW(NIM_MODIFY,&fallback)){
   HICON previous=trayDynamicIcon;trayData.hIcon=originalTrayIcon();trayDynamicIcon=nullptr;trayIconCache=L"original";trayIconRetryAt=monotonic()+30.0;
   if(tooltipChanged){wcsncpy_s(trayData.szTip,tip.c_str(),_TRUNCATE);trayTooltipCache=tip;}trayData.uFlags=fallback.uFlags;if(previous)DestroyIcon(previous);
  }
 }
 void clearNotification(){if(!trayAdded)return;trayData.uFlags=NIF_INFO;trayData.szInfo[0]=0;Shell_NotifyIconW(NIM_MODIFY,&trayData);}
 void notify(std::uint64_t cycle){if(!settings.notifications||!trayAdded||notifiedCycle==cycle)return;notifiedCycle=cycle;trayData.uFlags=NIF_INFO|NIF_REALTIME;wcscpy_s(trayData.szInfoTitle,L"Time to rest your eyes");auto message=L"Look 20 feet / 6 metres away for "+std::to_wstring(settings.breakSeconds)+L" seconds. Click to open the reminder.";wcsncpy_s(trayData.szInfo,message.c_str(),_TRUNCATE);trayData.dwInfoFlags=NIIF_INFO|NIIF_NOSOUND|NIIF_RESPECT_QUIET_TIME;Shell_NotifyIconW(NIM_MODIFY,&trayData);}
 void trayMenu(POINT anchor){
  if(IsWindowVisible(trayMenuOwner))return;
  auto s=engine->snapshot();HMENU menu=CreatePopupMenu();if(!menu)return;
  AppendMenuW(menu,MF_STRING,1,L"Open Eye Break Reminder");AppendMenuW(menu,MF_STRING,2,s.paused?L"Resume timer":L"Pause timer");AppendMenuW(menu,MF_STRING|(s.phase==Phase::Break?MF_GRAYED:0),3,L"Take a break now");AppendMenuW(menu,MF_STRING,4,settings.alarm?L"Mute alarm":L"Unmute alarm");AppendMenuW(menu,MF_STRING,5,L"Settings");AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,6,L"Exit");
  // Capture the icon bounds before foreground activation closes the overflow panel.
  NOTIFYICONIDENTIFIER identity{};identity.cbSize=sizeof(identity);identity.hWnd=main;identity.uID=trayData.uID;
  RECT iconBounds{};bool haveIcon=SUCCEEDED(Shell_NotifyIconGetRect(&identity,&iconBounds));
  if(anchor.x==-1&&anchor.y==-1){if(haveIcon)anchor={iconBounds.left,iconBounds.top};else GetCursorPos(&anchor);}
  // A hidden main window cannot reliably own the foreground menu. Use a visible,
  // zero-size tool window that is topmost only for the lifetime of this menu.
  SetWindowPos(trayMenuOwner,HWND_TOPMOST,anchor.x,anchor.y,0,0,SWP_SHOWWINDOW);
  SetForegroundWindow(trayMenuOwner);
  int gap=int(8*GetDpiForWindow(trayMenuOwner)/96);TPMPARAMS parameters{};parameters.cbSize=sizeof(parameters);
  UINT flags=TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON|TPM_BOTTOMALIGN|TPM_VERTICAL;
  bool rightAligned=GetSystemMetrics(SM_MENUDROPALIGNMENT)!=0;if(rightAligned)flags|=TPM_RIGHTALIGN;
  if(haveIcon){parameters.rcExclude=iconBounds;InflateRect(&parameters.rcExclude,gap,gap);anchor.x=rightAligned?iconBounds.right:iconBounds.left;anchor.y=parameters.rcExclude.top;}
  int chosen=int(TrackPopupMenuEx(menu,flags,anchor.x,anchor.y,trayMenuOwner,haveIcon?&parameters:nullptr));
  DestroyMenu(menu);PostMessageW(trayMenuOwner,WM_NULL,0,0);ShowWindow(trayMenuOwner,SW_HIDE);
  SetWindowPos(trayMenuOwner,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
  // Return focus to the tray only when the command doesn't open an app window.
  if(chosen!=1&&chosen!=3&&chosen!=5&&chosen!=6)Shell_NotifyIconW(NIM_SETFOCUS,&trayData);
  switch(chosen){case 1:showMain();break;case 2:togglePause();break;case 3:engine->takeBreak();break;case 4:settings.alarm=!settings.alarm;if(!settings.alarm)audio->stop();settingsChanged();if(page==2)buildSettings();break;case 5:switchPage(2,previousSettingsSection);buildSettings();showMain(false);SetFocus(nav[2]);break;case 6:exit();break;}
 }
 void togglePause(){if(engine->snapshot().paused){observeEnvironment(true);engine->resume();}else {engine->pause();audio->stop();}}
 void settingsChanged(){settings.validate();if(engine->configure(settings)){observeEnvironment(true,false);tickTimer();schedule();}dirtySettings=true;applyTheme();updateTray();updateScheduleStatus();InvalidateRect(main,nullptr,TRUE);}
 void persistAccentPreferences(){applyTheme();saveSettings();updateTray();InvalidateRect(main,nullptr,TRUE);if(breakWindow)InvalidateRect(breakWindow,nullptr,TRUE);}
 void chooseAccentColor(bool work){
  auto pendingColors=pickerCustomColors;CHOOSECOLORW picker{};picker.lStructSize=sizeof(picker);picker.hwndOwner=main;picker.lpCustColors=pendingColors.data();picker.rgbResult=accentSwatch(work);picker.Flags=CC_FULLOPEN|CC_RGBINIT|CC_ANYCOLOR;
  if(!ChooseColorW(&picker))return;
  pickerCustomColors=pendingColors;for(std::size_t i=0;i<pickerCustomColors.size();++i)settings.pickerCustomColors[i]=theme::rgb(GetRValue(pickerCustomColors[i]),GetGValue(pickerCustomColors[i]),GetBValue(pickerCustomColors[i]));theme::Color selected=theme::rgb(GetRValue(picker.rgbResult),GetGValue(picker.rgbResult),GetBValue(picker.rgbResult));
  if(work){settings.customWorkAccent=true;settings.workAccentColor=selected;}
  else{settings.customBreakAccent=true;settings.breakAccentColor=selected;}
  persistAccentPreferences();
 }
 void resetAccentColors(){if(!settings.customWorkAccent&&!settings.customBreakAccent)return;settings.customWorkAccent=false;settings.customBreakAccent=false;persistAccentPreferences();}
 // Rebuilds the Settings controls after periods are added, removed or replaced, then focuses `focusId`.
 void rebuildSettings(int focusId){
  SendMessageW(settingsPane,WM_SETREDRAW,FALSE,0);buildSettings();SendMessageW(settingsPane,WM_SETREDRAW,TRUE,0);
  RedrawWindow(settingsPane,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME);if(HWND h=find(focusId))SetFocus(h);
 }
 // A typed time is stored only when it forms a valid period; otherwise the field shows the stored value again and explains why.
 void commitTime(int day,int period,bool end){
  HWND h=find(PERIOD_BASE+day*10+period*3+(end?1:0));if(!h||period>=settings.schedule.counts[day])return;
  Period&p=settings.schedule.periods[day][period];Period next=p;int typed=0;
  bool readable=parseClock(utf8(windowText(h)),end,typed),valid=readable&&makePeriod(end?p.start:typed,end?typed:p.end,next);
  if(valid&&!(next==p)){p=next;settingsChanged();saveSettings();}
  SetWindowTextW(h,wide(formatClock(end?p.end:p.start)).c_str());
  if(!valid){EDITBALLOONTIP tip{sizeof(tip),L"Time not changed",readable?L"Start and end can't be the same. For a whole day, use 00:00 to 24:00.":end?L"Enter a 24-hour time such as 17:30. Use 24:00 for midnight at the end of the day.":L"Enter a 24-hour time such as 09:00 or 13:30.",TTI_WARNING};Edit_ShowBalloonTip(h,&tip);}
 }
 void addPeriod(int day){
  auto&s=settings.schedule;if(s.counts[day]>=Schedule::maxPeriods)return;
  // The new period starts an hour after the previous one ends and lasts up to four hours; it can be edited at once.
  const Period&last=s.periods[day][s.counts[day]-1];int start=(last.end+60)%1440;s.periods[day][s.counts[day]++]=Period{start,std::min(start+240,1440)};
  settingsChanged();saveSettings();rebuildSettings(PERIOD_BASE+day*10+(s.counts[day]-1)*3);
 }
 void removePeriod(int day,int period){
  auto&s=settings.schedule;if(s.counts[day]<=1||period>=s.counts[day])return;
  std::copy(s.periods[day].begin()+period+1,s.periods[day].begin()+s.counts[day],s.periods[day].begin()+period);s.periods[day][--s.counts[day]]=Period{};
  settingsChanged();saveSettings();rebuildSettings(PERIOD_BASE+day*10+std::min(period,s.counts[day]-1)*3);
 }
 void applyPreset(bool everyDay){
  Schedule preset=Schedule::preset(everyDay);
  if(!settings.schedule.sameHours(preset)&&!confirm(main,L"Replace the weekly hours?",everyDay?L"Every day will run from 09:00 to 17:00. Your current days and periods are replaced.":L"Monday to Friday will run from 09:00 to 17:00, and Saturday and Sunday are turned off. Your current days and periods are replaced.",colors.dark,colors.systemContrast))return;
  preset.enabled=settings.schedule.enabled;settings.schedule=preset;settingsChanged();saveSettings();rebuildSettings(everyDay?PRESET_EVERYDAY:PRESET_WEEKDAYS);
 }
 bool scheduleCommand(int id,int code){
  if(id>=DAY_BASE&&id<DAY_BASE+7){if(code==BN_CLICKED){settings.schedule.days[id-DAY_BASE]=checked(id);enableDay(id-DAY_BASE);settingsChanged();saveSettings();}return true;}
  if(id<PERIOD_BASE||id>=PERIOD_END)return false;
  int day=(id-PERIOD_BASE)/10,slot=(id-PERIOD_BASE)%10;
  if(slot==9){if(code==BN_CLICKED)addPeriod(day);return true;}
  if(slot>=9)return true;
  int period=slot/3,part=slot%3;
  if(part==2&&code==BN_CLICKED)removePeriod(day,period);
  else if(part<2&&code==EN_KILLFOCUS)commitTime(day,period,part==1);
  return true;
 }
 int selected(int id){return int(SendMessageW(find(id),CB_GETCURSEL,0,0));}
 bool checked(int id){return SendMessageW(find(id),BM_GETCHECK,0,0)==BST_CHECKED;}
 int integer(int id,int previous){wchar_t text[32]{};GetWindowTextW(find(id),text,32);if(!*text)return previous;wchar_t*end=nullptr;long value=wcstol(text,&end,10);return *end?previous:int(std::clamp(value,0L,10000L));}
 void command(int id,int code){
  if(loading)return;
  if(code==EN_SETFOCUS||code==CBN_SETFOCUS||code==BN_SETFOCUS)ensureFocused(find(id));
  if(code==BN_CLICKED){
   if(id==NAV_ABOUT){switchPage(2,SECTION_COUNT-1);return;}
   if(id==NAV_SETTINGS&&settingsSection==SECTION_COUNT-1){switchPage(2,previousSettingsSection);return;}
   if(id>=NAV_TIMER&&id<=NAV_SETTINGS){switchPage(id-NAV_TIMER);return;}
   if(id==OVERVIEW_HISTORY){switchPage(1);SetFocus(nav[1]);return;}
   if(id==OVERVIEW_SETTINGS){switchPage(2,3);SetFocus(nav[2]);return;}
  }
  if(id==SECTION_PICKER&&code==CBN_SELCHANGE){
   const int section=int(SendMessageW(sectionPicker,CB_GETCURSEL,0,0));
   if(section!=CB_ERR)selectSection(section);
   return;
  }
  if(id>=SECTION_BASE&&id<SECTION_BASE+SECTION_COUNT&&code==BN_CLICKED){selectSection(id-SECTION_BASE);return;}
  if(scheduleCommand(id,code))return;
  if(code==BN_CLICKED){switch(id){
#if defined(EYEBREAK_WEBVIEW2) && defined(EYEBREAK_LOCAL_RENDER_BUILD)
   case UPDATE_TEST_PREVIEW:{
    UpdateModalState fixture;fixture.owner=this;fixture.kind=UpdateModalKind::Choice;
    fixture.headingText=L"Eye Break Reminder Update Available";
    fixture.bodyText=L"Isolated test fixture. This dialog cannot download or install an update.";
    fixture.primaryText=L"Preview action";
    for(int i=1;i<=16;++i)fixture.releaseNotes+=L"Test section "+std::to_wstring(i)+L"\nScroll through these release notes to inspect the new presentation. No update will be installed.\n\n";
    runUpdateModal(fixture);return;}
#endif
   case UPDATE_CHECK:startUpdateCheck();return;case UPDATE_OPEN:openOfficialRelease();return;
   case ABOUT_REPOSITORY:case ABOUT_RELEASE_NOTES:case ABOUT_LICENSES:{
    const wchar_t* url=id==ABOUT_REPOSITORY?L"https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER":
     id==ABOUT_RELEASE_NOTES?L"https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/releases":
     L"https://github.com/REMEDIOSSAMUEL/EYE-BREAK-REMINDER/blob/main/docs/THIRD-PARTY-LICENSES.txt";
    const auto result=reinterpret_cast<INT_PTR>(ShellExecuteW(main,L"open",url,nullptr,nullptr,SW_SHOWNORMAL));
    if(result<=32)error(L"The GitHub page couldn't be opened. Check your default browser settings.");
    return;
   }
   case CHOOSE_WORK_ACCENT:chooseAccentColor(true);return;case CHOOSE_BREAK_ACCENT:chooseAccentColor(false);return;case RESET_ACCENT_COLORS:resetAccentColors();return;
   case PRESET_WEEKDAYS:applyPreset(false);return;case PRESET_EVERYDAY:applyPreset(true);return;
   case IDLE_DETECTION:settings.idleDetection=checked(id);break;
   case FULLSCREEN_DETECTION:settings.fullscreenDetection=checked(id);break;
    case SCHEDULE_TOGGLE:settings.schedule.enabled=checked(id);break;case UPDATE_AUTO_CHECK:settings.autoCheckUpdates=checked(id);EnableWindow(find(UPDATE_AUTO_DOWNLOAD),settings.autoCheckUpdates?TRUE:FALSE);break;case UPDATE_AUTO_DOWNLOAD:settings.autoDownloadUpdates=checked(id);break;case PAUSE:togglePause();return;case RESET:engine->reset();return;case TAKE_BREAK:engine->takeBreak();return;case COMPLETE:engine->finish(true);return;case SKIP:engine->finish(false);return;case SNOOZE1:engine->snooze(1);return;case SNOOZE3:engine->snooze(3);return;case SNOOZE5:engine->snooze(5);return;
   case CLEAR_HISTORY:clearHistory();return;
   case PREVIEW:if(!audio->play(settings,true))error(L"The alarm couldn't play. Check your Windows audio output.");return;
   case STOP_AUDIO:audio->stop();return;
   case RESET_SETTINGS:if(confirm(main,L"Reset all settings?",L"Restores defaults, turns the operating schedule off and disables Start with Windows. Your history is preserved.",colors.dark,colors.systemContrast)){if(!setStartup(false)){error(L"Startup registration couldn't be removed.");return;}settings={};settingsChanged();engine->reset();saveSettings();buildSettings();}return;
   case HISTORY_TOGGLE:settings.history=checked(id);break;case ALARM_TOGGLE:settings.alarm=checked(id);if(!settings.alarm)audio->stop();break;case REPEAT:settings.repeat=checked(id);break;case NOTIFY:settings.notifications=checked(id);if(!settings.notifications)clearNotification();break;case SNOOZE:settings.snooze=checked(id);break;case BREAK_COLORS:settings.breakModeColors=checked(id);break;case AUTO_START:settings.autoStart=checked(id);break;case TRAY:settings.tray=checked(id);break;case RESTORE:settings.restore=checked(id);break;case PAUSE_LOCK:settings.pauseLocked=checked(id);break;
   case STARTUP:{bool requested=checked(id);if(!setStartup(requested)){SendMessageW(find(id),BM_SETCHECK,settings.startup?BST_CHECKED:BST_UNCHECKED,0);error(L"Startup couldn't be changed. Your organisation may manage startup apps.");return;}settings.startup=requested;break;}default:return;}}
  else if(code==CBN_SELCHANGE){switch(id){
   case IDLE_THRESHOLD:{int index=selected(id);if(index<0||index>=int(idleThresholdChoices.size()))return;settings.idleThresholdMinutes=idleThresholdChoices[index];break;}
   case SOUND:settings.sound=selected(id);break;case MODE:settings.mode=selected(id);break;case MONITOR:settings.monitor=selected(id);break;case THEME:settings.theme=selected(id);break;case TRAY_APPEARANCE:settings.trayAppearance=tray::safeAppearance(selected(id));break;case SELECT_MONITOR:{int index=selected(id);if(index>=0&&index<int(displays.size()))settings.selectedMonitor=utf8(displays[index].device);break;}default:return;}}
  else if(code==EN_KILLFOCUS&&(id==WORK||id==BREAK_SECONDS)){if(id==WORK)settings.workMinutes=integer(id,settings.workMinutes);else settings.breakSeconds=integer(id,settings.breakSeconds);settings.validate();SetWindowTextW(find(id),std::to_wstring(id==WORK?settings.workMinutes:settings.breakSeconds).c_str());}
  else return;
  settingsChanged();saveSettings();
  if(id==THEME)layoutSettings();
  if(id==TRAY_APPEARANCE){if(HWND preview=find(TRAY_PREVIEW))InvalidateRect(preview,nullptr,FALSE);schedule();}
 }
 void captureBounds(){if(!main||IsIconic(main)||IsZoomed(main)||hidden)return;RECT r{};GetWindowRect(main,&r);settings.x=r.left;settings.y=r.top;settings.width=MulDiv(r.right-r.left,96,int(dpi));settings.height=MulDiv(r.bottom-r.top,96,int(dpi));settings.validate();normalBounds=r;haveNormalBounds=true;}
 void showMain(bool focusBreak=true){hidden=false;ShowWindow(main,IsIconic(main)?SW_RESTORE:SW_SHOW);dashboardRefresh();updateAccessibleTimer();InvalidateRect(main,nullptr,FALSE);SetForegroundWindow(main);updateRenderTimer();if(focusBreak&&engine->snapshot().phase==Phase::Break){if(!breakWindow)showBreak();else SetForegroundWindow(breakWindow);}else if(activeUpdateDialog&&IsWindowVisible(activeUpdateDialog))SetForegroundWindow(activeUpdateDialog);}
 void hideMain(){if(activeUpdateDialog&&IsWindow(activeUpdateDialog))return;if(!trayAdded){error(L"The tray icon isn't available. The window will stay open so you can control the timer.");ShowWindow(main,SW_RESTORE);return;}captureBounds();hidden=true;ShowWindow(main,SW_HIDE);saveSettings();saveTimer();updateRenderTimer();}
 void closeMain(){if(!settings.tray){exit();return;}if(!settings.trayExplained){settings.trayExplained=true;saveSettings();messageDialog(L"The timer keeps running in the system tray",L"Closing keeps your reminders active. To quit, right-click the tray icon and choose Exit. You can change this in Settings.");}hideMain();}
  void updateRenderTimer(){
   if(!main)return;
   UINT interval=0;
   if(engine&&visibleCountdown(engine->snapshot())){BOOL animations=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animations,0);interval=animations?250:1000;}
   InterlockedExchange(&resizeVisualInterval,LONG(interval));
   if(interval==renderTimerInterval)return;
   if(renderTimerInterval){KillTimer(main,RENDER);renderTimerInterval=0;}
#ifdef EYEBREAK_TEST_BUILD
   if(updates::client_detail::testFailureEnabled(L"EBR_GUI_TEST_NO_RENDER_TIMER"))interval=0;
#endif
   if(interval&&SetTimer(main,RENDER,interval,nullptr))renderTimerInterval=interval;
   if(engine)schedule(false);
  }
 void observeEnvironment(bool force=false,bool accountIdleBoundary=true){
  if(engine->isSuspended()||quitting||updateExitPending)return;
  if(!settings.idleDetection&&!settings.fullscreenDetection){
   if(nextEnvironmentPoll>0){
    nextEnvironmentPoll=0;fullscreenExitSince.reset();inputIdleClock.reset();
    engine->observeEnvironment(0,false);
   }
   return;
  }
  const double now=monotonic();
  if(!force&&now<nextEnvironmentPoll)return;
  double seconds=1;
#ifdef EYEBREAK_TEST_BUILD
  seconds=monotonicScale;
#endif
  nextEnvironmentPoll=now+seconds;
  LASTINPUTINFO input{sizeof(input),0};
  std::optional<std::uint32_t> inputTick;
  if(settings.idleDetection&&GetLastInputInfo(&input))inputTick=input.dwTime;
  const auto uptime=GetTickCount64();
  std::optional<std::uint64_t> inputAge;
  if(settings.idleDetection)inputAge=inputIdleClock.observe(uptime,inputTick);
  else inputIdleClock.reset();
  bool fullscreen=settings.fullscreenDetection&&foregroundFullscreen();
  // Recheck a possible exit after 400 ms. A quick return from an overlay or focus transition clears the exit candidate.
  if(settings.fullscreenDetection&&!fullscreen&&engine->snapshot().fullscreen){
   if(!fullscreenExitSince)fullscreenExitSince=uptime;
   const auto exitAge=uptime-*fullscreenExitSince;
   if(exitAge<400){
    fullscreen=true;
    nextEnvironmentPoll=now+double(400-exitAge)/1000*seconds;
   }else fullscreenExitSince.reset();
  }else fullscreenExitSince.reset();
  // Without a reliable age, let the ordinary countdown and delivery rules apply.
  engine->observeEnvironment(inputAge.value_or(0),fullscreen,accountIdleBoundary?seconds:0);
 }
 void tickTimer(){
  if(quitting||updateExitPending)return;
  const auto s=engine->snapshot();
  const bool due=s.phase!=Phase::Break&&!s.paused&&s.remaining<=0&&
   (!s.held||(s.pending&&engine->scheduleOpen()))&&(!s.pending||(!s.idle&&!s.fullscreen));
  observeEnvironment(due);
  engine->tick();
 }
 void environmentChanged(){
  updateAccessibleTimer();schedule(false);saveTimer();updateTray();updateRenderTimer();
  if(!hidden&&page==0)InvalidateRect(main,nullptr,FALSE);
 }
 // The worker wakes for the next countdown, environmental sample or operating-schedule boundary. Boundaries are
 // wall-clock instants, so with the schedule on the deadline is also re-derived at least once a minute; a clock or time-zone change
 // that Windows does not announce cannot leave a hidden window in the wrong state for long. The engine checks the schedule before
 // a due countdown can start a break.
 CountdownRefresh countdownRefresh;
 double updateResultPoll=0;
 bool visibleCountdown(const Snapshot& s)const{
  return !engine->isSuspended()&&s.counting()&&((IsWindowVisible(main)&&!IsIconic(main)&&page==0)||breakWindow);
 }
 static constexpr double schedulerClockScale(){
#ifdef EYEBREAK_TEST_BUILD
  return monotonicScale;
#else
  return 1;
#endif
 }
 void schedule(bool refreshSchedule=true){
  auto s=engine->snapshot();double now=monotonic(),next=0;bool away=engine->isSuspended();
  if(!away&&s.counting())next=now+s.remaining;
  if(!away&&engine->scheduled()){
   if(refreshSchedule||nextScheduleCheck<=now){
    nextScheduleCheck=now+60;
    if(std::int64_t change=engine->scheduleBoundary())
     nextScheduleCheck=std::min(nextScheduleCheck,now+std::max(0.0,double(change)-preciseUtc())+0.02);
   }
   next=next>0?std::min(next,nextScheduleCheck):nextScheduleCheck;
  }else nextScheduleCheck=0;
  if(!away&&!updateExitPending&&nextEnvironmentPoll>0)next=next>0?std::min(next,nextEnvironmentPoll):nextEnvironmentPoll;
  // Alternative appearances reuse the existing engine worker for a once-per-second native refresh.
  // This keeps the tray and Timer page current even if a WM_TIMER render tick is delayed or lost.
  if(!away&&settings.trayAppearance!=0&&s.counting()){const double trayRefresh=now+1.0;next=next>0?std::min(next,trayRefresh):trayRefresh;}
  const double fallback=countdownRefresh.schedule(!updateExitPending&&!quitting&&visibleCountdown(s),now,schedulerClockScale());
  if(fallback>0)next=next>0?std::min(next,fallback):fallback;
  if(updateResultPoll>0)next=next>0?std::min(next,updateResultPoll):updateResultPoll;
  EnterCriticalSection(&deadlineLock);deadline=next;LeaveCriticalSection(&deadlineLock);SetEvent(dueEvent);
 }
  static DWORD WINAPI work(LPVOID context){auto self=static_cast<Application*>(context);HANDLE events[]={self->stopEvent,self->dueEvent};double nextVisual=0;constexpr double clockScale=schedulerClockScale();
   for(;;){EnterCriticalSection(&self->deadlineLock);double when=self->deadline;LeaveCriticalSection(&self->deadlineLock);
   LONG interval=InterlockedCompareExchange(&self->resizeVisualInterval,0,0);bool resizing=InterlockedCompareExchange(&self->interactiveResize,0,0)!=0&&interval>0;double now=monotonic();if(resizing){if(nextVisual<=0)nextVisual=now+interval/1000.0*clockScale;}else nextVisual=0;
   double wakeAt=when;if(resizing&&(wakeAt<=0||nextVisual<wakeAt))wakeAt=nextVisual;DWORD timeout=wakeAt<=0?INFINITE:DWORD(std::clamp(std::ceil((wakeAt-now)*1000/clockScale),1.0,double(MAXDWORD-1)));
   DWORD result=WaitForMultipleObjects(2,events,FALSE,timeout);if(result==WAIT_OBJECT_0||result==WAIT_FAILED)return 0;if(result==WAIT_TIMEOUT){double after=monotonic();
    if(when>0&&after>=when){EnterCriticalSection(&self->deadlineLock);if(self->deadline==when){
      // Keep a bounded retry if the queue rejects this notification.
      self->deadline=PostMessageW(self->main,ENGINE_MESSAGE,0,0)?0:after+0.1*clockScale;
    }LeaveCriticalSection(&self->deadlineLock);}
    LONG currentInterval=InterlockedCompareExchange(&self->resizeVisualInterval,0,0);if(InterlockedCompareExchange(&self->interactiveResize,0,0)!=0&&currentInterval>0&&nextVisual>0&&after>=nextVisual){nextVisual=after+currentInterval/1000.0*clockScale;if(InterlockedCompareExchange(&self->resizeRefreshPosted,1,0)==0&&!PostMessageW(self->main,RESIZE_REFRESH,0,0))InterlockedExchange(&self->resizeRefreshPosted,0);}}}}
 void changed(){auto snap=engine->snapshot();applyTheme();updateAccessibleTimer();
  if(snap.phase!=Phase::Break)dismissBreak();
  // Operating hours closed during a break the user started: it may finish, but no alarm, notification or snooze outside hours.
  else if(snap.held){if(audio->playing&&!audio->preview)audio->stop();clearNotification();if(breakWindow)for(int id:{SNOOZE1,SNOOZE3,SNOOZE5})if(HWND b=GetDlgItem(breakWindow,id))EnableWindow(b,FALSE);}
  updateScheduleStatus();SetWindowTextW(find(PAUSE),engine->snapshot().paused?L"Resume":L"Pause");schedule();saveTimer();updateTray();updateRenderTimer();InvalidateRect(main,nullptr,TRUE);if(breakWindow){SetWindowTextW(GetDlgItem(breakWindow,BREAK_GUIDANCE),engine->snapshot().paused?L"Break paused. Resume from the main window.":L"Keep looking into the distance.");InvalidateRect(breakWindow,nullptr,TRUE);}queueDeferredAutomaticUpdate();}
 // Outside operating hours the only break is one the user asked for: the engine sends it without the alarm and it is not notified.
 void breakDue(std::uint64_t cycle,bool alarm){if(locked||sleeping||engine->isSuspended())return;if(alarm&&!audio->play(settings))error(L"The alarm couldn't play. Check your Windows audio output.");if((hidden||IsIconic(main))&&!engine->snapshot().held)notify(cycle);showBreak();}
 // The completion alarm reuses the selected sound, volume and mute setting. It is asynchronous (waveOut) and keyed to the
 // finished break, so repeated timer messages, repaints, window restores and recovery cannot play it twice.
 void breakCompleted(std::uint64_t cycle,bool alarm){if(!alarm||locked||sleeping||engine->isSuspended()||alarmedCycle==cycle)return;alarmedCycle=cycle;if(!audio->play(settings))error(L"The alarm couldn't play. Check your Windows audio output.");}
 void dismissBreak(){audio->stop();clearNotification();if(breakWindow){quietBreak=true;HWND old=breakWindow;breakWindow=nullptr;DestroyWindow(old);breakItems.clear();quietBreak=false;if(breakFont){DeleteObject(breakFont);breakFont=nullptr;}if(breakTitleFont){DeleteObject(breakTitleFont);breakTitleFont=nullptr;}if(breakCountFont){DeleteObject(breakCountFont);breakCountFont=nullptr;}}updateRenderTimer();}
 void createBreakFonts(UINT displayDpi){
  breakDpi=displayDpi?displayDpi:96;
  const auto make=[&](double height,int weight,const wchar_t* family){
   return CreateFontW(-int(std::lround(height*breakDpi/96)),0,0,0,weight,FALSE,FALSE,FALSE,
    DEFAULT_CHARSET,0,0,DEFAULT_QUALITY,0,family);
  };
  const auto normal=make(14*textScale,FW_NORMAL,L"Segoe UI Variable");
  const auto title=make(25*textScale,FW_SEMIBOLD,L"Segoe UI Variable");
  const auto countdown=CreateFontW(-int(std::lround(66*std::sqrt(textScale)*breakDpi/96)),0,0,0,
   FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,DEFAULT_QUALITY,0,L"Segoe UI");
  if(!normal||!title||!countdown){
   for(const auto font:{normal,title,countdown})if(font)DeleteObject(font);
   return;
  }
  const auto previous=std::array<HFONT,3>{breakFont,breakTitleFont,breakCountFont};
  breakFont=normal;
  breakTitleFont=title;
  breakCountFont=countdown;
  for(int id:{BREAK_TITLE,BREAK_INSTRUCTION,COUNTDOWN,BREAK_GUIDANCE,COMPLETE,SKIP,SNOOZE1,SNOOZE3,SNOOZE5}){
   const HWND child=GetDlgItem(breakWindow,id);
   const auto font=id==BREAK_TITLE?breakTitleFont:id==COUNTDOWN?breakCountFont:breakFont;
   if(child)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  }
  for(const auto font:previous)if(font)DeleteObject(font);
 }
 void showBreak(){
  if(breakWindow||engine->snapshot().phase!=Phase::Break||locked||sleeping||engine->isSuspended())return;
  auto monitor=preferred(settings,GetForegroundWindow());RECT work=monitor.work;UINT monitorDpi=dpi;
  // Place first, then read the window's actual per-monitor DPI before sizing it.
  DWORD style=settings.mode==2?WS_POPUP|WS_CLIPCHILDREN:WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
  breakWindow=CreateWindowExW(WS_EX_APPWINDOW,BREAK_CLASS,L"Taking an eye break — Eye Break Reminder",style|WS_VSCROLL,work.left,work.top,100,100,nullptr,nullptr,instance,nullptr);
  if(!breakWindow){error(L"The break reminder couldn't open. Please rest your eyes for 20 seconds.");return;}
  monitorDpi=GetDpiForWindow(breakWindow);breakScroller=ScrollModel();breakApplied=INT_MIN;breakItems.clear();
  createBreakFonts(monitorDpi);
  int w=int((settings.mode==1?440:580)*monitorDpi/96*textScale),h=int((settings.mode==1?500:480)*monitorDpi/96);
  if(settings.mode==2){work=monitor.bounds;w=work.right-work.left;h=work.bottom-work.top;}else {w=std::min(w,int(work.right-work.left));h=std::min(h,int(work.bottom-work.top));}
  SetWindowPos(breakWindow,nullptr,work.left+(work.right-work.left-w)/2,work.top+(work.bottom-work.top-h)/2,w,h,SWP_NOZORDER);
  SendMessageW(breakWindow,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(icon));
  fluent::setCaptionIcon(breakWindow,GetDpiForWindow(breakWindow));
  // Snoozing schedules an automatic reminder, so a break outside operating hours offers no snooze.
  breakSnooze=settings.snooze&&!engine->snapshot().held;
  auto button=[&](const wchar_t* name,int id){HWND child=CreateWindowExW(0,L"BUTTON",name,WS_CHILD|WS_VISIBLE|WS_TABSTOP|(id==COMPLETE?BS_DEFPUSHBUTTON:BS_PUSHBUTTON)|BS_MULTILINE,0,0,0,0,breakWindow,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);update_accessibility::attachButton(child);SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(breakFont),TRUE);return child;};button(L"I'm back",COMPLETE);button(L"Skip",SKIP);if(breakSnooze){button(L"Snooze 1 min",SNOOZE1);button(L"Snooze 3 min",SNOOZE3);button(L"Snooze 5 min",SNOOZE5);}
  auto caption=[&](const wchar_t*name,int id,HFONT font){HWND child=CreateWindowExW(0,L"STATIC",name,WS_CHILD|WS_VISIBLE|SS_CENTER|(id==COUNTDOWN?SS_CENTERIMAGE:0),0,0,1,1,breakWindow,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);};
  caption(L"Taking an eye break",BREAK_TITLE,breakTitleFont);caption(L"Look at something at least 20 feet / 6 metres away.",BREAK_INSTRUCTION,breakFont);caption(timeText(engine->snapshot().remaining).c_str(),COUNTDOWN,breakCountFont);caption(L"Keep looking into the distance.",BREAK_GUIDANCE,breakFont);
  SetWindowSubclass(GetDlgItem(breakWindow,COUNTDOWN),timerLabelProc,1,0);
  layoutBreak();applyTheme();ShowWindow(breakWindow,SW_SHOW);SetForegroundWindow(breakWindow);FLASHWINFO flash{sizeof(flash),breakWindow,FLASHW_TRAY,3,0};FlashWindowEx(&flash);SetFocus(GetDlgItem(breakWindow,COMPLETE));updateRenderTimer();
 }
 void layoutBreak(){
  // The initial SetWindowPos in showBreak sends WM_SIZE before the reminder's child controls exist.
  // Do not build a deferred-position batch from null HWNDs; Windows leaks a USER object when that batch fails.
  if(!breakWindow||!GetDlgItem(breakWindow,BREAK_TITLE)||!GetDlgItem(breakWindow,COMPLETE))return;
  RECT r{};GetClientRect(breakWindow,&r);int scale=int(GetDpiForWindow(breakWindow));auto bpx=[&](double n){return geometry::scaled(n,scale);};
  int pad=std::min(bpx(30),int(r.right)/5),gap=bpx(10),bh=bpx(40*textScale);
  int width=std::max(1,std::min(bpx(452*textScale),int(r.right)-2*pad)),x=(r.right-width)/2,y=pad;
  breakItems.clear();
  auto place=[&](int id,int height){breakItems.push_back({GetDlgItem(breakWindow,id),x,y,width,height});y+=height+gap;};
  int titleHeight=bpx(36*textScale);
  HDC titleDc=GetDC(breakWindow);
  if(titleDc){
   HGDIOBJ previous=SelectObject(titleDc,breakTitleFont);RECT titleBounds{0,0,width,0};
   int measured=DrawTextW(titleDc,L"Taking an eye break",-1,&titleBounds,DT_CALCRECT|DT_WORDBREAK|DT_CENTER|DT_NOPREFIX);
   SelectObject(titleDc,previous);ReleaseDC(breakWindow,titleDc);
   if(measured>0)titleHeight=std::max(titleHeight,int(titleBounds.bottom)+2*bpx(4));
  }
  auto captionHeight=[&](const wchar_t* text,HFONT font){
   int height=0;HDC dc=GetDC(breakWindow);
   if(dc){HGDIOBJ previous=SelectObject(dc,font);RECT bounds{0,0,width,0};int measured=DrawTextW(dc,text,-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_CENTER|DT_NOPREFIX);SelectObject(dc,previous);ReleaseDC(breakWindow,dc);if(measured>0)height=int(bounds.bottom)+bpx(8);}
   return std::max(bpx(26*textScale),height);
  };
  place(BREAK_TITLE,titleHeight);place(BREAK_INSTRUCTION,captionHeight(L"Look at something at least 20 feet / 6 metres away.",breakFont));place(COUNTDOWN,bpx(93*std::sqrt(textScale)));y+=bpx(9);place(BREAK_GUIDANCE,captionHeight(L"Keep looking into the distance.",breakFont));place(COMPLETE,bh);
  const std::vector<int> actions=breakSnooze?std::vector<int>{SKIP,SNOOZE1,SNOOZE3,SNOOZE5}:std::vector<int>{SKIP};
  std::vector<int> widths;
  for(int id:actions){const auto button=GetDlgItem(breakWindow,id);widths.push_back(measureWidth(button,windowText(button))+bpx(24));}
  int lastRow=0;
  for(const auto& item:geometry::segmentRows(widths,x,width,bpx(6),bpx(46))){
   lastRow=std::max(lastRow,item.row);
   breakItems.push_back({GetDlgItem(breakWindow,actions[item.index]),item.x,y+item.row*(bh+bpx(6)),item.width,bh});
  }
  breakHeight=y+lastRow*(bh+bpx(6))+bh+pad;
  if(settings.mode==2&&r.bottom>breakHeight){
   const int offset=(int(r.bottom)-breakHeight)/2;
   for(auto& item:breakItems)item.y+=offset;
   breakHeight+=offset;
  }
  breakScroller.setRange(std::max(0,breakHeight-int(r.bottom)));positionBreak(true);
  // At large text scales, keep as much of the reminder visible as the monitor allows.
  // The initial focus is on the completion button; if the window stays short, ensureBreakVisible
  // scrolls to that off-screen button and can move the wrapped heading above the viewport.
  RECT windowRect{};MONITORINFO monitorInfo{};monitorInfo.cbSize=sizeof(monitorInfo);
  if(GetWindowRect(breakWindow,&windowRect)&&GetMonitorInfoW(MonitorFromWindow(breakWindow,MONITOR_DEFAULTTONEAREST),&monitorInfo)){
   int currentHeight=int(windowRect.bottom-windowRect.top),availableHeight=int(monitorInfo.rcWork.bottom-monitorInfo.rcWork.top);
   int frameHeight=currentHeight-int(r.bottom-r.top),requiredHeight=breakHeight+frameHeight;
   int expandedHeight=std::min(availableHeight,std::max(currentHeight,requiredHeight));
   if(settings.mode!=2&&expandedHeight>currentHeight){int top=int(monitorInfo.rcWork.top)+(availableHeight-expandedHeight)/2;SetWindowPos(breakWindow,nullptr,windowRect.left,top,int(windowRect.right-windowRect.left),expandedHeight,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);}
  }
  InvalidateRect(breakWindow,nullptr,TRUE);
 }
 void positionBreak(bool force=false){
  if(!breakWindow)return;
  int offset=breakScroller.pixel();if(!force&&offset==breakApplied)return;breakApplied=offset;
  moveAll(breakItems,force,offset,!force);
  if(force){
   RECT r{};GetClientRect(breakWindow,&r);
   SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,std::max(0,breakHeight-1),UINT(std::max(1L,r.bottom)),offset,0};
   SetScrollInfo(breakWindow,SB_VERT,&info,TRUE);
  }else{
   SetScrollPos(breakWindow,SB_VERT,offset,TRUE);
   InvalidateRect(breakWindow,nullptr,FALSE);
  }
 }
 void suspend(bool isLock){engine->suspend(isLock);dismissBreak();schedule();saveTimer();}
 void wake(){if(locked||sleeping||!engine->isSuspended())return;fullscreenExitSince.reset();engine->wake(false);observeEnvironment(true,false);tickTimer();schedule();if(engine->snapshot().phase==Phase::Break)showBreak();}
 void stopScheduler(){
  if(stopEvent)SetEvent(stopEvent);
  // This worker only waits on events and posts asynchronous messages. It must
  // return before its events, critical section or Application can be released.
  if(worker){WaitForSingleObject(worker,INFINITE);CloseHandle(worker);worker=nullptr;}
 }
 void exit(){if(quitting)return;quitting=true;saveSettings();saveTimer();if(historyWriteFailed)saveHistory();dismissBreak();DestroyWindow(main);}
 LRESULT color(HDC dc,HWND child=nullptr,bool input=false,bool seamless=false,bool form=false){
  bool dimmed=false;
  if(child&&!input&&!IsWindowEnabled(child)){
   wchar_t cls[16]{};
   GetClassNameW(child,cls,16);
   dimmed=input=_wcsicmp(cls,L"Edit")==0;
  }
  const int id=child?GetDlgCtrlID(child):0;
  const HWND parent=child?GetParent(child):nullptr;
  const bool overviewLabel=parent==main&&page==0&&(id==COUNTDOWN||id==TIMER_STATE||id==COUNT_CAPTION||
   id==OVERVIEW_TOTAL_LABEL||(id>=OVERVIEW_TODAY&&id<=OVERVIEW_REMINDER_STATUS));
  const bool card=form||overviewLabel||(breakWindow&&parent==breakWindow);
  HBRUSH brush=card?formCardBrush:input?surfaceBrush:backgroundBrush;
  const auto background=card||input?formCardColor():colors.background;
  SetBkColor(dc,background);
  SetBkMode(dc,seamless?TRANSPARENT:OPAQUE);
  COLORREF ink=dimmed?colors.secondary:colors.foreground;
  if(child&&!dimmed){
   if(id==TIMER_STATE||id==BREAK_TITLE){
    ink=colors.contrast?activeAccent():nativeColor(theme::readableAccentText(themeColor(activeAccent()),themeColor(background)));
   }else if(id==COUNT_CAPTION||id==BREAK_INSTRUCTION||id==BREAK_GUIDANCE||id==OVERVIEW_RATE||id==OVERVIEW_TOTAL_LABEL||
      id==OVERVIEW_REMINDER_STATUS||GetWindowLongPtrW(child,GWLP_USERDATA)==1)ink=colors.secondary;
  }
  SetTextColor(dc,ink);
  return reinterpret_cast<LRESULT>(brush);
 }
 void paintSettingsCards(HDC dc,const RECT& clip){
  FillRect(dc,&clip,backgroundBrush);
  const int offset=settingsScroller.pixel();
  for(RECT rect:settingsCards){
   OffsetRect(&rect,0,-offset);
   RECT exposed{};
   if(IntersectRect(&exposed,&rect,&clip))paintCard(dc,rect);
  }
  RECT glyph=settingsHeadingIcon,exposed{};
  OffsetRect(&glyph,0,-offset);
  if(IntersectRect(&exposed,&glyph,&clip)){
   constexpr fluent::Icon icons[]={fluent::Icon::Overview,fluent::Icon::Calendar,fluent::Icon::Audio,fluent::Icon::Reminder,fluent::Icon::Appearance};
   Gdiplus::Graphics graphics(dc);
   graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
   fluent::icon(graphics,icons[settingsSection],float(glyph.left),float(glyph.top),float(glyph.right-glyph.left),colors.foreground);
  }
 }
 static LRESULT CALLBACK paneProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
  auto&a=*app;
  switch(msg){
   case WM_PAINT:{PAINTSTRUCT paint{};HDC dc=BeginPaint(hwnd,&paint);if(dc)a.paintSettingsCards(dc,paint.rcPaint);EndPaint(hwnd,&paint);return 0;}
   case WM_PRINTCLIENT:{RECT r{};GetClientRect(hwnd,&r);a.paintSettingsCards(reinterpret_cast<HDC>(w),r);return 0;}
   case WM_ERASEBKGND:return 1;
   case WM_DRAWITEM:{
    auto* draw=reinterpret_cast<DRAWITEMSTRUCT*>(l);
    if(!draw)return FALSE;
    if(draw->CtlID==ABOUT_ICON){
     const RECT& rect=draw->rcItem;
      const int size=std::max(1,std::min(a.px(34),int(rect.bottom-rect.top)-a.px(2)));
     FillRect(draw->hDC,&rect,a.formCardBrush);
      if(!a.colors.contrast){
       Gdiplus::Graphics graphics(draw->hDC);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
       Gdiplus::GraphicsPath plate;roundedRect(plate,float(rect.left+1),float(rect.top+1),float(rect.right-rect.left-2),float(rect.bottom-rect.top-2),float(a.px(13)));
       Gdiplus::SolidBrush fill(fluent::color(mix(a.colors.surface,a.colors.workAccent,12)));
       Gdiplus::Pen edge(fluent::color(a.cardBorderColor()));graphics.FillPath(&fill,&plate);graphics.DrawPath(&edge,&plate);
      }
      fluent::appMark(draw->hDC,float(rect.left)+(float(rect.right-rect.left)-size)/2,
       float(rect.top)+(float(rect.bottom-rect.top)-size)/2,float(size));
     return TRUE;
    }
    if(a.paintTrayPreviews(*draw))return TRUE;
    return a.drawAccentSwatch(draw)?TRUE:FALSE;
   }
   case WM_NOTIFY:return a.drawButton(reinterpret_cast<NMHDR*>(l));
   case WM_COMMAND:a.command(LOWORD(w),HIWORD(w));return 0;
   case WM_HSCROLL:
    if(reinterpret_cast<HWND>(l)==a.find(VOLUME)){
     a.settings.volume=int(SendMessageW(a.find(VOLUME),TBM_GETPOS,0,0));
     a.updateVolumeLabel();a.settingsChanged();
     if(LOWORD(w)==TB_ENDTRACK)a.saveSettings();
    }
    return 0;
   case WM_VSCROLL:if(a.barScroll(a.settingsScroller,hwnd,LOWORD(w),a.px(40)))a.settingsMoved();return 0;
   case WM_MOUSEWHEEL:a.wheelSettings(GET_WHEEL_DELTA_WPARAM(w));return 0;
   case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
    HWND child=reinterpret_cast<HWND>(l);
    const bool heading=reinterpret_cast<HFONT>(SendMessageW(child,WM_GETFONT,0,0))==a.headingFont;
    return a.color(reinterpret_cast<HDC>(w),child,false,false,!heading);
   }
   case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:return a.color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),true);
  }
  return DefWindowProcW(hwnd,msg,w,l);
 }
 static LRESULT CALLBACK breakProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){auto&a=*app;switch(msg){case WM_NOTIFY:return a.drawButton(reinterpret_cast<NMHDR*>(l));case WM_PAINT:a.paint(hwnd,true);return 0;case WM_ERASEBKGND:return 1;case WM_SIZE:if(!a.applyingBreakDpi)a.layoutBreak();return 0;case WM_COMMAND:a.command(LOWORD(w),HIWORD(w));return 0;
  case WM_VSCROLL:if(a.barScroll(a.breakScroller,hwnd,LOWORD(w),MulDiv(40,int(GetDpiForWindow(hwnd)),96)))a.breakMoved();return 0;
  case WM_MOUSEWHEEL:a.wheelBreak(GET_WHEEL_DELTA_WPARAM(w));return 0;
  case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:return a.color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l));case WM_CLOSE:if(!a.quietBreak){a.engine->finish(false);return 0;}break;case WM_DPICHANGED:{
   const UINT nextDpi=HIWORD(w);
   a.breakScroller.rescale(double(nextDpi)/a.breakDpi);
   a.applyingBreakDpi=true;
   a.createBreakFonts(nextDpi);
   const auto* suggested=reinterpret_cast<const RECT*>(l);
   MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
   RECT bounds=*suggested;
   if(a.settings.mode==2&&GetMonitorInfoW(MonitorFromRect(suggested,MONITOR_DEFAULTTONEAREST),&monitor))bounds=monitor.rcMonitor;
   SetWindowPos(hwnd,nullptr,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOZORDER|SWP_NOACTIVATE);
   a.applyingBreakDpi=false;
   a.layoutBreak();
   return 0;
  }}return DefWindowProcW(hwnd,msg,w,l);}
 static LRESULT CALLBACK mainProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){auto&a=*app;
  if(msg==a.activateMessage){a.showMain();return 0;}if(msg==a.quitMessage){a.exit();return 0;}if(msg==a.explorerMessage){a.addTray();a.updateTray();return 0;}
  switch(msg){case WM_DRAWITEM:{auto* draw=reinterpret_cast<DRAWITEMSTRUCT*>(l);if(draw&&draw->CtlID==OVERVIEW_REMINDER_STATUS){a.paintOverviewReminderStatus(*draw);return TRUE;}return FALSE;}case WM_NOTIFY:return a.drawButton(reinterpret_cast<NMHDR*>(l));case WM_PAINT:if(a.engine)a.paint(hwnd,false);else {PAINTSTRUCT p{};BeginPaint(hwnd,&p);EndPaint(hwnd,&p);}return 0;case WM_ERASEBKGND:return 1;
 #ifdef EYEBREAK_WEBVIEW2
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
   case WEB_TEST_SCROLL:
#ifdef EYEBREAK_DISPLAY_BATCH
    if(a.page!=0&&((w>=1&&w<=10)||(w>=1001&&w<=1050)||(w>=2001&&w<=2050)))
     a.mainWeb.testScroll(int(w),a.directory);
#else
    if(a.page==2&&a.settingsSection==SCHEDULE_SECTION&&w>=1&&w<=4)a.mainWeb.testScroll(int(w),a.directory);
#endif
    return 0;
   case WEB_TEST_INPUT:
    if(w==1&&a.page==2&&a.settingsSection==SCHEDULE_SECTION)a.mainWeb.testClick(L"Enable operating schedule");
    if(w==2&&a.page==1)a.mainWeb.testClick(L"Calendar history");
    if(w==3&&a.page==2&&a.settingsSection==SECTION_COUNT-1)a.mainWeb.testClick(L"Preview update dialog (test fixture)");
    return 0;
   case WEB_TEST_CAPTURE:
    a.mainWeb.capture(a.directory+L"\\main-web.png");
    a.mainWeb.localGpuReport(a.directory);return 0;
#endif
   case WEB_FOCUS:a.focusFromWeb(w!=0);return 0;
   case WEB_REFRESH:a.mainWebRefreshPending=false;a.publishWebSurface();return 0;
   case WEB_ACTION:a.publishWebSurface();a.runWebActions();return 0;
   case WEB_PREPARED:a.finishPagePresentation(static_cast<int>(w));return 0;
   case WEB_SIDEBAR:a.sidebarPaintPending=false;a.presentSidebar();return 0;
   case WEB_FAILED:
    a.failMainWeb();
    return 0;
   case WM_MOVE:a.mainWeb.geometryChanged();break;
#endif
   case WM_SHOWWINDOW:
    if(w)a.hidden=false;
#ifdef EYEBREAK_WEBVIEW2
    if(!w)a.suspendPagePresentation();
    else if(a.settingsPane&&!IsIconic(hwnd))a.openMainWeb();
#endif
    break;
   case WM_WINDOWPOSCHANGED:{
    // Shell restore can show a tray-hidden window without calling showMain().
    const auto* position=reinterpret_cast<const WINDOWPOS*>(l);
    if(a.engine&&position&&(position->flags&(SWP_SHOWWINDOW|SWP_HIDEWINDOW))){
     if(IsWindowVisible(hwnd)&&!IsIconic(hwnd))a.hidden=false;
     a.updateRenderTimer();
    }
    break;
   }
   case WM_SIZE:
    if(a.settingsPane&&!a.applyingMainDpi){
     if(w==SIZE_MINIMIZED){
#ifdef EYEBREAK_WEBVIEW2
      a.suspendPagePresentation();
#endif
      if(a.settings.tray)PostMessageW(hwnd,WM_APP+4,0,0);
     }else{
      if(IsWindowVisible(hwnd))a.hidden=false;
      a.layout();
     }
     a.updateRenderTimer();
    }
    return 0;
    case WM_SIZING:if(!a.hidden&&a.renderTimerInterval>0&&(a.page==0||a.breakWindow)&&InterlockedExchange(&a.interactiveResize,1)==0)SetEvent(a.dueEvent);break;
    case WM_EXITSIZEMOVE:if(InterlockedExchange(&a.interactiveResize,0)!=0){SetEvent(a.dueEvent);a.refreshTimerDisplay();}a.updateRenderTimer();return 0;
   case WM_GETMINMAXINFO:{
    auto* size=reinterpret_cast<MINMAXINFO*>(l);
    const int displayDpi=std::max(96,int(GetDpiForWindow(hwnd)));
    RECT frame{0,0,geometry::scaled(620,displayDpi),geometry::scaled(a.minimumTimerLogicalHeight(),displayDpi)};
    AdjustWindowRectExForDpi(&frame,DWORD(GetWindowLongPtrW(hwnd,GWL_STYLE)),GetMenu(hwnd)!=nullptr,
     DWORD(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)),displayDpi);
    MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
    size->ptMinTrackSize={frame.right-frame.left,frame.bottom-frame.top};
    if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor)){
     size->ptMinTrackSize.x=std::min(size->ptMinTrackSize.x,monitor.rcWork.right-monitor.rcWork.left);
     size->ptMinTrackSize.y=std::min(size->ptMinTrackSize.y,monitor.rcWork.bottom-monitor.rcWork.top);
    }
    return 0;
   }
   case WM_DPICHANGED:{
    const UINT nextDpi=HIWORD(w);
    if(a.settingsPane)a.rescalePageScroll(double(nextDpi)/a.dpi);
    a.dpi=nextDpi;
    a.applyingMainDpi=true;
    if(a.settingsPane)a.createFonts();
    const auto* suggested=reinterpret_cast<const RECT*>(l);
    RECT bounds=*suggested;
    if(!IsZoomed(hwnd)&&!IsIconic(hwnd)){
     MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
     if(GetMonitorInfoW(MonitorFromRect(suggested,MONITOR_DEFAULTTONEAREST),&monitor)&&
       (bounds.right-bounds.left>monitor.rcWork.right-monitor.rcWork.left||
        bounds.bottom-bounds.top>monitor.rcWork.bottom-monitor.rcWork.top))
      bounds=fitMainBounds(bounds,monitor.rcWork);
    }
    SetWindowPos(hwnd,nullptr,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOZORDER|SWP_NOACTIVATE);
    a.applyingMainDpi=false;
    if(a.settingsPane){
     a.layout();
     RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    return 0;
   }
   case WM_SETTINGCHANGE:case WM_THEMECHANGED:case WM_SYSCOLORCHANGE:if(a.engine){
    const auto previousTextScale=a.textScale;
    a.createFonts();
    if(a.breakWindow&&a.textScale!=previousTextScale)a.createBreakFonts(a.breakDpi);
    a.applyTheme();a.updateTray();a.layout();a.layoutBreak();
    RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    a.updateRenderTimer();if(msg==WM_SETTINGCHANGE)a.timeChanged();
   }return 0;
   case WM_TIMECHANGE:_tzset();a.timeChanged();return 0;
   case WM_DISPLAYCHANGE:a.refreshDisplays();return 0;
   case WM_VSCROLL:if(l&&reinterpret_cast<HWND>(l)==a.overviewBar){a.scrollOverview(LOWORD(w));return 0;}break;
   case WM_COMMAND:
    if(HIWORD(w)==BN_CLICKED&&a.sidebarReceivingFocus&&reinterpret_cast<HWND>(l)==a.sidebarReceivingFocus)return 0;
    a.command(LOWORD(w),HIWORD(w));return 0;
   case WM_TIMER:if(w==RENDER){a.countdownRefresh.rendered(monotonic());a.refreshTimerDisplay();}else if(w==CHECKPOINT){a.takeUpdateResult();if(!a.quitting){a.saveTimer();if(a.dirtySettings)a.saveSettings();if(a.historyWriteFailed)a.saveHistory();a.refreshHistoryDate();}}else if(w==SCROLL)a.stepScroll();
#ifdef EYEBREAK_WEBVIEW2
    else if(w==WEB_PREPARE_TIMER&&a.pagePresentation)a.failMainWeb();
#endif
    return 0;
   case UPDATE_RESULT:a.takeUpdateResult();return 0;
    case DEFERRED_UPDATE:a.dispatchDeferredAutomaticUpdate();return 0;
   case ENGINE_MESSAGE:
    if(a.engine&&!a.quitting&&!a.updateExitPending){
     const double now=monotonic();
     if(a.updateResultPoll>0&&now>=a.updateResultPoll){
      a.updateResultPoll=now+2*schedulerClockScale();
      a.takeUpdateResult();
      if(a.quitting||a.updateExitPending)return 0;
     }
     const bool scheduleDue=a.engine->scheduled()&&a.nextScheduleCheck<=now;
     a.tickTimer();
     const bool fallback=a.countdownRefresh.check(now,schedulerClockScale());
#ifdef EYEBREAK_TEST_BUILD
     if(fallback&&updates::client_detail::testFailureEnabled(L"EBR_GUI_TEST_NO_RENDER_TIMER")){
      char trace[160]{};
      std::snprintf(trace,sizeof(trace),"countdown-fallback mono=%.3f cycle=%llu queue_ms=%lu ui_thread=%lu\n",
       now,static_cast<unsigned long long>(a.engine->snapshot().cycle),
       static_cast<unsigned long>(GetTickCount()-DWORD(GetMessageTime())),
       static_cast<unsigned long>(GetCurrentThreadId()));
      testUpdateDiagnostic(trace);
     }
#endif
     if(a.settings.trayAppearance!=0||fallback)a.refreshTimerDisplay(false);
     else a.updateTray();
     if(fallback&&!a.renderTimerInterval)a.updateRenderTimer();
     a.schedule(false);a.dispatchDeferredAutomaticUpdate();
     if(scheduleDue){a.updateAccessibleTimer();a.updateScheduleStatus();if(!a.hidden&&a.page==0)InvalidateRect(hwnd,nullptr,FALSE);}
    }
    return 0;
   case WM_APP+3:
    if(a.settingsUnavailable||a.timerUnavailable)a.error(L"Some saved data couldn't be read or backed up safely. The affected files will be left in place. Restart Eye Break Reminder after checking their availability.");
    else a.error(L"Eye Break Reminder saved a recovery copy of damaged data and loaded defaults or a fresh timer.");
    return 0;
   case WM_APP+4:if(a.settings.tray&&IsIconic(hwnd))a.hideMain();return 0;
   case HISTORY_SAVE_FAILED:if(!a.quitting)a.error(L"History couldn’t be saved. Check available disk space and permissions.");return 0;
    case PREVIEW_REFRESH:a.previewRefreshPosted=false;a.refreshPreview();return 0;
    case RESIZE_REFRESH:InterlockedExchange(&a.resizeRefreshPosted,0);if(!a.quitting&&InterlockedCompareExchange(&a.interactiveResize,0,0)!=0)a.refreshTimerDisplay(false);return 0;
   case TRAY_MESSAGE:{UINT event=LOWORD(l);if(event==WM_LBUTTONUP||event==NIN_SELECT||event==NIN_KEYSELECT||event==NIN_BALLOONUSERCLICK)a.showMain();else if(event==WM_CONTEXTMENU||event==WM_RBUTTONUP)a.trayMenu({GET_X_LPARAM(w),GET_Y_LPARAM(w)});return 0;}
   case MM_WOM_DONE:if(a.audio&&a.audio->done(w,l)&&!a.audio->preview&&a.settings.repeat&&a.settings.alarm&&a.engine->snapshot().phase==Phase::Break&&!a.engine->snapshot().held&&!a.locked&&!a.sleeping)a.audio->play(a.settings);return 0;
   case WM_POWERBROADCAST:if(w==PBT_APMSUSPEND){a.sleeping=true;a.suspend(false);}else if(w==PBT_APMRESUMEAUTOMATIC||w==PBT_APMRESUMESUSPEND){a.sleeping=false;a.wake();}return TRUE;
   case WM_WTSSESSION_CHANGE:if(w==WTS_SESSION_LOCK){a.locked=true;a.suspend(true);}else if(w==WTS_SESSION_UNLOCK){a.locked=false;a.wake();}return 0;
   case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:return a.color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l));case WM_CTLCOLOREDIT:return a.color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),true);
   case WM_QUERYENDSESSION:if(a.engine){a.saveSettings();a.saveTimer();if(a.historyWriteFailed)a.saveHistory();}return TRUE;
   case WM_CLOSE:a.closeMain();return 0;
   case WM_DESTROY:{
#ifdef EYEBREAK_WEBVIEW2
   a.mainWeb.close();a.mainWebModel.clear();
#endif
   a.quitting=true;if(a.updateDispatch){std::lock_guard<std::mutex> lock(a.updateDispatch->mutex);a.updateDispatch->target=nullptr;a.updateDispatch->pending.reset();}if(a.updateCheckWorker.joinable())a.updateCheckWorker.detach();KillTimer(hwnd,RENDER);KillTimer(hwnd,CHECKPOINT);KillTimer(hwnd,SCROLL);a.stopScheduler();if(a.trayAdded)Shell_NotifyIconW(NIM_DELETE,&a.trayData);a.releaseTrayIcons();WTSUnRegisterSessionNotification(hwnd);if(a.trayMenuOwner){DestroyWindow(a.trayMenuOwner);a.trayMenuOwner=nullptr;}PostQuitMessage(0);return 0;}
  }return DefWindowProcW(hwnd,msg,w,l);
 }
 int run(HINSTANCE h,int show){instance=h;app=this;InitializeCriticalSection(&deadlineLock);stopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);dueEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!stopEvent||!dueEvent)throw std::runtime_error("Timer scheduler unavailable");
   INITCOMMONCONTROLSEX common{sizeof(common),ICC_STANDARD_CLASSES|ICC_LISTVIEW_CLASSES|ICC_UPDOWN_CLASS|ICC_BAR_CLASSES|ICC_DATE_CLASSES};InitCommonControlsEx(&common);icon=LoadIconW(instance,MAKEINTRESOURCEW(1));
  smallIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,
   GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
  WNDCLASSEXW cls{};cls.cbSize=sizeof(cls);cls.hInstance=instance;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=cls.hIconSm=icon;cls.style=0;cls.lpfnWndProc=mainProc;cls.lpszClassName=CLASS;RegisterClassExW(&cls);cls.style=0;cls.lpfnWndProc=breakProc;cls.lpszClassName=BREAK_CLASS;RegisterClassExW(&cls);cls.style=0;cls.lpfnWndProc=paneProc;cls.lpszClassName=L"EyeBreakReminder.Settings";RegisterClassExW(&cls);cls.style=0;
  cls.lpfnWndProc=DefWindowProcW;cls.lpszClassName=TRAY_MENU_CLASS;RegisterClassExW(&cls);
  trayMenuOwner=CreateWindowExW(WS_EX_TOOLWINDOW,TRAY_MENU_CLASS,L"",WS_POPUP,0,0,0,0,nullptr,nullptr,instance,nullptr);if(!trayMenuOwner)throw std::runtime_error("Tray menu window unavailable");
  main=CreateWindowExW(WS_EX_APPWINDOW|WS_EX_CONTROLPARENT,CLASS,MAIN_TITLE,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,820,720,nullptr,nullptr,instance,nullptr);if(!main)throw std::runtime_error("Window unavailable");updateDispatch=std::make_shared<UpdateDispatch>();updateDispatch->target=main;audio=std::make_unique<Audio>(main);audio->changed=[this]{postPreviewRefresh();};load();dpi=GetDpiForWindow(main);fluent::setCaptionIcon(main,dpi);
  auto list=monitors();Monitor selected=preferred(settings,main);for(auto&m:list)if(settings.x>=m.work.left&&settings.x<m.work.right&&settings.y>=m.work.top&&settings.y<m.work.bottom)selected=m;RECT work=selected.work;
  // Locate the hidden HWND on the target display before converting persisted 96-DPI dimensions.
  SetWindowPos(main,nullptr,work.left,work.top,1,1,SWP_NOZORDER|SWP_NOACTIVATE);
  dpi=GetDpiForWindow(main);
  textScale=systemTextScale();
  RECT minimum{0,0,px(620),px(minimumTimerLogicalHeight())};
  AdjustWindowRectExForDpi(&minimum,DWORD(GetWindowLongPtrW(main,GWL_STYLE)),FALSE,
   DWORD(GetWindowLongPtrW(main,GWL_EXSTYLE)),dpi);
  const int width=std::min(std::max(px(settings.width),int(minimum.right-minimum.left)),int(work.right-work.left));
  const int height=std::min(std::max(px(settings.height),int(minimum.bottom-minimum.top)),int(work.bottom-work.top));
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
  settings.tray=false;
  const int x=std::max(int(work.left),int(work.right)-width-px(24));
  const int y=work.top+px(24);
#else
  const int x=settings.x==-32000?work.left+(work.right-work.left-width)/2:settings.x;
  const int y=settings.y==-32000?work.top+(work.bottom-work.top-height)/2:settings.y;
#endif
  const RECT bounds=fitMainBounds({x,y,x+width,y+height},work);
  SetWindowPos(main,nullptr,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOZORDER|SWP_NOACTIVATE);
  createControls();
  SendMessageW(main,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEACCEL|UISF_HIDEFOCUS),0);
  applyTheme();addTray();WTSRegisterSessionNotification(main,NOTIFY_FOR_THIS_SESSION);
   engine->changed=[this]{changed();};engine->environmentChanged=[this]{environmentChanged();};engine->due=[this](auto cycle,bool alarm){breakDue(cycle,alarm);};engine->breakCompleted=[this](auto cycle,bool alarm){breakCompleted(cycle,alarm);};engine->ended=[this](Record record){if(settings.history&&!historyUnavailable){history.push_back(record);if(history.size()>10000)history.erase(history.begin());saveHistory();updateHistory();}};
   worker=CreateThread(nullptr,0,Application::work,this,0,nullptr);if(!worker)throw std::runtime_error("Timer worker unavailable");changed();SetTimer(main,CHECKPOINT,30000,nullptr);
   const bool startupFullscreen=engine->snapshot().fullscreen;
   if(startupFullscreen&&trayAdded)hidden=true;
   else ShowWindow(main,startupFullscreen?SW_SHOWMINNOACTIVE:show);
   UpdateWindow(main);updateRenderTimer();if(!startupFullscreen)SetFocus(nav[0]);confirmUpdateStartup();
   if(settings.autoCheckUpdates&&(settings.updateLastCheck==0||std::time(nullptr)-settings.updateLastCheck>=24*60*60))startUpdateCheck(true);
  HWND lastFocus=nullptr;MSG message{};BOOL messageResult=0;while((messageResult=GetMessageW(&message,nullptr,0,0))>0){
#ifdef EYEBREAK_WEBVIEW2
   if(enterWebContent(message))continue;
#endif
   if(handleSidebarArrow(message))continue;
   if(handleStatisticsCalendarMessage(message))continue;
   if(message.message==WM_MOUSEWHEEL&&handleWheel(message))continue;
   if(handleScrollKey(message))continue;
   if(message.message==WM_KEYDOWN&&GetKeyState(VK_CONTROL)<0){if(message.wParam=='R'){engine->reset();continue;}if(message.wParam=='B'&&GetKeyState(VK_SHIFT)<0){engine->takeBreak();continue;}if(message.wParam==VK_OEM_COMMA){showMain();switchPage(2,previousSettingsSection);SetFocus(nav[2]);continue;}}
   if(message.message==WM_SYSKEYDOWN&&message.wParam=='T'&&GetKeyState(VK_MENU)<0&&
      GetAncestor(message.hwnd,GA_ROOT)==main){switchPage(0);SetFocus(nav[0]);continue;}
   if(message.message==WM_KEYDOWN&&message.wParam==VK_RETURN){HWND focus=GetFocus();wchar_t clsName[32]{};GetClassNameW(focus,clsName,32);if(wcscmp(clsName,L"Button")==0){SendMessageW(focus,BM_CLICK,0,0);continue;}
    // Enter in a schedule time field stores (or rejects) the typed time without leaving the field.
    int focusId=GetDlgCtrlID(focus);if(_wcsicmp(clsName,L"Edit")==0&&focusId>=PERIOD_BASE&&focusId<PERIOD_END){command(focusId,EN_KILLFOCUS);SendMessageW(focus,EM_SETSEL,0,-1);continue;}}
   if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE&&breakWindow){engine->finish(false);continue;}
   HWND dialog=breakWindow&&IsChild(breakWindow,GetFocus())?breakWindow:main;if(!IsDialogMessageW(dialog,&message)){TranslateMessage(&message);DispatchMessageW(&message);}HWND focus=GetFocus();if(focus!=lastFocus){lastFocus=focus;ensureFocused(focus);ensureBreakVisible(focus);dashboardEnsureFocused(focus);}}
  if(IsWindow(main))DestroyWindow(main);
  stopScheduler();
  audio->changed=nullptr;audio.reset();clearAccessibleNames();if(accessibility){accessibility->Release();accessibility=nullptr;}if(backgroundBrush)DeleteObject(backgroundBrush);if(surfaceBrush)DeleteObject(surfaceBrush);if(normalFont)DeleteObject(normalFont);
  if(headingFont)DeleteObject(headingFont);
  if(tabFont)DeleteObject(tabFont);
  if(smallFont)DeleteObject(smallFont);
  if(titleFont)DeleteObject(titleFont);
  if(numberFont)DeleteObject(numberFont);
  if(countFont)DeleteObject(countFont);
  CloseHandle(stopEvent);CloseHandle(dueEvent);DeleteCriticalSection(&deadlineLock);return messageResult<0?1:0;
 }
};
Application*Application::app=nullptr;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show){
 OSVERSIONINFOEXW version{};version.dwOSVersionInfoSize=sizeof(version);GetVersionExW(reinterpret_cast<OSVERSIONINFOW*>(&version));if(version.dwMajorVersion<10||version.dwBuildNumber<22000){MessageBoxW(nullptr,L"Eye Break Reminder requires Windows 11 x64.",L"Eye Break Reminder",MB_OK|MB_ICONINFORMATION);return 1;}
 SYSTEM_INFO system{};GetNativeSystemInfo(&system);if(system.wProcessorArchitecture!=PROCESSOR_ARCHITECTURE_AMD64){MessageBoxW(nullptr,L"This release supports Windows 11 x64.",L"Eye Break Reminder",MB_OK);return 1;}
 int argumentCount=0;LPWSTR*arguments=CommandLineToArgvW(GetCommandLineW(),&argumentCount);
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
 if(!arguments)return 1;
 LocalFree(arguments);
 if(argumentCount!=1)return 2;
#else
  bool authorizedUpdateStart=false;
  if(arguments){
#ifdef EYEBREAK_TEST_BUILD
   if((argumentCount==2||argumentCount==3)&&(wcscmp(arguments[1],L"--test-coordinator-success")==0||wcscmp(arguments[1],L"--test-coordinator-failure")==0)){
    const bool success=wcscmp(arguments[1],L"--test-coordinator-success")==0;
    const bool dark=argumentCount==2||wcscmp(arguments[2],L"light")!=0;
    LocalFree(arguments);return updates::runCoordinatorVisualFixture(success,dark);
   }
#endif
   if(argumentCount>=2&&wcscmp(arguments[1],L"--update-coordinator")==0){int result=argumentCount==3?updates::runCoordinator(arguments[2]):2;LocalFree(arguments);return result;}
   if(argumentCount>=2&&wcscmp(arguments[1],L"--update-recover")==0){
    const auto coordinator=eye::win::executable();
    const auto transaction=argumentCount==3?std::wstring(arguments[2]):updates::parentPath(coordinator)+L"\\transaction.ini";
    const int result=argumentCount<=3&&!coordinator.empty()?updates::runRecovery(transaction,coordinator):2;
    LocalFree(arguments);return result;
   }
  for(int i=1;i<argumentCount;++i){
    if(wcscmp(arguments[i],L"--update-confirm")==0&&i+1<argumentCount){std::wstring nonce=arguments[++i];if(nonce.size()==36&&nonce.find_first_not_of(L"0123456789abcdefABCDEF-")==std::wstring::npos){startupUpdateNonce=std::move(nonce);authorizedUpdateStart=true;}}
    else if(wcscmp(arguments[i],L"--update-cleanup")==0&&i+2<argumentCount){startupCleanupDirectory=arguments[++i];try{auto pid=std::stoul(arguments[++i]);if(pid>0&&pid<=UINT32_MAX){startupCoordinatorPid=DWORD(pid);authorizedUpdateStart=true;}}catch(...){startupCleanupDirectory.clear();startupCoordinatorPid=0;}}
  }
  LocalFree(arguments);
 }
  if(!authorizedUpdateStart&&updates::coordinatorActive())return 0;
#endif
#ifdef EYEBREAK_WEBVIEW2
 if(!web::runtimeAvailable()){
#ifndef EYEBREAK_LOCAL_RENDER_BUILD
  if(!authorizedUpdateStart)web::offerRuntimeDownload();
#else
  web::offerRuntimeDownload();
#endif
  return 3;
 }
#endif
 HANDLE mutex=CreateMutexW(nullptr,FALSE,INSTANCE_MUTEX);
 if(!mutex)return 1;
 if(GetLastError()==ERROR_ALREADY_EXISTS){for(int i=0;i<12;++i){HWND existing=FindWindowW(CLASS,nullptr);if(existing){DWORD pid=0;GetWindowThreadProcessId(existing,&pid);AllowSetForegroundWindow(pid);PostMessageW(existing,RegisterWindowMessageW(ACTIVATE_MESSAGE),0,0);break;}Sleep(100);}CloseHandle(mutex);return 0;}
 HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);ULONG_PTR graphics=0;Gdiplus::GdiplusStartupInput input;if(Gdiplus::GdiplusStartup(&graphics,&input,nullptr)!=Gdiplus::Ok){CloseHandle(mutex);return 1;}
 int result=1;try{Application app;result=app.run(instance,show);}catch(const std::exception&){MessageBoxW(nullptr,L"Eye Break Reminder couldn't start. Please close the app and try again.",L"Eye Break Reminder",MB_OK|MB_ICONERROR);}
 Gdiplus::GdiplusShutdown(graphics);if(SUCCEEDED(com))CoUninitialize();CloseHandle(mutex);return result;
}
