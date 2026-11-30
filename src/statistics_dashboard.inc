// Included inside Application. The dashboard uses the app's window, theme and font lifetime.
 HWND dashboardWindow{};
 enum DashboardControl {
  StatisticsTitle=1000, StatisticsPeriodLabel, StatisticsPeriod, StatisticsFromLabel,
  StatisticsFrom, StatisticsToLabel, StatisticsTo, StatisticsApply, StatisticsRange,
  StatisticsCompletedLabel, StatisticsCompletedValue, StatisticsSkippedLabel,
  StatisticsSkippedValue, StatisticsRateLabel, StatisticsRateValue, StatisticsTimeLabel,
  StatisticsTimeValue, StatisticsChartTitle, StatisticsLegend, StatisticsChart,
  StatisticsBucketLabel, StatisticsBucket, StatisticsBucketValue, StatisticsDay,
  StatisticsCalendar, StatisticsExport, StatisticsStatus
 };
 insights::Period dashboardPeriod=insights::Period::ThisWeek;
 std::optional<insights::Range> dashboardCustom;
 insights::Summary dashboardSummary;
 std::vector<Placement> dashboardItems;
 std::array<RECT,4> dashboardCards{};
 RECT dashboardPlot{};
 int dashboardOffset=0,dashboardHeight=0,dashboardSelected=0;

 HWND dashboardControl(int id)const{return GetDlgItem(dashboardWindow,id);}
 void dashboardSet(int id,const std::wstring& value){
  HWND h=dashboardControl(id);
  if(windowText(h)!=value)SetWindowTextW(h,value.c_str());
 }
 void dashboardCreate(){
  WNDCLASSEXW cls{};
  cls.cbSize=sizeof(cls);
  cls.style=CS_HREDRAW|CS_VREDRAW;
  cls.lpfnWndProc=dashboardProc;
  cls.hInstance=instance;
  cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  cls.lpszClassName=L"EyeBreakReminder.Statistics";
  RegisterClassExW(&cls);
  dashboardWindow=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"Statistics and insights",
   WS_CHILD|WS_VSCROLL|WS_CLIPCHILDREN,0,0,1,1,main,nullptr,instance,this);
  if(!dashboardWindow)throw std::runtime_error("Statistics window unavailable");
  auto add=[&](int id,const wchar_t* text,const wchar_t* clsName=L"STATIC",DWORD style=SS_NOPREFIX){
   HWND h=CreateWindowExW(0,clsName,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,dashboardWindow,
    reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),instance,nullptr);
   if(!h)throw std::runtime_error("Statistics control unavailable");
   if(wcscmp(clsName,L"BUTTON")==0)update_accessibility::attachButton(h);
   if(wcscmp(clsName,L"EDIT")==0){
    SetWindowSubclass(h,editProc,1,0);
    SendMessageW(h,EM_SETLIMITTEXT,10,0);
    SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(8),px(8)));
   }
   dashboardItems.push_back({h,0,0,0,0});
   return h;
  };
  auto button=[&](int id,const wchar_t* label){return add(id,label,L"BUTTON",WS_TABSTOP|BS_PUSHBUTTON);};
  auto combo=[&](int labelId,int id,const wchar_t* label){
   add(labelId,label);
   HWND h=add(id,L"",WC_COMBOBOXW,WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL);
   update_accessibility::attach(h,update_accessibility::Kind::NamedComboBox,false,label);
   SendMessageW(h,CB_SETMINVISIBLE,8,0);
   return h;
  };
  add(StatisticsTitle,L"Statistics and insights");
  HWND periods=combo(StatisticsPeriodLabel,StatisticsPeriod,L"Period");
  for(const wchar_t* period:{L"Today",L"This week",L"This month",L"All time",L"Custom range"})
   SendMessageW(periods,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(period));
  SendMessageW(periods,CB_SETCURSEL,static_cast<WPARAM>(dashboardPeriod),0);
  add(StatisticsFromLabel,L"Start date (YYYY-MM-DD)");
  add(StatisticsFrom,L"",L"EDIT",WS_TABSTOP|ES_AUTOHSCROLL);
  add(StatisticsToLabel,L"End date (YYYY-MM-DD)");
  add(StatisticsTo,L"",L"EDIT",WS_TABSTOP|ES_AUTOHSCROLL);
  // The main settings pane rebuilds its accessibility annotation list separately.
  if(!accessibility&&FAILED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,
    IID_IAccPropServices,reinterpret_cast<void**>(&accessibility))))accessibility=nullptr;
  if(accessibility){
   for(int id:{StatisticsFrom,StatisticsTo}){
    const auto label=windowText(dashboardControl(id-1));
    accessibility->SetHwndPropStr(dashboardControl(id),DWORD(OBJID_CLIENT),DWORD(CHILDID_SELF),PROPID_ACC_NAME,label.c_str());
   }
  }
  button(StatisticsApply,L"Apply dates");
  add(StatisticsRange,L"");
  add(StatisticsCompletedLabel,L"Completed breaks");
  add(StatisticsCompletedValue,L"");
  add(StatisticsSkippedLabel,L"Skipped / interrupted");
  add(StatisticsSkippedValue,L"");
  add(StatisticsRateLabel,L"Completion rate");
  add(StatisticsRateValue,L"");
  add(StatisticsTimeLabel,L"Completed countdown time");
  add(StatisticsTimeValue,L"");
  button(StatisticsCalendar,L"Calendar history");
  button(StatisticsExport,L"Export CSV");
  add(StatisticsChartTitle,L"Break activity");
  add(StatisticsLegend,L"Solid: Completed    Striped: Skipped / interrupted");
  add(StatisticsChart,L"Break activity chart",L"STATIC",SS_OWNERDRAW|SS_NOTIFY);
  combo(StatisticsBucketLabel,StatisticsBucket,L"Inspect chart interval");
  add(StatisticsBucketValue,L"");
  button(StatisticsDay,L"Open selected day");
  add(StatisticsStatus,L"");
  dashboardTheme();
 }
 void dashboardTheme(){
  if(!dashboardWindow)return;
  const bool dark=colors.dark&&!colors.systemContrast;
  SetWindowTheme(dashboardWindow,dark?L"DarkMode_Explorer":nullptr,nullptr);
  for(const auto& item:dashboardItems){
   const int id=GetDlgCtrlID(item.handle);
   const bool value=id>=StatisticsCompletedValue&&id<=StatisticsTimeValue&&
    (id-StatisticsCompletedValue)%2==0;
   HFONT font=id==StatisticsTitle||value?titleFont:id==StatisticsChartTitle?headingFont:normalFont;
   SendMessageW(item.handle,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
   themeControl(item.handle);
   if(id==StatisticsPeriod||id==StatisticsBucket){
    const int height=fieldHeight()-px(6);
    SendMessageW(item.handle,CB_SETITEMHEIGHT,WPARAM(-1),height);
    SendMessageW(item.handle,CB_SETITEMHEIGHT,0,height);
   }
  }
  InvalidateRect(dashboardWindow,nullptr,TRUE);
 }
 static std::wstring dashboardIsoDate(insights::Day day){
  const auto date=insights::dateFromDay(day);
  wchar_t caption[16]{};
  swprintf(caption,std::size(caption),L"%04d-%02d-%02d",date.year,date.month,date.day);
  return caption;
 }
 std::wstring dashboardDate(insights::Day day,const wchar_t* format=nullptr)const{
  const auto date=insights::dateFromDay(day);
  SYSTEMTIME label{};
  label.wYear=WORD(date.year);label.wMonth=WORD(date.month);label.wDay=WORD(date.day);
  wchar_t caption[96]{};
  if(GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,format?0:DATE_SHORTDATE,&label,format,
    caption,int(std::size(caption)),nullptr))return caption;
  return dashboardIsoDate(day);
 }
 static std::optional<insights::Day> dashboardParseDate(const std::wstring& text){
  if(text.size()!=10||text[4]!=L'-'||text[7]!=L'-')return {};
  for(std::size_t i=0;i<text.size();++i)
   if(i!=4&&i!=7&&(text[i]<L'0'||text[i]>L'9'))return {};
  return insights::dateDay({std::stoi(text.substr(0,4)),std::stoi(text.substr(5,2)),std::stoi(text.substr(8,2))});
 }
 std::wstring dashboardBucketName(const insights::Bucket& bucket,bool shortLabel=false)const{
  switch(dashboardSummary.interval){
   case insights::Interval::Hour:{
    wchar_t hour[6]{};
    swprintf(hour,std::size(hour),L"%02d:00",bucket.hour);
    return shortLabel?std::wstring(hour):dashboardDate(bucket.dates.first)+L" · "+hour;
   }
   case insights::Interval::Day:
    return dashboardDate(bucket.dates.first,shortLabel?L"d MMM":nullptr);
   case insights::Interval::Month:
    return dashboardDate(bucket.dates.first,shortLabel?L"MMM yy":L"MMMM yyyy");
   case insights::Interval::Year:{
    const int year=insights::dateFromDay(bucket.dates.first).year;
    const int last=insights::dateFromDay(bucket.dates.last).year;
    return std::to_wstring(year)+(last==year?L"":L"–"+std::to_wstring(last));
   }
  }
  return {};
 }
 static std::wstring dashboardDuration(double seconds){
  const auto whole=static_cast<unsigned long long>(std::round(seconds));
  if(whole>=3600)return std::to_wstring(whole/3600)+L" h "+std::to_wstring(whole/60%60)+L" min "+
   std::to_wstring(whole%60)+L" sec";
  if(whole>=60)return std::to_wstring(whole/60)+L" min "+std::to_wstring(whole%60)+L" sec";
  return std::to_wstring(whole)+L" sec";
 }
 bool dashboardHasActivity()const{
  return dashboardSummary.counts.completed!=0||dashboardSummary.counts.skipped!=0;
 }
 void dashboardSelectBucket(int index){
  if(index<0||std::size_t(index)>=dashboardSummary.buckets.size()||!dashboardHasActivity())return;
  dashboardSelected=index;
  SendMessageW(dashboardControl(StatisticsBucket),CB_SETCURSEL,WPARAM(index),0);
  const auto& bucket=dashboardSummary.buckets[std::size_t(index)];
  const auto& counts=bucket.counts;
  std::wstring detail=L"No break activity was recorded in this interval.";
  if(counts.completed||counts.skipped){
   detail=std::to_wstring(counts.completed)+L" completed · "+std::to_wstring(counts.skipped)+L" skipped / interrupted";
   if(counts.completed)detail+=L" · "+dashboardDuration(counts.completedSeconds)+L" completed countdown time";
  }
  dashboardSet(StatisticsBucketValue,detail);
  EnableWindow(dashboardControl(StatisticsDay),bucket.dates.first==bucket.dates.last);
 }
 void dashboardRefresh(){
  if(!dashboardWindow||page!=1||hidden)return;
  const LocalTime now=localTime(utc());
  const auto events=historyUnavailable?std::vector<insights::Event>{}:projectStatisticsHistory();
  if(dashboardCustom&&!insights::validRange(*dashboardCustom,now.day)){
   dashboardCustom.reset();
   if(dashboardPeriod==insights::Period::Custom){
    dashboardPeriod=insights::Period::ThisWeek;
    SendMessageW(dashboardControl(StatisticsPeriod),CB_SETCURSEL,static_cast<WPARAM>(dashboardPeriod),0);
   }
  }
  const insights::Range range=dashboardPeriod==insights::Period::Custom&&dashboardCustom
   ?*dashboardCustom:insights::periodRange(events,dashboardPeriod,now.day);
  const auto previousInterval=dashboardSummary.interval;
  const bool sameRange=dashboardSummary.dates.first==range.first&&dashboardSummary.dates.last==range.last;
  dashboardSummary=insights::summarize(events,range,range.last==now.day?now.minute/60:23,dashboardPeriod);
  std::wstring rangeText=dashboardDate(range.first);
  if(range.first!=range.last)rangeText+=L" – "+dashboardDate(range.last);
  if(range.last==now.day)rangeText+=L" · Through today";
  dashboardSet(StatisticsRange,rangeText);
  const auto& counts=dashboardSummary.counts;
  const auto rate=counts.completionPercent();
  dashboardSet(StatisticsCompletedValue,historyUnavailable?L"N/A":std::to_wstring(counts.completed));
  dashboardSet(StatisticsSkippedValue,historyUnavailable?L"N/A":std::to_wstring(counts.skipped));
  dashboardSet(StatisticsRateValue,rate?std::to_wstring(*rate)+L"%":L"N/A");
  dashboardSet(StatisticsTimeValue,counts.completed?dashboardDuration(counts.completedSeconds):L"N/A");
  dashboardSet(StatisticsStatus,historyUnavailable?L"Saved history is unavailable.":
   historyWriteFailed?L"Recent activity could not be saved to disk. It is still available in this session.":
   dashboardHasActivity()?L"Counts cover recorded outcomes. An empty day may have no records because the app was closed or history saving was off.":
   L"No break activity was recorded for this period.");
  HWND buckets=dashboardControl(StatisticsBucket);
  SendMessageW(buckets,CB_RESETCONTENT,0,0);
  if(dashboardHasActivity()){
   int latest=0,index=0;
   for(const auto& bucket:dashboardSummary.buckets){
    auto label=dashboardBucketName(bucket);
    const auto& totals=bucket.counts;
    if(totals.completed||totals.skipped){
     latest=index;
     label+=L" · "+std::to_wstring(totals.completed)+L" completed, "+
      std::to_wstring(totals.skipped)+L" skipped / interrupted";
    }else label+=L" · No break records";
    SendMessageW(buckets,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
    ++index;
   }
   const int selection=sameRange&&previousInterval==dashboardSummary.interval
    ?std::clamp(dashboardSelected,0,int(dashboardSummary.buckets.size())-1):latest;
   dashboardSelectBucket(selection);
  }else{
   dashboardSet(StatisticsBucketValue,L"");
   EnableWindow(dashboardControl(StatisticsDay),FALSE);
  }
  EnableWindow(dashboardControl(StatisticsExport),!historyUnavailable);
  dashboardArrange();
  InvalidateRect(dashboardControl(StatisticsChart),nullptr,FALSE);
 }
 void dashboardCommand(int id,int code){
  if(id==StatisticsPeriod&&code==CBN_SELCHANGE){
   const auto selected=SendMessageW(dashboardControl(id),CB_GETCURSEL,0,0);
   if(selected==CB_ERR)return;
   auto period=static_cast<insights::Period>(selected);
   if(period==insights::Period::Custom){
    const auto range=dashboardCustom.value_or(dashboardSummary.dates);
    dashboardCustom=range;
    dashboardSet(StatisticsFrom,dashboardIsoDate(range.first));
    dashboardSet(StatisticsTo,dashboardIsoDate(range.last));
   }
   dashboardPeriod=period;
   dashboardRefresh();
  }else if(id==StatisticsBucket&&code==CBN_SELCHANGE){
   dashboardSelectBucket(int(SendMessageW(dashboardControl(id),CB_GETCURSEL,0,0)));
   dashboardArrange();
   InvalidateRect(dashboardControl(StatisticsChart),nullptr,FALSE);
  }else if(id==StatisticsApply&&code==BN_CLICKED){
   auto first=dashboardParseDate(windowText(dashboardControl(StatisticsFrom)));
   auto last=dashboardParseDate(windowText(dashboardControl(StatisticsTo)));
   if(!first||!last){error(L"Enter valid dates in YYYY-MM-DD format.");return;}
   if(!insights::validRange({*first,*last},localTime(utc()).day)){
    error(L"Use a start date on or before the end date, and an end date of today or earlier.");return;
   }
   dashboardCustom=insights::Range{*first,*last};
   dashboardRefresh();
  }else if(id==StatisticsCalendar&&code==BN_CLICKED){
   openStatisticsCalendar();
  }else if(id==StatisticsDay&&code==BN_CLICKED&&dashboardHasActivity()){
   const auto& date=dashboardSummary.buckets[std::size_t(dashboardSelected)].dates;
   if(date.first==date.last)openStatisticsCalendar(date.first);
  }else if(id==StatisticsExport&&code==BN_CLICKED&&!historyUnavailable){
   exportStatisticsCsv(dashboardSummary.dates);
  }
 }
 void dashboardPosition(){
  if(!dashboardWindow)return;
  std::vector<Placement> visible;
  for(const auto& item:dashboardItems)if(item.h){
   visible.push_back({item.handle,item.x,item.y-dashboardOffset,item.w,item.h});
  }
  moveAll(visible,true);
  InvalidateRect(dashboardWindow,nullptr,TRUE);
 }
 void dashboardArrange(){
  if(!dashboardWindow||dashboardItems.empty())return;
  RECT client{};
  GetClientRect(dashboardWindow,&client);
  RECT outer{};
  GetWindowRect(dashboardWindow,&outer);
  // Reserve the same content width whether the system scrollbar is visible or hidden.
  const int width=std::max(px(100),int(outer.right-outer.left)-GetSystemMetricsForDpi(SM_CXVSCROLL,dpi));
  const int pad=px(8),gap=px(10),rowGap=px(14),field=fieldHeight();
  const int inner=width-2*pad;
  int y=pad;
  for(auto& item:dashboardItems)item.h=0;
  auto place=[&](int id,int x,int top,int w,int h){
   auto it=std::find_if(dashboardItems.begin(),dashboardItems.end(),
    [&](const Placement& item){return GetDlgCtrlID(item.handle)==id;});
   if(it!=dashboardItems.end())*it={it->handle,x,top,std::max(1,w),h};
  };
  auto height=[&](int id,int w){
   HWND h=dashboardControl(id);
   return std::max(px(17*textScale),measureHeight(h,windowText(h),w)+px(2));
  };
  auto line=[&](int id,int hgap){
   int h=height(id,inner);
   place(id,pad,y,inner,h);
   y+=h+hgap;
  };
  line(StatisticsTitle,gap);
  const int periodWidth=std::min(inner,std::max(px(192),
   measureWidth(dashboardControl(StatisticsPeriod),L"Custom range",normalFont)+px(38)));
  const int periodLabelW=measureWidth(dashboardControl(StatisticsPeriodLabel),L"Period",normalFont)+px(12);
  const int periodLabelH=height(StatisticsPeriodLabel,periodLabelW);
  if(periodWidth+periodLabelW>inner){
   line(StatisticsPeriodLabel,px(3));
   place(StatisticsPeriod,pad,y,periodWidth,field);
  }else{
   place(StatisticsPeriodLabel,pad,y+(field-periodLabelH)/2,periodLabelW,periodLabelH);
   place(StatisticsPeriod,pad+periodLabelW,y,periodWidth,field);
  }
  y+=field+gap;
  if(dashboardPeriod==insights::Period::Custom){
   const int editWidth=(inner-gap)/2;
   if(editWidth<measureWidth(dashboardControl(StatisticsFrom),L"2026-11-30",normalFont)+px(18)){
    line(StatisticsFromLabel,px(3));
    place(StatisticsFrom,pad,y,inner,field);y+=field+gap;
    line(StatisticsToLabel,px(3));
    place(StatisticsTo,pad,y,inner,field);y+=field+gap;
   }else{
    int labelHeight=std::max(height(StatisticsFromLabel,editWidth),height(StatisticsToLabel,editWidth));
    place(StatisticsFromLabel,pad,y,editWidth,labelHeight);
    place(StatisticsToLabel,pad+editWidth+gap,y,editWidth,labelHeight);
    y+=labelHeight+px(3);
    place(StatisticsFrom,pad,y,editWidth,field);
    place(StatisticsTo,pad+editWidth+gap,y,editWidth,field);
    y+=field+gap;
   }
   const int applyWidth=measureWidth(dashboardControl(StatisticsApply),L"Apply dates",normalFont)+px(32);
   place(StatisticsApply,pad,y,std::min(inner,applyWidth),field);
   y+=field+gap;
  }
  line(StatisticsRange,rowGap);
  const int columns=inner>=px(680*textScale)?4:2;
  const int cardWidth=(inner-(columns-1)*gap)/columns,cardPad=px(10);
  const int valueWidth=cardWidth-2*cardPad;
  for(int row=0;row<4/columns;++row){
   int labelHeight=0,valueHeight=0;
   for(int col=0;col<columns;++col){
    const int label=StatisticsCompletedLabel+2*(row*columns+col);
    labelHeight=std::max(labelHeight,height(label,valueWidth));
    valueHeight=std::max(valueHeight,height(label+1,valueWidth));
   }
   const int cardHeight=2*cardPad+labelHeight+valueHeight;
   for(int col=0;col<columns;++col){
    const int index=row*columns+col,x=pad+col*(cardWidth+gap);
    const int label=StatisticsCompletedLabel+2*index;
    dashboardCards[index]={x,y,x+cardWidth,y+cardHeight};
    place(label,x+cardPad,y+cardPad,valueWidth,labelHeight);
    place(label+1,x+cardPad,y+cardPad+labelHeight,valueWidth,valueHeight);
   }
   y+=cardHeight+gap;
  }
  y+=rowGap-gap;
  auto buttonWidth=[&](int id){
   HWND h=dashboardControl(id);
   return std::min(inner,measureWidth(h,windowText(h),normalFont)+px(32));
  };
  const int calendarWidth=buttonWidth(StatisticsCalendar),exportWidth=buttonWidth(StatisticsExport);
  place(StatisticsCalendar,pad,y,calendarWidth,field);
  if(calendarWidth+gap+exportWidth<=inner){
   place(StatisticsExport,pad+calendarWidth+gap,y,exportWidth,field);
  }else{
   y+=field+gap;
   place(StatisticsExport,pad,y,exportWidth,field);
  }
  y+=field+rowGap;
  if(dashboardHasActivity()){
   line(StatisticsChartTitle,px(4));
   line(StatisticsLegend,px(4));
   const int chartHeight=px(142+24*textScale);
   place(StatisticsChart,pad,y,inner,chartHeight);
   y+=chartHeight+gap;
   line(StatisticsBucketLabel,px(3));
   place(StatisticsBucket,pad,y,inner,field);
   y+=field+px(4);
   line(StatisticsBucketValue,gap);
   if(IsWindowEnabled(dashboardControl(StatisticsDay))){
    place(StatisticsDay,pad,y,buttonWidth(StatisticsDay),field);
    y+=field+rowGap;
   }
  }
  line(StatisticsStatus,rowGap);
  dashboardHeight=y;
  int view=std::max(1,int(client.bottom));
  dashboardOffset=std::clamp(dashboardOffset,0,std::max(0,y-view));
  SCROLLINFO scroll{sizeof(scroll),SIF_RANGE|SIF_PAGE|SIF_POS,0,y-1,UINT(view),dashboardOffset,0};
  SetScrollInfo(dashboardWindow,SB_VERT,&scroll,TRUE);
  for(const auto& item:dashboardItems){
   const bool shouldShow=item.h!=0;
   const bool showing=(GetWindowLongPtrW(item.handle,GWL_STYLE)&WS_VISIBLE)!=0;
   if(shouldShow!=showing)ShowWindow(item.handle,shouldShow?SW_SHOW:SW_HIDE);
  }
  dashboardPosition();
 }
 void dashboardLayout(int x,int y,int w,int h){
  if(!dashboardWindow)return;
  MoveWindow(dashboardWindow,x,y,w,std::max(h,1),TRUE);
  dashboardArrange();
 }
 void dashboardScrollTo(int offset){
  RECT client{};
  GetClientRect(dashboardWindow,&client);
  int next=std::clamp(offset,0,std::max(0,dashboardHeight-int(client.bottom)));
  if(next==dashboardOffset)return;
  dashboardOffset=next;
  SetScrollPos(dashboardWindow,SB_VERT,dashboardOffset,TRUE);
  dashboardPosition();
 }
 void dashboardWheel(int delta){
  RECT client{};
  GetClientRect(dashboardWindow,&client);
  const int movement=int(std::round(wheelAmount(client.bottom*0.9,px(20))*delta/WHEEL_DELTA));
  dashboardScrollTo(dashboardOffset-movement);
 }
 void dashboardEnsureFocused(HWND focus){
  if(!dashboardWindow||GetParent(focus)!=dashboardWindow)return;
  RECT client{};
  GetClientRect(dashboardWindow,&client);
  for(const auto& item:dashboardItems)if(item.handle==focus){
   const int pad=px(4);
   const int top=item.y-pad,bottom=item.y+item.h+pad;
   if(top<dashboardOffset)dashboardScrollTo(top);
   else if(bottom>dashboardOffset+client.bottom)dashboardScrollTo(bottom-int(client.bottom));
   break;
  }
 }
 void dashboardPaintCards(HWND window){
  PAINTSTRUCT paint{};
  HDC dc=BeginPaint(window,&paint);
  if(dc){
   FillRect(dc,&paint.rcPaint,backgroundBrush);
   HBRUSH border=CreateSolidBrush(colors.line);
   for(auto card:dashboardCards){
    OffsetRect(&card,0,-dashboardOffset);
    FillRect(dc,&card,surfaceBrush);
    if(border)FrameRect(dc,&card,border);
   }
   if(border)DeleteObject(border);
  }
  EndPaint(window,&paint);
 }
 bool dashboardPaintChart(const DRAWITEMSTRUCT& item){
  HDC dc=item.hDC;
  const RECT client=item.rcItem;
  FillRect(dc,&client,surfaceBrush);
  const auto& buckets=dashboardSummary.buckets;
  if(buckets.empty()||!dashboardHasActivity())return true;
  const int saved=SaveDC(dc);
  if(!saved)return true;
  SelectObject(dc,smallFont);
  TEXTMETRICW metrics{};
  GetTextMetricsW(dc,&metrics);
  const int inset=px(8),lineHeight=metrics.tmHeight+px(4);
  std::uint64_t peak=1;
  for(const auto& bucket:buckets)peak=std::max(peak,bucket.counts.completed+bucket.counts.skipped);
  // Round the top tick to a multiple of two to keep the middle tick integral.
  const std::uint64_t maximum=peak+(peak%2);
  const auto topLabel=std::to_wstring(maximum);
  SIZE labelSize{};
  GetTextExtentPoint32W(dc,topLabel.c_str(),int(topLabel.size()),&labelSize);
  dashboardPlot={client.left+labelSize.cx+3*inset,client.top+lineHeight/2,
   client.right-inset,client.bottom-lineHeight-px(4)};
  const auto& plot=dashboardPlot;
  if(plot.left>=plot.right||plot.top>=plot.bottom){RestoreDC(dc,saved);return true;}
  const int plotHeight=int(plot.bottom-plot.top),plotWidth=int(plot.right-plot.left);
  const int baseline=plot.bottom-1;
  HGDIOBJ grid=GetStockObject(DC_PEN);
  SelectObject(dc,grid);
  for(int i=0;i<3;++i){
   int y=baseline-(plotHeight-1)*i/2;
   SetDCPenColor(dc,i==0?colors.secondary:colors.line);
   MoveToEx(dc,plot.left,y,nullptr);
   LineTo(dc,plot.right,y);
   text(dc,std::to_wstring(maximum*i/2),{client.left+inset,y-lineHeight/2,plot.left-inset,y+lineHeight/2},
    smallFont,colors.foreground,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  }
  // Patterns preserve the outcome distinction with arbitrary custom accents and system high contrast.
  COLORREF completed=colors.breakAccent;
  if(theme::contrastRatio(themeColor(completed),themeColor(colors.surface))<3.0)completed=colors.foreground;
  COLORREF skipped=colors.workAccent;
  if(theme::contrastRatio(themeColor(skipped),themeColor(colors.surface))<3.0)skipped=colors.foreground;
  HBRUSH ink=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
  HBRUSH stripes=CreateHatchBrush(HS_FDIAGONAL,skipped);
  const int count=int(buckets.size());
  for(int i=0;i<count;++i){
   const int first=plot.left+plotWidth*i/count,last=plot.left+plotWidth*(i+1)/count;
   const int barGap=std::min(px(4),std::max(0,(last-first-2)/3));
   const int barWidth=std::clamp(last-first-2*barGap,1,px(72));
   const int left=first+(last-first-barWidth)/2,right=left+barWidth;
   const auto& counts=buckets[std::size_t(i)].counts;
   auto pixels=[&](std::uint64_t amount){
    return amount?std::max(1,int((plotHeight-1)*amount/maximum)):0;
   };
   const int middle=baseline-pixels(counts.completed);
   const int top=baseline-pixels(counts.completed+counts.skipped);
   RECT filled{left,middle,right,baseline};
   SetDCBrushColor(dc,completed);
   if(counts.completed)FillRect(dc,&filled,ink);
   if(counts.skipped){
    RECT striped{left,std::min(top,middle-1),right,middle};
    SetBkColor(dc,colors.surface);
    SetBkMode(dc,OPAQUE);
    if(stripes)FillRect(dc,&striped,stripes);
    SetDCBrushColor(dc,skipped);
    FrameRect(dc,&striped,ink);
   }
   if(i==dashboardSelected){
    RECT marker{first,baseline+1,last,baseline+px(3)};
    SetDCBrushColor(dc,colors.foreground);
    FillRect(dc,&marker,ink);
   }
  }
  if(stripes)DeleteObject(stripes);
  const int labelTop=baseline+px(4);
  const auto first=dashboardBucketName(buckets.front(),true),last=dashboardBucketName(buckets.back(),true);
  const auto flags=DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX;
  if(count==1){
   text(dc,first,{plot.left,labelTop,plot.right,client.bottom},smallFont,colors.foreground,flags|DT_CENTER);
  }else{
   const int center=(plot.left+plot.right)/2;
   text(dc,first,{plot.left,labelTop,center,client.bottom},smallFont,colors.foreground,flags|DT_LEFT);
   text(dc,last,{center,labelTop,plot.right,client.bottom},smallFont,colors.foreground,flags|DT_RIGHT);
   if(count>2){
    const auto middle=dashboardBucketName(buckets[buckets.size()/2],true);
    const int required=measureWidth(item.hwndItem,first,smallFont)+measureWidth(item.hwndItem,last,smallFont)+
     2*measureWidth(item.hwndItem,middle,smallFont)+px(16);
    if(plotWidth>required)text(dc,middle,{plot.left,labelTop,plot.right,client.bottom},smallFont,colors.foreground,flags|DT_CENTER);
   }
  }
  RestoreDC(dc,saved);
  return true;
 }
 void dashboardChartClick(){
  if(!dashboardHasActivity())return;
  POINT point{};
  GetCursorPos(&point);
  ScreenToClient(dashboardControl(StatisticsChart),&point);
  if(!PtInRect(&dashboardPlot,point))return;
  // Match the integer slot boundaries used to paint the bars.
  const int index=int(((point.x-dashboardPlot.left+1)*int(dashboardSummary.buckets.size())-1)/
   (dashboardPlot.right-dashboardPlot.left));
  dashboardSelectBucket(index);
  dashboardArrange();
  InvalidateRect(dashboardControl(StatisticsChart),nullptr,FALSE);
  if(dashboardSummary.interval==insights::Interval::Day){
   openStatisticsCalendar(dashboardSummary.buckets[std::size_t(index)].dates.first);
  }else{
   SetFocus(dashboardControl(StatisticsBucket));
  }
 }
 static LRESULT CALLBACK dashboardProc(HWND window,UINT message,WPARAM w,LPARAM l){
  if(message==WM_NCCREATE){
   auto* create=reinterpret_cast<CREATESTRUCTW*>(l);
   SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  auto* owner=reinterpret_cast<Application*>(GetWindowLongPtrW(window,GWLP_USERDATA));
  if(!owner)return DefWindowProcW(window,message,w,l);
  auto& a=*owner;
  switch(message){
   case WM_DESTROY:
    if(a.accessibility){
     const MSAAPROPID name=PROPID_ACC_NAME;
     for(int id:{StatisticsFrom,StatisticsTo}){
      if(HWND child=a.dashboardControl(id))
       a.accessibility->ClearHwndProps(child,DWORD(OBJID_CLIENT),DWORD(CHILDID_SELF),&name,1);
     }
    }
    return 0;
   case WM_PAINT:a.dashboardPaintCards(window);return 0;
   case WM_ERASEBKGND:return 1;
   case WM_DRAWITEM:{
    auto* item=reinterpret_cast<DRAWITEMSTRUCT*>(l);
    if(item&&item->CtlID==StatisticsChart)return a.dashboardPaintChart(*item);
    break;
   }
   case WM_COMMAND:
    if(LOWORD(w)==StatisticsChart&&HIWORD(w)==STN_CLICKED)a.dashboardChartClick();
    else a.dashboardCommand(LOWORD(w),HIWORD(w));
    return 0;
   case WM_NOTIFY:return a.drawButton(reinterpret_cast<NMHDR*>(l));
   case WM_CTLCOLORSTATIC:{
    HWND child=reinterpret_cast<HWND>(l);
    const int id=GetDlgCtrlID(child);
    if(id>=StatisticsCompletedLabel&&id<=StatisticsTimeValue){
     HDC dc=reinterpret_cast<HDC>(w);
     SetTextColor(dc,a.colors.foreground);
     SetBkColor(dc,a.colors.surface);
     SetBkMode(dc,OPAQUE);
     return reinterpret_cast<LRESULT>(a.surfaceBrush);
    }
    return a.color(reinterpret_cast<HDC>(w),child,false,true);
   }
   case WM_CTLCOLORBTN:return a.color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),false,true);
   case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:
    return a.color(reinterpret_cast<HDC>(w),reinterpret_cast<HWND>(l),true);
   case WM_MOUSEWHEEL:a.dashboardWheel(GET_WHEEL_DELTA_WPARAM(w));return 0;
   case WM_VSCROLL:{
    SCROLLINFO scroll{sizeof(scroll),SIF_ALL,0,0,0,0,0};
    GetScrollInfo(window,SB_VERT,&scroll);
    int next=a.dashboardOffset;
    switch(LOWORD(w)){
     case SB_LINEUP:next-=a.px(24);break;
     case SB_LINEDOWN:next+=a.px(24);break;
     case SB_PAGEUP:next-=int(scroll.nPage);break;
     case SB_PAGEDOWN:next+=int(scroll.nPage);break;
     case SB_THUMBTRACK:case SB_THUMBPOSITION:next=scroll.nTrackPos;break;
     case SB_TOP:next=0;break;
     case SB_BOTTOM:next=a.dashboardHeight;break;
     default:return 0;
    }
    a.dashboardScrollTo(next);
    return 0;
   }
  }
  return DefWindowProcW(window,message,w,l);
 }
