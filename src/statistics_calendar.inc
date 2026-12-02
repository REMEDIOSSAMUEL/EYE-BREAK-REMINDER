 // The owned calendar exists only while open. Dates and detail rows share the same local projection.
 static constexpr int CAL_PREVIOUS=5100,CAL_NEXT=5101,CAL_TODAY=5102,CAL_CLOSE=5103,CAL_LIST=5104,CAL_CELL=5120;
 struct CalendarState {
  HWND window{},previous{},next{},todayButton{},monthLabel{},legend{},dateTitle{},details{},list{},close{},hotCell{};
  std::array<HWND,7> weekday{};
  std::array<HWND,42> cell{};
  std::array<insights::Day,42> days{};
  std::array<std::size_t,42> completed{},skipped{};
  std::vector<insights::Event> events;
  std::vector<std::size_t> rows;
  insights::Day selected{},today{};
  HFONT font{},heading{};
  RECT gridCard{},detailsCard{};
  UINT fontDpi=0;
  double fontScale=0;
  ScrollModel scroller{};
  std::vector<Placement> items;
  int scroll=0,preferredDay=0;
  bool ready=false,layingOut=false;
  std::optional<bool> paneDark;
#ifdef EYEBREAK_WEBVIEW2
  web::Surface web;
  web::Model model;
  std::vector<std::wstring> requests;
#endif
 } calendar;

#ifdef EYEBREAK_WEBVIEW2
 #include "web_calendar.inc"
