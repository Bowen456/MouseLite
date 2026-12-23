static HFONT makeFont(int size,int weight) {
    return CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
}
static void button(int id,LPCWSTR text,int x,int y,int width,int height) {
    child[id]=CreateWindowW(L"BUTTON",text,WS_TABSTOP|WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,
        px(x),px(y),px(width),px(height),window,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(child[id],WM_SETFONT,(WPARAM)font,0);
}
// The arrow opens the device list immediately. The name owns double click.
static WNDPROC deviceProc;
static LRESULT CALLBACK deviceNameProc(HWND w,UINT m,WPARAM wp,LPARAM lp){
    if(m==BM_CLICK && IsWindowEnabled(w)){command(DEVICE);return 0;}
    if(selected && (m==WM_LBUTTONDOWN || m==WM_LBUTTONDBLCLK)){
        RECT r;GetClientRect(w,&r);
        if((SHORT)LOWORD(lp)<r.right-px(30)){
            if(m==WM_LBUTTONDBLCLK && !testOnly && !arranging)command(RENAME_MOUSE);
            return 0;
        }
    }
    return CallWindowProcW(deviceProc,w,m,wp,lp);
}
static HFONT sectionFont,panelTitle,icons;
static WNDPROC listProc;
static LRESULT CALLBACK panelListProc(HWND w,UINT m,WPARAM wp,LPARAM lp);
static void buildView(void) {
    font=makeFont(14,400);bold=makeFont(15,400);small=makeFont(12,400);title=makeFont(24,600);

    sectionFont=makeFont(14,600);panelTitle=makeFont(20,600);
    icons=CreateFontW(-px(17),0,0,0,400,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe MDL2 Assets");
    panelEdge=px(PANEL_X);
    button(DEVICE,L"",36,18,390,58);
    deviceProc=(WNDPROC)SetWindowLongPtrW(child[DEVICE],GWLP_WNDPROC,(LONG_PTR)deviceNameProc);
    button(CLEAR,L"清除标记",478,27,94,40);
    button(TEST,L"仅测试",578,27,82,40);
    for(int j=0;j<4;j++)button(STYLE0+j,shapes[j],0,0,160,68);
    for(int k=0;k<3;k++){
        button(LINK0+k,k==2?L"滚轮按钮":names[k],0,0,120,68);
    }
    button(EXTBTN,L"扩展按键",675,27,112,40);
    button(PAIR,L"重命名",112,666,136,42);
    button(RESET,L"自动排列",264,666,136,42);
    button(LEARN,L"取消",416,666,136,42);
    button(EDITLAY,L"保存布局",568,666,136,42);
    HINSTANCE h=GetModuleHandleW(NULL);
    searchBox=CreateWindowW(L"EDIT",L"",WS_VISIBLE|WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,
        px(PANEL_X+36),px(101),px(PANEL_W-98),px(23),window,(HMENU)SEARCH,h,NULL);
    SendMessageW(searchBox,WM_SETFONT,(WPARAM)font,0);
    SendMessageW(searchBox,EM_SETLIMITTEXT,95,0);
    actionList=CreateWindowW(L"LISTBOX",L"",WS_VISIBLE|WS_CHILD|WS_TABSTOP|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_HASSTRINGS|LBS_OWNERDRAWFIXED,
        px(PANEL_X+18),px(146),px(PANEL_W-36),px(642),window,(HMENU)RESULTS,h,NULL);
    listProc=(WNDPROC)SetWindowLongPtrW(actionList,GWLP_WNDPROC,(LONG_PTR)panelListProc);
    closePanel=CreateWindowW(L"BUTTON",L"返回设置",WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,
        px(1132),px(16),px(40),px(40),window,(HMENU)CLOSE_PANEL,h,NULL);
}
static void box(HDC dc,RECT r,COLORREF fill,COLORREF border,int radius) {
    HGDIOBJ ob=SelectObject(dc,GetStockObject(DC_BRUSH)),op=SelectObject(dc,GetStockObject(DC_PEN));
    SetDCPenColor(dc,border);SetDCBrushColor(dc,fill);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(radius*2),px(radius*2));
    SelectObject(dc,op);SelectObject(dc,ob);
}
static RECT rect(int x,int y,int w,int h){RECT r={px(x),px(y),px(x+w),px(y+h)};return r;}
static void textAt(HDC dc,RECT r,LPCWSTR s,HFONT f,COLORREF color,UINT flags) {
    HGDIOBJ old=SelectObject(dc,f);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,s,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|flags);
    SelectObject(dc,old);
}
static void chevron(HDC dc,int x,int y,int dir,COLORREF color){
    HPEN p=CreatePen(PS_SOLID,px(2),color);HGDIOBJ prev=SelectObject(dc,p);
    if(!dir){
        MoveToEx(dc,x-px(4),y-px(2),NULL);LineTo(dc,x,y+px(2));LineTo(dc,x+px(4),y-px(2));
    }else{
        MoveToEx(dc,x-dir*px(2),y-px(5),NULL);LineTo(dc,x+dir*px(3),y);LineTo(dc,x-dir*px(2),y+px(5));
    }
    SelectObject(dc,prev);DeleteObject(p);
}
#include "diagram.h"
static void position(int id,int x,int y,int w,int h){
    RECT r;GetWindowRect(child[id],&r);MapWindowPoints(NULL,window,(POINT*)&r,2);
    if(r.left!=px(x) || r.top!=px(y) || r.right-r.left!=px(w) || r.bottom-r.top!=px(h))
        MoveWindow(child[id],px(x),px(y),px(w),px(h),FALSE);
}
// Use a common edge for all labels on one side, independent of the mouse contour.
enum { CARD_W=110, CARD_H=56, CARD_STEP=65 };
static int leftColumn(void){
    static const int gap[]={122,134,157,158};
    return canvasX()-gap[shape[shown]]-CARD_W;
}
static int sideY(int k){return 375-k*CARD_STEP;}
static void placeControls(void){
    int center=canvasX();
    WCHAR name[160];GetWindowTextW(child[DEVICE],name,ARRAYSIZE(name));
    SIZE size={0};HDC dc=GetDC(window);HGDIOBJ old=SelectObject(dc,title);
    GetTextExtentPoint32W(dc,name,lstrlenW(name),&size);SelectObject(dc,old);ReleaseDC(window,dc);
    int nameWidth=min(420,MulDiv(size.cx,96,dpi)+32);
    position(DEVICE,36,18,nameWidth,58);
    pad=rect(20,92,PANEL_X-40,506);
    for(int j=0;j<4;j++){
        int step=148;
        position(STYLE0+j,center-2*step+j*step,663,step-8,54);
    }
    for(int k=0;k<3;k++){
        int x=k==2?center-CARD_W/2:leftColumn();
        int y=k==2?136:sideY(k);
        position(LINK0+k,x,y-CARD_H/2,CARD_W,CARD_H);
    }
    visible(CLEAR,!arranging);visible(TEST,!arranging);
}
static void miniMouse(HDC dc,int n,COLORREF back){
    HDC g=CreateCompatibleDC(dc);HBITMAP b=CreateCompatibleBitmap(dc,222,234);
    if(g && b){
        HGDIOBJ old=SelectObject(g,b);
        SelectObject(g,GetStockObject(DC_BRUSH));SelectObject(g,GetStockObject(DC_PEN));
        SetDCBrushColor(g,back);RECT r={0,0,222,234};FillRect(g,&r,GetStockObject(DC_BRUSH));
        SetViewportOrgEx(g,-139,-185,NULL);int s[KEYS]={0};
        drawMouse(g,n,s,0,-1,TRUE);SetViewportOrgEx(g,0,0,NULL);
        SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,NULL);
        StretchBlt(dc,px(8),px(9),px(30),px(36),g,0,0,222,234,SRCCOPY);
        SelectObject(g,old);
    }
    if(b)DeleteObject(b);if(g)DeleteDC(g);
}
static void compactAction(unsigned op,WCHAR *s){
    label(op,s,TRUE);
    WCHAR *gap=wcsstr(s,L"    ");if(gap)*gap=0;
}
static void drawCallout(HDC dc,int x,int y,LPCWSTR name,LPCWSTR action,BOOL on){
    POINT origin;OffsetViewportOrgEx(dc,px(x),px(y),&origin);
    RECT card=rect(3,3,CARD_W-6,49),shadow=card;
    OffsetRect(&shadow,0,px(2));box(dc,shadow,RGB(241,241,243),RGB(241,241,243),6);
    box(dc,card,on?BLUE:WHITE,on?BLUE:LINE,6);
    textAt(dc,rect(14,8,CARD_W-28,18),name,small,on?WHITE:MUTED,0);
    textAt(dc,rect(14,25,CARD_W-28,21),action,bold,on?WHITE:INK,0);
    SetViewportOrgEx(dc,origin.x,origin.y,NULL);
}
static void linkText(int k,WCHAR *s){
    if(testButton(k)){lstrcpyW(s,k==LEFT_TEST?L"单击（固定）":L"快捷菜单（固定）");return;}
    if(k==EXTRA_LINK){
        if(learning)lstrcpyW(s,L"等待按键…  Esc 取消");
        else if(ext[selected].layout.n)wsprintfW(s,L"已学习 %u 个  ·  编辑布局",ext[selected].layout.n);
        else lstrcpyW(s,L"学习新按键");
        return;
    }
    if(record==k){lstrcpyW(s,L"等待按键…");return;}
    if(!map[k]){lstrcpyW(s,k<2 && !presentSwitch(k)?L"试按确认":k==0?L"后退":k==1?L"前进":k==2?L"中键":L"系统默认");return;}
    compactAction(map[k],s);
}
static void drawButton(DRAWITEMSTRUCT *d) {
    int id=d->CtlID;RECT r=d->rcItem;HDC dc=d->hDC;
    BOOL down=d->itemState&ODS_SELECTED,disabled=d->itemState&ODS_DISABLED;
    BOOL primary=arranging && id==EDITLAY;
    WCHAR str[128];GetWindowTextW(d->hwndItem,str,ARRAYSIZE(str));
    int cy=r.bottom/2;
    COLORREF color=disabled?RGB(150,161,179):down?BLUE:INK;
    FillRect(dc,&r,id==CLOSE_PANEL?GetStockObject(WHITE_BRUSH):bg);
    if(id==CLOSE_PANEL){
        box(dc,r,RGB(244,244,246),RGB(244,244,246),0);
        textAt(dc,r,L"\xE711",icons,down?BLUE:MUTED,DT_CENTER);
    }else if(id==DEVICE){
        RECT t=r;t.right-=px(28);textAt(dc,t,str,title,color,0);
        SIZE size;HGDIOBJ old=SelectObject(dc,title);
        GetTextExtentPoint32W(dc,str,lstrlenW(str),&size);SelectObject(dc,old);
        chevron(dc,min(r.right-px(9),size.cx+px(17)),cy,0,MUTED);
    }else if(id==CLEAR || id==TEST || id==EXTBTN){
        BOOL on=id==TEST && testOnly;
        if(on || down)box(dc,r,on?BLUE:TINT,on?BLUE:TINT,8);
        textAt(dc,r,id==EXTBTN?(learning?L"取消学习":L"＋ 扩展按键"):str,font,
               on?WHITE:id==TEST?BLUE:id==EXTBTN?INK:MUTED,DT_CENTER);
    }else if(id>=STYLE0 && id<LINK0){
        int n=id-STYLE0;BOOL on=shape[selected]==n;
        COLORREF back=on || down?TINT:BG;
        if(on || down)box(dc,r,back,back,10);
        miniMouse(dc,n,back);
        RECT t=r;t.left+=px(44);
        textAt(dc,t,str,font,on?BLUE:INK,0);
    }else if(id>=LINK0 && id<=LAST){
        int k=id-LINK0;WCHAR desc[128];linkText(k,desc);
        BOOL on=down || (drawer>=0?drawer==k && k<COUNT:homeHover==k || (k<COUNT && focusRow==k));
        drawCallout(dc,0,0,str,desc,on);
    }else{
        COLORREF back=disabled?BG:down?TINT:primary?BLUE:WHITE;
        box(dc,r,back,primary?back:LINE,10);
        textAt(dc,r,str,font,disabled?color:primary && !down?WHITE:color,DT_CENTER);
    }
    if((d->itemState&ODS_FOCUS) && !(d->itemState&ODS_NOFOCUSRECT)){
        InflateRect(&r,-px(4),-px(4));DrawFocusRect(dc,&r);
    }
}
// Inline assignment panel. The action values match the existing on-disk format.
static int expanded=-1;
enum { ROW_HEADER=1<<16, ROW_NEXT=1<<17, ROW_SWITCH=1<<18 };
typedef struct {int code;WCHAR text[128];UINT flags;} ActionRow;
static ActionRow rows[ARRAYSIZE(options)+44];
static int rowCount;
static WCHAR query[96];
static void searchTerm(WCHAR *s){
    WCHAR *dst=s;
    for(;*s;s++)if(*s!=L' ')*dst++=*s;
    *dst=0;
}
static void addAction(int code,LPCWSTR text){
    if(*query){
        WCHAR test[128];lstrcpynW(test,text,ARRAYSIZE(test));CharLowerBuffW(test,lstrlenW(test));
        searchTerm(test);
        if(!wcsstr(test,query))return;
    }
    if(rowCount>=(int)ARRAYSIZE(rows))return;
    rows[rowCount].code=code;lstrcpynW(rows[rowCount].text,text,128);
    rows[rowCount++].flags=0;
    SendMessageW(actionList,LB_ADDSTRING,0,(LPARAM)text);
}
static BOOL resettingPanel;
static int hoverRow=-1,pressedRow=-1;
static BOOL panelLocked(void){return arranging || testOnly || learning || until || record>=0;}
static void addSetting(int code,LPCWSTR label,UINT flags){
    int count=rowCount;
    addAction(code,label);
    if(rowCount>count)rows[count].flags=flags;
}
static void section(LPCWSTR name){
    if(!*query)addSetting(0,name,ROW_HEADER);
}
// Read the same checked and disabled states as the tray menu. Do not query
// Windows services from paint handlers, input hooks or on every keystroke.
static ActionRow logiRows[3];
static int logiCount;
static void readLogiRows(void){
    HMENU menu=CreatePopupMenu();if(!menu)return;
    optionsMenu(menu);logiCount=0;
    for(int i=0;i<GetMenuItemCount(menu) && logiCount<(int)ARRAYSIZE(logiRows);i++){
        ActionRow *a=&logiRows[logiCount++];
        a->code=GetMenuItemID(menu,i);
        GetMenuStringW(menu,i,a->text,ARRAYSIZE(a->text),MF_BYPOSITION);
        a->flags=GetMenuState(menu,i,MF_BYPOSITION);
    }
    DestroyMenu(menu);
}
static void fillSettings(void){
    if(settingsPage){
        HMENU m=settingsPage==PAGE_LAYOUT?modelMenu(selected):wheelMenu(selected);
        int sectionNo=0;
        if(settingsPage==PAGE_LAYOUT)section(L"通用布局");
        else section(L"主滚轮");
        for(int j=0;j<GetMenuItemCount(m);j++){
            UINT flags=GetMenuState(m,j,MF_BYPOSITION);
            if(flags&MF_SEPARATOR){
                if(settingsPage==PAGE_WHEEL)section(L"拇指滚轮");
                else if(!sectionNo++)section(L"按型号选择");
                continue;
            }
            WCHAR text[128];GetMenuStringW(m,j,text,ARRAYSIZE(text),MF_BYPOSITION);
            addSetting(GetMenuItemID(m,j),text,flags);
        }
        DestroyMenu(m);return;
    }
    if(selected){
        section(L"鼠标");
        addSetting(PAGE_LAYOUT,L"修改键位布局",ROW_NEXT);
        addSetting(PAGE_WHEEL,L"滚轮方向",ROW_NEXT);
        addSetting(DETECT,L"识别按键",0);
        addSetting(PAIR,L"侧键设为复制 / 粘贴",0);
        addSetting(RESET,L"恢复默认键位",0);
    }
    section(L"罗技");
    for(int i=0;i<logiCount;i++){
        ActionRow *a=logiRows+i;
        addSetting(a->code,a->text,a->flags|(a->code==LOGI_TOGGLE?ROW_SWITCH:0));
    }
    section(L"轻键");
    addSetting(PAUSE,paused?L"恢复映射":L"暂停映射",0);
    addSetting(AUTO,L"开机启动",ROW_SWITCH|(autoRun?MF_CHECKED:0));
    addSetting(HIDE,L"收起到托盘",0);
    addSetting(EXITAPP,L"彻底退出",0);
}
static void fillBindings(int *start);
static void fillActions(void){
    GetWindowTextW(searchBox,query,ARRAYSIZE(query));CharLowerBuffW(query,lstrlenW(query));
    searchTerm(query);
    if(!lstrcmpW(query,L"截屏"))lstrcpyW(query,L"截图");
    if(!lstrcmpW(query,L"shift+win+s"))lstrcpyW(query,L"win+shift+s");
    SendMessageW(actionList,WM_SETREDRAW,FALSE,0);
    SendMessageW(actionList,LB_RESETCONTENT,0,0);rowCount=0;
    hoverRow=pressedRow=-1;
    int top=0;
    if(drawer<0)fillSettings();
    else fillBindings(&top);
    if(!rowCount){query[0]=0;addAction(0,drawer<0?L"没有匹配的设置":L"没有匹配的操作");}
    SendMessageW(actionList,LB_SETTOPINDEX,top,0);
    SendMessageW(actionList,WM_SETREDRAW,TRUE,0);InvalidateRect(actionList,NULL,TRUE);
}
static void fillBindings(int *start){
    addAction(20001,L"录制快捷键");
    if(drawer<4)addAction(20002,L"录制单键 · 按住生效");
    addAction(1,drawer>=COUNT?L"不执行额外操作":L"系统默认");
    if(drawer<COUNT)addAction(BLOCK+1,L"禁用此键");
    else {addAction(20004,L"重命名扩展键");addAction(20003,L"移除此扩展键");}
    if(!*query && expanded<0){
        for(unsigned i=0;i<ARRAYSIZE(quickActions);i++){
            WCHAR buf[128];label(quickActions[i],buf,TRUE);addAction(quickActions[i]+1,buf);
        }
    }
    int group=0,top=0;
    for(unsigned j=2;j<ARRAYSIZE(options);j++){
        Item item=options[j];
        if(!item.code){
            if(drawer>=4 && options[j+1].code>=HOLD && options[j+1].code<BLOCK)break;
            group++;
            if(expanded==group)top=rowCount;
            if(!*query)addAction(-group,item.text);
        }else if(*query || group==expanded){
            WCHAR buf[128];label(item.code,buf,TRUE);addAction(item.code+1,buf);
        }
    }
    if(expanded==99)top=rowCount;
    if(!*query)addAction(-99,L"功能键 F1 – F24");
    if(*query || expanded==99)for(int i=0;i<24;i++){
        WCHAR name[16];wsprintfW(name,L"F%d",i+1);addAction(VK_F1+i+1,name);
    }
    *start=top;
}
static WCHAR panelDevice[20];
static void resetPanel(void){
    resettingPanel=TRUE;
    SetWindowTextW(searchBox,L"");
    LPCWSTR cue=drawer>=0?L"搜索操作或快捷键":settingsPage==PAGE_LAYOUT?L"搜索布局或型号":
                settingsPage==PAGE_WHEEL?L"搜索滚轮方向":L"搜索设置";
    SendMessageW(searchBox,0x1501,TRUE,(LPARAM)cue);
    resettingPanel=FALSE;
    ShowWindow(closePanel,drawer>=0 || settingsPage?SW_SHOWNA:SW_HIDE);
    fillActions();
    RECT r=rect(PANEL_X,0,PANEL_W,145);InvalidateRect(window,&r,FALSE);
}
static void syncPanel(void){
    static int lastState=-1;
    int state=logiSession.state | (!!accessProcess<<4) | (!!startupChecks<<5) |
              (!!autoDisable<<6) | (!!arranging<<7);
    BOOL changed=lastState==-1 || lstrcmpW(panelDevice,dev[selected].key)!=0;
    if(changed || lastState!=state || !logiCount){
        lastState=state;readLogiRows();
    }
    BOOL locked=panelLocked();
    EnableWindow(actionList,!locked);EnableWindow(searchBox,!locked);
    if(changed || (locked && (settingsPage || GetWindowTextLengthW(searchBox)))){
        lstrcpynW(panelDevice,dev[selected].key,ARRAYSIZE(panelDevice));
        drawer=-1;settingsPage=0;
        resetPanel();
    }else if(drawer<0)fillActions();
}
static void selectAction(void){
    int i=(int)SendMessageW(actionList,LB_GETCURSEL,0,0);
    if(panelLocked() || i<0 || i>=rowCount)return;
    int code=rows[i].code;
    if(!code || (rows[i].flags&(MF_GRAYED|MF_DISABLED)))return;
    if(drawer<0){
        if(lstrcmpW(panelDevice,dev[selected].key))return;
        if(code==PAGE_LAYOUT || code==PAGE_WHEEL){
            if(!selected)return;
            settingsPage=code;resetPanel();SetFocus(searchBox);return;
        }
        if(GetWindowTextLengthW(searchBox) || settingsPage)hidePanel();
        else {SendMessageW(actionList,LB_SETCURSEL,-1,0);SetFocus(window);}
        command(code);return;
    }
    if(code<0){expanded=expanded==-code?-1:-code;fillActions();return;}
    int key=drawer;
    hidePanel();hint(L"");applyChoice(key,code);
}
static void highlightRow(int row){
    if(hoverRow==row)return;
    RECT r;
    if(hoverRow>=0 && SendMessageW(actionList,LB_GETITEMRECT,hoverRow,(LPARAM)&r)!=LB_ERR)InvalidateRect(actionList,&r,FALSE);
    hoverRow=row;
    if(row>=0 && SendMessageW(actionList,LB_GETITEMRECT,row,(LPARAM)&r)!=LB_ERR)InvalidateRect(actionList,&r,FALSE);
}
// Navigation only moves focus. Commit on Enter or a click that ends on the same row.
static LRESULT CALLBACK panelListProc(HWND w,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_MOUSELEAVE)highlightRow(-1);
    if(m==WM_CANCELMODE || m==WM_CAPTURECHANGED)pressedRow=-1;
    if(m==WM_MOUSEMOVE || m==WM_LBUTTONDOWN || m==WM_LBUTTONUP || m==WM_LBUTTONDBLCLK){
        DWORD hit=(DWORD)SendMessageW(w,LB_ITEMFROMPOINT,0,lp);
        int row=HIWORD(hit)?-1:(int)LOWORD(hit);RECT r;
        POINT p={(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)};
        if(row<0 || row>=rowCount || !rows[row].code || (rows[row].flags&(MF_GRAYED|MF_DISABLED)) ||
           SendMessageW(w,LB_GETITEMRECT,row,(LPARAM)&r)==LB_ERR || !PtInRect(&r,p))row=-1;
        if(m==WM_MOUSEMOVE){
            TRACKMOUSEEVENT track={sizeof track,TME_LEAVE,w,0};TrackMouseEvent(&track);
            highlightRow(row);
        }else if(m==WM_LBUTTONDOWN || m==WM_LBUTTONDBLCLK){
            pressedRow=row;
            if(row<0 || m==WM_LBUTTONDBLCLK){pressedRow=-1;return 0;}
        }else{
            BOOL activate=pressedRow>=0 && pressedRow==row;
            pressedRow=-1;
            LRESULT result=CallWindowProcW(listProc,w,m,wp,lp);
            if(activate && SendMessageW(w,LB_GETCURSEL,0,0)==row)selectAction();
            return result;
        }
    }
    return CallWindowProcW(listProc,w,m,wp,lp);
}
static LPCWSTR settingIcon(int id){
    switch(id){
    case PAGE_LAYOUT:return L"\xECA5";
    case PAGE_WHEEL:return L"\xE8CB";
    case DETECT:return L"\xE721";
    case PAIR:return L"\xE8C8";
    case RESET:return L"\xE7A7";
    case LOGI_TOGGLE:return L"\xE950";
    case LOGI_FORGET:return L"\xE711";
    case LOGI_ACCESS:return L"\xE72E";
    case PAUSE:return paused?L"\xE768":L"\xE769";
    case AUTO:return L"\xE7E8";
    case HIDE:return L"\xE921";
    case EXITAPP:return L"\xE8BB";
    default:return L"";
    }
}
static void drawAction(DRAWITEMSTRUCT *d){
    HDC dc=d->hDC;RECT r=d->rcItem;
    FillRect(dc,&r,GetStockObject(WHITE_BRUSH));
    if(d->itemID>=(unsigned)rowCount)return;
    const ActionRow *a=rows+d->itemID;
    int cy=(r.top+r.bottom)/2;
    if(a->flags&ROW_HEADER){
        r.left+=px(6);r.top+=px(5);
        textAt(dc,r,a->text,sectionFont,INK,0);return;
    }
    BOOL settings=drawer<0,group=a->code<0;
    BOOL disabled=panelLocked() || (a->flags&(MF_GRAYED|MF_DISABLED));
    BOOL hot=!disabled && a->code && (hoverRow==(int)d->itemID || (d->itemState&ODS_SELECTED));
    BOOL checked=(a->flags&MF_CHECKED)!=0;
    if(!settings){
        unsigned op=drawer>=COUNT?ext[selected].layout.items[drawer-COUNT].op:map[drawer];
        checked=group?expanded==-a->code:(unsigned)a->code==op+1;
    }
    BOOL toggle=a->flags&ROW_SWITCH;
    BOOL active=hot || (checked && !toggle);
    COLORREF color=disabled?RGB(159,159,169):active?BLUE:a->code==20003?RGB(174,58,72):a->code?INK:MUTED;
    RECT card=r;InflateRect(&card,-px(2),-px(2));
    if(active)box(dc,card,TINT,TINT,6);
    else if(!group && a->code)box(dc,card,RGB(251,251,252),RGB(239,239,242),6);
    r.left+=px(14);
    if(settings && !settingsPage && a->code){
        RECT icon=r;icon.right=icon.left+px(20);
        textAt(dc,icon,settingIcon(a->code),icons,color,DT_CENTER);
        r.left+=px(34);
    }
    if(toggle){
        int x=r.right-px(48);
        COLORREF track=disabled?LINE:checked?BLUE:RGB(202,202,211);
        RECT sw={x,cy-px(8),x+px(30),cy+px(8)};
        box(dc,sw,track,track,8);
        x+=px(checked?16:2);
        RECT dot={x,cy-px(6),x+px(12),cy+px(6)};
        box(dc,dot,WHITE,WHITE,6);
    }else if(group || (a->flags&ROW_NEXT))
        chevron(dc,r.right-px(22),cy,group && checked?0:1,color);
    else if(checked){
        RECT check=r;check.left=r.right-px(42);textAt(dc,check,L"\xE73E",icons,BLUE,DT_CENTER);
    }
    r.right-=px(toggle?56:36);
    textAt(dc,r,a->text,group?sectionFont:font,color,0);
}
static void openPanel(int i){
    expanded=-1;settingsPage=0;drawer=i;
    update(L"");resetPanel();SetFocus(searchBox);
}
static void extraLabel(int i,WCHAR *name,WCHAR *desc){
    Layout *v=&ext[shown].layout;
    Binding b=v->items[i];
    if(v->badges[i].name[0])lstrcpyW(name,v->badges[i].name);
    else if(preferredSlot(b.source)==1 || (fixedMode() && preferredSlot(b.source)==0))lstrcpyW(name,L"拇指按钮");
    else if(preferredSlot(b.source)==0)lstrcpyW(name,L"顶部按钮");
    else if((b.source&SOURCE_MASK)==LOGIKEY)sourceName(b.source,name);
    else wsprintfW(name,L"扩展键 %d",i+1);
    if(record==COUNT+i)lstrcpyW(desc,L"等待按键…");
    else if((b.source&SOURCE_MASK)==HOTKEYSRC && b.op && !paused && !(ext[shown].hot&(1u<<i)))
        lstrcpyW(desc,L"快捷键被占用");
    else if(b.op)compactAction(b.op,desc);
    else lstrcpyW(desc,home() && homeHover==KEYS+i?L"右键设置":L"未设置");
}
static void paintPanel(HDC dc){
    RECT field=rect(PANEL_X,0,PANEL_W,HEIGHT);
    if(!RectVisible(dc,&field))return;
    FillRect(dc,&field,GetStockObject(WHITE_BRUSH));
    box(dc,rect(PANEL_X,0,PANEL_W,72),RGB(244,244,246),RGB(244,244,246),0);
    box(dc,rect(PANEL_X,0,1,HEIGHT),LINE,LINE,0);
    LPCWSTR heading=drawer>=0?L"所有操作":settingsPage==PAGE_LAYOUT?L"修改键位布局":
                     settingsPage==PAGE_WHEEL?L"滚轮方向":L"设置";
    textAt(dc,rect(PANEL_X+25,drawer>=0?7:16,PANEL_W-90,40),heading,panelTitle,INK,0);
    if(drawer>=0){
        WCHAR name[128],desc[132],s[272];
        if(drawer<COUNT){lstrcpyW(name,names[drawer]);linkText(drawer,desc);}
        else extraLabel(drawer-COUNT,name,desc);
        wsprintfW(s,L"%s  ·  %s",name,desc);
        textAt(dc,rect(PANEL_X+26,42,PANEL_W-80,22),s,small,BLUE,0);
    }
    box(dc,rect(PANEL_X+20,90,PANEL_W-40,42),WHITE,LINE,6);
    textAt(dc,rect(WIDTH-58,90,32,42),L"\xE721",icons,MUTED,DT_CENTER);
}
static void paint(HDC dc);
#include "map-view.h"
static void paint(HDC dc){
    RECT area;GetClientRect(window,&area);FillRect(dc,&area,bg);
    if(RectVisible(dc,&pad))homeCanvas(dc);
    if(arranging){
        WCHAR s[96];wsprintfW(s,L"已选 E%d   %s     ·     拖动调整位置，双击改名",pick+1,draft.badges[pick].name);
        textAt(dc,rect(30,601,PANEL_X-60,36),s,font,BLUE,DT_CENTER);
    }else if(testOnly)textAt(dc,rect(30,601,PANEL_X-60,40),L"仅显示按键响应   ·   Esc 恢复编辑",font,BLUE,DT_CENTER);
    else hoverText(dc);
    COLORREF c=paused?RGB(183,112,21):SUCCESS;
    box(dc,rect(45,772,7,7),c,c,5);
    textAt(dc,rect(62,750,86,52),paused?L"已暂停":L"运行中",small,c,0);
    
    textAt(dc,rect(134,750,PANEL_X-160,52),status,small,learning||until||record>=0?BLUE:MUTED,0);
    paintPanel(dc);
}
