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
static void buildView(void) {
    font=makeFont(14,400);bold=makeFont(15,400);small=makeFont(12,400);title=makeFont(24,600);

    button(DEVICE,L"",44,18,410,58);
    deviceProc=(WNDPROC)SetWindowLongPtrW(child[DEVICE],GWLP_WNDPROC,(LONG_PTR)deviceNameProc);
    button(CLEAR,L"清除标记",807,27,94,40);
    button(TEST,L"仅测试",910,27,82,40);
    button(MORE,L"更多设置",1116,25,48,44);
    for(int j=0;j<4;j++)button(STYLE0+j,shapes[j],0,0,160,68);
    for(int k=0;k<3;k++){
        button(LINK0+k,k==2?L"滚轮按钮":names[k],0,0,120,68);
    }
    button(EXTBTN,L"扩展按键",836,27,120,40);
    button(PAIR,L"重命名",282,666,144,42);
    button(RESET,L"自动排列",442,666,144,42);
    button(LEARN,L"取消",602,666,144,42);
    button(EDITLAY,L"保存布局",762,666,144,42);
    button(HIDE,L"收起到托盘",1032,756,126,40);
    HINSTANCE h=GetModuleHandleW(NULL);
    searchBox=CreateWindowW(L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,
        px(891),px(116),px(259),px(25),window,(HMENU)SEARCH,h,NULL);
    SendMessageW(searchBox,WM_SETFONT,(WPARAM)font,0);
    SendMessageW(searchBox,EM_SETLIMITTEXT,95,0);
    SendMessageW(searchBox,0x1501,TRUE,(LPARAM)L"搜索操作或快捷键");
    actionList=CreateWindowW(L"LISTBOX",L"",WS_CHILD|WS_TABSTOP|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY|LBS_OWNERDRAWFIXED,
        px(869),px(176),px(311),px(604),window,(HMENU)RESULTS,h,NULL);
    closePanel=CreateWindowW(L"BUTTON",L"关闭操作面板",WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,
        px(1128),px(23),px(40),px(40),window,(HMENU)CLOSE_PANEL,h,NULL);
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
    BOOL open=drawer>=0;
    int center=canvasX();
    WCHAR name[160];GetWindowTextW(child[DEVICE],name,ARRAYSIZE(name));
    SIZE size={0};HDC dc=GetDC(window);HGDIOBJ old=SelectObject(dc,title);
    GetTextExtentPoint32W(dc,name,lstrlenW(name),&size);SelectObject(dc,old);ReleaseDC(window,dc);
    int nameWidth=min(410,MulDiv(size.cx,96,dpi)+32);
    position(DEVICE,44,18,nameWidth,58);
    pad=rect(20,92,open?812:1152,506);
    for(int j=0;j<4;j++){
        int step=148;
        position(STYLE0+j,center-2*step+j*step,663,step-8,54);
    }
    for(int k=0;k<3;k++){
        int x=k==2?center-CARD_W/2:leftColumn();
        int y=k==2?136:sideY(k);
        position(LINK0+k,x,y-CARD_H/2,CARD_W,CARD_H);
    }
    visible(CLEAR,!open);visible(TEST,!open);visible(MORE,!open);
    position(EXTBTN,open?705:997,28,110,38);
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
    if(id==CLOSE_PANEL)textAt(dc,r,L"×",title,MUTED,DT_CENTER);
    else if(id==MORE){
        if(down)box(dc,r,TINT,TINT,10);
        for(int j=-1;j<=1;j++)box(dc,rect(22+8*j,20,5,5),color,color,2);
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
    }else if(id==HIDE){
        textAt(dc,r,str,small,down?BLUE:MUTED,DT_CENTER);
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
typedef struct {int code;WCHAR text[128];} ActionRow;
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
    SendMessageW(actionList,LB_ADDSTRING,0,rowCount++);
}
static void fillActions(void){
    GetWindowTextW(searchBox,query,ARRAYSIZE(query));CharLowerBuffW(query,lstrlenW(query));
    searchTerm(query);
    if(!lstrcmpW(query,L"截屏"))lstrcpyW(query,L"截图");
    if(!lstrcmpW(query,L"shift+win+s"))lstrcpyW(query,L"win+shift+s");
    SendMessageW(actionList,WM_SETREDRAW,FALSE,0);
    SendMessageW(actionList,LB_RESETCONTENT,0,0);rowCount=0;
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
    if(!rowCount){query[0]=0;addAction(0,L"没有匹配的操作");}
    SendMessageW(actionList,LB_SETTOPINDEX,top,0);
    SendMessageW(actionList,WM_SETREDRAW,TRUE,0);InvalidateRect(actionList,NULL,TRUE);
}
static void selectAction(void){
    int i=(int)SendMessageW(actionList,LB_GETCURSEL,0,0);
    if(drawer<0 || i<0 || i>=rowCount)return;
    int code=rows[i].code;
    if(!code)return;
    if(code<0){expanded=expanded==-code?-1:-code;fillActions();return;}
    int key=drawer;
    hidePanel();hint(L"");applyChoice(key,code);
}
static void drawAction(DRAWITEMSTRUCT *d){
    HDC dc=d->hDC;RECT r=d->rcItem;
    FillRect(dc,&r,GetStockObject(WHITE_BRUSH));
    if(drawer<0 || d->itemID>=(unsigned)rowCount)return;
    const ActionRow *a=rows+d->itemID;
    unsigned op=drawer>=COUNT?ext[selected].layout.items[drawer-COUNT].op:map[drawer];
    BOOL group=a->code<0,on=group?expanded==-a->code:(unsigned)a->code==op+1;
    if(on || (d->itemState&ODS_SELECTED))box(dc,r,TINT,TINT,7);
    if(group)chevron(dc,r.right-px(18),(r.top+r.bottom)/2,on?0:1,on?BLUE:MUTED);
    else if(on){
        RECT check=r;check.left=r.right-px(36);textAt(dc,check,L"✓",bold,BLUE,DT_CENTER);
    }
    r.left+=px(13);r.right-=px(36);
    textAt(dc,r,a->text,group?bold:font,on?BLUE:a->code==20003?RGB(174,58,72):INK,0);
}
static void openPanel(int i){
    expanded=-1;SetWindowTextW(searchBox,L"");drawer=i;
    update(L"");
    ShowWindow(closePanel,SW_SHOWNA);ShowWindow(searchBox,SW_SHOWNA);ShowWindow(actionList,SW_SHOWNA);
    fillActions();SetFocus(searchBox);
}
static void extraLabel(int i,WCHAR *name,WCHAR *desc){
    Layout *v=&ext[shown].layout;
    Binding b=v->items[i];
    if(v->badges[i].name[0])lstrcpyW(name,v->badges[i].name);
    else if(preferredSlot(b.source)==1 || (fixedMode() && b.source==M720_SOURCE))lstrcpyW(name,L"拇指按钮");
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
    RECT field=rect(852,0,340,HEIGHT);
    FillRect(dc,&field,GetStockObject(WHITE_BRUSH));
    box(dc,rect(852,0,1,HEIGHT),LINE,LINE,0);
    WCHAR name[128],desc[132],s[272];
    if(drawer<COUNT){
        lstrcpyW(name,names[drawer]);linkText(drawer,desc);
    }else extraLabel(drawer-COUNT,name,desc);
    wsprintfW(s,L"%s  ·  %s",name,desc);
    textAt(dc,rect(882,22,222,40),L"所有操作",title,INK,0);
    textAt(dc,rect(882,65,274,26),s,small,BLUE,0);
    box(dc,rect(878,106,286,42),WHITE,LINE,8);
    box(dc,rect(874,164,292,1),LINE,LINE,0);
}
static void paint(HDC dc);
#include "map-view.h"
static void paint(HDC dc){
    RECT area;GetClientRect(window,&area);FillRect(dc,&area,bg);
    if(RectVisible(dc,&pad))homeCanvas(dc);
    if(arranging){
        WCHAR s[96];wsprintfW(s,L"已选 E%d   %s     ·     拖动调整位置，双击改名",pick+1,draft.badges[pick].name);
        textAt(dc,rect(166,601,860,36),s,font,BLUE,DT_CENTER);
    }else if(testOnly)textAt(dc,rect(286,601,620,40),L"仅显示按键响应   ·   Esc 恢复编辑",font,BLUE,DT_CENTER);
    else hoverText(dc);
    COLORREF c=paused?RGB(183,112,21):SUCCESS;
    box(dc,rect(45,772,7,7),c,c,5);
    textAt(dc,rect(62,750,86,52),paused?L"已暂停":L"运行中",small,c,0);
    
    textAt(dc,rect(134,750,drawer<0?880:700,52),status,small,learning||until||record>=0?BLUE:MUTED,0);
    if(drawer>=0)paintPanel(dc);
}
