struct OverviewLayout {
 RECT timer{},today{},reminders{},advice{},schedule{},completionTrack{};
 TimerGeometry ring{};
};

HBRUSH formCardBrush{};
OverviewLayout overview;
fluent::PaintBuffer ringBuffer;
HWND overviewBar{};
ScrollModel overviewScroll;
std::vector<Placement> overviewControls;
int overviewMaximum=0,overviewViewport=0,overviewApplied=0;
std::optional<unsigned> overviewCompletion;
std::int64_t overviewDay=INT64_MIN;

COLORREF formCardColor() const {return colors.surface;}
COLORREF cardBorderColor() const {
 return colors.contrast?colors.line:mix(colors.surface,colors.line,38);
}
COLORREF sidebarColor() const {
 return colors.contrast?colors.background:mix(colors.background,colors.surface,48);
}
void paintCard(HDC dc,RECT bounds,UINT surfaceDpi=0) const {
 if(bounds.right-bounds.left<2||bounds.bottom-bounds.top<2)return;
 if(colors.contrast){
  FillRect(dc,&bounds,formCardBrush);
  HBRUSH edge=CreateSolidBrush(colors.line);
  FrameRect(dc,&bounds,edge);
  DeleteObject(edge);
  return;
 }
 const float scale=float(surfaceDpi?surfaceDpi:dpi)/96.0f;
 const float width=float(bounds.right-bounds.left)-scale,height=float(bounds.bottom-bounds.top)-scale;
 if(width<=0||height<=0){FillRect(dc,&bounds,formCardBrush);return;}
 Gdiplus::Graphics graphics(dc);
 graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
 Gdiplus::GraphicsPath path;
 roundedRect(path,float(bounds.left)+scale/2,float(bounds.top)+scale/2,width,height,18.0f*scale);
 Gdiplus::SolidBrush fill(fluent::color(formCardColor()));
 Gdiplus::Pen edge(fluent::color(cardBorderColor()),scale);
 graphics.FillPath(&fill,&path);
 graphics.DrawPath(&edge,&path);
}
int railWidth(int width) const {
 if(colors.systemContrast)
  return std::min(px(214*std::min(textScale,1.65)),std::max(px(104),width*2/5));
 if(width>=px(765*std::min(textScale,1.65)))
  return px(214*std::min(textScale,1.65));
 return px(62);
}
geometry::Column pageColumn(int width) const {
 const int rail=railWidth(width),pad=px(width<px(760)?16:24);
 const int available=std::max(1,width-rail-pad*2);
 const int content=std::min(px(1220),available);
 return {rail+pad+(available-content)/2,content};
}
int pageContentTop() const {return px(26)+px(39*textScale);}

static LRESULT CALLBACK overviewCardHeadingProc(HWND window,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
 if(message==WM_PAINT){
  PAINTSTRUCT paint{};
  const HDC target=BeginPaint(window,&paint);
  if(target){
   RECT bounds{};
   GetClientRect(window,&bounds);
   HDC buffer{};
   const HPAINTBUFFER frame=BeginBufferedPaint(target,&bounds,BPBF_COMPATIBLEBITMAP,nullptr,&buffer);
   DefSubclassProc(window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(frame?buffer:target),PRF_CLIENT);
   if(frame)EndBufferedPaint(frame,TRUE);
  }
  EndPaint(window,&paint);
  return 0;
 }
 if(message==WM_NCDESTROY)RemoveWindowSubclass(window,overviewCardHeadingProc,id);
 return DefSubclassProc(window,message,w,l);
}

