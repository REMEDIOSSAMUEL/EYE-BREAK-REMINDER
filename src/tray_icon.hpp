#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core.hpp"
#include <windows.h>
#include <gdiplus.h>
#include <objidl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace eye::tray {
enum class Appearance : int { Original=0, Numerical=1, Circular=2 };
enum class State : int { Running, Due, Paused, Break, BreakPaused, Snoozed, Deferred, Inactive };
struct Presentation {
 State state=State::Running;
 double remaining=0;
 double duration=0;
 bool idle=false;
 bool suspended=false;
 double remainingFraction() const {return duration>0&&std::isfinite(duration)?std::clamp(remaining/duration,0.0,1.0):0.0;}
 bool hasCountdown() const {return state==State::Running||state==State::Paused||state==State::Break||state==State::BreakPaused||state==State::Snoozed;}
};
inline bool validAppearance(int value){return value>=int(Appearance::Original)&&value<=int(Appearance::Circular);}
inline int safeAppearance(int value){return validAppearance(value)?value:int(Appearance::Original);}
inline Presentation present(const Snapshot&s,bool suspended=false){
 Presentation p;p.remaining=std::isfinite(s.remaining)?std::max(0.0,s.remaining):0.0;p.duration=std::isfinite(s.duration)&&s.duration>0?s.duration:0;p.idle=s.idle;p.suspended=suspended;
 if(s.pending){p.state=State::Deferred;return p;}
 if(s.phase==Phase::Break){p.state=(s.paused||suspended)?State::BreakPaused:State::Break;return p;}
 if(s.paused||s.idle||suspended){p.state=State::Paused;return p;}
 if(s.held&&s.phase!=Phase::Break){p.state=State::Inactive;return p;}
 p.state=s.phase==Phase::Snooze?State::Snoozed:s.remaining<=0?State::Due:State::Running;return p;
}
inline int roundedMinutes(double seconds){if(!std::isfinite(seconds)||seconds<=0)return 1;return std::max(1,int(std::min(1000000.0,std::ceil(seconds/60.0))));}
inline std::wstring numericalLabel(double seconds){const int minutes=roundedMinutes(seconds);if(minutes<=99)return std::to_wstring(minutes);const int hours=minutes/60;if(minutes%60==0&&hours<=99)return std::to_wstring(hours)+L"h";return L">99";}
inline std::wstring remainingText(double seconds){
 if(!std::isfinite(seconds)||seconds<=0)return L"0s";
 const auto total=static_cast<std::uint64_t>(std::min(86400000.0,std::ceil(seconds)));
 const auto hours=total/3600,minutes=(total/60)%60,secs=total%60;
 if(hours)return std::to_wstring(hours)+L"h "+std::to_wstring(minutes)+L"m"+(secs?L" "+std::to_wstring(secs)+L"s":L"");
 if(minutes){std::wstring out=std::to_wstring(minutes)+L"m ";if(secs<10)out+=L"0";return out+std::to_wstring(secs)+L"s";}
 return std::to_wstring(secs)+L"s";
}
inline std::wstring tooltip(const Snapshot&s,bool suspended=false,const std::wstring&pauseReason=L""){
 const auto p=present(s,suspended);std::wstring detail;
 switch(p.state){
  case State::Inactive: detail=L"Outside scheduled hours";break;
  case State::Deferred: detail=s.fullscreen?L"Waiting for fullscreen activity to end":s.idle?L"Break reminder pending — computer inactive":L"Break reminder pending";break;
  case State::Break: detail=L"Eye break in progress — "+remainingText(p.remaining)+L" remaining";break;
  case State::BreakPaused: detail=L"Eye break paused — "+remainingText(p.remaining)+L" remaining";break;
  case State::Due: detail=L"Next eye break is due";break;
  case State::Snoozed: detail=p.remaining<=0?L"Snoozed — reminder due":L"Snoozed — next reminder in "+remainingText(p.remaining);break;
  case State::Paused:
   if(!pauseReason.empty())detail=L"Paused — "+pauseReason+L" — "+remainingText(p.remaining)+L" remaining";
   else if(s.held)detail=L"Paused — outside scheduled hours — "+remainingText(p.remaining)+L" remaining";
   else if(s.idle)detail=L"Paused — computer inactive — "+remainingText(p.remaining)+L" remaining";
   else detail=L"Paused — "+remainingText(p.remaining)+L" remaining";
   break;
  case State::Running: detail=p.remaining<=0?L"Next eye break is due":L"Next break in "+remainingText(p.remaining);break;
 }
 std::wstring result=L"Eye Break Reminder — "+detail;
 // Legacy Shell_NotifyIcon tooltips are limited to 127 visible characters.
 if(result.size()>127){result.resize(126);result.push_back(L'…');}
 return result;
}
inline std::wstring displayText(Appearance appearance,const Presentation&p){
 if(appearance==Appearance::Numerical){
  switch(p.state){case State::Running:return numericalLabel(p.remaining);case State::Due:return L"0";case State::Paused:case State::BreakPaused:return L"||";case State::Break:return L"B";case State::Snoozed:return L"S";case State::Deferred:return L"…";case State::Inactive:return L"—";}
 }
 return L"";
}
inline Gdiplus::Color color(COLORREF value,BYTE alpha=255){return Gdiplus::Color(alpha,GetRValue(value),GetGValue(value),GetBValue(value));}
inline void centeredText(Gdiplus::Graphics&g,const std::wstring&text,float x,float y,float width,float height,float emSize,COLORREF ink){
 if(text.empty())return;
 Gdiplus::FontFamily family(L"Segoe UI");Gdiplus::Font font(&family,emSize,Gdiplus::FontStyleBold,Gdiplus::UnitPixel);Gdiplus::SolidBrush brush(color(ink));Gdiplus::StringFormat format;format.SetAlignment(Gdiplus::StringAlignmentCenter);format.SetLineAlignment(Gdiplus::StringAlignmentCenter);format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);Gdiplus::RectF bounds(x,y,width,height);g.DrawString(text.c_str(),int(text.size()),&font,bounds,&format,&brush);
}
inline void drawEye(Gdiplus::Graphics&g,float cx,float cy,float size,COLORREF accent){
 const float left=cx-size*0.5f,top=cy-size*0.32f,w=size,h=size*0.64f;Gdiplus::GraphicsPath eye;eye.AddBezier(left,cy,left+w*.23f,top,left+w*.77f,top,left+w,cy);eye.AddBezier(left+w,cy,left+w*.77f,top+h,left+w*.23f,top+h,left,cy);eye.CloseFigure();Gdiplus::Pen outline(Gdiplus::Color(245,255,255,255),std::max(0.8f,size*.09f));outline.SetLineJoin(Gdiplus::LineJoinRound);g.DrawPath(&outline,&eye);Gdiplus::SolidBrush iris(color(RGB(255,255,255)));Gdiplus::SolidBrush pupil(color(accent));const float irisSize=size*.37f;g.FillEllipse(&iris,cx-irisSize/2,cy-irisSize/2,irisSize,irisSize);const float pupilSize=size*.19f;g.FillEllipse(&pupil,cx-pupilSize/2,cy-pupilSize/2,pupilSize,pupilSize);
}
inline void drawPauseGlyph(Gdiplus::Graphics&g,float cx,float cy,float width,float height,COLORREF ink){Gdiplus::SolidBrush brush(color(ink));const float bar=std::max(1.0f,width*.19f),gap=bar*.65f;g.FillRectangle(&brush,cx-gap/2-bar,cy-height/2,bar,height);g.FillRectangle(&brush,cx+gap/2,cy-height/2,bar,height);}
inline void drawHourglass(Gdiplus::Graphics&g,float cx,float cy,float width,float height,COLORREF ink){Gdiplus::Pen pen(color(ink),std::max(1.0f,width*.13f));pen.SetStartCap(Gdiplus::LineCapRound);pen.SetEndCap(Gdiplus::LineCapRound);g.DrawLine(&pen,cx-width/2,cy-height/2,cx+width/2,cy-height/2);g.DrawLine(&pen,cx-width/2,cy+height/2,cx+width/2,cy+height/2);g.DrawLine(&pen,cx-width/2,cy-height/2,cx+width/2,cy+height/2);g.DrawLine(&pen,cx+width/2,cy-height/2,cx-width/2,cy+height/2);}
inline void draw(Gdiplus::Graphics&g,Appearance appearance,const Presentation&p,int size,COLORREF workAccent,COLORREF breakAccent){
 if(size<=0)return;
 g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias8x8);g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
 const float s=float(size),cx=s/2,cy=s/2;const COLORREF ink=RGB(255,255,255),neutral=RGB(113,128,150);
 if(appearance==Appearance::Numerical){Gdiplus::SolidBrush background(color(p.state==State::Break||p.state==State::BreakPaused?breakAccent:workAccent));g.FillEllipse(&background,.45f,.45f,s-.9f,s-.9f);const auto label=displayText(appearance,p);if(label==L"||")drawPauseGlyph(g,cx,cy,s*.25f,s*.48f,ink);else if(label==L"…")drawHourglass(g,cx,cy,s*.37f,s*.45f,ink);else if(label==L"—"){Gdiplus::Pen dash(color(ink),std::max(1.2f,s*.1f));dash.SetStartCap(Gdiplus::LineCapRound);dash.SetEndCap(Gdiplus::LineCapRound);g.DrawLine(&dash,cx-s*.19f,cy,cx+s*.19f,cy);}else centeredText(g,label,.5f,.1f,s-1,s-.2f,std::max(6.0f,s*(label.size()==1?.68f:label.size()==2?.51f:.41f)),ink);return;}
 const float stroke=std::max(1.15f,s*.105f),pad=stroke*.8f,d=s-2*pad;Gdiplus::Pen track(Gdiplus::Color(178,GetRValue(neutral),GetGValue(neutral),GetBValue(neutral)),stroke);track.SetStartCap(Gdiplus::LineCapRound);track.SetEndCap(Gdiplus::LineCapRound);g.DrawEllipse(&track,pad+stroke/2,pad+stroke/2,d-stroke,d-stroke);
 if(p.hasCountdown()&&p.remainingFraction()>0){const COLORREF arcColor=(p.state==State::Break||p.state==State::BreakPaused)?breakAccent:workAccent;Gdiplus::Pen arc(color(arcColor),stroke);arc.SetStartCap(Gdiplus::LineCapRound);arc.SetEndCap(Gdiplus::LineCapRound);const float sweep=std::min(359.8f,float(360.0*p.remainingFraction()));g.DrawArc(&arc,pad+stroke/2,pad+stroke/2,d-stroke,d-stroke,-90.0f,sweep);}
 const float eyeSize=s*.43f;drawEye(g,cx,cy-s*.015f,eyeSize,workAccent);
 if(p.state==State::Paused||p.state==State::BreakPaused)drawPauseGlyph(g,cx,cy+s*.29f,s*.19f,s*.25f,workAccent);
 else if(p.state==State::Deferred)drawHourglass(g,cx,cy+s*.30f,s*.20f,s*.25f,workAccent);
 else if(p.state==State::Inactive){Gdiplus::Pen dash(color(workAccent),std::max(1.1f,s*.07f));dash.SetStartCap(Gdiplus::LineCapRound);dash.SetEndCap(Gdiplus::LineCapRound);g.DrawLine(&dash,cx-s*.12f,cy+s*.31f,cx+s*.12f,cy+s*.31f);}
 else if(p.state==State::Break)centeredText(g,L"B",cx-s*.11f,cy+s*.21f,s*.22f,s*.20f,std::max(4.0f,s*.17f),ink);
 else if(p.state==State::Snoozed)centeredText(g,L"S",cx-s*.11f,cy+s*.21f,s*.22f,s*.20f,std::max(4.0f,s*.17f),ink);
}
inline HICON createIcon(Appearance appearance,const Presentation&p,int size,COLORREF workAccent,COLORREF breakAccent){
 if(size<1||size>256)return nullptr;
 Gdiplus::Bitmap bitmap(size,size,PixelFormat32bppPARGB);if(bitmap.GetLastStatus()!=Gdiplus::Ok)return nullptr;
 Gdiplus::Graphics graphics(&bitmap);if(graphics.GetLastStatus()!=Gdiplus::Ok)return nullptr;
 graphics.Clear(Gdiplus::Color(0,0,0,0));draw(graphics,appearance,p,size,workAccent,breakAccent);
 Gdiplus::Rect rectangle(0,0,size,size);Gdiplus::BitmapData data{};if(bitmap.LockBits(&rectangle,Gdiplus::ImageLockModeRead,PixelFormat32bppPARGB,&data)!=Gdiplus::Ok)return nullptr;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=size;info.bmiHeader.biHeight=-size;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;void*bits=nullptr;HBITMAP colorBitmap=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,&bits,nullptr,0);HBITMAP mask=CreateBitmap(size,size,1,1,nullptr);
 bool copied=colorBitmap&&mask&&bits; if(copied){for(int y=0;y<size;++y)std::memcpy(static_cast<std::uint8_t*>(bits)+std::size_t(y)*size*4,static_cast<const std::uint8_t*>(data.Scan0)+std::ptrdiff_t(y)*data.Stride,std::size_t(size)*4);}
 bitmap.UnlockBits(&data);HICON icon=nullptr;if(copied){ICONINFO ii{};ii.fIcon=TRUE;ii.hbmColor=colorBitmap;ii.hbmMask=mask;icon=CreateIconIndirect(&ii);}if(mask)DeleteObject(mask);if(colorBitmap)DeleteObject(colorBitmap);return icon;
}
struct IconSelection { HICON icon=nullptr; bool owned=false; bool fallback=false; };
inline IconSelection createIconOrFallback(Appearance appearance,const Presentation&p,int size,COLORREF workAccent,COLORREF breakAccent,HICON original){
 HICON generated=createIcon(appearance,p,size,workAccent,breakAccent);
 return generated?IconSelection{generated,true,false}:IconSelection{original,false,true};
}
inline std::wstring pngDataUri(HICON icon){
 if(!icon)return{};
 Gdiplus::Bitmap bitmap(icon);
 if(bitmap.GetLastStatus()!=Gdiplus::Ok)return{};
 IStream*stream=nullptr;
 if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream)))return{};
 const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
 std::wstring result;
 STATSTG info{};
 if(bitmap.Save(stream,&png,nullptr)==Gdiplus::Ok&&SUCCEEDED(stream->Stat(&info,STATFLAG_NONAME))&&info.cbSize.QuadPart>0&&info.cbSize.QuadPart<=1024*1024){
  std::vector<unsigned char>bytes(std::size_t(info.cbSize.QuadPart));
  LARGE_INTEGER start{};ULONG read=0;
  if(SUCCEEDED(stream->Seek(start,STREAM_SEEK_SET,nullptr))&&SUCCEEDED(stream->Read(bytes.data(),ULONG(bytes.size()),&read))&&read==bytes.size()){
   constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   result=L"data:image/png;base64,";
   result.reserve(result.size()+((bytes.size()+2)/3)*4);
   for(std::size_t i=0;i<bytes.size();i+=3){
    const std::uint32_t value=(std::uint32_t(bytes[i])<<16)|(i+1<bytes.size()?std::uint32_t(bytes[i+1])<<8:0)|(i+2<bytes.size()?bytes[i+2]:0);
    result.push_back(wchar_t(alphabet[(value>>18)&63]));result.push_back(wchar_t(alphabet[(value>>12)&63]));
    result.push_back(i+1<bytes.size()?wchar_t(alphabet[(value>>6)&63]):L'=');result.push_back(i+2<bytes.size()?wchar_t(alphabet[value&63]):L'=');
   }
  }
 }
 stream->Release();
 return result;
}
} // namespace eye::tray