#endif
 HWND statisticsCalendarWindow()const{return calendar.window;}
 int calendarPx(double value)const{return geometry::scaled(value,int(GetDpiForWindow(calendar.window)));}
 static std::wstring calendarDateText(insights::Day day,const wchar_t* pattern=nullptr){
  const auto d=insights::dateFromDay(day);
  SYSTEMTIME date{};
  date.wYear=WORD(d.year);date.wMonth=WORD(d.month);date.wDay=WORD(d.day);
  wchar_t buffer[128]{};
  if(GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,pattern?0:DATE_LONGDATE,&date,pattern,buffer,128,nullptr))return buffer;
  return std::to_wstring(d.day)+L"/"+std::to_wstring(d.month)+L"/"+std::to_wstring(d.year);
 }
 static std::wstring calendarTimeText(const LocalTime& time){
  SYSTEMTIME date{};date.wHour=WORD(time.minute/60);date.wMinute=WORD(time.minute%60);date.wSecond=WORD(time.second);
  wchar_t buffer[64]{};
  if(GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,0,&date,nullptr,buffer,64))return buffer;
  return wide(formatClock(time.minute));
 }
 void makeCalendarFonts(){
  const UINT dpi=GetDpiForWindow(calendar.window);
  if(calendar.fontDpi==dpi&&calendar.fontScale==textScale)return;
  calendar.fontDpi=dpi;
  calendar.fontScale=textScale;
  const HFONT previous=calendar.font,previousHeading=calendar.heading;
  auto make=[&](int points,int weight){
   const int height=-int(std::lround(points*dpi*textScale/72.0));
   return CreateFontW(height,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
       CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI Variable");
  };
  calendar.font=make(11,FW_NORMAL);
  calendar.heading=make(13,FW_SEMIBOLD);
  const HFONT fallback=reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
  for(HWND child=GetWindow(calendar.window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
   const HFONT font=child==calendar.monthLabel||child==calendar.dateTitle?calendar.heading:calendar.font;
   SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font?font:fallback),TRUE);
  }
  if(previous)DeleteObject(previous);
  if(previousHeading)DeleteObject(previousHeading);
 }
 void layoutStatisticsCalendar(){
#ifdef EYEBREAK_WEBVIEW2
  if(calendar.web.ready()){publishCalendarWeb();return;}
#endif
  if(!calendar.ready||calendar.layingOut)return;
  RECT client{};GetClientRect(calendar.window,&client);
  const int pad=calendarPx(16),gap=calendarPx(8),width=std::max(7,int(client.right)-2*pad);
  const int cardPad=calendarPx(10),cardWidth=std::max(7,width-2*cardPad);
  const int line=calendarPx(std::max(23.0,23.0*textScale));
  const int buttonHeight=calendarPx(std::max(33.0,28.0*textScale));
  const int activityInset=calendarPx(4);
  const int cellHeight=2*line+activityInset,cellGap=calendarPx(3);
  const int navArrow=std::min(calendarPx(40*std::sqrt(textScale)),std::max(calendarPx(30),width/9));
  const int todayWidth=std::min(calendarPx(76*std::sqrt(textScale)),std::max(calendarPx(56),width/4));
  const int dateHeight=std::max(line,measureHeight(calendar.dateTitle,windowText(calendar.dateTitle),cardWidth));
  const int detailsHeight=std::max(line,measureHeight(calendar.details,windowText(calendar.details),cardWidth));
  const int legendHeight=std::max(line,measureHeight(calendar.legend,windowText(calendar.legend),cardWidth));
  const int gridCardTop=pad+buttonHeight+gap;
  const int gridTop=gridCardTop+cardPad+line;
  const int legendTop=gridTop+6*(cellHeight+cellGap)+gap;
  const int gridCardBottom=legendTop+legendHeight+cardPad;
  const int detailsCardTop=gridCardBottom+gap;
  const int dateTop=detailsCardTop+cardPad;
  const int detailsTop=dateTop+dateHeight;
  const int listTop=detailsTop+detailsHeight+gap;
  const int listHeight=std::max(calendarPx(150),line*5);
  const int detailsCardBottom=listTop+listHeight+cardPad;
  const int closeTop=detailsCardBottom+gap;
  const int contentHeight=closeTop+buttonHeight+pad;
  calendar.scroller.setRange(std::max(0,contentHeight-int(client.bottom)));
  SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE|SIF_POS,0,contentHeight-1,UINT(client.bottom),calendar.scroller.pixel(),0};
  calendar.layingOut=true;
  SetScrollInfo(calendar.window,SB_VERT,&info,TRUE);
  calendar.layingOut=false;
  RECT afterScroll{};GetClientRect(calendar.window,&afterScroll);
  if(afterScroll.right!=client.right){layoutStatisticsCalendar();return;}
  calendar.gridCard={pad,gridCardTop,pad+width,gridCardBottom};
  calendar.detailsCard={pad,detailsCardTop,pad+width,detailsCardBottom};
  calendar.items.clear();
  auto place=[&](HWND child,int x,int y,int w,int h){calendar.items.push_back({child,pad+x,y,std::max(1,w),h});};
  const int navGap=calendarPx(6),navTotal=2*navArrow+todayWidth+2*navGap;
  const int navStart=std::max(0,width-navTotal);
  place(calendar.monthLabel,0,pad+(buttonHeight-line)/2,std::max(calendarPx(120),navStart-navGap),line);
  place(calendar.previous,navStart,pad,navArrow,buttonHeight);
  place(calendar.todayButton,navStart+navArrow+navGap,pad,todayWidth,buttonHeight);
  place(calendar.next,navStart+navArrow+navGap+todayWidth+navGap,pad,navArrow,buttonHeight);
  for(int i=0;i<7;++i)place(calendar.weekday[i],cardPad+cardWidth*i/7,gridTop-line,cardWidth*(i+1)/7-cardWidth*i/7-cellGap,line);
  for(int i=0;i<42;++i){
   const int column=i%7;
   place(calendar.cell[i],cardPad+cardWidth*column/7,gridTop+(i/7)*(cellHeight+cellGap),
         cardWidth*(column+1)/7-cardWidth*column/7-cellGap,cellHeight);
  }
  place(calendar.legend,cardPad,legendTop,cardWidth,legendHeight);
  place(calendar.dateTitle,cardPad,dateTop,cardWidth,dateHeight);
  place(calendar.details,cardPad,detailsTop,cardWidth,detailsHeight);
  place(calendar.list,cardPad,listTop,cardWidth,listHeight);
  const int closeWidth=std::min(width,calendarPx(92*std::sqrt(textScale)));
  place(calendar.close,width-closeWidth,closeTop,closeWidth,buttonHeight);
  positionCalendar(true);
  RECT listClient{};GetClientRect(calendar.list,&listClient);
  const int inner=int(listClient.right);
  const int columnPad=calendarPx(18);
  const int localWidth=std::max(inner*27/100,measureWidth(calendar.list,L"11:59:59 PM",calendar.font)+columnPad);
  const int outcomeWidth=std::max(inner*44/100,measureWidth(calendar.list,L"Skipped / interrupted",calendar.font)+columnPad);
  const int durationWidth=std::max(inner-localWidth-outcomeWidth,measureWidth(calendar.list,L"Timer seconds",calendar.font)+columnPad);
  ListView_SetColumnWidth(calendar.list,0,localWidth);
  ListView_SetColumnWidth(calendar.list,1,outcomeWidth);
  ListView_SetColumnWidth(calendar.list,2,durationWidth);
 }
 void positionCalendar(bool fresh=false){
  if(!calendar.ready)return;
  const int offset=calendar.scroller.pixel();
  if(!fresh&&offset==calendar.scroll)return;
  calendar.scroll=offset;
  moveAll(calendar.items,fresh,offset,!fresh);
  if(!fresh)SetScrollPos(calendar.window,SB_VERT,offset,TRUE);
  InvalidateRect(calendar.window,nullptr,FALSE);
 }
 void calendarMoved(){
  positionCalendar();
  if(calendar.scroller.animating())startScroll();
 }
 void calendarWheel(int delta){
  RECT client{};GetClientRect(calendar.window,&client);
  calendar.scroller.wheel(delta,wheelAmount(client.bottom*.9,calendarPx(14)),animateWheel(delta));
  calendarMoved();
 }
 void ensureCalendarVisible(HWND child){
  RECT rect{},client{};
  GetWindowRect(child,&rect);MapWindowPoints(nullptr,calendar.window,reinterpret_cast<POINT*>(&rect),2);
  GetClientRect(calendar.window,&client);
  int position=calendar.scroll;
  const int relativeTarget=int(std::lround(calendar.scroller.target()))-position;
  if(rect.top<0||rect.top<relativeTarget)position+=rect.top;
  else if(rect.bottom>client.bottom||rect.bottom>relativeTarget+client.bottom)
   position+=std::min(int(rect.bottom-client.bottom),int(rect.top));
  else return;
  calendar.scroller.jump(position);
  positionCalendar();
 }
 void themeStatisticsCalendar(){
  if(!calendar.ready)return;
  const BOOL dark=colors.dark&&!colors.systemContrast;
  fluent::windowFrame(calendar.window,colors.dark,colors.systemContrast);
  if(calendar.paneDark!=bool(dark)){
   calendar.paneDark=bool(dark);
   SetWindowTheme(calendar.window,dark?L"DarkMode_Explorer":nullptr,nullptr);
  }
  SetWindowTheme(calendar.list,dark?L"DarkMode_Explorer":nullptr,nullptr);
  ListView_SetBkColor(calendar.list,formCardColor());
  ListView_SetTextBkColor(calendar.list,formCardColor());
  ListView_SetTextColor(calendar.list,colors.foreground);
  if(HWND header=ListView_GetHeader(calendar.list))InvalidateRect(header,nullptr,TRUE);
  for(HWND child:{calendar.previous,calendar.todayButton,calendar.next,calendar.close})themeControl(child);
  makeCalendarFonts();
  layoutStatisticsCalendar();
  RedrawWindow(calendar.window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
 }
 void selectCalendarDay(insights::Day day,bool focus,bool rememberDay=true){
  if(!calendar.ready)return;
  const auto first=eye::daysFromCivil(1601,1,1);
  calendar.selected=std::clamp(day,std::min(first,calendar.today),calendar.today);
  if(rememberDay||!calendar.preferredDay)calendar.preferredDay=insights::dateFromDay(calendar.selected).day;
  const auto month=insights::monthStart(calendar.selected);
  const auto nextMonth=insights::moveMonth(month,1);
  calendar.days=insights::monthCells(calendar.selected);
  calendar.completed.fill(0);
  calendar.skipped.fill(0);
  calendar.rows.clear();
  for(std::size_t i=0;i<calendar.events.size();++i){
   const auto& event=calendar.events[i];
   const auto offset=event.local.day-calendar.days.front();
   if(offset<0||offset>=int(calendar.days.size())||event.local.day>calendar.today)continue;
   const auto cell=std::size_t(offset);
   if(event.record.completed)++calendar.completed[cell];else ++calendar.skipped[cell];
   if(event.local.day==calendar.selected)calendar.rows.push_back(i);
  }
  SetWindowTextW(calendar.monthLabel,calendarDateText(month,L"MMMM yyyy").c_str());
  EnableWindow(calendar.previous,month>first);
  EnableWindow(calendar.next,nextMonth<=calendar.today);
  HWND selectedCell{};
  for(std::size_t i=0;i<calendar.days.size();++i){
   const auto cell=calendar.cell[i];
   const auto date=calendar.days[i];
   const bool selected=date==calendar.selected,inMonth=date>=month&&date<nextMonth;
   auto label=calendarDateText(date);
   if(date==calendar.today)label+=L", today";
   if(selected)label+=L", selected";
   if(!inMonth)label+=L", outside displayed month";
   if(date>calendar.today)label+=L", future date";
   else if(historyUnavailable)label+=L", history unavailable";
   else if(!calendar.completed[i]&&!calendar.skipped[i])label+=L", no recorded activity";
   else label+=L", "+std::to_wstring(calendar.completed[i])+L" completed, "+std::to_wstring(calendar.skipped[i])+L" skipped or interrupted";
   SetWindowTextW(cell,label.c_str());
   EnableWindow(cell,inMonth&&date<=calendar.today);
   const LONG_PTR style=GetWindowLongPtrW(cell,GWL_STYLE);
   SetWindowLongPtrW(cell,GWL_STYLE,selected?style|WS_TABSTOP:style&~WS_TABSTOP);
   if(selected)selectedCell=cell;
   InvalidateRect(cell,nullptr,FALSE);
  }
  const auto selectedIndex=std::size_t(calendar.selected-calendar.days.front());
  SetWindowTextW(calendar.dateTitle,calendarDateText(calendar.selected).c_str());
  std::wstring summary;
  if(historyUnavailable)summary=L"Recorded history could not be read.";
  else if(calendar.rows.empty())summary=L"No break activity was recorded for this date.";
  else summary=std::to_wstring(calendar.completed[selectedIndex])+L" completed  \x00b7  "+
       std::to_wstring(calendar.skipped[selectedIndex])+L" skipped or interrupted";
  SetWindowTextW(calendar.details,summary.c_str());
  ListView_SetItemState(calendar.list,-1,0,LVIS_FOCUSED|LVIS_SELECTED);
  ListView_SetItemCount(calendar.list,int(calendar.rows.size()));
  if(!calendar.rows.empty())ListView_EnsureVisible(calendar.list,0,FALSE);
  InvalidateRect(calendar.list,nullptr,TRUE);
  layoutStatisticsCalendar();
  if(focus&&selectedCell)SetFocus(selectedCell);
 }
 void moveStatisticsCalendarMonth(int direction,bool focus){
  const auto month=insights::moveMonth(insights::monthStart(calendar.selected),direction);
  const auto end=insights::moveMonth(month,1)-1;
  selectCalendarDay(std::min(month+calendar.preferredDay-1,end),focus,false);
 }
 void refreshStatisticsCalendar(){
  if(!calendar.ready)return;
  calendar.today=localTime(utc()).day;
  calendar.events=historyUnavailable?std::vector<insights::Event>{}:projectStatisticsHistory();
  std::stable_sort(calendar.events.begin(),calendar.events.end(),[](const auto& a,const auto& b){return a.record.at>b.record.at;});
  const HWND focus=GetFocus();
  const int id=focus&&IsChild(calendar.window,focus)?GetDlgCtrlID(focus):0;
  selectCalendarDay(calendar.selected,id>=CAL_CELL&&id<CAL_CELL+42,false);
 }
 LRESULT paintCalendarDay(const DRAWITEMSTRUCT& draw){
  const auto index=std::size_t(draw.CtlID-CAL_CELL);
  const auto day=calendar.days[index];
  const auto date=insights::dateFromDay(day);
  const auto month=insights::dateFromDay(calendar.selected);
  const bool outside=date.month!=month.month||date.year!=month.year;
  const bool selected=day==calendar.selected,today=day==calendar.today;
  const bool disabled=(draw.itemState&ODS_DISABLED)!=0,pressed=(draw.itemState&ODS_SELECTED)!=0;
  const bool focused=(draw.itemState&ODS_FOCUS)!=0,hot=draw.hwndItem==calendar.hotCell;
  RECT box=draw.rcItem;
  FillRect(draw.hDC,&box,formCardBrush);
  const int saved=SaveDC(draw.hDC);
  if(!saved)return TRUE;
  COLORREF dayInk=disabled?colors.secondary:colors.foreground;
  COLORREF countInk=colors.secondary;
  if(!disabled){
   const COLORREF fill=selected?mix(formCardColor(),colors.workAccent,colors.dark?24:12):
    hot||pressed?colors.hover:formCardColor();
   dayInk=outside?colors.secondary:colors.foreground;
   countInk=colors.secondary;
   if(colors.systemContrast){
    if(selected||pressed){
     FillRect(draw.hDC,&box,GetSysColorBrush(COLOR_HIGHLIGHT));
     dayInk=countInk=GetSysColor(COLOR_HIGHLIGHTTEXT);
    }
    FrameRect(draw.hDC,&box,GetSysColorBrush(today?COLOR_WINDOWTEXT:COLOR_WINDOWFRAME));
   }else{
    auto outline=[&](COLORREF candidate){
     const auto adjusted=theme::readableAccentText(themeColor(candidate),themeColor(formCardColor()),3.0);
     return fluent::color(nativeColor(adjusted));
    };
    Gdiplus::Graphics graphics(draw.hDC);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath shape;
    roundedRect(shape,float(box.left+1),float(box.top+1),float(box.right-box.left-2),float(box.bottom-box.top-2),float(calendarPx(11)));
    Gdiplus::SolidBrush brush(fluent::color(fill));
    if(selected||hot||pressed)graphics.FillPath(&brush,&shape);
    if(selected&&!focused){
     Gdiplus::Pen selectedEdge(outline(colors.workAccent),float(calendarPx(1)));
     graphics.DrawPath(&selectedEdge,&shape);
    }
    if(today&&!selected){
     Gdiplus::SolidBrush indicator(outline(colors.breakAccent));
     const float dot=float(calendarPx(4));
     graphics.FillEllipse(&indicator,float((box.left+box.right)/2)-dot/2,
      float(box.bottom-calendarPx(5)),dot,dot);
    }
    if(focused){
     RECT focus=box;
     fluent::focusOutline(draw.hDC,focus,int(GetDpiForWindow(draw.hwndItem)),
      colors.focus,false);
    }
   }
  }
  const HFONT body=calendar.font?calendar.font:reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
  SelectObject(draw.hDC,(selected||today)&&calendar.heading?calendar.heading:body);
  SetBkMode(draw.hDC,TRANSPARENT);
  SetTextColor(draw.hDC,dayInk);
  auto number=std::to_wstring(date.day);
  if(outside)number=L"("+number+L")";
  if(today)number+=L"*";
  RECT top=box;top.bottom=(box.top+box.bottom)/2;
  DrawTextW(draw.hDC,number.c_str(),-1,&top,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
  std::wstring counts;
  if(!outside&&day>calendar.today)counts=L"\x2013";
  else if(day<=calendar.today&&!historyUnavailable&&(calendar.completed[index]||calendar.skipped[index]))
   counts=std::to_wstring(calendar.completed[index])+L"/"+std::to_wstring(calendar.skipped[index]);
  if(!counts.empty()){
   RECT lower=box;lower.top=top.bottom;
   lower.bottom=std::max(lower.top,lower.bottom-calendarPx(9));
   SelectObject(draw.hDC,body);
   SetTextColor(draw.hDC,countInk);
   DrawTextW(draw.hDC,counts.c_str(),-1,&lower,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
  }
   if(!outside&&!disabled&&!historyUnavailable&&
      (calendar.completed[index]||calendar.skipped[index])){
    const int total=int(calendar.completed[index]+calendar.skipped[index]);
    const int inner=std::max(1,int(box.right-box.left)-calendarPx(22));
    const int full=std::min(inner,std::max(calendarPx(12),inner*std::min(total,4)/4));
    const int segment=std::max(1,(full-calendarPx(3))/2),barHeight=std::max(1,calendarPx(2));
    const int start=box.left+(int(box.right-box.left)-full)/2;
    const int barY=box.bottom-calendarPx(8);
    const auto systemInk=GetSysColor(selected||pressed?COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT);
    const COLORREF doneInk=colors.systemContrast?systemInk:(colors.dark?RGB(133,224,191):RGB(13,104,77));
    const COLORREF skippedInk=colors.systemContrast?systemInk:(colors.dark?RGB(251,203,122):RGB(124,77,9));
    const auto adjusted=[&](COLORREF candidate){
     if(colors.systemContrast)return fluent::color(candidate);
     return fluent::color(nativeColor(theme::readableAccentText(themeColor(candidate),themeColor(formCardColor()),3.0)));
    };
    Gdiplus::Graphics graphics(draw.hDC);graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath done;roundedRect(done,float(start),float(barY),float(segment),float(barHeight),float(barHeight));
    Gdiplus::SolidBrush complete(adjusted(doneInk));
    if(calendar.completed[index])graphics.FillPath(&complete,&done);
    Gdiplus::GraphicsPath skipped;roundedRect(skipped,float(start+segment+calendarPx(3)),float(barY),float(segment),float(barHeight),float(barHeight));
    Gdiplus::Pen skippedPen(adjusted(skippedInk),float(std::max(1,calendarPx(1))));
    skippedPen.SetDashStyle(Gdiplus::DashStyleDash);
    if(calendar.skipped[index])graphics.DrawPath(&skippedPen,&skipped);
   }
  if(focused&&colors.systemContrast){
   RECT focus=box;InflateRect(&focus,-calendarPx(2),-calendarPx(2));
   DrawFocusRect(draw.hDC,&focus);
  }
  RestoreDC(draw.hDC,saved);
  return TRUE;
 }
 LRESULT paintCalendarHeader(NMCUSTOMDRAW& draw){
  if(draw.dwDrawStage==CDDS_PREPAINT){
   RECT bounds{};GetClientRect(draw.hdr.hwndFrom,&bounds);
   FillRect(draw.hdc,&bounds,surfaceBrush);
   return CDRF_NOTIFYITEMDRAW;
  }
  if(draw.dwDrawStage!=CDDS_ITEMPREPAINT)return CDRF_DODEFAULT;
  wchar_t label[64]{};
  HDITEMW column{};column.mask=HDI_TEXT;column.pszText=label;column.cchTextMax=int(std::size(label));
  if(!Header_GetItem(draw.hdr.hwndFrom,int(draw.dwItemSpec),&column))return CDRF_DODEFAULT;
  const int saved=SaveDC(draw.hdc);
  if(!saved)return CDRF_DODEFAULT;
  const RECT bounds=draw.rc;
  FillRect(draw.hdc,&bounds,surfaceBrush);
  const auto edge=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
  SetDCBrushColor(draw.hdc,colors.line);
  const RECT bottom{bounds.left,bounds.bottom-1,bounds.right,bounds.bottom};
  FillRect(draw.hdc,&bottom,edge);
  SelectObject(draw.hdc,calendar.font?calendar.font:GetStockObject(DEFAULT_GUI_FONT));
  SetTextColor(draw.hdc,colors.foreground);
  SetBkMode(draw.hdc,TRANSPARENT);
  RECT caption=bounds;InflateRect(&caption,-calendarPx(6),0);
  DrawTextW(draw.hdc,label,-1,&caption,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
  RestoreDC(draw.hdc,saved);
  return CDRF_SKIPDEFAULT;
 }
 static LRESULT CALLBACK calendarControlProc(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
  auto& owner=*reinterpret_cast<Application*>(data);
  const bool cell=id>=CAL_CELL&&id<CAL_CELL+42;
  if(message==WM_NOTIFY&&id==CAL_LIST&&!owner.colors.systemContrast){
   auto* note=reinterpret_cast<NMHDR*>(l);
   if(note&&note->code==NM_CUSTOMDRAW&&note->hwndFrom==ListView_GetHeader(hwnd))
    return owner.paintCalendarHeader(*reinterpret_cast<NMCUSTOMDRAW*>(note));
  }
  if(message==WM_MOUSEMOVE&&cell&&owner.calendar.hotCell!=hwnd){
   TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
   if(TrackMouseEvent(&track)){
    if(owner.calendar.hotCell)InvalidateRect(owner.calendar.hotCell,nullptr,FALSE);
    owner.calendar.hotCell=hwnd;
    InvalidateRect(hwnd,nullptr,FALSE);
   }
  }
  if(message==WM_MOUSELEAVE&&cell&&owner.calendar.hotCell==hwnd){
   owner.calendar.hotCell=nullptr;
   InvalidateRect(hwnd,nullptr,FALSE);
  }
  if(message==WM_GETDLGCODE&&cell)return DefSubclassProc(hwnd,message,w,l)|DLGC_WANTARROWS;
  if(message==WM_SETFOCUS)owner.ensureCalendarVisible(hwnd);
  if(message==WM_KEYDOWN&&cell){
   const auto selected=owner.calendar.selected;
   switch(w){
    case VK_LEFT:owner.selectCalendarDay(selected-1,true);return 0;
    case VK_RIGHT:owner.selectCalendarDay(selected+1,true);return 0;
    case VK_UP:owner.selectCalendarDay(selected-7,true);return 0;
    case VK_DOWN:owner.selectCalendarDay(selected+7,true);return 0;
    case VK_PRIOR:owner.moveStatisticsCalendarMonth(-1,true);return 0;
    case VK_NEXT:owner.moveStatisticsCalendarMonth(1,true);return 0;
    case VK_HOME:owner.selectCalendarDay(owner.calendar.today,true);return 0;
   }
  }
  if(message==WM_NCDESTROY){
   if(id==CAL_LIST&&owner.accessibility){
    MSAAPROPID property=PROPID_ACC_NAME;
    owner.accessibility->ClearHwndProps(hwnd,DWORD(OBJID_CLIENT),DWORD(CHILDID_SELF),&property,1);
   }
   RemoveWindowSubclass(hwnd,calendarControlProc,id);
  }
  return DefSubclassProc(hwnd,message,w,l);
 }
 bool buildStatisticsCalendar(){
  auto create=[&](const wchar_t* cls,const wchar_t* text,DWORD style,int id=0){
   HWND child=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,calendar.window,
       reinterpret_cast<HMENU>(INT_PTR(id)),instance,nullptr);
   if(child&&id&&!SetWindowSubclass(child,calendarControlProc,UINT_PTR(id),reinterpret_cast<DWORD_PTR>(this))){
    DestroyWindow(child);return HWND{};
   }
   return child;
  };
  auto button=[&](const wchar_t* caption,int id,const wchar_t* name){
   HWND child=create(L"BUTTON",caption,WS_TABSTOP|BS_PUSHBUTTON,id);
   if(child)update_accessibility::attachButton(child,name);
   return child;
  };
  calendar.monthLabel=create(L"STATIC",L"",SS_LEFT|SS_CENTERIMAGE|SS_NOPREFIX);
  calendar.previous=button(L"‹",CAL_PREVIOUS,L"Previous month");
  calendar.todayButton=button(L"&Today",CAL_TODAY,L"Go to today");
  calendar.next=button(L"›",CAL_NEXT,L"Next month");
  constexpr const wchar_t* weekdays[]={L"Mon",L"Tue",L"Wed",L"Thu",L"Fri",L"Sat",L"Sun"};
  for(std::size_t i=0;i<calendar.weekday.size();++i)
   calendar.weekday[i]=create(L"STATIC",weekdays[i],SS_CENTER|SS_NOPREFIX);
  for(int i=0;i<42;++i){
   calendar.cell[i]=create(L"BUTTON",L"",BS_OWNERDRAW,CAL_CELL+i);
   if(calendar.cell[i])update_accessibility::attach(calendar.cell[i],update_accessibility::Kind::Button);
  }
  calendar.legend=create(L"STATIC",L"* Today   \x00b7   ( ) Outside month   \x00b7   \x2013 Future date\nCompleted / skipped or interrupted (solid / dashed)",SS_LEFT|SS_NOPREFIX);
  calendar.dateTitle=create(L"STATIC",L"",SS_LEFT|SS_NOPREFIX);
  calendar.details=create(L"STATIC",L"",SS_LEFT|SS_NOPREFIX);
  calendar.list=create(WC_LISTVIEWW,L"Recorded eye breaks for selected date",WS_TABSTOP|LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_NOSORTHEADER,CAL_LIST);
  calendar.close=button(L"&Close",CAL_CLOSE,L"Close calendar history");
  if(!calendar.monthLabel||!calendar.previous||!calendar.todayButton||!calendar.next||!calendar.legend||
     !calendar.dateTitle||!calendar.details||!calendar.list||!calendar.close||
     std::find(calendar.weekday.begin(),calendar.weekday.end(),nullptr)!=calendar.weekday.end()||
     std::find(calendar.cell.begin(),calendar.cell.end(),nullptr)!=calendar.cell.end())return false;
  if(accessibility)accessibility->SetHwndPropStr(calendar.list,DWORD(OBJID_CLIENT),DWORD(CHILDID_SELF),PROPID_ACC_NAME,L"Recorded eye breaks for selected date");
  update_accessibility::attach(calendar.monthLabel,update_accessibility::Kind::Text);
  update_accessibility::attach(calendar.dateTitle,update_accessibility::Kind::Text);
  update_accessibility::attach(calendar.details,update_accessibility::Kind::Text);
  ListView_SetExtendedListViewStyle(calendar.list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
  const wchar_t* headers[]={L"Local time",L"Outcome",L"Timer seconds"};
  for(int i=0;i<3;++i){
   LVCOLUMNW column{};column.mask=LVCF_TEXT|LVCF_WIDTH|LVCF_SUBITEM;
   column.pszText=const_cast<wchar_t*>(headers[i]);column.cx=80;column.iSubItem=i;
   ListView_InsertColumn(calendar.list,i,&column);
  }
  calendar.ready=true;
  return true;
 }
 LRESULT calendarNotification(NMHDR* note){
  if(note->hwndFrom!=calendar.list)return drawButton(note);
  if(note->code!=LVN_GETDISPINFOW)return 0;
  auto& item=reinterpret_cast<NMLVDISPINFOW*>(note)->item;
  if(!(item.mask&LVIF_TEXT)||!item.pszText||item.cchTextMax<=0||item.iItem<0||std::size_t(item.iItem)>=calendar.rows.size())return 0;
  const auto& event=calendar.events[calendar.rows[std::size_t(item.iItem)]];
  std::wstring value;
  if(item.iSubItem==0)value=calendarTimeText(event.local);
  if(item.iSubItem==1)value=event.record.completed?L"Completed":L"Skipped / interrupted";
  if(item.iSubItem==2){wchar_t duration[32]{};swprintf(duration,32,L"%.2f",event.record.seconds);value=duration;}
  lstrcpynW(item.pszText,value.c_str(),item.cchTextMax);
  return 0;
 }
 static LRESULT CALLBACK statisticsCalendarProc(HWND hwnd,UINT message,WPARAM w,LPARAM l){
  if(message==WM_NCCREATE){
   const auto* create=reinterpret_cast<CREATESTRUCTW*>(l);
   SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  auto* owner=reinterpret_cast<Application*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
  if(!owner)return DefWindowProcW(hwnd,message,w,l);
  auto& state=owner->calendar;
  switch(message){
#ifdef EYEBREAK_WEBVIEW2
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
#ifdef EYEBREAK_DISPLAY_BATCH
   case WEB_TEST_SCROLL:state.web.testScroll(int(w),owner->directory);return 0;
#endif
   case WEB_TEST_CAPTURE:state.web.capture(owner->directory+L"\\calendar-web.png");return 0;
#endif
   case WEB_REFRESH:owner->publishCalendarWeb();return 0;
   case WEB_ACTION:{
    auto requests=std::move(state.requests);state.requests.clear();
    for(const auto& request:requests){if(owner->calendar.window!=hwnd)break;state.model.receive(request);}
    owner->publishCalendarWeb();return 0;
   }
   case WEB_FAILED:
    state.web.close();state.model.clear();
    for(const auto& item:state.items)ShowWindow(item.handle,SW_SHOWNA);
    owner->layoutStatisticsCalendar();return 0;
   case WM_MOVE:state.web.geometryChanged();break;
#endif
   case WM_CLOSE:owner->closeStatisticsCalendar(hwnd);return 0;
   case WM_NCDESTROY:
#ifdef EYEBREAK_WEBVIEW2
    state.web.close();
#endif
    if(state.font)DeleteObject(state.font);
    if(state.heading)DeleteObject(state.heading);
    state={};
    SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
    break;
   case WM_SIZE:owner->layoutStatisticsCalendar();return 0;
   case WM_GETMINMAXINFO:{
    auto* limits=reinterpret_cast<MINMAXINFO*>(l);
    const int scale=std::max(96,int(GetDpiForWindow(hwnd)));
    limits->ptMinTrackSize.x=geometry::scaled(350,scale);
    limits->ptMinTrackSize.y=geometry::scaled(250,scale);
    return 0;
   }
   case WM_DPICHANGED:{
    if(state.fontDpi)state.scroller.rescale(double(HIWORD(w))/state.fontDpi);
    owner->makeCalendarFonts();
    const auto* bounds=reinterpret_cast<const RECT*>(l);
    const bool wasLayingOut=state.layingOut;
    state.layingOut=true;
    SetWindowPos(hwnd,nullptr,bounds->left,bounds->top,bounds->right-bounds->left,bounds->bottom-bounds->top,SWP_NOZORDER|SWP_NOACTIVATE);
    state.layingOut=wasLayingOut;
    owner->themeStatisticsCalendar();
    return 0;
   }
   case WM_TIMECHANGE:owner->refreshStatisticsCalendar();return 0;
   case WM_ERASEBKGND:return 1;
   case WM_PAINT:{
    PAINTSTRUCT paint{};
    HDC dc=BeginPaint(hwnd,&paint);
    if(dc){
     FillRect(dc,&paint.rcPaint,owner->backgroundBrush);
     for(auto bounds:{state.gridCard,state.detailsCard}){
      OffsetRect(&bounds,0,-state.scroll);
      RECT intersection{};
      if(IntersectRect(&intersection,&paint.rcPaint,&bounds))owner->paintCard(dc,bounds,GetDpiForWindow(hwnd));
     }
    }
    EndPaint(hwnd,&paint);
    return 0;
   }
   case WM_CTLCOLORSTATIC:{
    const auto child=reinterpret_cast<HWND>(l);
    const auto dc=reinterpret_cast<HDC>(w);
    const bool weekday=std::find(state.weekday.begin(),state.weekday.end(),child)!=state.weekday.end();
    if(weekday||child==state.legend||child==state.dateTitle||child==state.details){
     SetTextColor(dc,child==state.dateTitle?owner->colors.foreground:owner->colors.secondary);
     SetBkColor(dc,owner->formCardColor());
     SetBkMode(dc,OPAQUE);
     return reinterpret_cast<LRESULT>(owner->formCardBrush);
    }
    return owner->color(dc,child);
   }
   case WM_CTLCOLORBTN:return owner->color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l));
   case WM_NOTIFY:return owner->calendarNotification(reinterpret_cast<NMHDR*>(l));
   case WM_DRAWITEM:{
    const auto* draw=reinterpret_cast<const DRAWITEMSTRUCT*>(l);
    if(draw&&draw->CtlID>=CAL_CELL&&draw->CtlID<CAL_CELL+42)return owner->paintCalendarDay(*draw);
    break;
   }
   case WM_COMMAND:{
    const int id=LOWORD(w);
    if(HIWORD(w)!=BN_CLICKED)break;
    if(id==CAL_CLOSE){owner->closeStatisticsCalendar(hwnd);return 0;}
    if(id==CAL_TODAY)owner->selectCalendarDay(localTime(utc()).day,true);
    else if(id==CAL_PREVIOUS||id==CAL_NEXT){
     owner->moveStatisticsCalendarMonth(id==CAL_NEXT?1:-1,false);
     if(!IsWindowEnabled(id==CAL_NEXT?state.next:state.previous))SetFocus(state.todayButton);
    }else if(id>=CAL_CELL&&id<CAL_CELL+42)owner->selectCalendarDay(state.days[std::size_t(id-CAL_CELL)],true);
    return 0;
   }
   case WM_MOUSEWHEEL:owner->calendarWheel(GET_WHEEL_DELTA_WPARAM(w));return 0;
   case WM_VSCROLL:
    if(owner->barScroll(state.scroller,hwnd,LOWORD(w),owner->calendarPx(36)))owner->calendarMoved();
    return 0;
  }
  return DefWindowProcW(hwnd,message,w,l);
 }
 void closeStatisticsCalendar(HWND window){
  const HWND focus=dashboardControl(StatisticsBucket);
  DestroyWindow(window);
  if(page==1&&focus&&IsWindowVisible(main)&&GetForegroundWindow()==main)
   SetFocus(focus);
 }
 bool handleStatisticsCalendarMessage(MSG& message){
  const HWND window=calendar.window;
  if(!window||(message.hwnd!=window&&!IsChild(window,message.hwnd)))return false;
  const int id=GetDlgCtrlID(message.hwnd);
#ifdef EYEBREAK_WEBVIEW2
  if(calendar.web.ready()){
   if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE)closeStatisticsCalendar(window);
   else {TranslateMessage(&message);DispatchMessageW(&message);}
   return true;
  }
#endif
  if(message.message==WM_MOUSEWHEEL){
   POINT point{GET_X_LPARAM(message.lParam),GET_Y_LPARAM(message.lParam)};
   HWND hovered=WindowFromPoint(point);
   SCROLLINFO listScroll{sizeof(listScroll),SIF_RANGE|SIF_PAGE,0,0,0,0,0};
   const bool overList=hovered==calendar.list||IsChild(calendar.list,hovered);
   if(overList&&GetScrollInfo(calendar.list,SB_VERT,&listScroll)&&
       listScroll.nMax-listScroll.nMin+1>int(listScroll.nPage)){
    SendMessageW(calendar.list,WM_MOUSEWHEEL,message.wParam,message.lParam);
   }else calendarWheel(GET_WHEEL_DELTA_WPARAM(message.wParam));
   return true;
  }
  if(const auto code=scrollKey(message);code&&calendar.scroller.maximum()>0&&
      !(id>=CAL_CELL&&id<CAL_CELL+42&&message.wParam!=VK_END)){
   SendMessageW(window,WM_VSCROLL,*code,0);
   return true;
  }
  if(message.message==WM_KEYDOWN&&message.wParam==VK_ESCAPE)closeStatisticsCalendar(window);
  else if(message.message==WM_KEYDOWN&&message.wParam==VK_RETURN&&
          ((id>=CAL_CELL&&id<CAL_CELL+42)||message.hwnd==calendar.previous||
           message.hwnd==calendar.todayButton||message.hwnd==calendar.next||message.hwnd==calendar.close))
   SendMessageW(message.hwnd,BM_CLICK,0,0);
  else if(!IsDialogMessageW(window,&message)){TranslateMessage(&message);DispatchMessageW(&message);}
  return true;
 }
 void openStatisticsCalendar(std::optional<insights::Day> day={}){
  if(calendar.window){
   ShowWindow(calendar.window,SW_RESTORE);SetForegroundWindow(calendar.window);
   if(day){calendar.selected=*day;calendar.preferredDay=0;}
   refreshStatisticsCalendar();
   SetFocus(calendar.cell[std::size_t(calendar.selected-calendar.days.front())]);
   return;
  }
  constexpr wchar_t className[]=L"EyeBreakReminder.StatisticsCalendar";
  WNDCLASSW cls{};cls.lpfnWndProc=statisticsCalendarProc;cls.hInstance=instance;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  cls.hIcon=icon;cls.lpszClassName=className;
  if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){error(L"Calendar history couldn't be opened.");return;}
  constexpr DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_VSCROLL|WS_CLIPCHILDREN;
  constexpr DWORD ex=WS_EX_CONTROLPARENT|WS_EX_DLGMODALFRAME;
  calendar.window=CreateWindowExW(ex,className,L"Calendar History \x2014 Eye Break Reminder",style,
      CW_USEDEFAULT,CW_USEDEFAULT,1,1,main,nullptr,instance,this);
  if(calendar.window)fluent::setCaptionIcon(calendar.window,GetDpiForWindow(calendar.window));
  if(!calendar.window||!buildStatisticsCalendar()){
   if(calendar.window)DestroyWindow(calendar.window);
   error(L"Calendar history couldn't be opened.");return;
  }
  MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);
  if(!GetMonitorInfoW(MonitorFromWindow(main,MONITOR_DEFAULTTONEAREST),&monitor))
   SystemParametersInfoW(SPI_GETWORKAREA,0,&monitor.rcWork,0);
  const RECT work=monitor.rcWork;
  const int margin=calendarPx(12);
  const int width=std::max(1,std::min(calendarPx(680*std::sqrt(textScale)),int(work.right-work.left)-2*margin));
  const int height=std::max(1,std::min(calendarPx(780*std::sqrt(textScale)),int(work.bottom-work.top)-2*margin));
#ifdef EYEBREAK_LOCAL_RENDER_BUILD
  const int x=work.right-width-margin;
#else
  const int x=work.left+(work.right-work.left-width)/2;
#endif
  SetWindowPos(calendar.window,nullptr,x,work.top+(work.bottom-work.top-height)/2,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
  themeStatisticsCalendar();
  calendar.selected=day.value_or(localTime(utc()).day);
  refreshStatisticsCalendar();
  ShowWindow(calendar.window,SW_SHOWNORMAL);
#ifdef EYEBREAK_WEBVIEW2
  openCalendarWeb();
#endif
  SetFocus(calendar.cell[std::size_t(calendar.selected-calendar.days.front())]);
 }
