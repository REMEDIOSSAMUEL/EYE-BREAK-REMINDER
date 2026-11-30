struct OverviewLayout {
 RECT timer{},today{},reminders{},footer{};
 TimerGeometry ring{};
};

HBRUSH formCardBrush{};
OverviewLayout overview;
std::int64_t overviewDay=INT64_MIN;

COLORREF formCardColor() const {return colors.surface;}
COLORREF cardBorderColor() const {
 return colors.contrast?colors.line:mix(colors.surface,colors.line,38);
}
COLORREF sidebarColor() const {
 return colors.contrast?colors.background:mix(colors.background,colors.surface,48);
}
void paintCard(HDC dc,RECT bounds) const {
 if(bounds.right-bounds.left<2||bounds.bottom-bounds.top<2)return;
 if(colors.contrast){
  FillRect(dc,&bounds,formCardBrush);
  HBRUSH edge=CreateSolidBrush(colors.line);
  FrameRect(dc,&bounds,edge);
  DeleteObject(edge);
  return;
 }
 Gdiplus::Graphics graphics(dc);
 graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
 Gdiplus::GraphicsPath path;
 roundedRect(path,float(bounds.left)+0.5f,float(bounds.top)+0.5f,
  float(bounds.right-bounds.left)-1,float(bounds.bottom-bounds.top)-1,float(px(18)));
 Gdiplus::SolidBrush fill(fluent::color(formCardColor()));
 Gdiplus::Pen edge(fluent::color(cardBorderColor()));
 graphics.FillPath(&fill,&path);
 graphics.DrawPath(&edge,&path);
}
int railWidth(int width) const {
 if(colors.systemContrast||width>=px(765*std::min(textScale,1.65)))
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

void createOverview() {
 for(const auto& label:std::array<std::pair<int,const wchar_t*>,6>{
  {{OVERVIEW_TITLE,L"Overview"},{OVERVIEW_TODAY,L"Today"},
   {OVERVIEW_TOTAL,L""},{OVERVIEW_RATE,L""},
   {OVERVIEW_REMINDERS,L"Intelligent reminders"},{OVERVIEW_REMINDER_STATUS,L""}}})
  control(L"STATIC",label.second,SS_LEFT|SS_NOPREFIX,label.first,0);
 control(L"BUTTON",L"View history",BS_PUSHBUTTON,OVERVIEW_HISTORY,0);
 control(L"BUTTON",L"Open settings",BS_PUSHBUTTON,OVERVIEW_SETTINGS,0);
}
void refreshOverviewToday() {
 if(!find(OVERVIEW_TOTAL))return;
 const auto day=localTime(utc()).day;
 overviewDay=day;
 const auto events=historyUnavailable?std::vector<insights::Event>{}:projectStatisticsHistory();
 const auto counts=insights::summarize(events,{day,day},23,insights::Period::Today).counts;
 const auto rate=counts.completionPercent();
 SetWindowTextW(find(OVERVIEW_TOTAL),historyUnavailable?L"Completed breaks: N/A":
  (std::to_wstring(counts.completed)+L" completed").c_str());
 SetWindowTextW(find(OVERVIEW_RATE),rate?(std::to_wstring(*rate)+L"% completion rate").c_str():L"Completion rate: N/A");
}
void refreshOverviewReminders(const Snapshot& snapshot) {
 HWND label=find(OVERVIEW_REMINDER_STATUS);
 if(!label)return;
 std::wstring idle=L"Idle detection off";
 if(settings.idleDetection){
  idle=snapshot.idle&&!snapshot.paused?L"Idle pause active":L"Idle detection on";
  idle+=L" · "+std::to_wstring(settings.idleThresholdMinutes)+L" min";
 }
 const wchar_t* fullscreen=!settings.fullscreenDetection?L"Full-screen detection off":
  snapshot.pending&&snapshot.fullscreen?L"Reminder deferred · Full screen":
  snapshot.fullscreen?L"Full-screen application detected":L"Full-screen detection on";
 const auto value=idle+L"\n"+fullscreen;
 if(windowText(label)!=value)SetWindowTextW(label,value.c_str());
}
template<class Move>
void layoutOverview(geometry::Column col,int height,int buttonHeight,Move move) {
 const int top=pageContentTop()+px(18),gap=px(14),inset=px(16);
 const int line=px(22*textScale);
 const bool wide=col.width>=px(495);
 const int rightWidth=wide?std::max(px(210),col.width*36/100):(col.width-gap)/2;
 const int timerWidth=wide?col.width-gap-rightWidth:col.width;
 const int detailWidth=rightWidth-2*inset;
 const int rateHeight=std::max(line,measureHeight(find(OVERVIEW_RATE),L"100% completion rate",detailWidth)+px(4));
 const int todayHeight=inset*2+line*2+rateHeight+buttonHeight+px(8);
 SendMessageW(find(OVERVIEW_REMINDERS),WM_SETFONT,reinterpret_cast<WPARAM>(headingFont),FALSE);
 const int reminderHeading=std::max(line,measureHeight(find(OVERVIEW_REMINDERS),L"Intelligent reminders",detailWidth)+px(4));
 int detailHeight=0;
 for(const wchar_t* value:{L"Idle detection on · 15 min\nFull-screen application detected",
  L"Idle pause active · 15 min\nReminder deferred · Full screen"}){
  detailHeight=std::max(detailHeight,measureHeight(find(OVERVIEW_REMINDER_STATUS),value,detailWidth)+px(7));
 }
 const int reminderHeight=inset*2+reminderHeading+detailHeight+buttonHeight+px(12);
 const int bottom=height-px(16);
 const int timerBottom=wide?std::min(bottom,top+px(520+95*(textScale-1))):bottom-gap-std::max(todayHeight,reminderHeight);
 const int timerRight=col.x+timerWidth;
 overview.timer={col.x,top,timerRight,std::max(top+px(220),timerBottom)};
 const int detailX=wide?timerRight+gap:col.x;
 const int detailY=wide?top:int(overview.timer.bottom)+gap;
 overview.today={detailX,detailY,detailX+rightWidth,detailY+todayHeight};
 const int reminderX=wide?detailX:detailX+rightWidth+gap;
 const int reminderY=wide?detailY+todayHeight+gap:detailY;
 overview.reminders={reminderX,reminderY,reminderX+rightWidth,reminderY+reminderHeight};
 move(find(OVERVIEW_TITLE),col.x,px(18),col.width,px(38*textScale));
 const auto staticRow=[&](int id,int x,int y,int width,int rowHeight){
  HWND label=find(id);
  SendMessageW(label,WM_SETFONT,reinterpret_cast<WPARAM>(
   id==OVERVIEW_TODAY||id==OVERVIEW_REMINDERS?headingFont:
   id==OVERVIEW_TOTAL?tabFont:normalFont),FALSE);
  move(label,x,y,width,rowHeight);
 };
 SendMessageW(find(OVERVIEW_TITLE),WM_SETFONT,reinterpret_cast<WPARAM>(titleFont),FALSE);
 staticRow(OVERVIEW_TODAY,detailX+inset,detailY+inset,rightWidth-2*inset,line);
 staticRow(OVERVIEW_TOTAL,detailX+inset,detailY+inset+line,rightWidth-2*inset,line);
 staticRow(OVERVIEW_RATE,detailX+inset,detailY+inset+2*line,rightWidth-2*inset,rateHeight);
 move(find(OVERVIEW_HISTORY),detailX+inset,detailY+todayHeight-inset-buttonHeight,rightWidth-2*inset,buttonHeight);
 staticRow(OVERVIEW_REMINDERS,reminderX+inset,reminderY+inset,rightWidth-2*inset,reminderHeading);
 staticRow(OVERVIEW_REMINDER_STATUS,reminderX+inset,reminderY+inset+reminderHeading,rightWidth-2*inset,detailHeight);
 move(find(OVERVIEW_SETTINGS),reminderX+inset,reminderY+reminderHeight-inset-buttonHeight,rightWidth-2*inset,buttonHeight);
 const int footerWidth=timerWidth-2*inset;
 const int footerHeight=timerFooterTextHeight(footerWidth);
 overview.footer={col.x+inset,overview.timer.bottom-inset-footerHeight,timerRight-inset,overview.timer.bottom-inset};
 const int actionTop=overview.footer.top-px(10)-2*buttonHeight-px(6);
 const int captionHeight=px(24*textScale);
 const int statusHeight=std::max(captionHeight,measureHeight(find(TIMER_STATE),
  L"Outside scheduled hours — next period Wednesday at 09:00",footerWidth)+px(5));
 move(find(TIMER_STATE),col.x+inset,top+px(12),footerWidth,statusHeight);
 move(find(COUNT_CAPTION),col.x+inset,top+px(12)+statusHeight,footerWidth,captionHeight);
 const int availableTop=top+px(12)+statusHeight+captionHeight;
 const int diameter=std::max(px(54),std::min({px(270),timerWidth-2*inset,actionTop-availableTop-px(9)}));
 const int ringX=col.x+(timerWidth-diameter)/2,ringY=availableTop+std::max(0,(actionTop-availableTop-diameter)/2);
 overview.ring={ringX,ringY,diameter,ringX+px(5),ringY+px(5),diameter-px(10)};
 const int countTop=ringY+diameter/3,countHeight=diameter/3;
 const int countWidth=timerLabelWidth(overview.ring,countTop,countHeight);
 move(find(COUNTDOWN),ringX+(diameter-countWidth)/2,countTop,countWidth,countHeight);
 const int size=std::max(1,std::min(px(48*std::sqrt(textScale)),diameter/5));
 if(size!=countSize){
  HFONT previous=countFont;
  countSize=size;
  countFont=CreateFontW(-size,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Consolas");
  SendMessageW(find(COUNTDOWN),WM_SETFONT,reinterpret_cast<WPARAM>(countFont),TRUE);
  if(previous)DeleteObject(previous);
 }
 const int actions=std::min(footerWidth,px(280*textScale)),actionX=col.x+(timerWidth-actions)/2;
 move(find(TAKE_BREAK),actionX,actionTop,actions,buttonHeight);
 const int half=(actions-px(6))/2;
 move(find(PAUSE),actionX,actionTop+buttonHeight+px(6),half,buttonHeight);
 move(find(RESET),actionX+half+px(6),actionTop+buttonHeight+px(6),actions-half-px(6),buttonHeight);
}
