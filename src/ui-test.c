// Run in a disposable directory. All settings use preview-* files, no system hook.
#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static int chooseMenuItem(HMENU menu);
#define TrackPopupMenu(menu,flags,x,y,r,w,rect) chooseMenuItem(menu)
#define WinMain AppMain
#define MOUSELITE_TEST
static INPUT simulatedKeys[128];
static UINT keyCount;
static UINT recordKeys(UINT n,INPUT *values,int size){
    if(n+keyCount>ARRAYSIZE(simulatedKeys))return 0;
    memcpy(simulatedKeys+keyCount,values,n*size);
    keyCount+=n;return n;
}
#define SendInput recordKeys
#define GetAsyncKeyState(v) 0
// Simulate modifiers too, so a real key held during the test cannot alter a recording.
static int testModifier;
#define GetKeyState(v) ((v)==testModifier?-32768:0)
unsigned mockOutput;
#include "main.c"
#undef WinMain
#include <stdio.h>
#define VERIFY(x) do{if(!(x))ExitProcess(__LINE__);}while(0)
// Exercise the real device menu and command handler without opening a modal popup.
static int menuChoice=-1;
static void verifyLayoutRow(BOOL visible){
    for(int i=STYLE0;i<LINK0;i++){
        VERIFY(!!IsWindowVisible(child[i])==visible);
        VERIFY(!!IsWindowEnabled(child[i])==visible);
    }
}
static int chooseMenuItem(HMENU menu){

    int count=0;
    for(int d=1;d<SLOTS;d++)if(dev[d].handle){
        VERIFY(GetMenuItemID(menu,count++)==(UINT)d+1);
        WCHAR entry[204];
        VERIFY(GetMenuStringW(menu,d+1,entry,ARRAYSIZE(entry),MF_BYCOMMAND)>0);
        VERIFY(wcsstr(entry,L" · #") && wcsstr(entry,dev[d].key+12));
        if(!lstrcmpW(dev[d].alias,L"办公鼠标"))VERIFY(wcsstr(entry,L"办公鼠标 · #")==entry);
        VERIFY(!!(GetMenuState(menu,d+1,MF_BYCOMMAND)&MF_CHECKED)==(selected==d));
    }
    VERIFY(GetMenuItemCount(menu)==(count?count:1));
    VERIFY(menuChoice==0 || (menuChoice>0 && dev[menuChoice].handle));
    int id=menuChoice?menuChoice+1:0;
    menuChoice=-1;
    return id;
}
static int settingIndex(int code){
    for(int i=0;i<rowCount;i++)if(rows[i].code==code)return i;
    return -1;
}
static void clickSetting(int code){
    int i=settingIndex(code);VERIFY(i>=0);
    RECT r;VERIFY(SendMessageW(actionList,LB_GETITEMRECT,i,(LPARAM)&r)!=LB_ERR);
    LPARAM pt=MAKELPARAM(px(22),(r.top+r.bottom)/2);
    SendMessageW(actionList,WM_LBUTTONDOWN,MK_LBUTTON,pt);
    SendMessageW(actionList,WM_LBUTTONUP,0,pt);
}
static void changeLayout(int id){
    clickSetting(PAGE_LAYOUT);VERIFY(settingsPage==PAGE_LAYOUT);
    for(int i=MODEL_MENU;i<STYLE_MENU+4;i++){
        int k=settingIndex(i);VERIFY(k>=0);
        VERIFY(!!(rows[k].flags&MF_CHECKED)==(layoutItem[selected]==i));
    }
    if(!id)SendMessageW(closePanel,BM_CLICK,0,0);
    else clickSetting(id);
    VERIFY(!settingsPage);
    verifyLayoutRow(FALSE);
}
static void dropdown(int d){
    menuChoice=d;
    SendMessageW(child[DEVICE],BM_CLICK,0,0);
    VERIFY(menuChoice==-1);
}
static void screenshot(LPCWSTR file){
    RECT r;GetClientRect(window,&r);
    HDC dc=GetDC(window),mem=CreateCompatibleDC(dc);
    BITMAPINFO bi={0};
    BITMAPINFOHEADER *b=&bi.bmiHeader;
    b->biSize=sizeof *b;b->biWidth=r.right;b->biHeight=r.bottom;
    b->biPlanes=1;b->biBitCount=32;b->biSizeImage=4*r.right*r.bottom;
    void *data=NULL;
    HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&data,NULL,0);
    HGDIOBJ old=SelectObject(mem,bmp);
    VERIFY(PrintWindow(window,mem,PW_CLIENTONLY));GdiFlush();
    BITMAPFILEHEADER head={0x4D42,54+b->biSizeImage,0,0,54};
    HANDLE f=CreateFileW(file,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL);
    DWORD n;
    VERIFY(WriteFile(f,&head,sizeof head,&n,NULL) && WriteFile(f,b,sizeof *b,&n,NULL) && WriteFile(f,data,b->biSizeImage,&n,NULL));
    CloseHandle(f);SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(window,dc);
}
static void input(int d,USHORT f,SHORT delta,BOOL zone){
    RAWMOUSE m={0};m.usButtonFlags=f;m.usButtonData=delta;
    rawButtons(d,&m,zone,0);
}
static void CALLBACK fillName(HWND w,UINT msg,UINT_PTR id,DWORD time){
    (void)w;(void)msg;(void)time;
    HWND dlg=GetLastActivePopup(window);
    static int retries;
    if((!dlg || dlg==window || !GetDlgItem(dlg,102)) && retries++<12)return;
    retries=0;KillTimer(NULL,id);
    VERIFY(dlg && dlg!=window && GetDlgItem(dlg,102));
    WCHAR s[100];GetWindowTextW(dlg,s,100);VERIFY(!lstrcmpW(s,L"重命名扩展键"));
    VERIFY(SendDlgItemMessageW(dlg,102,EM_GETLIMITTEXT,0,0)==16);
    SetDlgItemTextW(dlg,102,L"  拇指键 ");
    SendMessageW(dlg,WM_COMMAND,IDOK,0);
}
static LPCWSTR inputAlias;
static void CALLBACK fillAlias(HWND w,UINT msg,UINT_PTR id,DWORD time){
    (void)w;(void)msg;(void)time;
    HWND dlg=GetLastActivePopup(window);
    static int retries;
    if((!dlg || dlg==window || !GetDlgItem(dlg,102)) && retries++<12)return;
    retries=0;KillTimer(NULL,id);
    VERIFY(dlg && dlg!=window && GetDlgItem(dlg,102));
    WCHAR s[100];GetWindowTextW(dlg,s,100);VERIFY(wcsstr(s,L"修改鼠标名称"));
    VERIFY(SendDlgItemMessageW(dlg,102,EM_GETLIMITTEXT,0,0)==24);
    SetDlgItemTextW(dlg,102,inputAlias?inputAlias:L"取消输入");
    SendMessageW(dlg,WM_COMMAND,inputAlias?IDOK:IDCANCEL,0);
}
static void testAlias(LPCWSTR text){
    VERIFY(selected && !arranging);inputAlias=text;
    SetTimer(NULL,0,85,fillAlias);
    SendMessageW(child[DEVICE],WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(8,12));
    SendMessageW(child[DEVICE],WM_LBUTTONUP,0,MAKELPARAM(8,12));
    SendMessageW(child[DEVICE],WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(8,12));
    SendMessageW(child[DEVICE],WM_LBUTTONUP,0,MAKELPARAM(8,12));
}
static void checkAliases(void){
    VERIFY(selected==1);
    selectMouse(1);shown=1;if(testOnly)command(TEST);
    testAlias(L"  办公鼠标 & MX 3S  ");
    WCHAR title[100];GetWindowTextW(child[DEVICE],title,100);
    VERIFY(!lstrcmpW(title,L"办公鼠标 & MX 3S"));
    dropdown(0);
    VERIFY(!dev[1].own && !dev[2].alias[0]);
    testAlias(NULL);VERIFY(!lstrcmpW(dev[1].alias,L"办公鼠标 & MX 3S"));
    testAlias(L"办公鼠标");screenshot(L"alias.bmp");
    VERIFY(saveAlias(2,L"办公鼠标"));
    dropdown(2);GetWindowTextW(child[DEVICE],title,100);
    VERIFY(selected==2 && !lstrcmpW(title,L"办公鼠标"));
    dropdown(1);VERIFY(selected==1);
    VERIFY(saveAlias(2,L"另一只鼠标"));
    ZeroMemory(dev[1].alias,sizeof dev[1].alias);
    loadAlias(1);loadAlias(2);
    VERIFY(!lstrcmpW(dev[1].alias,L"办公鼠标") && !lstrcmpW(dev[2].alias,L"另一只鼠标"));
    testAlias(L"   ");loadAlias(1);
    GetWindowTextW(child[DEVICE],title,100);
    VERIFY(!dev[1].alias[0] && !lstrcmpW(title,dev[1].name));
    VERIFY(saveAlias(2,L"") && !saveAlias(0,L"禁止"));
    pickDevice(1);if(!testOnly)command(TEST);
}
static LPARAM badgeCentre(int i){
    RECT r[EXTRA_MAX];badgeRects(r);
    return MAKELPARAM((r[i].left+r[i].right)/2,(r[i].top+r[i].bottom)/2);
}
static void dragBadge(int i,int x,int y,BOOL cancel){
    SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,badgeCentre(i));
    VERIFY(drag==i);
    LPARAM target=MAKELPARAM(hx(x),hy(y));
    SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,target);
    SendMessageW(window,cancel?WM_CANCELMODE:WM_LBUTTONUP,0,target);
    VERIFY(drag<0 && GetCapture()!=window);
}
static void clickPad(int x,int y,BOOL right){
    LPARAM pos=MAKELPARAM(hx(x),hy(y));
    SendMessageW(window,right?WM_RBUTTONDOWN:WM_LBUTTONDOWN,right?MK_RBUTTON:MK_LBUTTON,pos);
    SendMessageW(window,right?WM_RBUTTONUP:WM_LBUTTONUP,0,pos);
}
static void checkPlacement(void){
    command(STYLE_MENU+2);command(CLEAR);
    BYTE signal[20]={0x11,2,0x0a,0,0,0xc3};
    for(int pass=0;pass<2;pass++){
        Layout v={0};v.n=2;
        v.items[pass]=(Binding){LOGIKEY|0xc3,VK_F6};
        v.items[1-pass]=(Binding){LOGIKEY|0xc4,VK_F7};
        VERIFY(saveLayout(1,&v));loadLayout(1);
        VERIFY(hitHome((POINT){hx(185),hy(342)})==KEYS+pass);
        VERIFY(hitHome((POINT){hx(254),hy(296)})==KEYS+1-pass);
        logiEvent(1,signal,20,TRUE);VERIFY(dev[1].meter.pressed==(1u<<(KEYS+pass)));
        signal[5]=0;logiEvent(1,signal,20,TRUE);
        signal[5]=0xc4;logiEvent(1,signal,20,TRUE);VERIFY(dev[1].meter.pressed==(1u<<(KEYS+1-pass)));
        signal[5]=0;logiEvent(1,signal,20,TRUE);signal[5]=0xc3;
        VERIFY(ext[1].layout.items[pass].op==VK_F6 && ext[1].layout.items[1-pass].op==VK_F7);
        ext[1].layout.badges[pass].x=283;ext[1].layout.badges[pass].y=370;
        VERIFY(hitHome((POINT){hx(283),hy(370)})==KEYS+pass);
    }
    Layout empty={0};VERIFY(saveLayout(1,&empty));loadLayout(1);
    command(CLEAR);command(LEARN);logiEvent(1,signal,20,TRUE);
    signal[5]=0;logiEvent(1,signal,20,TRUE);
    VERIFY(pendingSource==(LOGIKEY|0xc3) && !ext[1].layout.n && !pendingDown);
    VERIFY(learnChord(VK_ESCAPE,TRUE) && !pendingSource);loadLayout(1);VERIFY(!ext[1].layout.n);
    signal[5]=0xc3;logiEvent(1,signal,20,TRUE);
    signal[5]=0;logiEvent(1,signal,20,TRUE);
    clickPad(254,296,FALSE);VERIFY(ext[1].layout.n==1 && ext[1].layout.badges[0].x==254);
    VERIFY(saveLayout(1,&empty));loadLayout(1);command(CLEAR);
    signal[5]=0xc3;logiEvent(1,signal,20,TRUE);
    signal[5]=0;logiEvent(1,signal,20,TRUE);
    VERIFY(preferredSlot(pendingSource)==1 && hitHome((POINT){hx(185),hy(342)})==PLUS_LINK+1);
    screenshot(L"placement.bmp");
    clickPad(185,342,FALSE);VERIFY(!learning && ext[1].layout.n==1 && drawer<0);
    signal[5]=0xc4;logiEvent(1,signal,20,TRUE);
    signal[5]=0;logiEvent(1,signal,20,TRUE);
    VERIFY(preferredSlot(pendingSource)==0);
    clickPad(185,342,FALSE);VERIFY(pendingSource && ext[1].layout.n==1);
    clickPad(254,296,FALSE);VERIFY(!pendingSource && ext[1].layout.n==2);
    loadLayout(1);
    VERIFY(ext[1].layout.badges[0].x==185 && ext[1].layout.badges[1].y==296);
    clickPad(185,342,FALSE);VERIFY(drawer<0);
    clickPad(185,342,TRUE);VERIFY(drawer==COUNT);hidePanel();
    clickPad(254,296,TRUE);VERIFY(drawer==COUNT+1);hidePanel();
    command(TEST);clickPad(254,296,TRUE);VERIFY(drawer<0);command(TEST);
    clickPad(254,377,TRUE);VERIFY(drawer<0);
    // Match the three common actions on the same mouse, including recorded Ctrl+X.
    save(1,256+'C');save(0,256+'V');setExtra(0,256+'X',FALSE);
    command(CLEAR);
    RECT pins[EXTRA_MAX],front,back;POINT cards[EXTRA_MAX];WCHAR name[128],desc[128];
    badgeRects(pins);extraCards(pins,cards);
    GetWindowRect(child[LINK0+1],&front);GetWindowRect(child[LINK0],&back);
    MapWindowPoints(NULL,window,(POINT*)&front,2);MapWindowPoints(NULL,window,(POINT*)&back,2);
    VERIFY(front.left==back.left && back.left==px(cards[0].x));
    VERIFY(abs((back.top-front.top)-(px(cards[0].y)-back.top))<=1);
    VERIFY(cards[1].x>canvasX() && hitHome((POINT){px(cards[0].x+10),px(cards[0].y+10)})==KEYS);
    linkText(1,desc);VERIFY(!lstrcmpW(desc,L"复制"));
    linkText(0,desc);VERIFY(!lstrcmpW(desc,L"粘贴"));
    extraLabel(0,name,desc);VERIFY(!lstrcmpW(desc,L"剪切") && !lstrcmpW(name,L"拇指按钮"));
    screenshot(L"thumb.bmp");
    clickPad(logicalX(px(cards[0].x+32)),logicalY(px(cards[0].y+28)),TRUE);
    VERIFY(drawer==COUNT);hidePanel();
    dev[1].meter.completed=((1u<<KEYS)-1) | (3u<<KEYS);
    setHover(KEYS);screenshot(L"thumb-hover.bmp");setHover(-1);command(CLEAR);
    FILE *log=fopen("devices.txt","a");VERIFY(log);
    fputs("PASS aligned callouts, copy/paste/cut labels, card click, C3/C4 both orders, manual override, cancel, occupied slots, right click and test-only mode\n",log);fclose(log);
}
static void checkLayout(void){
    if(!testOnly)command(TEST);command(EDITLAY);
    VERIFY(arranging && draft.n==5 && shown==1);
    VERIFY(!IsWindowEnabled(actionList) && !IsWindowEnabled(searchBox));
    input(2,RI_MOUSE_LEFT_BUTTON_DOWN,0,TRUE);VERIFY(selected==1 && shown==1);
    dragBadge(0,145,369,TRUE);VERIFY(!draft.badges[0].x);
    dragBadge(0,-100,798,FALSE);
    RECT r[EXTRA_MAX];badgeRects(r);VERIFY(r[0].left>=pad.left && r[0].bottom<=pad.bottom);
    command(LEARN);VERIFY(!arranging && !ext[1].layout.badges[0].x);
    command(EDITLAY);
    dragBadge(0,145,369,FALSE);
    VERIFY(draft.badges[0].x==145 && draft.badges[0].y==369);
    SetTimer(NULL,0,90,fillName);
    SendMessageW(window,WM_LBUTTONDBLCLK,MK_LBUTTON,badgeCentre(0));
    VERIFY(!lstrcmpW(draft.badges[0].name,L"拇指键"));
    dragBadge(1,254,307,FALSE);lstrcpyW(draft.badges[1].name,L"DPI");
    dragBadge(2,212,217,FALSE);
    dragBadge(3,292,217,FALSE);
    dragBadge(4,254,349,FALSE);lstrcpyW(draft.badges[4].name,L"手势");
    command(RESET);VERIFY(!draft.badges[0].x && draft.badges[0].name[0]);
    command(LEARN);command(EDITLAY);
    dragBadge(1,254,307,FALSE);lstrcpyW(draft.badges[1].name,L"DPI");
    dragBadge(2,212,217,FALSE);dragBadge(3,292,217,FALSE);
    dragBadge(4,254,349,FALSE);lstrcpyW(draft.badges[4].name,L"手势");
    dragBadge(0,145,369,FALSE);lstrcpyW(draft.badges[0].name,L"拇指键");
    ZeroMemory(&dev[1].meter,sizeof(Meter));
    screenshot(L"layout.bmp");
    command(EDITLAY);VERIFY(!arranging);
    loadLayout(1);Layout *v=&ext[1].layout;
    VERIFY(v->n==5 && v->badges[0].x==145 && v->badges[0].y==369 && !lstrcmpW(v->badges[0].name,L"拇指键"));
    VERIFY(v->items[0].op==256+'C' && !ext[2].layout.badges[0].x);
    rawExtra(1,32,TRUE);VERIFY(dev[1].meter.pressed==(1u<<KEYS));
    screenshot(L"custom.bmp");rawExtra(1,0,TRUE);
    if(testOnly)command(TEST);screenshot(L"names.bmp");
    SetTimer(NULL,0,80,fillName);renameExtra(1);loadLayout(1);
    VERIFY(!lstrcmpW(v->badges[1].name,L"拇指键") && v->badges[1].y==307);
    WCHAR file[MAX_PATH+70];layoutPath(1,file);
    HANDLE f=CreateFileW(file,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL);
    DWORD n=0;v->version=1;
    VERIFY(WriteFile(f,v,offsetof(Layout,badges),&n,NULL));CloseHandle(f);loadLayout(1);
    VERIFY(v->n==5 && !v->badges[0].x && !v->badges[0].name[0] && v->items[0].op==256+'C');
    if(testOnly)command(TEST);testAlias(L"我的鼠标");
    VERIFY(dev[1].own && map[0]==256+'C' && v->n==5 && v->items[0].op==256+'C');
    testAlias(L"");
    command(KEYCMD);VERIFY(drawer==0 && IsWindowVisible(searchBox));
    VERIFY(rows[6].code==257+'X' && rows[7].code==SCREEN_CLIP+1);
    SetWindowTextW(searchBox,L"复制");VERIFY(rowCount==1 && rows[0].code==257+'C');
    SendMessageW(actionList,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(px(22),px(17)));
    SendMessageW(actionList,WM_LBUTTONUP,0,MAKELPARAM(px(22),px(17)));
    VERIFY(drawer<0 && map[0]==256+'C' && settingIndex(HIDE)>=0);
    command(KEYCMD+COUNT);VERIFY(drawer==COUNT);
    VERIFY(rows[4].code==257+'C' && rows[5].code==257+'V' && rows[6].code==257+'X');
    VERIFY(rows[7].code==SCREEN_CLIP+1 && !lstrcmpW(rows[7].text,L"截图    Win + Shift + S"));
    SendMessageW(actionList,LB_SETCURSEL,6,0);selectAction();
    VERIFY(drawer<0 && v->items[0].op==256+'X');
    command(KEYCMD+COUNT);
    SetWindowTextW(searchBox,L"剪切");VERIFY(rowCount==1 && rows[0].code==257+'X');
    SetWindowTextW(searchBox,L"截屏");VERIFY(rowCount==1 && rows[0].code==SCREEN_CLIP+1);
    SetWindowTextW(searchBox,L"截图");VERIFY(rowCount==1 && rows[0].code==SCREEN_CLIP+1);
    SetWindowTextW(searchBox,L"Win+Shift+S");VERIFY(rowCount==1 && rows[0].code==SCREEN_CLIP+1);
    SendMessageW(actionList,LB_SETCURSEL,0,0);selectAction();
    VERIFY(drawer<0 && v->items[0].op==SCREEN_CLIP);
    command(KEYCMD+COUNT);SendMessageW(actionList,LB_SETCURSEL,4,0);selectAction();
    VERIFY(drawer<0 && v->items[0].op==256+'C');
    command(KEYCMD+COUNT);SetWindowTextW(searchBox,L"按住");VERIFY(!rows[0].code);
    SendMessageW(closePanel,BM_CLICK,0,0);VERIFY(drawer<0);
    command(KEYCMD+4);SetWindowTextW(searchBox,L"F24");VERIFY(rowCount==1 && rows[0].code==VK_F24+1);
    SetWindowTextW(searchBox,L"");SendMessageW(actionList,LB_SETCURSEL,rowCount-1,0);selectAction();
    VERIFY(expanded==99 && rows[rowCount-1].code==VK_F24+1);
    dropdown(2);VERIFY(drawer<0 && selected==2);dropdown(1);VERIFY(selected==1);
}
static void finishHelper(void){
    VERIFY(logiSession.helper && WaitForSingleObject(logiSession.helper,3000)==WAIT_OBJECT_0);
    optionsTick();
    VERIFY(logiSession.state==OP_IDLE && !logiSession.helper);
}
static void startFake(void){
    command(LOGI_TOGGLE);
    VERIFY(logiSession.state==OP_STARTING && WaitForSingleObject(logiSession.ready,3000)==WAIT_OBJECT_0);
    logiSession.since=GetTickCount()-1600;
    optionsTick();
    if(logiSession.attempted)optionsTick();
    VERIFY(logiSession.state==OP_ON && fakeService==SERVICE_STOPPED);
}
static void verifyChord(UINT offset,WORD vk){
    INPUT *b=simulatedKeys+offset;
    VERIFY(keyCount>=offset+4 && b[0].ki.wVk==VK_CONTROL && b[1].ki.wVk==vk);
    VERIFY(b[2].ki.wVk==vk && b[3].ki.wVk==VK_CONTROL);
    for(int i=0;i<4;i++){
        VERIFY(b[i].type==INPUT_KEYBOARD && b[i].ki.dwExtraInfo==OUTPUT_TAG);
        VERIFY(!!(b[i].ki.dwFlags&KEYEVENTF_KEYUP)==(i>=2));
    }
}
static void checkReceiver(void){
    // C548 unit 1, feature 9. Exercise the background path with the tray hidden.
    int d=1;
    BYTE p[20]={0x11,1,9,0,0,0x56};
    VERIFY(!paused && !learning && !directSides);
    dev[d].logiPid=0xc548;dev[d].own=TRUE;
    ZeroMemory(dev[d].vals,sizeof map);
    dev[d].vals[0]=256+'V';dev[d].vals[1]=256+'C';
    ZeroMemory(&ext[d],sizeof ext[d]);resetLogi(d);dropDevice(d);
    rebuild();extraLogi=FALSE;mask=3;
    keyCount=0;mockOutput=0;
    logiEvent(d,p,20,FALSE);VERIFY(!keyCount);
    ext[d].layout.n=1;
    ext[d].layout.items[0]=(Binding){LOGIKEY|0xc3,256+'X'};
    ext[d].logi[0]=0xc3;ext[d].logiGroup=265;ext[d].held=1;
    startFake();
    VERIFY(directSides && logiBackground() && !ext[d].held && !ext[d].logiGroup);
    logiEvent(d,p,20,FALSE);logiEvent(d,p,20,FALSE);
    VERIFY(keyCount==4);verifyChord(0,'C');
    clearPressed();p[5]=0;logiEvent(d,p,20,FALSE);
    VERIFY(!dev[d].logiMapped);
    p[5]=0x53;logiEvent(d,p,20,FALSE);
    VERIFY(keyCount==8);verifyChord(4,'V');
    p[5]=0;logiEvent(d,p,20,FALSE);
    VERIFY(dispatch(d,0,FALSE,0,FALSE) && dispatch(d,0,TRUE,0,FALSE) && keyCount==8);
    extraLogi=TRUE;
    p[5]=0xc3;logiEvent(d,p,20,FALSE);VERIFY(mockOutput==256+'X');
    mockOutput=0;logiEvent(d,p,20,FALSE);VERIFY(!mockOutput);
    p[5]=0;logiEvent(d,p,20,FALSE);VERIFY(!ext[d].held);
    p[5]=0x56;logiEvent(d,p,20,TRUE);p[5]=0;logiEvent(d,p,20,TRUE);
    VERIFY(keyCount==8);
    paused=TRUE;p[5]=0x53;logiEvent(d,p,20,FALSE);p[5]=0;logiEvent(d,p,20,FALSE);
    VERIFY(keyCount==8);paused=FALSE;
    dev[d].vals[1]=HOLD+VK_SHIFT;p[5]=0x56;logiEvent(d,p,20,FALSE);
    VERIFY(held[d*4+1]==VK_SHIFT);
    command(LOGI_TOGGLE);finishHelper();
    VERIFY(!directSides && !held[d*4+1] && keyCount==10);
    FILE *f=fopen("devices.txt","a");VERIFY(f);
    fputs("PASS C548 direct HID++ copy/paste/cut, stale thumb state, release, duplicate, test area, pause, handoff\n",f);
    fclose(f);
}
static void checkAutoDisable(void){
    VERIFY(!readAutoDisable() && !autoDisable);
    startFake();VERIFY(autoDisable && readAutoDisable());
    // Normal exit restores the service but must not forget the preference.
    HANDLE h=NULL;
    VERIFY(DuplicateHandle(GetCurrentProcess(),logiSession.helper,GetCurrentProcess(),&h,SYNCHRONIZE,FALSE,0));
    optionsClear();VERIFY(WaitForSingleObject(h,3000)==WAIT_OBJECT_0);CloseHandle(h);
    VERIFY(fakeService==SERVICE_RUNNING && readAutoDisable());
    autoDisable=FALSE;scheduleOptions();
    VERIFY(autoDisable && startupChecks && !directSides);
    fakeService=SERVICE_START_PENDING;SendMessageW(window,WM_TIMER,9,0);
    VERIFY(startupChecks && logiSession.state==OP_IDLE && fakeStops==1);
    fakeService=SERVICE_RUNNING;SendMessageW(window,WM_TIMER,9,0);
    VERIFY(!startupChecks && WaitForSingleObject(logiSession.ready,3000)==WAIT_OBJECT_0);
    logiSession.since=GetTickCount()-1500;optionsTick();
    VERIFY(directSides && fakeStops==2 && logiSession.state==OP_ON);
    int toggle=settingIndex(LOGI_TOGGLE);
    VERIFY(toggle>=0 && (rows[toggle].flags&MF_CHECKED) && (rows[toggle].flags&ROW_SWITCH));
    command(LOGI_TOGGLE);finishHelper();
    VERIFY(!readAutoDisable() && !autoDisable && fakeStarts==2);
    scheduleOptions();SendMessageW(window,WM_TIMER,9,0);
    VERIFY(!startupChecks && !logiSession.helper && fakeStops==2);
    VERIFY(rememberDisable(TRUE));fakeCancel=TRUE;
    scheduleOptions();startOptions(TRUE);fakeCancel=FALSE;startOptions(TRUE);
    VERIFY(readAutoDisable() && !startupChecks && !logiSession.helper && !directSides && fakeStops==2);
    HMENU m=CreatePopupMenu();optionsMenu(m);
    VERIFY(!(GetMenuState(m,LOGI_TOGGLE,MF_BYCOMMAND)&MF_CHECKED) && GetMenuItemCount(m)==3);
    DestroyMenu(m);command(LOGI_FORGET);
    VERIFY(!readAutoDisable() && !autoDisable);
    VERIFY(rememberDisable(TRUE));scheduleOptions();
    fakeService=SERVICE_STOPPED;
    for(int i=0;i<31;i++)startOptions(TRUE);
    VERIFY(!startupChecks && !logiSession.helper && fakeStarts==2 && fakeStops==2);
    command(LOGI_FORGET);fakeService=SERVICE_RUNNING;
    WCHAR other[32];
    GetPrivateProfileStringW(L"OptionsPlus",L"OtherSetting",L"",other,ARRAYSIZE(other),optionsFile);
    VERIFY(!lstrcmpW(other,L"unchanged"));
    fakeStarts=fakeStops=0;
}
static void checkMaster3S(void){
    int d=1;pickDevice(d);
    Device saved=dev[d],other=dev[2];Extension original=ext[d],second=ext[2];
    int oldModel=model[d],oldShape=shape[d],oldChoice=choice[d],oldItem=layoutItem[d];
    ZeroMemory(&ext[d],sizeof ext[d]);ZeroMemory(&ext[2],sizeof ext[2]);
    dev[d].logiPid=0xc548;lstrcpyW(dev[d].alias,L"MX Master 3S");
    dev[2].logiPid=0xc52b;ext[2].layout.n=1;
    ext[2].layout.items[0]=(Binding){M720_SOURCE,256+'X'};
    readModel(d,10+MASTER3S);
    Layout *v=&ext[d].layout;
    VERIFY(v->n==1 && v->items[0].source==MX_SOURCE);
    ext[d].presetOnly=FALSE;ext[d].savedLayout=TRUE;
    v->items[0]=(Binding){LOGIKEY|0xc4,VK_F7};
    v->items[1]=(Binding){MX_SOURCE,256+'X'};v->n=2;
    readModel(d,6);update(L"");command(CLEAR);
    VERIFY(model[d]==MASTER3S && fixedMode() && slotCount()==1 && slotPoint(0).x==185);
    VERIFY(v->n==1 && findSource(d,MX_SOURCE)==0 && ext[d].hiddenMode.op==VK_F7);
    VERIFY(hitHome((POINT){hx(254),hy(296)})<0);
    WCHAR name[100],desc[100];extraLabel(0,name,desc);
    VERIFY(!lstrcmpW(name,L"拇指按钮") && !lstrcmpW(desc,L"剪切"));
    verifyLayoutRow(FALSE);screenshot(L"mx3s.bmp");
    directSides=TRUE;extraLogi=TRUE;keyCount=0;mockOutput=0;
    VERIFY(gestureWanted(1,FALSE) && gestureWanted(2,FALSE) && receiverGesture(1)!=receiverGesture(2));
    BYTE report[20]={17,1,9,0,0,0xc4};
    logiEvent(d,report,20,TRUE);VERIFY(!pendingSource && !mockOutput && !ext[d].logiGroup);
    if(!testOnly)command(TEST);
    for(int i=0;i<2;i++){
        report[5]=MX_CID;logiEvent(d,report,20,TRUE);VERIFY(dev[d].meter.pressed&(1u<<KEYS));
        report[5]=0;logiEvent(d,report,20,TRUE);VERIFY(dev[d].meter.completed&(1u<<KEYS));
    }
    VERIFY(!mockOutput && !keyCount && !pendingSource);
    command(TEST);report[5]=MX_CID;logiEvent(d,report,20,FALSE);VERIFY(mockOutput==256+'X');
    mockOutput=0;logiEvent(d,report,20,FALSE);VERIFY(!mockOutput);
    report[5]=0;logiEvent(d,report,20,FALSE);
    directSides=FALSE;VERIFY(!gestureWanted(d,TRUE));
    readModel(d,10+MASTER3);VERIFY(!fixedMode() && v->n==2 && v->items[1].op==VK_F7);
    dev[d]=saved;ext[d]=original;dev[2]=other;ext[2]=second;
    model[d]=oldModel;shape[d]=oldShape;choice[d]=oldChoice;layoutItem[d]=oldItem;
    syncExtras();update(L"");
    FILE *f=fopen("devices.txt","a");VERIFY(f);
    fputs("PASS MX Master 3S C3, dual receivers, locked C4, legacy layout, two test taps, single cut\n",f);fclose(f);
}
static void checkM720(void){
    int d=1;pickDevice(d);
    Device saved=dev[d];Extension original=ext[d];
    int oldModel=model[d],oldShape=shape[d],oldChoice=choice[d],oldItem=layoutItem[d];
    ZeroMemory(&ext[d],sizeof ext[d]);
    dev[d].logiPid=0xc52b;lstrcpyW(dev[d].alias,L"M720");
    VERIFY(matchModel(L"MX Master 3S")==MASTER3S && matchModel(L"MX Anywhere 3")==ANYWHERE3);
    VERIFY(matchModel(L"G304")==G304 && matchModel(L"G305")==G305);
    readModel(d,2);update(L"");command(CLEAR);
    VERIFY(fixedMode() && slotCount()==1 && slotPoint(0).x==185 && findSource(d,M720_SOURCE)==0);
    VERIFY(hitHome((POINT){hx(254),hy(296)})<0);
    verifyLayoutRow(FALSE);screenshot(L"m720.bmp");
    directSides=TRUE;VERIFY(gestureWanted(d,TRUE) && !gestureWanted(d,FALSE));
    ext[d].layout.items[0].op=256+'X';ext[d].presetOnly=FALSE;
    ext[d].layout.badges[0].x=186;ext[d].layout.badges[0].y=342;
    readModel(d,10+MASTER3S);readModel(d,10+M720);
    VERIFY(ext[d].layout.n==1 && ext[d].layout.badges[0].x==186 && gestureWanted(d,FALSE));
    BYTE report[]={17,2,11,0,0,0xd0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    extraLogi=TRUE;keyCount=0;mockOutput=0;
    if(!testOnly)command(TEST);
    logiEvent(d,report,20,TRUE);VERIFY(dev[d].meter.pressed&(1u<<KEYS));
    report[5]=0;logiEvent(d,report,20,TRUE);VERIFY(dev[d].meter.completed&(1u<<KEYS));
    SendMessageW(window,TEST_SIGNAL,0,0);SendMessageW(window,TEST_SIGNAL,0,1);
    VERIFY(!mockOutput && !keyCount && !pendingSource && (dev[d].meter.completed&1));
    command(TEST);report[5]=0xd0;logiEvent(d,report,20,FALSE);VERIFY(mockOutput==256+'X');
    mockOutput=0;report[5]=0;logiEvent(d,report,20,FALSE);
    paused=TRUE;VERIFY(!gestureWanted(d,TRUE));paused=FALSE;
    directSides=FALSE;VERIFY(!gestureWanted(d,TRUE));
    dev[d]=saved;ext[d]=original;model[d]=oldModel;shape[d]=oldShape;choice[d]=oldChoice;layoutItem[d]=oldItem;
    syncExtras();update(L"");
    FILE *f=fopen("devices.txt","a");VERIFY(f);
    fputs("PASS M720 preset, mechanical mode key, device layouts, thumb test-only and mapped action\n",f);fclose(f);
}
static void checkThumbWheel(void){
    int d=selected;
    VERIFY(d==1 && !testOnly && !directSides && !paused);
    Device saved=dev[d];Thumb *t=&dev[d].thumb;
    dev[d].logiPid=0xc548;dev[d].vals[6]=dev[d].vals[7]=0;
    dev[d].vals[4]=dev[d].vals[5]=0;
    unsigned other=dev[2].wheelFlip;
    command(WHEEL_UP);command(THUMB_LEFT);
    VERIFY(dev[d].wheelFlip==2 && dev[2].wheelFlip==other);
    command(WHEEL_DOWN);VERIFY(dev[d].wheelFlip==3);
    dev[d].wheelFlip=0;loadStyle(d);VERIFY(dev[d].wheelFlip==3);
    HMENU m=wheelMenu(d);
    VERIFY((GetMenuState(m,THUMB_LEFT,MF_BYCOMMAND)&MF_CHECKED) && (GetMenuState(m,WHEEL_DOWN,MF_BYCOMMAND)&MF_CHECKED));
    DestroyMenu(m);
    keyCount=0;
    VERIFY(dispatch(d,4,FALSE,30,FALSE) && keyCount==1 && (LONG)simulatedKeys[0].mi.mouseData==-30);
    command(WHEEL_UP);VERIFY(!dispatch(d,4,FALSE,120,FALSE) && dev[d].wheelFlip==2);
    *t=(Thumb){.unit=1,.index=16,.step=7};
    BYTE p[20]={0x11,1,16,0,255,255,0,0,1,6};
    keyCount=0;directSides=TRUE;
    logiEvent(d,p,20,FALSE);
    VERIFY(keyCount==1 && simulatedKeys[0].mi.dwFlags==MOUSEEVENTF_HWHEEL &&
           (LONG)simulatedKeys[0].mi.mouseData==-120 && simulatedKeys[0].mi.dwExtraInfo==OUTPUT_TAG);
    p[8]=2;logiEvent(d,p,20,FALSE);VERIFY(keyCount==1);
    p[5]=250;logiEvent(d,p,20,FALSE);VERIFY(keyCount==2);
    p[4]=0;p[5]=1;logiEvent(d,p,20,FALSE);VERIFY(keyCount==3 && simulatedKeys[2].mi.mouseData==120);
    p[4]=p[5]=0;p[8]=3;logiEvent(d,p,20,FALSE);
    p[8]=0;logiEvent(d,p,20,FALSE);VERIFY(keyCount==3 && !t->last);
    p[4]=p[5]=255;p[8]=2;logiEvent(d,p,20,TRUE);
    VERIFY(keyCount==3 && dev[d].meter.flash[6] && !dev[d].meter.flash[7]);
    command(THUMB_RIGHT);logiEvent(d,p,20,FALSE);
    VERIFY(keyCount==4 && simulatedKeys[3].mi.mouseData==120);
    paused=TRUE;logiEvent(d,p,20,FALSE);paused=FALSE;VERIFY(keyCount==4);
    directSides=FALSE;logiEvent(d,p,20,FALSE);VERIFY(keyCount==4);
    dev[d]=saved;command((saved.wheelFlip&2)?THUMB_LEFT:THUMB_RIGHT);
    command((saved.wheelFlip&1)?WHEEL_DOWN:WHEEL_UP);
    FILE *f=fopen("devices.txt","a");VERIFY(f);
    fputs("PASS per-mouse wheel direction, thumb +1/-1, immediate reversal, accumulation, touch filtering and test-only output\n",f);
    fclose(f);
}
static void checkAccess(void){
    BYTE src[1024],tmp[1024],restored[1024];
    PACL before=(PACL)src,after=(PACL)tmp,undo=(PACL)restored;
    BYTE sid[SECURITY_MAX_SID_SIZE],other[SECURITY_MAX_SID_SIZE];
    DWORD n=sizeof sid;
    VERIFY(CreateWellKnownSid(WinBuiltinUsersSid,NULL,sid,&n));n=sizeof other;
    VERIFY(CreateWellKnownSid(WinBuiltinAdministratorsSid,NULL,other,&n));
    VERIFY(InitializeAcl(before,sizeof src,ACL_REVISION));
    VERIFY(AddAccessDeniedAce(before,ACL_REVISION,SERVICE_CHANGE_CONFIG,sid));
    VERIFY(AddAccessAllowedAce(before,ACL_REVISION,SERVICE_QUERY_STATUS,sid));
    VERIFY(AddAccessAllowedAce(before,ACL_REVISION,SERVICE_ALL_ACCESS,other));
    VERIFY(editStopEntry(before,sid,TRUE,after,sizeof tmp));
    VERIFY(after->AceCount==4 && before->AceCount==3);
    ACCESS_ALLOWED_ACE *added;
    VERIFY(GetAce(after,3,(void**)&added) && added->Mask==SERVICE_STOP && EqualSid(sid,&added->SidStart));
    VERIFY(!editStopEntry(after,sid,TRUE,undo,sizeof restored));
    VERIFY(!editStopEntry(after,other,FALSE,undo,sizeof restored));
    VERIFY(editStopEntry(after,sid,FALSE,undo,sizeof restored));
    ACL_SIZE_INFORMATION info;
    VERIFY(GetAclInformation(before,&info,sizeof info,AclSizeInformation) &&
           !memcmp(src,restored,info.AclBytesInUse));
    VERIFY(!editStopEntry(before,sid,FALSE,undo,sizeof restored));
    VERIFY(AddAccessDeniedAce(before,ACL_REVISION,SERVICE_STOP,sid));
    VERIFY(!editStopEntry(before,sid,TRUE,undo,sizeof restored));
    VERIFY(!fakeAccess && !autoDisable);
    command(LOGI_ACCESS);VERIFY(fakeAccess && accessManaged());
    fakeElevations=0;fakeCancel=TRUE;
    startFake();VERIFY(!fakeElevations && directSides && autoDisable);
    BOOL hadTray=trayOK;trayOK=TRUE;
    SendMessageW(window,WM_CLOSE,0,0);
    VERIFY(IsWindow(window) && !IsWindowVisible(window) && !quitting && directSides && fakeService==SERVICE_STOPPED);
    SendMessageW(window,OPEN,0,0);
    VERIFY(IsWindowVisible(window) && logiSession.state==OP_ON);
    command(EDITLAY);VERIFY(arranging);
    draft.badges[0].x=166;
    SendMessageW(window,WM_CLOSE,0,0);
    VERIFY(!IsWindowVisible(window) && arranging && draft.badges[0].x==166);
    SendMessageW(window,OPEN,0,0);command(LEARN);VERIFY(!arranging);trayOK=hadTray;
    command(LOGI_TOGGLE);finishHelper();
    VERIFY(!autoDisable && accessManaged() && fakeService==SERVICE_RUNNING);
    VERIFY(rememberDisable(TRUE));scheduleOptions();startOptions(TRUE);
    VERIFY(logiSession.helper && !fakeElevations && WaitForSingleObject(logiSession.ready,3000)==WAIT_OBJECT_0);
    logiSession.since=GetTickCount()-1500;optionsTick();
    VERIFY(logiSession.state==OP_ON && directSides);
    command(LOGI_ACCESS);VERIFY(!fakeAccess && !accessManaged() && directSides);
    command(LOGI_TOGGLE);finishHelper();command(LOGI_TOGGLE);
    VERIFY(fakeElevations==1 && !logiSession.helper && !autoDisable);
    fakeCancel=FALSE;fakeStarts=fakeStops=0;
    FILE *f=fopen("devices.txt","a");VERIFY(f);
    fputs("PASS service ACL roundtrip, grant, standard restart, revoke, close to tray, layout draft, service stays stopped\n",f);
    fclose(f);
}
static void checkOptions(void){
    VERIFY(GetFullPathNameW(L"preview-optionsplus.ini",ARRAYSIZE(optionsFile),optionsFile,NULL));
    VERIFY(WritePrivateProfileStringW(L"OptionsPlus",L"AutoDisable",NULL,optionsFile));
    VERIFY(WritePrivateProfileStringW(L"OptionsPlus",L"OtherSetting",L"unchanged",optionsFile));
    fakeService=SERVICE_RUNNING;checkAutoDisable();checkAccess();
    VERIFY(logiSession.state==OP_IDLE && !fakeStops);
    fakeService=SERVICE_STOPPED;command(LOGI_TOGGLE);
    VERIFY(!fakeStarts && !fakeStops && logiSession.state==OP_IDLE);
    fakeService=SERVICE_RUNNING;fakeCancel=TRUE;command(LOGI_TOGGLE);
    VERIFY(!fakeStops && logiSession.state==OP_IDLE);
    fakeCancel=FALSE;fakeDeny=TRUE;command(LOGI_TOGGLE);finishHelper();
    VERIFY(!fakeStops && !fakeStarts);
    VERIFY(!readAutoDisable());fakeDeny=FALSE;checkReceiver();fakeStarts=fakeStops=0;
    fakeAgent=TRUE;startFake();
    HMENU m=CreatePopupMenu();optionsMenu(m);
    VERIFY(GetMenuState(m,LOGI_TOGGLE,MF_BYCOMMAND)&MF_CHECKED);DestroyMenu(m);
    VERIFY(fakeEnds==1 && fakeStops==1 && !fakeStarts);
    command(LOGI_TOGGLE);finishHelper();
    VERIFY(fakeService==SERVICE_RUNNING && fakeStarts==1);
    startFake();fakeAgent=TRUE;optionsTick();finishHelper();
    VERIFY(fakeEnds==1 && fakeStarts==2 && fakeService==SERVICE_RUNNING);
    fakeAgent=FALSE;startFake();fakeRestartFail=TRUE;command(LOGI_TOGGLE);finishHelper();
    VERIFY(fakeService==SERVICE_STOPPED && wcsstr(status,L"恢复失败"));
    fakeRestartFail=FALSE;fakeService=SERVICE_RUNNING;startFake();
    HANDLE h=NULL;
    VERIFY(DuplicateHandle(GetCurrentProcess(),logiSession.helper,GetCurrentProcess(),&h,SYNCHRONIZE,FALSE,0));
    command(EXITAPP);
    VERIFY(WaitForSingleObject(h,3000)==WAIT_OBJECT_0 && fakeService==SERVICE_RUNNING && fakeStarts==4);
    VERIFY(readAutoDisable());
    CloseHandle(h);
    FILE *log=fopen("devices.txt","a");VERIFY(log);
    fprintf(log,"PASS saved preference, startup retry, uncheck, UAC cancellation, unrelated setting preserved, simulated Options+ stopped, denied, cancelled, fallback, checked menu, reactivation, restore failure and exit recovery\n");fclose(log);
}
static void CALLBACK run(HWND w,UINT msg,UINT_PTR id,DWORD time){
    (void)w;(void)msg;(void)time;KillTimer(NULL,id);
    VERIFY(testing);
    testing=FALSE;scan();testing=TRUE;
    int n=0;
    for(int d=1;d<SLOTS;d++)if(dev[d].handle)n++;
    FILE *report=fopen("devices.txt","w");
    VERIFY(report);
    fprintf(report,"Windows mouse interfaces: %d\n",n);
    fprintf(report,"Logitech matching channels: %d\n",channelCount);
    fprintf(report,"Auxiliary button collections: %d\n",nAux);
    if(channelCount)VERIFY(logiListen());
    // Repeated refresh calls used to trigger DEVNOTIFY -> scan -> refresh forever.
    testing=FALSE;
    int arrivals=0,duplicates=0;MSG event;
    for(int pass=0;pass<8;pass++){
        rawRegistration();VERIFY(rawOK);Sleep(40);
        PeekMessageW(&event,window,0,0,PM_NOREMOVE);
        while(PeekMessageW(&event,window,WM_INPUT_DEVICE_CHANGE,WM_INPUT_DEVICE_CHANGE,PM_REMOVE)){
            if(pass)duplicates++;else arrivals++;
            DispatchMessageW(&event);
        }
    }
    testing=TRUE;
    fprintf(report,"8 input refreshes: %d initial notifications, %d repeats\n",arrivals,duplicates);
    VERIFY(!duplicates && !KillTimer(window,4));
    fclose(report);
    ZeroMemory(dev,sizeof dev);
    ZeroMemory(ext,sizeof ext);
    selectMouse(0);shown=0;update(L"");
    dropdown(0);command(STYLE0+3);command(KEYCMD+2);command(PAIR);
    VERIFY(!selected && drawer<0 && shape[0]==0 && !saveProfile(0,map));
    VERIFY(!IsWindowEnabled(child[STYLE0]) && !IsWindowEnabled(child[LINK0+1]));
    for(int d=1;d<=2;d++){
        dev[d].handle=(HANDLE)(INT_PTR)d;
        profileKey(d==1?L"First mouse":L"Second mouse",dev[d].key);
        wsprintfW(dev[d].name,L"模拟鼠标 %d · #%s",d,dev[d].key+12);
        VERIFY(WritePrivateProfileStringW(L"layouts",styleKey(d),NULL,styleFile));
        loadStyle(d);
    }
    VERIFY(WritePrivateProfileStringW(L"view",L"device",L"shared",styleFile));
    restoreSelection();update(L"");VERIFY(selected==1 && shown==1);
    dev[2].handle=NULL;dropdown(0);dropdown(1);VERIFY(selected==1);
    dev[2].handle=(HANDLE)(INT_PTR)2;
    VERIFY(home() && IsWindowVisible(child[LINK0+1]) && !IsWindowVisible(child[LEARN]) && shape[0]==0);
    verifyLayoutRow(TRUE);screenshot(L"start.bmp");
    VERIFY(IsWindowVisible(actionList) && IsWindowVisible(searchBox) && !IsWindowVisible(closePanel));
    VERIFY(settingIndex(EXITAPP)>=0 && settingIndex(PAUSE)>=0 && settingIndex(LOGI_TOGGLE)>=0);
    VERIFY(settingIndex(LOGI_ACCESS)>=0);
    SetWindowTextW(searchBox,L"罗技");VERIFY(rowCount==1 && !rows[0].code);
    SetWindowTextW(searchBox,L"Options+");VERIFY(rowCount==2 && settingIndex(LOGI_TOGGLE)>=0 && settingIndex(LOGI_ACCESS)>=0);
    SetWindowTextW(searchBox,L"滚轮");VERIFY(rowCount==1 && rows[0].code==PAGE_WHEEL);
    clickSetting(PAGE_WHEEL);VERIFY(settingsPage==PAGE_WHEEL && settingIndex(WHEEL_UP)>=0);
    clickSetting(THUMB_LEFT);VERIFY(dev[1].wheelFlip==2 && !dev[2].wheelFlip && !settingsPage);
    clickSetting(PAGE_WHEEL);clickSetting(THUMB_RIGHT);VERIFY(!dev[1].wheelFlip);
    clickSetting(PAUSE);VERIFY(paused);clickSetting(PAUSE);VERIFY(!paused);
    SetWindowTextW(searchBox,L"没有此设置");VERIFY(rowCount==1 && !rows[0].code);
    SetWindowTextW(searchBox,L"");
    clickSetting(PAGE_LAYOUT);screenshot(L"styles.bmp");dropdown(2);
    VERIFY(!settingsPage && settingIndex(PAGE_WHEEL)>=0);dropdown(1);
    if(!testOnly)command(TEST);
    verifyLayoutRow(FALSE);VERIFY(!IsWindowEnabled(actionList));screenshot(L"idle.bmp");
    checkAliases();
    input(2,RI_MOUSE_RIGHT_BUTTON_DOWN,0,FALSE);VERIFY(!dev[2].meter.pressed);
    input(2,RI_MOUSE_RIGHT_BUTTON_DOWN,0,TRUE);input(2,RI_MOUSE_RIGHT_BUTTON_UP,0,FALSE);
    VERIFY(shown==2 && dev[2].meter.completed==8);
    for(int b=0;b<5;b++){
        input(1,1<<(2*b),0,TRUE);input(1,2<<(2*b),0,TRUE);
    }
    for(int d=0;d<4;d++)input(1,d<2?RI_MOUSE_WHEEL:RI_MOUSE_HWHEEL,(d==0 || d==3)?120:-120,TRUE);
    VERIFY(dev[1].meter.completed==(1u<<KEYS)-1);
    ZeroMemory(dev[1].meter.flash,sizeof dev[1].meter.flash);
    screenshot(L"complete.bmp");
    command(CLEAR);
    input(1,RI_MOUSE_LEFT_BUTTON_DOWN,0,TRUE);
    input(1,RI_MOUSE_LEFT_BUTTON_UP,0,TRUE);
    input(1,RI_MOUSE_BUTTON_5_DOWN,0,TRUE);
    input(1,RI_MOUSE_BUTTON_5_UP,0,TRUE);
    input(1,RI_MOUSE_WHEEL,120,TRUE);
    ZeroMemory(dev[1].meter.flash,sizeof dev[1].meter.flash);
    input(1,RI_MOUSE_BUTTON_4_DOWN,0,TRUE);
    VERIFY(selected==1 && shown==1 && dev[1].meter.pressed==1);
    screenshot(L"meter.bmp");
    input(1,RI_MOUSE_BUTTON_4_UP,0,TRUE);command(CLEAR);
    VERIFY(!dev[1].meter.completed && !dev[1].meter.pressed && dev[2].meter.completed==8);
    dev[1].logiPid=0xc52b;dev[2].logiPid=0xc548;active=1;
    BYTE reportA[20]={0x11,1,0x0a,0,0,0x53};
    logiEvent(1,reportA,20,TRUE);VERIFY(dev[1].meter.pressed==1 && shown==1);
    VERIFY(logiAlias(0,TRUE) && dev[1].meter.pressed==1 && !dev[1].meter.completed);
    reportA[7]=0x56;
    logiEvent(1,reportA,20,TRUE);VERIFY(dev[1].meter.pressed==3);
    reportA[5]=reportA[7]=0;reportA[2]=9;
    logiEvent(1,reportA,20,TRUE);VERIFY(dev[1].meter.pressed==3);
    reportA[2]=10;logiEvent(1,reportA,20,TRUE);
    VERIFY(!dev[1].meter.pressed && dev[1].meter.completed==3);
    command(CLEAR);
    reportA[5]=0x5b;logiEvent(1,reportA,20,TRUE);
    VERIFY(dev[1].meter.pressed==64 && !(dev[1].meter.completed&4));
    reportA[5]=0;logiEvent(1,reportA,20,TRUE);
    VERIFY(dev[1].meter.pressed==0 && dev[1].meter.completed==64);
    ZeroMemory(dev[1].meter.flash,sizeof dev[1].meter.flash);
    reportA[5]=0x5d;logiEvent(1,reportA,20,TRUE);
    VERIFY(dev[1].meter.pressed==128 && (dev[1].meter.completed&64));
    screenshot(L"tilt.bmp");
    reportA[5]=0;logiEvent(1,reportA,20,TRUE);
    VERIFY(!dev[1].meter.pressed && dev[1].meter.completed==192);
    command(CLEAR);
    VERIFY(!horizontalMessage(WM_MOUSEHWHEEL,MAKEWPARAM(0,120),FALSE));
    VERIFY(!horizontalMessage(WM_MOUSEHWHEEL,0,TRUE));
    VERIFY(!horizontalMessage(WM_HSCROLL,SB_ENDSCROLL,TRUE));
    VERIFY(horizontalMessage(WM_MOUSEHWHEEL,MAKEWPARAM(0,(WORD)-120),TRUE) && dev[1].meter.completed==64);
    VERIFY(horizontalMessage(WM_MOUSEHWHEEL,MAKEWPARAM(0,30),TRUE) && dev[1].meter.completed==192);
    command(CLEAR);
    VERIFY(horizontalMessage(WM_HSCROLL,SB_LINELEFT,TRUE) && dev[1].meter.completed==64);
    VERIFY(horizontalMessage(WM_HSCROLL,SB_LINERIGHT,TRUE) && dev[1].meter.completed==192);
    command(CLEAR);until=GetTickCount64()+5000;
    reportA[5]=0x5b;logiEvent(1,reportA,20,FALSE);VERIFY(detected==6 && !until);
    reportA[5]=0;logiEvent(1,reportA,20,FALSE);
    until=GetTickCount64()+5000;
    VERIFY(horizontalMessage(WM_MOUSEHWHEEL,MAKEWPARAM(0,120),FALSE) && detected==7 && !until);
    detected=-1;
    VERIFY(aliasFor('C',TRUE,FALSE,FALSE)==-1 && aliasFor('V',TRUE,FALSE,FALSE)==-1);
    VERIFY(aliasFor('C',TRUE,FALSE,TRUE)==1 && aliasFor('V',TRUE,FALSE,TRUE)==0);
    VERIFY(aliasFor(VK_BROWSER_BACK,FALSE,FALSE,TRUE)==0 && aliasFor(VK_RIGHT,FALSE,TRUE,TRUE)==1);
    command(CLEAR);active=2;
    VERIFY(!logiAlias(1,FALSE) && logiAlias(1,TRUE));
    VERIFY(shown==2 && dev[2].meter.completed==10 && !dev[1].meter.completed);
    active=1;selectMouse(1);shown=1;
    command(TEST);VERIFY(!testOnly && selected==1);
    homePress(RIGHT_TEST);VERIFY(drawer<0 && record<0);
    command(KEYCMD+RIGHT_TEST);VERIFY(drawer<0 && record<0);
    command(PAIR);VERIFY(dev[1].own && map[0]==256+'C');
    command(CLEAR);
    input(1,RI_MOUSE_BUTTON_5_DOWN,0,TRUE);input(1,RI_MOUSE_BUTTON_5_UP,0,TRUE);
    ZeroMemory(dev[1].meter.flash,sizeof dev[1].meter.flash);
    input(1,RI_MOUSE_BUTTON_4_DOWN,0,TRUE);
    screenshot(L"mapped.bmp");input(1,RI_MOUSE_BUTTON_4_UP,0,TRUE);
    VERIFY(!testOnly && IsWindowVisible(child[CLEAR]));
    verifyLayoutRow(TRUE);
    SendMessageW(child[STYLE0+1],BM_CLICK,0,0);verifyLayoutRow(FALSE);
    VERIFY(shape[1]==1);
    SendMessageW(child[STYLE0+3],BM_CLICK,0,0);command(STYLE0+2);
    VERIFY(shape[1]==1);command(CLEAR);
    for(int pass=0;pass<2;pass++){
        for(int j=0;j<10;j++){
            input(0,RI_MOUSE_MIDDLE_BUTTON_DOWN,0,TRUE);input(0,RI_MOUSE_MIDDLE_BUTTON_UP,0,TRUE);
            VERIFY(shown==1 && selected==1 && shape[shown]==1 && map[0]==256+'C' && unknown.flash[2]);
            VERIFY(!dev[1].meter.pressed && !dev[1].meter.completed);
        }
        input(1,RI_MOUSE_MIDDLE_BUTTON_DOWN,0,TRUE);input(0,RI_MOUSE_MIDDLE_BUTTON_UP,0,TRUE);
        VERIFY(!dev[1].meter.pressed && dev[1].meter.completed==4 && selected==1);
        command(TEST);command(CLEAR);
    }
    command(KEYCMD+2);input(0,RI_MOUSE_MIDDLE_BUTTON_DOWN,0,TRUE);
    VERIFY(drawer==2 && selected==1 && shown==1);hidePanel();
    command(STYLE_MENU);
    command(CLEAR);
    input(1,RI_MOUSE_BUTTON_4_DOWN,0,TRUE);VERIFY(dev[1].meter.pressed==1);
    input(1,RI_MOUSE_BUTTON_4_UP,0,TRUE);VERIFY(dev[1].meter.completed==1);
    input(1,RI_MOUSE_HWHEEL,-120,TRUE);VERIFY(dev[1].meter.completed==65);
    pressedKey=1;input(2,RI_MOUSE_LEFT_BUTTON_DOWN,0,TRUE);VERIFY(selected==1 && shown==1);pressedKey=-1;
    command(TEST);VERIFY(testOnly && hitHome((POINT){hx(188),hy(268)})<0);
    command(TEST);command(CLEAR);VERIFY(home() && !dev[1].meter.completed && map[0]==256+'C');
    VERIFY(home() && selected==1);
    for(int k=0;k<4;k++){
        changeLayout(STYLE_MENU+k);VERIFY(shape[1]==k);
        shape[1]=-1;loadStyle(1);VERIFY(shape[1]==k && map[0]==256+'C');
        const int counts[]={0,1,2,8};VERIFY(slotCount()==counts[k]);
        for(int i=0;i<4;i++){
            POINT p=pin(i);
            VERIFY(hitHome((POINT){hx(p.x),hy(p.y)})==i);
        }
        for(int j=0;j<slotCount();j++){
            POINT p=slotPoint(j);VERIFY(hitHome((POINT){hx(p.x),hy(p.y)})!=PLUS_LINK+j);
        }
        VERIFY(hitHome((POINT){hx(pin(LEFT_TEST).x),hy(pin(LEFT_TEST).y)})==LEFT_TEST);
        for(int i=0;i<4;i++)VERIFY(hitHome((POINT){hx(arrows[i].x),hy(arrows[i].y)})==4+i);
        VERIFY(hitHome((POINT){hx(254),hy(377)})==-1);
        if(k==1)screenshot(L"classic.bmp");
        if(k==2)screenshot(L"ergo.bmp");
        if(k==3)screenshot(L"multi.bmp");
    }
    VERIFY(WritePrivateProfileStringW(L"view",L"device",dev[1].key,styleFile));pickDevice(2);restoreSelection();VERIFY(selected==1);
    dropdown(2);VERIFY(selected==2 && !shape[2]);verifyLayoutRow(TRUE);
    SendMessageW(child[STYLE0],BM_CLICK,0,0);verifyLayoutRow(FALSE);
    loadStyle(2);update(L"");verifyLayoutRow(FALSE);
    changeLayout(0);VERIFY(shape[2]==0);
    changeLayout(MODEL_MENU+G305);VERIFY(model[2]==G305);
    changeLayout(STYLE_MENU);VERIFY(!model[2] && !shape[2]);
    dropdown(1);VERIFY(selected==1 && shape[1]==3);verifyLayoutRow(FALSE);
    command(TEST);command(STYLE_MENU);command(MODEL_MENU+M720);
    VERIFY(shape[1]==3);command(TEST);
    FILE *layoutReport=fopen("devices.txt","a");VERIFY(layoutReport);
    fputs("PASS sidebar: search, wheel direction, pause/resume, device switch and return to settings\n",layoutReport);
    fputs("PASS layout row: first choice, hidden clicks, dropdown, per-device reload, menu, cancel and test lock\n",layoutReport);
    fclose(layoutReport);
    command(STYLE_MENU+2);command(KEYCMD+1);VERIFY(drawer==1);screenshot(L"drawer.bmp");hidePanel();
    command(STYLE_MENU);LPARAM thumb=MAKELPARAM(hx(pin(1).x),hy(pin(1).y));
    simulatedChoice=VK_F6+1;
    SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,thumb);
    SendMessageW(window,WM_LBUTTONUP,0,thumb);
    VERIFY(map[1]==VK_F6 && map[0]==256+'C');
    simulatedChoice=20001;SendMessageW(child[LINK0+1],BM_CLICK,0,0);
    VERIFY(record==1);
    capture(VK_F7);
    VERIFY(map[1]==VK_F7 && record==-1);
    simulatedChoice=20001;command(LINK0+1);VERIFY(record==1);
    testModifier=VK_CONTROL;capture(VK_F7);testModifier=0;
    VERIFY(map[1]==256+VK_F7 && record==-1);
    simulatedChoice=1;command(LINK0+1);VERIFY(!map[1]);command(PAIR);
    for(int i=0;i<4;i++){
        POINT p=arrows[i];LPARAM pos=MAKELPARAM(hx(p.x),hy(p.y));
        VERIFY(hitHome((POINT){hx(p.x),hy(p.y)})==4+i);
        simulatedChoice=VK_F5+i+1;
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,pos);SendMessageW(window,WM_LBUTTONUP,0,pos);
        VERIFY(home() && map[4+i]==(unsigned)(VK_F5+i));
    }
    setHover(6);screenshot(L"wheel.bmp");setHover(-1);
    for(int i=4;i<8;i++)save(i,0);
    command(STYLE_MENU);VERIFY(home() && !shape[1]);
    selectMouse(2);save(0,VK_F9);
    loadProfile(1);loadProfile(2);
    VERIFY(dev[2].vals[0]==VK_F9 && dev[1].vals[0]==256+'C' && dev[0].vals[0]==0);
    unsigned legacy[COUNT]={VK_F9,RIGHT,0,BLOCK,0,0,VK_F8,0};
    profilePath(2);VERIFY(config(legacy,TRUE));loadProfile(2);selectMouse(2);rebuild();
    VERIFY(dev[2].own && map[0]==VK_F9 && map[1]==RIGHT && !map[RIGHT_TEST] && map[6]==VK_F8);
    VERIFY(!(mask&(1u<<RIGHT_TEST)) && !saveProfile(2,legacy));
    unsigned defaults[COUNT]={0};
    VERIFY(saveProfile(2,defaults) && dev[2].own && map[0]==0 && dev[1].vals[0]==256+'C');
    command(PAUSE);VERIFY(paused);command(PAUSE);VERIFY(!paused);
    // Additional inputs never change a standard mouse mapping.
    selectMouse(1);if(!testOnly)command(TEST);command(CLEAR);
    dev[1].declared=3;dev[1].observed=0;
    VERIFY(!presentSwitch(0) && !presentSwitch(1));
    input(1,RI_MOUSE_BUTTON_4_DOWN,0,TRUE);input(1,RI_MOUSE_BUTTON_4_UP,0,TRUE);
    VERIFY(presentSwitch(0) && !presentSwitch(1));
    dev[1].declared=5;command(CLEAR);
    rawExtra(1,31,TRUE);rawExtra(1,0,TRUE);
    rawExtra(1,32,FALSE);rawExtra(1,0,FALSE);
    VERIFY(ext[1].layout.n==0);
    rawExtra(1,32,TRUE);rawExtra(1,0,TRUE);VERIFY(testOnly && !pendingSource && !ext[1].layout.n);
    command(LEARN);VERIFY(learning);
    rawExtra(1,32,TRUE);rawExtra(1,32,TRUE);
    VERIFY(learning && pendingSource==(RAWKEY|6) && !ext[1].layout.n);
    clickPad(254,342,FALSE);
    VERIFY(!learning && ext[1].layout.n==1 && dev[1].meter.pressed==(1u<<KEYS));
    rawExtra(1,0,TRUE);rawExtra(1,32,TRUE);rawExtra(1,0,TRUE);
    VERIFY(ext[1].layout.n==1 && !dev[1].meter.pressed);
    BYTE extraReport[20]={0x11,2,0x0a,0,0,0xc3};
    logiEvent(1,extraReport,20,TRUE);extraReport[5]=0;logiEvent(1,extraReport,20,TRUE);
    clickPad(220,342,FALSE);VERIFY(findSource(1,LOGIKEY|0xc3)==1);
    Aux mock={0};mock.device=1;mock.salt=20;
    USAGE buttons[2]={7,8};auxButtons(&mock,3,buttons,1,TRUE);clickPad(288,342,FALSE);
    auxButtons(&mock,3,buttons,2,TRUE);clickPad(220,370,FALSE);
    VERIFY(ext[1].layout.n==4 && dev[1].meter.pressed==(12u<<KEYS));
    auxButtons(&mock,3,buttons,0,TRUE);
    VERIFY(!dev[1].meter.pressed && (dev[1].meter.completed>>KEYS)==15);
    ZeroMemory(dev[1].meter.flash,sizeof dev[1].meter.flash);
    rawExtra(1,64,TRUE);clickPad(254,370,FALSE);screenshot(L"learn.bmp");rawExtra(1,0,TRUE);
    if(testOnly)command(TEST);VERIFY(home() && focusExtra==4);
    setExtra(0,256+'C',FALSE);setExtra(1,VK_F5,FALSE);
    VERIFY(extraRaw && extraLogi && ext[1].layout.n==5);
    screenshot(L"extras.bmp");
    loadLayout(1);VERIFY(ext[1].layout.n==5 && ext[1].layout.items[0].op==256+'C' && !ext[2].layout.n);
    rawExtra(1,32,FALSE);VERIFY(mockOutput==256+'C');
    mockOutput=0;rawExtra(1,32,FALSE);VERIFY(mockOutput==0);
    rawExtra(1,0,FALSE);
    command(PAUSE);rawExtra(1,32,FALSE);rawExtra(1,0,FALSE);VERIFY(mockOutput==0);
    command(PAUSE);
    extraReport[5]=0xc3;logiEvent(1,extraReport,20,FALSE);VERIFY(mockOutput==VK_F5);
    extraReport[5]=0;logiEvent(1,extraReport,20,FALSE);mockOutput=0;
    VERIFY(dev[1].vals[0]==256+'C' && !dev[0].vals[0]);
    VERIFY(!chordAllowed('K') && !chordAllowed('C'+256) && chordAllowed(256+512+VK_F6));
    VERIFY(chordAllowed(VK_F13) && !chordAllowed(VK_F12));
    VERIFY(!testOnly);rawExtra(2,32,TRUE);rawExtra(2,0,TRUE);clickPad(190,342,FALSE);
    VERIFY(shown==2 && ext[2].layout.n==1 && findSource(2,RAWKEY|6)==0);
    for(int j=6;j<21;j++){
        rawExtra(2,1u<<j,TRUE);
        clickPad(190+((j-5)%4)*40,342+((j-5)/4)*21,FALSE);
        VERIFY(!pendingSource);
    }
    rawExtra(2,0,TRUE);VERIFY(ext[2].layout.n==EXTRA_MAX);
    screenshot(L"full.bmp");
    ZeroMemory(dev[2].meter.flash,sizeof dev[2].meter.flash);
    command(EDITLAY);VERIFY(arranging);
    SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,badgeCentre(15));VERIFY(drag==15);
    UpdateWindow(window);
    HDC firstGraphic=graphic;VERIFY(firstGraphic);
    ULONGLONG start=GetTickCount64();
    for(int x=0;x<100;x++){
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(px(100+x*3),px(355)));
        UpdateWindow(window);VERIFY(graphic==firstGraphic);
    }
    GdiFlush();
    report=fopen("devices.txt","a");VERIFY(report);
    fprintf(report,"16 keys, 100 synchronous drag paints in %llu ms\n",GetTickCount64()-start);fclose(report);
    endDrag(FALSE);command(LEARN);VERIFY(!arranging);
    requestPlacement(2,RAWKEY|25);VERIFY(!pendingSource && ext[2].layout.n==EXTRA_MAX);
    command(EDITLAY);command(RESET);command(EDITLAY);
    VERIFY(ext[1].layout.n==5);
    if(testOnly)command(TEST);command(LEARN);VERIFY(learning && home());
    VERIFY(learnChord(VK_ESCAPE,TRUE) && !learning);
    VERIFY(!learnChord(VK_F13,TRUE));
    if(!testOnly)command(TEST);Layout temp=ext[1].layout;
    ext[1].layout.items[5]=(Binding){HOTKEYSRC|VK_F13,256+'V'};ext[1].layout.n=6;
    syncExtras();VERIFY(ext[1].hot==32);
    extraHotkey(HOT_BASE+EXTRA_MAX+5,TRUE);
    VERIFY(shown==1 && (dev[1].meter.completed&(1u<<(KEYS+5))) && !mockOutput);
    if(testOnly)command(TEST);
    extraHotkey(HOT_BASE+EXTRA_MAX+5,FALSE);fireHotkey();VERIFY(mockOutput==256+'V');
    ext[1].layout=temp;syncExtras();VERIFY(!ext[1].hot);
    command(EDITLAY);command(RESET);command(EDITLAY);
    checkLayout();
    dropdown(0);VERIFY(selected==1);dropdown(2);VERIFY(selected==2);
    dropdown(1);VERIFY(selected==1);command(STYLE_MENU+3);
    command(LEARN);VERIFY(home() && learning);rawExtra(1,1u<<14,TRUE);rawExtra(1,0,TRUE);
    VERIFY(hitHome((POINT){hx(212),hy(322)})==PLUS_LINK+7 && ext[1].layout.n==5);
    clickPad(212,322,FALSE);
    VERIFY(ext[1].layout.n==6 && ext[1].layout.badges[5].x==212 && !learning);
    VERIFY(hitHome((POINT){hx(212),hy(322)})==KEYS+5);
    simulatedChoice=VK_F9+1;clickPad(212,322,TRUE);
    VERIFY(ext[1].layout.items[5].op==VK_F9);
    screenshot(L"learned.bmp");command(EDITLAY);VERIFY(arranging && home());command(LEARN);VERIFY(!arranging);command(STYLE_MENU);
    
    checkPlacement();
    checkThumbWheel();checkM720();checkMaster3S();
    detachKeys(2);
    checkOptions();
    VERIFY(quitting);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int mode){
    if(!wcsstr(GetCommandLineW(),L"--preview"))return 91;
    SetTimer(NULL,0,350,run);
    return AppMain(inst,prev,args,mode);
}