void createOverview() {
 for(const auto& label:std::array<std::pair<int,const wchar_t*>,7>{
  {{OVERVIEW_TITLE,L"Overview"},{OVERVIEW_TODAY,L"Today"},
   {OVERVIEW_TOTAL,L""},{OVERVIEW_TOTAL_LABEL,L"Completed breaks"},{OVERVIEW_RATE,L""},
   {OVERVIEW_REMINDERS,L"Intelligent reminders"},{OVERVIEW_REMINDER_STATUS,L""}}})
  control(L"STATIC",label.second,SS_LEFT|SS_NOPREFIX|
   (label.first==OVERVIEW_REMINDER_STATUS?SS_OWNERDRAW:0),label.first,0);
 for(const int id:{OVERVIEW_TODAY,OVERVIEW_REMINDERS})
  SetWindowSubclass(find(id),overviewCardHeadingProc,1,0);
 control(L"BUTTON",L"View history",BS_PUSHBUTTON,OVERVIEW_HISTORY,0);
 control(L"BUTTON",L"Open settings",BS_PUSHBUTTON,OVERVIEW_SETTINGS,0);
 overviewBar=CreateWindowExW(0,L"SCROLLBAR",nullptr,WS_CHILD|SBS_VERT,0,0,1,1,main,nullptr,instance,nullptr);
 if(!overviewBar)throw std::runtime_error("Could not create Overview scrollbar");
}
void refreshOverviewToday() {
 if(!find(OVERVIEW_TOTAL))return;
 const auto day=localTime(utc()).day;
 overviewDay=day;
 const auto events=historyUnavailable?std::vector<insights::Event>{}:projectStatisticsHistory();
 const auto counts=insights::summarize(events,{day,day},23,insights::Period::Today).counts;
 const auto rate=counts.completionPercent();
 overviewCompletion=rate?std::optional<unsigned>(unsigned(*rate)):std::nullopt;
 SetWindowTextW(find(OVERVIEW_TOTAL),historyUnavailable?L"—":std::to_wstring(counts.completed).c_str());
 SetWindowTextW(find(OVERVIEW_RATE),rate?(std::to_wstring(*rate)+L"% completion rate").c_str():L"Completion rate unavailable");
 InvalidateRect(main,&overview.today,FALSE);
}
void refreshOverviewReminders(const Snapshot& snapshot) {
 HWND label=find(OVERVIEW_REMINDER_STATUS);
 if(!label)return;
 std::wstring value=L"Idle detection\t";
 value+=settings.idleDetection?L"On":L"Off";
 value+=L"\nInactivity threshold\t"+std::to_wstring(settings.idleThresholdMinutes)+L" min";
 value.append(L"\nIdle pause\t");
 value.append(snapshot.idle&&!snapshot.paused?L"Active":L"Inactive");
 value+=L"\nFull-screen detection\t";
 value+=settings.fullscreenDetection?L"On":L"Off";
 value+=L"\nReminder deferral\t";
 value+=snapshot.pending?L"Deferred":L"Not deferred";
 if(windowText(label)!=value){
  SetWindowTextW(label,value.c_str());
  InvalidateRect(label,nullptr,FALSE);
 }
}
 void paintOverviewReminderStatus(const DRAWITEMSTRUCT& item){
  auto draw=item;
  HDC buffer{};
  const HPAINTBUFFER paint=BeginBufferedPaint(item.hDC,&item.rcItem,BPBF_COMPATIBLEBITMAP,nullptr,&buffer);
  if(paint)draw.hDC=buffer;
  const auto value=windowText(draw.hwndItem);
  const int saved=SaveDC(draw.hDC);
  if(!saved){
   if(paint)EndBufferedPaint(paint,FALSE);
   return;
  }
  FillRect(draw.hDC,&draw.rcItem,formCardBrush);
  SetBkMode(draw.hDC,TRANSPARENT);
  const HFONT font=reinterpret_cast<HFONT>(SendMessageW(draw.hwndItem,WM_GETFONT,0,0));
  const int rowHeight=std::max(px(20),int(draw.rcItem.bottom-draw.rcItem.top)/5);
  const int iconSize=std::max(px(11),rowHeight/2),left=px(2),gap=px(8),rightPad=px(2);
  std::size_t start=0;int row=0;
  while(start<=value.size()&&row<5){
   const auto end=value.find(L'\n',start);
   const auto count=(end==std::wstring::npos?value.size():end)-start;
   const std::wstring line=value.substr(start,count);
   const auto split=line.find(L'\t');
   const std::wstring label=line.substr(0,split),status=split==std::wstring::npos?L"":line.substr(split+1);
   RECT bounds{draw.rcItem.left,draw.rcItem.top+row*rowHeight,draw.rcItem.right,
    std::min<LONG>(draw.rcItem.bottom,draw.rcItem.top+(row+1)*rowHeight)};
   if(!status.empty()){
    COLORREF ink=colors.secondary;bool active=false,enabled=false;
    if(label==L"Idle detection"||label==L"Full-screen detection")enabled=status==L"On";
    else active=status==L"Active"||status==L"Deferred";
    if(enabled)ink=colors.contrast?colors.foreground:(colors.dark?RGB(133,224,191):RGB(13,104,77));
    if(active)ink=colors.contrast?colors.foreground:(colors.dark?RGB(251,203,122):RGB(124,77,9));
    const int x=draw.rcItem.left+left,cy=(bounds.top+bounds.bottom)/2;
    Gdiplus::Graphics graphics(draw.hDC);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::Pen symbol(fluent::color(colors.contrast?colors.foreground:ink),float(std::max(1,px(1.3))));
    symbol.SetStartCap(Gdiplus::LineCapRound);symbol.SetEndCap(Gdiplus::LineCapRound);
    const float d=float(iconSize),cx=float(x)+d/2.0f,fy=float(cy)-d/2.0f;
    if(label==L"Idle detection"){
     graphics.DrawEllipse(&symbol,cx-d*.38f,fy+d*.12f,d*.76f,d*.76f);
     if(enabled){
      graphics.DrawLine(&symbol,cx-d*.2f,fy+d*.5f,cx-d*.04f,fy+d*.65f);
      graphics.DrawLine(&symbol,cx-d*.04f,fy+d*.65f,cx+d*.25f,fy+d*.32f);
     }else{
      graphics.DrawLine(&symbol,cx-d*.22f,fy+d*.72f,cx+d*.22f,fy+d*.28f);
     }
    }else if(label==L"Inactivity threshold"){
     graphics.DrawEllipse(&symbol,cx-d*.38f,fy+d*.12f,d*.76f,d*.76f);
     graphics.DrawLine(&symbol,cx,fy+d*.27f,cx,float(cy));
     graphics.DrawLine(&symbol,cx,float(cy),cx+d*.2f,float(cy)+d*.08f);
    }else if(label==L"Idle pause"){
     if(active){
      graphics.DrawLine(&symbol,cx-d*.2f,fy+d*.25f,cx-d*.2f,fy+d*.75f);
      graphics.DrawLine(&symbol,cx+d*.2f,fy+d*.25f,cx+d*.2f,fy+d*.75f);
     }else{
      Gdiplus::PointF play[3]={{cx-d*.2f,fy+d*.2f},{cx+d*.28f,float(cy)},{cx-d*.2f,fy+d*.8f}};
      graphics.DrawPolygon(&symbol,play,3);
     }
    }else if(label==L"Full-screen detection"){
     graphics.DrawRectangle(&symbol,cx-d*.38f,fy+d*.16f,d*.76f,d*.52f);
     graphics.DrawLine(&symbol,cx,fy+d*.68f,cx,fy+d*.82f);
     graphics.DrawLine(&symbol,cx-d*.2f,fy+d*.84f,cx+d*.2f,fy+d*.84f);
     if(!enabled)graphics.DrawLine(&symbol,cx-d*.35f,fy+d*.72f,cx+d*.34f,fy+d*.08f);
    }else if(label==L"Reminder deferral"){
     graphics.DrawArc(&symbol,cx-d*.3f,fy+d*.18f,d*.6f,d*.62f,200.0f,140.0f);
     graphics.DrawLine(&symbol,cx-d*.3f,fy+d*.5f,cx+d*.3f,fy+d*.5f);
     graphics.DrawEllipse(&symbol,cx-d*.08f,fy+d*.68f,d*.16f,d*.14f);
     if(active){
      graphics.DrawLine(&symbol,cx+d*.34f,fy+d*.16f,cx+d*.34f,fy+d*.37f);
      graphics.DrawLine(&symbol,cx+d*.34f,fy+d*.37f,cx+d*.45f,fy+d*.43f);
     }
    }
    const std::wstring visualLabel=label==L"Inactivity threshold"?L"Idle threshold":
     label==L"Full-screen detection"?L"Full-screen":
     label==L"Reminder deferral"?L"Deferral":label;
    SelectObject(draw.hDC,font?font:GetStockObject(DEFAULT_GUI_FONT));
    SIZE extent{};GetTextExtentPoint32W(draw.hDC,status.c_str(),int(status.size()),&extent);
    const int badgePad=px(7),badgeWidth=extent.cx+badgePad*2,badgeHeight=std::max(px(18),rowHeight-px(3));
    RECT badge{draw.rcItem.right-rightPad-badgeWidth,cy-badgeHeight/2,draw.rcItem.right-rightPad,cy-badgeHeight/2+badgeHeight};
    RECT labelRect{draw.rcItem.left+left+iconSize+gap,bounds.top,
     std::max(draw.rcItem.left+left+iconSize+gap,badge.left-px(5)),bounds.bottom};
    SetTextColor(draw.hDC,colors.foreground);
    DrawTextW(draw.hDC,visualLabel.c_str(),int(visualLabel.size()),&labelRect,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(!colors.contrast){
     Gdiplus::GraphicsPath shape;roundedRect(shape,float(badge.left),float(badge.top),float(badge.right-badge.left),float(badge.bottom-badge.top),float(badgeHeight));
     const COLORREF wash=(enabled||active)?mix(formCardColor(),ink,colors.dark?22:10):mix(formCardColor(),colors.line,12);
     Gdiplus::SolidBrush background(fluent::color(wash));graphics.FillPath(&background,&shape);
    }else{HBRUSH edge=CreateSolidBrush(colors.line);FrameRect(draw.hDC,&badge,edge);DeleteObject(edge);}
    SetTextColor(draw.hDC,colors.contrast?colors.foreground:ink);
    DrawTextW(draw.hDC,status.c_str(),int(status.size()),&badge,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
   }
   ++row;if(end==std::wstring::npos)break;start=end+1;
  }
  RestoreDC(draw.hDC,saved);
  if(paint)EndBufferedPaint(paint,TRUE);
 }
COLORREF statusInk() const {
 if(colors.contrast)return colors.foreground;
 const bool dark=colors.dark;
 switch(timerPresentation.kind){
 case TimerStatus::Running:case TimerStatus::Break:return dark?RGB(133,224,191):RGB(13,104,77);
 case TimerStatus::Idle:case TimerStatus::Paused:return dark?RGB(251,203,122):RGB(124,77,9);
 case TimerStatus::Deferred:case TimerStatus::Snooze:return dark?RGB(166,199,255):RGB(29,79,153);
 case TimerStatus::Schedule:return colors.secondary;
 }
 return colors.foreground;
}
void paintTimerStatus(HWND label,HDC dc,RECT bounds) {
 const auto status=windowText(label);
 const int iconSpace=px(30),padding=px(12);
 const auto ink=statusInk();
 const HFONT font=reinterpret_cast<HFONT>(SendMessageW(label,WM_GETFONT,0,0));
 const int height=std::min(int(bounds.bottom),px(29*textScale));
 const int natural=measureWidth(label,status,font)+padding+iconSpace;
 const int width=std::min(int(bounds.right),natural);
 const int x=(int(bounds.right)-width)/2;
 if(!colors.contrast&&natural<=bounds.right){
  Gdiplus::Graphics graphics(dc);
  graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  Gdiplus::GraphicsPath shape;
  roundedRect(shape,float(x),0,float(width),float(height),float(height));
  Gdiplus::SolidBrush wash(fluent::color(mix(formCardColor(),ink,colors.dark?15:9)));
  graphics.FillPath(&wash,&shape);
  const float cx=float(x+iconSpace/2),cy=float(height)/2,unit=float(px(1));
  Gdiplus::Pen symbol(fluent::color(ink),1.6f*unit);
  symbol.SetStartCap(Gdiplus::LineCapRound);
  symbol.SetEndCap(Gdiplus::LineCapRound);
  switch(timerPresentation.kind){
  case TimerStatus::Running:case TimerStatus::Break:{
   Gdiplus::SolidBrush dot(fluent::color(ink));
   graphics.FillEllipse(&dot,cx-3*unit,cy-3*unit,6*unit,6*unit);
   break;
  }
  case TimerStatus::Paused:case TimerStatus::Idle:
   graphics.DrawLine(&symbol,cx-2*unit,cy-4*unit,cx-2*unit,cy+4*unit);
   graphics.DrawLine(&symbol,cx+2*unit,cy-4*unit,cx+2*unit,cy+4*unit);
   break;
  case TimerStatus::Deferred:case TimerStatus::Schedule:case TimerStatus::Snooze:
   graphics.DrawEllipse(&symbol,cx-5*unit,cy-5*unit,10*unit,10*unit);
   graphics.DrawLine(&symbol,cx,cy-2.5f*unit,cx,cy);
   graphics.DrawLine(&symbol,cx,cy,cx+2.5f*unit,cy+1.5f*unit);
   break;
  }
 }
 const int saved=SaveDC(dc);
 if(!colors.contrast&&natural<=bounds.right)
  text(dc,status,{x+iconSpace,0,x+width-padding,height},font,ink,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
 else text(dc,status,bounds,font,ink,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
 RestoreDC(dc,saved);
}
static LRESULT CALLBACK timerLabelProc(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
 auto& owner=*app;
 if(message==WM_PAINT||message==WM_PRINTCLIENT){
  PAINTSTRUCT paint{};
  HDC dc=message==WM_PAINT?BeginPaint(hwnd,&paint):reinterpret_cast<HDC>(w);
  if(dc){
   RECT bounds{};
   GetClientRect(hwnd,&bounds);
   if(GetDlgCtrlID(hwnd)==TIMER_STATE){
    HDC buffer{};
    const HPAINTBUFFER status=BeginBufferedPaint(dc,&bounds,BPBF_COMPATIBLEBITMAP,nullptr,&buffer);
    const HDC target=status?buffer:dc;
    FillRect(target,&bounds,owner.formCardBrush);
    owner.paintTimerStatus(hwnd,target,bounds);
    if(status)EndBufferedPaint(status,TRUE);
   }else{
    const auto value=windowText(hwnd);
    const auto font=reinterpret_cast<HFONT>(SendMessageW(hwnd,WM_GETFONT,0,0));
    if(owner.colors.systemContrast||!owner.directText.countdown(dc,bounds,value,font,
     owner.colors.foreground,owner.formCardColor(),GetParent(hwnd)==owner.breakWindow)){
     FillRect(dc,&bounds,owner.formCardBrush);
     fluent::countdown(dc,bounds,value,font,owner.colors.foreground);
    }
   }
  }
  if(message==WM_PAINT)EndPaint(hwnd,&paint);
  return 0;
 }
 if(message==WM_ERASEBKGND)return 1;
 if(message==WM_NCDESTROY)RemoveWindowSubclass(hwnd,timerLabelProc,id);
 return DefSubclassProc(hwnd,message,w,l);
}
void syncOverviewBar(){
 SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,overviewMaximum+overviewViewport-1,
  UINT(std::max(1,overviewViewport)),overviewScroll.pixel(),0};
 SetScrollInfo(overviewBar,SB_CTL,&info,TRUE);
}
void offsetOverviewGeometry(int delta){
 for(auto box:{&overview.timer,&overview.today,&overview.reminders,&overview.advice,&overview.schedule,&overview.completionTrack})
  OffsetRect(box,0,delta);
 overview.ring.top+=delta;
 overview.ring.ringY+=delta;
}
void positionOverviewScroll(){
 const int next=overviewScroll.pixel();
 if(next==overviewApplied)return;
 offsetOverviewGeometry(overviewApplied-next);
 overviewApplied=next;
 moveAll(overviewControls,false,next,true);
 SetScrollPos(overviewBar,SB_CTL,next,TRUE);
 RECT content{};GetClientRect(main,&content);
 content.left=railWidth(content.right);
 content.right-=GetSystemMetricsForDpi(SM_CXVSCROLL,dpi);
 InvalidateRect(main,&content,FALSE);
}
void scrollOverview(WORD command){
 if(!barScroll(overviewScroll,overviewBar,command,px(24),SB_CTL))return;
 positionOverviewScroll();
 if(overviewScroll.animating())startScroll();
}
void ensureOverviewVisible(HWND hwnd){
 for(const auto& item:overviewControls){
  if(item.handle!=hwnd)continue;
  const int scroll=overviewScroll.pixel();
  if(item.y<scroll||item.y<overviewScroll.target())overviewScroll.jump(item.y-px(12));
  else if(item.y+item.h>scroll+overviewViewport||item.y+item.h>overviewScroll.target()+overviewViewport)
   overviewScroll.jump(std::min(item.y,item.y+item.h-overviewViewport+px(12)));
  positionOverviewScroll();
  break;
 }
}
void paintOverviewDetails(HDC dc){
 text(dc,overviewAdvice,overview.advice,normalFont,colors.foreground,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
 text(dc,overviewSchedule(),overview.schedule,smallFont,colors.secondary,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
 if(!overviewCompletion)return;
 const auto& track=overview.completionTrack;
 const float width=float(track.right-track.left),height=float(track.bottom-track.top);
 if(width<1||height<1)return;
 const float fillWidth=width*float(*overviewCompletion)/100.0f;
 const COLORREF trackInk=colors.contrast?colors.line:mix(colors.surface,colors.line,27);
 const COLORREF fillInk=colors.contrast?colors.workAccent:colors.dark?RGB(133,224,191):RGB(13,104,77);
 Gdiplus::Graphics graphics(dc);
 graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
 Gdiplus::SolidBrush base(fluent::color(trackInk)),fill(fluent::color(fillInk));
 Gdiplus::GraphicsPath trackShape;
 roundedRect(trackShape,float(track.left),float(track.top),width,height,height);
 graphics.FillPath(&base,&trackShape);
 if(fillWidth>0){
  Gdiplus::GraphicsPath progress;
  roundedRect(progress,float(track.left),float(track.top),fillWidth,height,height);
  graphics.FillPath(&fill,&progress);
 }
}
template<class Move>
void layoutOverview(int width,int height,int buttonHeight,Move move) {
 const int scrollbar=GetSystemMetricsForDpi(SM_CXVSCROLL,dpi);
 // Keep the column stable while the scrollbar appears as the window is resized.
 const auto col=pageColumn(width-scrollbar);
 const int top=pageContentTop()+px(14),gap=px(14),inset=px(16);
 const int line=px(22*textScale);
 const int reminderRowHeight=px(23*textScale);
 const int reminderIconWidth=std::max(px(11),reminderRowHeight/2);
 const int reminderRowSpacing=px(2)+reminderIconWidth+px(8)+px(5)+2*px(7)+px(2)+px(2);
 const std::pair<const wchar_t*,const wchar_t*> reminderWidthSamples[]={
  {L"Idle detection",L"Off"},{L"Idle threshold",L"15 min"},{L"Idle pause",L"Inactive"},
  {L"Full-screen",L"Off"},{L"Deferral",L"Not deferred"}
 };
 int minimumDetailWidth=px(208);
 const HWND reminderStatus=find(OVERVIEW_REMINDER_STATUS);
 for(const auto& sample:reminderWidthSamples){
  const int labelWidth=measureWidth(reminderStatus,sample.first,normalFont);
  const int valueWidth=measureWidth(reminderStatus,sample.second,normalFont);
  minimumDetailWidth=std::max(minimumDetailWidth,2*inset+reminderRowSpacing+labelWidth+valueWidth);
 }
 // Keep both the timer and the longest reminder label/value pair readable before placing them side by side.
 const bool wide=col.width>=std::max(px(515+215*(textScale-1)),px(292+215*(textScale-1))+gap+minimumDetailWidth);
 const bool split=!wide&&col.width>=std::max(px(435*textScale),2*minimumDetailWidth+gap);
 const int rightWidth=wide?std::max(minimumDetailWidth,col.width*33/100):split?(col.width-gap)/2:col.width;
 const int timerWidth=wide?col.width-gap-rightWidth:col.width;
 const int detailWidth=rightWidth-2*inset;
 const int footerWidth=timerWidth-2*inset;
 const auto row=[&](int id,HFONT font){
  const HWND child=find(id);
  SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
  return child;
 };
 const int rateHeight=std::max(line,measureHeight(row(OVERVIEW_RATE,normalFont),L"Completion rate unavailable",detailWidth)+px(4));
 const int valueHeight=px(42*textScale);
 const int todayHeight=inset*2+line*2+valueHeight+rateHeight+buttonHeight+px(20);
 const int reminderHeading=std::max(line,measureHeight(row(OVERVIEW_REMINDERS,headingFont),L"Intelligent reminders",detailWidth)+px(4));
 const int detailHeight=reminderRowHeight*5;
 const int reminderHeight=inset*2+reminderHeading+detailHeight+buttonHeight+px(12);
 const HWND status=row(TIMER_STATE,tabFont);
 const int statusHeight=std::max(px(29*textScale),measureHeight(status,
  L"Outside scheduled hours — next period Wednesday at 09:00",footerWidth)+px(4));
 const int adviceHeight=measureHeight(find(COUNT_CAPTION),overviewAdvice,footerWidth)+px(4);
 const int scheduleHeight=measureHeight(find(COUNT_CAPTION),overviewSchedule(),footerWidth)+px(2);
 const int diameter=std::min(footerWidth,px(268+48*std::min(1.0,textScale-1)));
 const int ringX=col.x+(timerWidth-diameter)/2,ringY=top+inset+statusHeight+px(8);
 const int actionTop=ringY+diameter+px(16);
 const int adviceTop=actionTop+2*buttonHeight+px(20);
 const int timerBottom=adviceTop+adviceHeight+scheduleHeight+px(16);
 const int timerRight=col.x+timerWidth;
 overview.timer={col.x,top,timerRight,timerBottom};
 const int detailX=wide?timerRight+gap:col.x;
 const int detailY=wide?top:timerBottom+gap;
 overview.today={detailX,detailY,detailX+rightWidth,detailY+todayHeight};
 const int reminderX=split?detailX+rightWidth+gap:detailX;
 const int reminderY=split?detailY:detailY+todayHeight+gap;
 overview.reminders={reminderX,reminderY,reminderX+rightWidth,reminderY+reminderHeight};
 overview.advice={col.x+inset,adviceTop,timerRight-inset,adviceTop+adviceHeight};
 overview.schedule={col.x+inset,adviceTop+adviceHeight,timerRight-inset,adviceTop+adviceHeight+scheduleHeight};
 const int trackY=detailY+inset+2*line+valueHeight+rateHeight+px(3);
 overview.completionTrack={detailX+inset,trackY,detailX+rightWidth-inset,trackY+px(5)};
 overview.ring={ringX,ringY,diameter,ringX+px(6),ringY+px(6),diameter-px(12)};
 overviewControls.clear();
 const auto place=[&](HWND window,int x,int y,int w,int h){
  overviewControls.push_back({window,x,y,w,h});
 };
 place(row(OVERVIEW_TITLE,titleFont),col.x,px(15),col.width,px(40*textScale));
 place(row(OVERVIEW_TODAY,headingFont),detailX+inset,detailY+inset,detailWidth,line);
 place(row(OVERVIEW_TOTAL,numberFont),detailX+inset,detailY+inset+line,detailWidth,valueHeight);
 place(row(OVERVIEW_TOTAL_LABEL,normalFont),detailX+inset,detailY+inset+line+valueHeight,detailWidth,line);
 place(find(OVERVIEW_RATE),detailX+inset,detailY+inset+2*line+valueHeight,detailWidth,rateHeight);
 place(find(OVERVIEW_HISTORY),detailX+inset,detailY+todayHeight-inset-buttonHeight,detailWidth,buttonHeight);
 place(find(OVERVIEW_REMINDERS),reminderX+inset,reminderY+inset,detailWidth,reminderHeading);
 place(find(OVERVIEW_REMINDER_STATUS),reminderX+inset,reminderY+inset+reminderHeading+px(3),detailWidth,detailHeight);
 place(find(OVERVIEW_SETTINGS),reminderX+inset,reminderY+reminderHeight-inset-buttonHeight,detailWidth,buttonHeight);
 place(status,col.x+inset,top+inset,footerWidth,statusHeight);
 const int countHeight=std::min(diameter/3,px(85*std::sqrt(textScale)));
 const int countTop=ringY+diameter/2-countHeight*3/5;
 const int labelTop=countTop+countHeight;
 const int captionHeight=px(24*textScale);
 const int captionWidth=timerLabelWidth(overview.ring,labelTop,captionHeight);
 place(find(COUNT_CAPTION),ringX+(diameter-captionWidth)/2,labelTop,captionWidth,captionHeight);
 const int countWidth=timerLabelWidth(overview.ring,countTop,countHeight);
 place(find(COUNTDOWN),ringX+(diameter-countWidth)/2,countTop,countWidth,countHeight);
 const int size=std::max(1,std::min(px(58*std::sqrt(textScale)),countWidth/4));
 if(size!=countSize){
  const auto font=CreateFontW(-size,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
   0,0,DEFAULT_QUALITY,0,L"Segoe UI");
  if(font){
   const HFONT previous=countFont;
   countSize=size;
   countFont=font;
   row(COUNTDOWN,countFont);
   if(previous)DeleteObject(previous);
  }
 }
 const int actions=std::min(footerWidth,px(326*textScale)),actionX=col.x+(timerWidth-actions)/2;
 place(find(TAKE_BREAK),actionX,actionTop,actions,buttonHeight);
 const int half=(actions-px(8))/2;
 place(find(PAUSE),actionX,actionTop+buttonHeight+px(6),half,buttonHeight);
 place(find(RESET),actionX+half+px(8),actionTop+buttonHeight+px(6),actions-half-px(8),buttonHeight);
 overviewViewport=height;
 overviewMaximum=std::max(0,int(std::max({overview.today.bottom,overview.reminders.bottom,overview.timer.bottom}))+px(16)-height);
 overviewScroll.setRange(overviewMaximum);
 overviewApplied=overviewScroll.pixel();
 offsetOverviewGeometry(-overviewApplied);
 for(const auto& item:overviewControls)move(item.handle,item.x,item.y-overviewApplied,item.w,item.h);
 move(overviewBar,width-scrollbar,0,scrollbar,height);
 ShowWindow(overviewBar,overviewMaximum>0?SW_SHOWNA:SW_HIDE);
 syncOverviewBar();
}
