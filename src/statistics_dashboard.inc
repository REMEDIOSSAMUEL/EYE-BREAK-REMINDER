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
 RECT dashboardFilters{},dashboardActivity{};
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
   SetWindowSubclass(h,comboFaceProc,1,0);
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
  add(StatisticsLegend,L"Completed (solid bars)   ·   Skipped / interrupted (hatched)");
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
   HFONT font=value?numberFont:id==StatisticsTitle?titleFont:id==StatisticsChartTitle?headingFont:normalFont;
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
  const int pad=px(2),gap=px(10),rowGap=px(14),field=fieldHeight();
  const int inner=width-2*pad;
  const int cardPad=px(14),cardX=pad+cardPad,cardInner=inner-2*cardPad;
  int y=pad+cardPad;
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
  auto line=[&](int id,int x,int w,int hgap){
   const int h=height(id,w);
   place(id,x,y,w,h);
   y+=h+hgap;
  };
  const int periodWidth=std::min(cardInner,std::max(px(166),
   measureWidth(dashboardControl(StatisticsPeriod),L"Custom range",normalFont)+px(38)));
  const int periodLabelW=measureWidth(dashboardControl(StatisticsPeriodLabel),L"Period",normalFont)+px(12);
  const int periodLabelH=height(StatisticsPeriodLabel,periodLabelW);
  const int rangeX=cardX+periodLabelW+periodWidth+px(20);
  const int rangeW=cardX+cardInner-rangeX;
  const bool inlineRange=dashboardPeriod!=insights::Period::Custom&&rangeW>=
   measureWidth(dashboardControl(StatisticsRange),windowText(dashboardControl(StatisticsRange)),normalFont)+px(4);
  if(periodWidth+periodLabelW>cardInner){
   line(StatisticsPeriodLabel,cardX,cardInner,px(3));
   place(StatisticsPeriod,cardX,y,periodWidth,field);
  }else{
   place(StatisticsPeriodLabel,cardX,y+(field-periodLabelH)/2,periodLabelW,periodLabelH);
   place(StatisticsPeriod,cardX+periodLabelW,y,periodWidth,field);
  }
  if(inlineRange){
   const int rangeHeight=height(StatisticsRange,rangeW);
   place(StatisticsRange,rangeX,y+(field-rangeHeight)/2,rangeW,rangeHeight);
  }
  y+=field+(inlineRange?cardPad:gap);
  if(dashboardPeriod==insights::Period::Custom){
   const int editWidth=(cardInner-gap)/2;
   if(editWidth<measureWidth(dashboardControl(StatisticsFrom),L"2026-11-30",normalFont)+px(18)){
    line(StatisticsFromLabel,cardX,cardInner,px(3));
    place(StatisticsFrom,cardX,y,cardInner,field);y+=field+gap;
    line(StatisticsToLabel,cardX,cardInner,px(3));
    place(StatisticsTo,cardX,y,cardInner,field);y+=field+gap;
   }else{
    const int labelHeight=std::max(height(StatisticsFromLabel,editWidth),height(StatisticsToLabel,editWidth));
    place(StatisticsFromLabel,cardX,y,editWidth,labelHeight);
    place(StatisticsToLabel,cardX+editWidth+gap,y,editWidth,labelHeight);
    y+=labelHeight+px(3);
    place(StatisticsFrom,cardX,y,editWidth,field);
    place(StatisticsTo,cardX+editWidth+gap,y,editWidth,field);
    y+=field+gap;
   }
   const int applyWidth=measureWidth(dashboardControl(StatisticsApply),L"Apply dates",normalFont)+px(32);
   place(StatisticsApply,cardX,y,std::min(cardInner,applyWidth),field);
   y+=field+gap;
  }
  if(!inlineRange)line(StatisticsRange,cardX,cardInner,cardPad);
  dashboardFilters={pad,pad,pad+inner,y};
  y+=rowGap;
  const int columns=inner>=px(600*textScale)?4:inner>=px(365*textScale)?2:1;
  const int cardWidth=(inner-(columns-1)*gap)/columns;
  const int valueWidth=cardWidth-2*cardPad;
  for(int row=0;row<4/columns;++row){
   int labelHeight=0,valueHeight=0;
   for(int col=0;col<columns;++col){
    const int label=StatisticsCompletedLabel+2*(row*columns+col);
    labelHeight=std::max(labelHeight,height(label,valueWidth));
    valueHeight=std::max(valueHeight,height(label+1,valueWidth));
   }
   const int labelGap=px(4),cardHeight=2*cardPad+labelHeight+labelGap+valueHeight;
   for(int col=0;col<columns;++col){
    const int index=row*columns+col,x=pad+col*(cardWidth+gap);
    const int label=StatisticsCompletedLabel+2*index;
    dashboardCards[index]={x,y,x+cardWidth,y+cardHeight};
    place(label,x+cardPad,y+cardPad,valueWidth,labelHeight);
    place(label+1,x+cardPad,y+cardPad+labelHeight+labelGap,valueWidth,valueHeight);
   }
   y+=cardHeight+gap;
  }
  y+=rowGap-gap;
  auto buttonWidth=[&](int id){
   HWND h=dashboardControl(id);
   const int spacing=id==StatisticsCalendar||id==StatisticsExport?54:32;
   return std::min(inner,measureWidth(h,windowText(h),normalFont)+px(spacing));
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
  const int activityTop=y;
  y+=cardPad;
  line(StatisticsChartTitle,cardX,cardInner,px(5));
  if(dashboardHasActivity()){
   line(StatisticsLegend,cardX,cardInner,px(6));
   const int chartHeight=px(146+24*textScale);
   place(StatisticsChart,cardX,y,cardInner,chartHeight);
   y+=chartHeight+gap;
   line(StatisticsBucketLabel,cardX,cardInner,px(3));
   place(StatisticsBucket,cardX,y,cardInner,field);
   y+=field+px(4);
   line(StatisticsBucketValue,cardX,cardInner,gap);
   if(IsWindowEnabled(dashboardControl(StatisticsDay))){
    place(StatisticsDay,cardX,y,std::min(cardInner,buttonWidth(StatisticsDay)),field);
    y+=field+gap;
   }
  }
  line(StatisticsStatus,cardX,cardInner,cardPad);
  dashboardActivity={pad,activityTop,pad+inner,y};
  dashboardHeight=y+rowGap;
  int view=std::max(1,int(client.bottom));
  dashboardOffset=std::clamp(dashboardOffset,0,std::max(0,dashboardHeight-view));
  SCROLLINFO scroll{sizeof(scroll),SIF_RANGE|SIF_PAGE|SIF_POS,0,dashboardHeight-1,UINT(view),dashboardOffset,0};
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
   auto paintVisibleCard=[&](RECT card){
    OffsetRect(&card,0,-dashboardOffset);
    RECT intersection{};
    if(IntersectRect(&intersection,&paint.rcPaint,&card))paintCard(dc,card);
   };
   paintVisibleCard(dashboardFilters);
   for(auto card:dashboardCards)paintVisibleCard(card);
   paintVisibleCard(dashboardActivity);
  }
  EndPaint(window,&paint);
 }
 bool dashboardPaintChart(const DRAWITEMSTRUCT& item){
  HDC dc=item.hDC;
  const RECT client=item.rcItem;
  FillRect(dc,&client,formCardBrush);
  const auto& buckets=dashboardSummary.buckets;
  if(buckets.empty()||!dashboardHasActivity())return true;
  const int saved=SaveDC(dc);
  if(!saved)return true;
  SelectObject(dc,smallFont);
  TEXTMETRICW metrics{};
  GetTextMetricsW(dc,&metrics);
  const int inset=px(6),lineHeight=metrics.tmHeight+px(5);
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
  const auto gridColor=colors.contrast?colors.line:cardBorderColor();
  for(int i=0;i<3;++i){
   int y=baseline-(plotHeight-1)*i/2;
   SetDCPenColor(dc,i==0?colors.secondary:gridColor);
   MoveToEx(dc,plot.left,y,nullptr);
   LineTo(dc,plot.right,y);
   text(dc,std::to_wstring(maximum*i/2),{client.left+inset,y-lineHeight/2,plot.left-inset,y+lineHeight/2},
    smallFont,colors.secondary,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
  }
  const int count=int(buckets.size());
  {
   auto chartAccent=[&](COLORREF candidate){
    const auto adjusted=theme::readableAccentText(themeColor(candidate),themeColor(formCardColor()),3.0);
    return fluent::color(nativeColor(adjusted));
   };
   Gdiplus::Graphics graphics(dc);
   graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
   const auto skipped=chartAccent(colors.workAccent);
   Gdiplus::SolidBrush completedBrush(chartAccent(colors.breakAccent));
   // The texture distinguishes outcomes even when both custom accents match.
   Gdiplus::HatchBrush skippedBrush(Gdiplus::HatchStyleLightDownwardDiagonal,skipped,fluent::color(formCardColor()));
   Gdiplus::Pen skippedBorder(skipped,1.0f);
   Gdiplus::SolidBrush marker(fluent::color(colors.systemContrast?colors.focus:colors.foreground));
   for(int i=0;i<count;++i){
    const int first=plot.left+plotWidth*i/count,last=plot.left+plotWidth*(i+1)/count;
    const int slot=last-first;
    if(slot<=0)continue;
    const int gap=std::min(px(5),std::max(0,(slot-2)/3));
    const float width=float(std::clamp(slot-2*gap,1,px(44)));
    const float left=float(first)+(float(slot)-width)/2.f;
    const auto& totals=buckets[std::size_t(i)].counts;
    auto pixels=[&](std::uint64_t amount){return float((plotHeight-1)*double(amount)/double(maximum));};
    const float completedHeight=totals.completed?std::max(1.f,pixels(totals.completed)):0.f;
    const float skippedHeight=totals.skipped?std::max(1.f,pixels(totals.skipped)):0.f;
    const float middle=float(baseline)-completedHeight;
    auto bar=[&](Gdiplus::Brush& brush,float y,float height,bool rounded,bool patterned){
     const float diameter=std::min({float(px(6)),width,height});
     if(rounded&&diameter>=2.0f&&!colors.contrast){
      Gdiplus::GraphicsPath shape;
      roundedRect(shape,left,y,width,height,diameter);
      graphics.FillPath(&brush,&shape);
      if(patterned)graphics.DrawPath(&skippedBorder,&shape);
     }else{
      graphics.FillRectangle(&brush,left,y,width,height);
      if(patterned)graphics.DrawRectangle(&skippedBorder,left,y,width,height);
     }
    };
    if(totals.completed)bar(completedBrush,middle,completedHeight,!totals.skipped,false);
    if(totals.skipped)bar(skippedBrush,middle-skippedHeight,skippedHeight,true,true);
    if(i==dashboardSelected)graphics.FillRectangle(&marker,left,float(baseline+px(2)),width,float(px(2)));
   }
  }
  const int labelTop=baseline+px(5);
  const auto flags=DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX;
  const int labelLeft=client.left+inset,labelRight=client.right-inset;
  const int labelGap=px(8);
  auto tick=[&](int index,int maxWidth){
   const auto caption=dashboardBucketName(buckets[std::size_t(index)],true);
   const int first=plot.left+plotWidth*index/count,last=plot.left+plotWidth*(index+1)/count;
   const int center=first+(last-first)/2;
   const int width=std::min(maxWidth,measureWidth(item.hwndItem,caption,smallFont)+px(2));
   const int left=std::clamp(center-width/2,labelLeft,labelRight-width);
   return std::pair{caption,RECT{left,labelTop,left+width,client.bottom}};
  };
  auto paintTick=[&](const auto& value){
   text(dc,value.first,value.second,smallFont,colors.foreground,flags|DT_CENTER);
  };
  const int available=labelRight-labelLeft;
  const int endWidth=count==1?available:std::max(1,(available-labelGap)/2);
  const auto firstTick=tick(0,endWidth);
  paintTick(firstTick);
  if(count>1){
   const auto lastTick=tick(count-1,endWidth);
   paintTick(lastTick);
   if(count>2){
    const auto middleTick=tick(count/2,available);
    if(middleTick.second.left>=firstTick.second.right+labelGap&&
       middleTick.second.right+labelGap<=lastTick.second.left)paintTick(middleTick);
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
   case WM_NOTIFY:{
    auto* note=reinterpret_cast<NMHDR*>(l);
    const bool onCard=note&&(note->idFrom==StatisticsApply||note->idFrom==StatisticsDay);
    std::optional<fluent::Icon> icon;
    if(note&&note->idFrom==StatisticsCalendar)icon=fluent::Icon::Calendar;
    else if(note&&note->idFrom==StatisticsExport)icon=fluent::Icon::Export;
    return a.drawButton(note,onCard?a.formCardBrush:nullptr,icon);
   }
   case WM_CTLCOLORSTATIC:{
    HWND child=reinterpret_cast<HWND>(l);
    const int id=GetDlgCtrlID(child);
    if(id>=StatisticsPeriodLabel&&id<=StatisticsStatus){
     const bool muted=id==StatisticsRange||id==StatisticsLegend||id==StatisticsBucketValue||id==StatisticsStatus||
      (id>=StatisticsCompletedLabel&&id<=StatisticsTimeLabel&&(id-StatisticsCompletedLabel)%2==0);
     HDC dc=reinterpret_cast<HDC>(w);
     SetTextColor(dc,muted?a.colors.secondary:a.colors.foreground);
     SetBkColor(dc,a.formCardColor());
     SetBkMode(dc,OPAQUE);
     return reinterpret_cast<LRESULT>(a.formCardBrush);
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
