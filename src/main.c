#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <string.h>
#include <stddef.h>
#include "engine.h"
#include "actions.h"
#define TITLE L"轻键 MouseLite"
#define CLS L"MouseLite.Controller.94B2"
#define TRAY (WM_APP+1)
#define OPEN (WM_APP+2)
#define WIDTH 1192
#define HEIGHT 802
#define INK RGB(34,35,39)
#define MUTED RGB(99,100,110)
#define LINE RGB(233,232,237)
#define BG RGB(250,250,251)
#define WHITE RGB(255,255,255)
#define BLUE RGB(121,75,241)
#define TINT RGB(240,234,255)
enum {CLEAR=1,DETECT,PAUSE,PAIR,RESET,HIDE,EXITAPP,AUTO,DEVICE,TEST,LEARN,EDITLAY,RENAME_MOUSE,
      LOGI_TOGGLE,LOGI_FORGET,LOGI_ACCESS,STYLE0,LINK0=STYLE0+4,EXTBTN=LINK0+3,LAST=EXTBTN,SEARCH=40,RESULTS,CLOSE_PANEL,EXTRA_LINK=50,PLUS_LINK,WHEEL_UP=80,WHEEL_DOWN,THUMB_RIGHT,THUMB_LEFT,KEYCMD=100};
static NOTIFYICONDATAW ni;
static WCHAR path[MAX_PATH+50],tmp[MAX_PATH+50],status[180];
static LPCWSTR names[]={L"后退按钮",L"前进按钮",L"中键",L"右键",L"向上滚动",L"向下滚动",L"滚轮左拨",L"滚轮右拨"};
static int dpi=96,record=-1,focusRow=-1;
static BOOL holdMode,autoRun,trayOK,testing,quitting;
static UINT restart;
static HBRUSH bg;
static HFONT title,font,small,bold;
static HWND child[LAST+1];
static void loadStyle(int d);
static void renameMouse(void);
static int px(int v){return MulDiv(v,dpi,96);}
static BOOL config(unsigned *vals,BOOL write) {
    DWORD size=sizeof(map),done=0;
    HANDLE f=CreateFileW(write?tmp:path,write?GENERIC_WRITE:GENERIC_READ,0,NULL,
                        write?CREATE_ALWAYS:OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok=write?WriteFile(f,vals,size,&done,NULL):
        (GetFileSize(f,NULL)==size && ReadFile(f,vals,size,&done,NULL));
    CloseHandle(f);
    if(!ok || done!=size) return FALSE;
    if(write) return MoveFileExW(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    // Keep the legacy eight-slot file format, ignoring old right-button actions.
    vals[RIGHT_TEST]=0;
    for(int i=0;i<COUNT;i++) if(!valid(vals[i],i)) return FALSE;
    return TRUE;
}
enum { PANEL_X=816, PANEL_W=WIDTH-PANEL_X, PAGE_LAYOUT=400, PAGE_WHEEL };
static int canvasX(void){return PANEL_X/2;}
static int pressedKey=-1;
static BOOL rightPress;
static int hitHome(POINT pt);
#include "devices.h"
static BOOL startup(BOOL change) {
    if(testing)return FALSE;
    LPCWSTR key=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    WCHAR exe[MAX_PATH+1],cmd[MAX_PATH+32],old[MAX_PATH+32]={0};
    if(GetModuleFileNameW(NULL,exe,MAX_PATH)>=MAX_PATH)return FALSE;
    wsprintfW(cmd,L"\"%s\" --tray",exe);
    HKEY k;
    if(RegOpenKeyExW(HKEY_CURRENT_USER,key,0,change?KEY_SET_VALUE:KEY_QUERY_VALUE,&k))return FALSE;
    LONG res;
    if(change)res=autoRun?RegDeleteValueW(k,L"MouseLite"):
            RegSetValueExW(k,L"MouseLite",0,REG_SZ,(BYTE*)cmd,(lstrlenW(cmd)+1)*sizeof(WCHAR));
    else {
        DWORD n=sizeof(old)-2;
        res=RegQueryValueExW(k,L"MouseLite",NULL,NULL,(BYTE*)old,&n);
        if(lstrcmpiW(old,cmd))res=1;
    }
    RegCloseKey(k);return !res;
}
static void tray(DWORD op) {
    if(testing)return;
    lstrcpyW(ni.szTip,paused?TITLE L" · 已暂停":TITLE L" · 单击设置，右键退出");
    trayOK=Shell_NotifyIconW(op,&ni);
    if(!trayOK && op==NIM_MODIFY)trayOK=Shell_NotifyIconW(NIM_ADD,&ni);
}
static BOOL refresh(void) {
    BOOL on=testOnly || testSwallowed || (until && GetTickCount64()<until);
    rawRegistration();
    if(anyDown() || countPending || (!paused && mask))on=TRUE;
    if(!on && hook) {UnhookWindowsHookEx(hook); hook=NULL;}
    if(on && !hook && !testing)hook=SetWindowsHookExW(WH_MOUSE_LL,mouse,GetModuleHandleW(NULL),0);
    return !on || hook || testing;
}
#include "learn-ui.h"
#include "options.h"
#include "home.h"
#include "gesture.h"
static void caption(int id,LPCWSTR text){
    WCHAR old[160];GetWindowTextW(child[id],old,ARRAYSIZE(old));
    if(lstrcmpW(old,text))SetWindowTextW(child[id],text);
}
static void hint(LPCWSTR message){
    lstrcpynW(status,message,ARRAYSIZE(status));
    RECT r={0,px(750),px(WIDTH),px(HEIGHT)};InvalidateRect(window,&r,FALSE);
}
static HWND searchBox,actionList,closePanel;
static int settingsPage;
static void resetPanel(void);
static void syncPanel(void);
static void openPanel(int i);
static void placeControls(void);
static void hidePanel(void){
    drawer=-1;settingsPage=0;
    resetPanel();SetFocus(window);placeControls();
    RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
static void update(LPCWSTR message) {
    gestureSync();
    if(shown!=selected)hidePanel();
    if(!testing && !rawOK && split)message=L"无法区分鼠标，已暂停依赖设备识别的映射。请重新启动轻键。";
    lstrcpynW(status,message,ARRAYSIZE(status));
    caption(DEVICE,selected?deviceName(selected):L"未检测到鼠标");
    BOOL front=!arranging;
    homeHover=pressedKey=-1;
    shown=selected;
    placeControls();
    if(front && selected && !testing && lstrcmpW(styleKey(selected),lastSelection)){
        if(WritePrivateProfileStringW(L"view",L"device",styleKey(selected),styleFile))lstrcpyW(lastSelection,styleKey(selected));
    }
    BOOL offer=offerLayouts();
    for(int j=STYLE0;j<=LAST;j++){
        BOOL show=j<LINK0?offer:front;
        EnableWindow(child[j],show && selected && !testOnly);
        visible(j,show);
    }
    caption(TEST,testOnly?L"恢复编辑":L"仅测试");
    syncPanel();
    int locked[]={DEVICE,CLEAR,TEST};
    for(unsigned j=0;j<ARRAYSIZE(locked);j++)EnableWindow(child[locked[j]],!arranging);
    int tools[]={PAIR,RESET,EDITLAY,LEARN};
    for(unsigned j=0;j<ARRAYSIZE(tools);j++)visible(tools[j],!front);
    EnableWindow(child[EDITLAY],ext[selected].layout.n!=0);
    if((testOnly || learning || until) && GetForegroundWindow()==window && GetFocus()!=window)SetFocus(window);
    RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
static void cancel(void) {
    stopLearn();record=-1;focusRow=-1;until=0;KillTimer(window,1);refresh();
}
static void save(int i,unsigned a) {
    unsigned v[COUNT];memcpy(v,map,sizeof map);
    cancel();
    if(i==-2)ZeroMemory(v,sizeof v);
    else if(i==-1){v[0]=256+'C';v[1]=256+'V';}
    else if(valid(a,i)) {v[i]=a;focusRow=i;}
    else {update(L"这个按键无法录制，请换一个键。");return;}
    expire(TRUE);
    if(!saveProfile(selected,v)) {update(L"配置写入失败，原设置已保留。");return;}
    releaseAll();
    if(!refresh()) {paused=TRUE;tray(NIM_MODIFY);update(L"设置已保存，但无法启动鼠标监听。请尝试恢复映射。");return;}
    update(paused?L"已保存。点击「恢复映射」后生效。":i==-2?L"当前配置已恢复系统默认。":L"已为这只鼠标单独保存，不影响其他鼠标。");
}
static void toggle(void) {
    cancel();expire(TRUE);releaseAll();paused=!paused;
    for(int d=1;d<SLOTS;d++)if(dev[d].logiPid)resetLogi(d);
    if(!refresh()) {paused=TRUE;update(L"无法启动鼠标监听，请重新打开轻键。");}
    else update(paused?L"映射已暂停，鼠标暂时使用系统默认操作。":L"已恢复按键映射。");
    syncExtras();rawRegistration();
    tray(NIM_MODIFY);
}
static void capture(UINT v) {
    if(v==VK_ESCAPE){cancel();update(L"已取消录制。");return;}
    if(v==VK_CONTROL || v==VK_MENU || v==VK_SHIFT || v==VK_LWIN || v==VK_RWIN)return;
    if(holdMode)v|=HOLD;
    else {
        if(GetKeyState(VK_CONTROL)<0)v|=256;
        if(GetKeyState(VK_MENU)<0)v|=512;
        if(GetKeyState(VK_SHIFT)<0)v|=1024;
        if(GetKeyState(VK_LWIN)<0 || GetKeyState(VK_RWIN)<0)v|=2048;
    }
    if(record>=COUNT){int j=record-COUNT;cancel();setExtra(j,v,FALSE);}
    else save(record,v);
}
static void show(void) {
    ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);
}
static void applyChoice(int i,int x){
    BOOL extKey=i>=COUNT;
    if(x==20003 && extKey){setExtra(i-COUNT,0,TRUE);return;}
    if(x==20004 && extKey){renameExtra(i-COUNT);return;}
    if(x>=20001) {
        record=focusRow=i;holdMode=x==20002;
        SetFocus(window);SetTimer(window,1,15000,NULL);
        update(holdMode?L"按一个键。按住鼠标键时保持按下，松开时释放。":L"请按单键或组合键，例如 Ctrl + Shift + V。Esc 取消。");
    } else if(x && extKey)setExtra(i-COUNT,(unsigned)x-1,FALSE);
    else if(x)save(i,(unsigned)x-1);
}
static void command(int id) {
    if(quitting)return;
    if(id>=STYLE0 && id<LINK0 && !offerLayouts())return;
    if(id>=MODEL_MENU && id<STYLE_MENU+4 && (testOnly || arranging))return;
    if(id==EXITAPP){
        quitting=TRUE;
        ShowWindow(window,SW_HIDE);
        DestroyWindow(window);
        return;
    }
    if(drawer>=0 || settingsPage)hidePanel();
    BOOL wasDetect=until!=0,wasLearning=learning;
    int old=record;cancel();
    if(wasLearning && id==EXTBTN){update(L"已取消学习。");return;}
    if(arranging && id==HIDE)endDrag(FALSE);
    else if(arranging || id==EDITLAY){editCommand(id);return;}

    if(!selected && (id>=STYLE0 || id==PAIR || id==RESET || id==LEARN || id==DETECT)){
        update(L"请先连接鼠标。");return;
    }
    if(id>=MODEL_MENU && id<MODEL_MENU+MODEL_COUNT){usePreset(id-MODEL_MENU);return;}
    if(id>=WHEEL_UP && id<=THUMB_LEFT){setWheelDirection(id);return;}
    if(id>=STYLE0 && id<LINK0){chooseStyle(id-STYLE0);return;}
    if(id>=STYLE_MENU && id<STYLE_MENU+4){chooseStyle(id-STYLE_MENU);return;}
    if(id>=LINK0 && id<=LAST && home()){if(wasLearning || old>=0 || wasDetect)update(L"已结束上一次操作。");homePress(id==EXTBTN?EXTRA_LINK:id-LINK0);return;}
    if(id>=KEYCMD && id<KEYCMD+COUNT+EXTRA_MAX && home()){
        int i=id-KEYCMD;
        if(i==RIGHT_TEST)return;
        BOOL extKey=i>=COUNT;
        if(extKey && i-COUNT>=(int)ext[selected].layout.n)return;
        if(old==i){update(L"已取消录制。");return;}
#ifdef MOUSELITE_TEST
        if(simulatedChoice){
            int x=simulatedChoice;simulatedChoice=0;applyChoice(i,x);return;
        }
#endif
        openPanel(i);
    } else switch(id) {
    case LEARN:
        if(wasLearning)update(L"已结束学习。");
        else beginLearn();
        break;
    case RENAME_MOUSE:renameMouse();break;
    case DEVICE:{
        pickDevice(deviceMenu());
        update(selected?L"当前更改只对所选鼠标生效。":L"请先连接鼠标。");break;}
    case TEST:
        expire(TRUE);pendingKey=0;KillTimer(window,7);
        testOnly=!testOnly;
        if(testOnly)gestureWake();
        if(!refresh() && testOnly){testOnly=FALSE;update(L"无法开启仅测试，请重新打开轻键。");break;}
        update(testOnly?L"指针在轻键窗口内时只显示按键响应。按 Esc 返回编辑。":L"点击图中按键设置动作。示意图区内可以直接测试。");break;
    case CLEAR:{
        ZeroMemory(&unknown,sizeof unknown);
        if(shown)ZeroMemory(&dev[shown].meter,sizeof(Meter));
        update(L"已清除测试标记，按键设置保持不变。");break;}
    case PAUSE:toggle();break;
    case LOGI_TOGGLE:toggleOptions();break;
    case LOGI_FORGET:forgetDisable();break;
    case LOGI_ACCESS:changeAccess();break;
    case DETECT:
        if(testOnly)break;
        if(wasDetect) {update(L"已取消识别。");break;}
        detected=-1;until=GetTickCount64()+10000;
        if(!refresh()){until=0;update(L"无法启动鼠标监听。");break;}
        SetTimer(window,1,10000,NULL);
        update(L"请在 10 秒内按键。若由 Options+ 接管，它仍可能执行原操作。");break;
    case PAIR:save(-1,0);break;
    case RESET:
        update(L"选择操作后自动保存。");
        if(MessageBoxW(window,L"仅将这只鼠标的标准按键恢复为系统默认？",TITLE,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)save(-2,0);break;
    case HIDE:
        clearPressed();
        update(arranging?L"布局草稿已保留，调整完成后请保存。":testOnly?L"在示意图区内点击或滚动，观察图中对应位置是否亮起。":L"点击图中的按键或两侧标签设置动作。");
        ShowWindow(window,trayOK?SW_HIDE:SW_MINIMIZE);break;
    case AUTO:
        if(startup(TRUE)) {autoRun=!autoRun;update(autoRun?L"已开启登录时启动。请保留当前程序路径。":L"已关闭登录时启动。");}
        else update(L"无法更新启动项。");
        break;
    }
}
#include "view.h"
static LRESULT CALLBACK proc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    if(restart && m==restart){tray(NIM_ADD);return 0;}
    if(m==WM_MOUSEWHEEL && !testOnly && !arranging){
        POINT pos={(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)};ScreenToClient(w,&pos);
        if(pos.x>=px(PANEL_X)){SendMessageW(actionList,WM_VSCROLL,GET_WHEEL_DELTA_WPARAM(wp)>0?SB_LINEUP:SB_LINEDOWN,0);return 0;}
    }
    if(arranging && editInput(m,wp,lp))return TRUE;
    if((m==WM_MOUSEHWHEEL || (m==WM_HSCROLL && !lp)) &&
       (ULONG_PTR)GetMessageExtraInfo()!=OUTPUT_TAG){
        POINT pt;GetCursorPos(&pt);
        if(horizontalMessage(m,wp,inside(pt)))return 0;
    }
    if((m==WM_KEYDOWN || m==WM_SYSKEYDOWN || m==WM_APPCOMMAND || m==WM_XBUTTONDOWN || m==WM_XBUTTONUP)
            && localSide(m,wp,lp))return TRUE;
    switch(m) {
    case WM_CAPTURECHANGED:case WM_CANCELMODE:
        pressedKey=-1;break;
    case WM_MOUSEMOVE:
        if(home() && !arranging){
            TRACKMOUSEEVENT watch={sizeof watch,TME_LEAVE,w,0};TrackMouseEvent(&watch);
            setHover(hitHome((POINT){(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)}));
        }
        break;
    case WM_MOUSELEAVE:if(home())setHover(-1);break;
    case WM_SETCURSOR:
        if(home() && !arranging && (HWND)wp==w && LOWORD(lp)==HTCLIENT){
            POINT pt;GetCursorPos(&pt);ScreenToClient(w,&pt);
            if(pendingSource && PtInRect(&pad,pt)){SetCursor(LoadCursorW(NULL,IDC_CROSS));return TRUE;}
            int hit=hitHome(pt);
            if(hit>=0 && !testButton(hit)){SetCursor(LoadCursorW(NULL,IDC_HAND));return TRUE;}
        }
        break;
    case TEST_SIGNAL:
        if(wp<COUNT && selected && (testOnly || lp))testEvent(selected,(int)wp,(BOOL)lp,TRUE);
        if(!testOnly && !testSwallowed)refresh();
        return 0;
    case THUMB_READY:thumbReady((HANDLE)wp,(DWORD)lp);return 0;
    case WM_INPUT:rawEvent((HRAWINPUT)lp);break;
    case WM_HOTKEY:{
        POINT p;GetCursorPos(&p);
        if(wp>=HOT_BASE && wp<HOT_BASE+SLOTS*EXTRA_MAX)extraHotkey((int)wp,inside(p));
        return 0;
    }
    case WM_INPUT_DEVICE_CHANGE:
        if(wp==GIDC_ARRIVAL && lookup((HANDLE)lp))return 0;
        SetTimer(w,4,120,NULL);return 0;
    case WM_XBUTTONDOWN:case WM_XBUTTONUP:case WM_RBUTTONDOWN:case WM_RBUTTONUP:
    case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:case WM_LBUTTONUP:case WM_MBUTTONDOWN:case WM_MBUTTONUP:
    case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:
        if(!rawOK){
            POINT pt;GetCursorPos(&pt);
            int idx=m==WM_LBUTTONDOWN || m==WM_LBUTTONDBLCLK || m==WM_LBUTTONUP?LEFT_TEST:source(m,(DWORD)wp);
            if(idx>=0)testEvent(0,idx,isUp(m),inside(pt));
        }
        if(home() && !arranging && !learning && (m==WM_RBUTTONDOWN || m==WM_RBUTTONUP)){
            int k=hitHome((POINT){(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)});
            if(m==WM_RBUTTONDOWN){
                if(GetCapture()==w)return 0;
                rightPress=TRUE;pressedKey=(k>=KEYS && k<KEYS+EXTRA_MAX)?k:-1;
                if(pressedKey>=0)SetCapture(w);
            }else{
                if(!rightPress || GetCapture()!=w)return 0;
                int start=pressedKey;pressedKey=-1;
                if(GetCapture()==w)ReleaseCapture();
                if(k>=KEYS && k<KEYS+EXTRA_MAX && k==start){
                    focusExtra=k-KEYS;command(KEYCMD+COUNT+focusExtra);
                }
            }
            return 0;
        }
        if(home() && (m==WM_LBUTTONDOWN || m==WM_LBUTTONUP || m==WM_LBUTTONDBLCLK)){
            POINT pt={(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)};
            int k=pendingSource && PtInRect(&pad,pt)?PLUS_LINK:hitHome(pt);
            if(m!=WM_LBUTTONUP){
                if(GetCapture()==w)return 0;
                rightPress=FALSE;pressedKey=k;
                if(k>=0)SetCapture(w);
            }else{
                if(rightPress && GetCapture()==w)return 0;
                int start=pressedKey;pressedKey=-1;
                if(GetCapture()==w)ReleaseCapture();
                if(pendingSource){
                    if(k==PLUS_LINK && start==PLUS_LINK)choosePosition(pt);
                }else if(k>=0 && k==start)homePress(k);
                else if((drawer>=0 || settingsPage) && k<0 && start<0 && (SHORT)LOWORD(lp)<px(PANEL_X)){hidePanel();hint(L"");}
            }
            return 0;
        }
        return TRUE;
    case WM_APPCOMMAND:if(testOnly)return TRUE;break;
    case WM_CONTEXTMENU:return 0;
    case WM_ERASEBKGND:return 1;
    case WM_SHOWWINDOW:if(!wp)freeGraphic();PostMessageW(w,GESTURE_SYNC,0,0);break;
    case WM_CTLCOLOREDIT:
        if((HWND)lp==searchBox){SetTextColor((HDC)wp,INK);SetBkColor((HDC)wp,WHITE);return (LRESULT)GetStockObject(WHITE_BRUSH);}
        break;
    case WM_CTLCOLORBTN:return (LRESULT)GetStockObject(NULL_BRUSH);
    case WM_PAINT:{
        PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);
        paintHomeBuffered(dc,&ps.rcPaint);
        EndPaint(w,&ps);return 0;
    }
    case WM_MEASUREITEM:
        if(wp==RESULTS){((MEASUREITEMSTRUCT*)lp)->itemHeight=px(40);return TRUE;}
        break;
    case WM_DRAWITEM:
        if(wp==RESULTS)drawAction((DRAWITEMSTRUCT*)lp);
        else drawButton((DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_COMMAND:
        if(LOWORD(wp)==CLOSE_PANEL){hidePanel();hint(L"");}
        else if(LOWORD(wp)==SEARCH && HIWORD(wp)==EN_CHANGE && !resettingPanel){expanded=-1;fillActions();}
        else if(LOWORD(wp)==RESULTS)return 0;
        else if(HIWORD(wp)==BN_CLICKED)command(LOWORD(wp));
        return 0;
    case OPEN:show();return 0;
    case GESTURE_SYNC:
        if(!lp){if(wp)gestureWake();else gestureSync();}
        else if(directSides && !paused){
            int d=receiverDevice((HANDLE)wp);
            if(!d || receiverGesture(d)!=lp)return 0;
            Extension *e=&ext[d];
            for(int i=0;i<4;i++)if(e->logi[i]==(unsigned)lp){
                e->logi[i]=0;
                int k=findSource(d,LOGIKEY|(unsigned)lp);
                if(k>=0){e->held&=~(1u<<k);dev[d].meter.pressed&=~(1u<<(KEYS+k));}
            }
            if(!e->logi[0] && !e->logi[1] && !e->logi[2] && !e->logi[3])e->logiGroup=0;
            if(d!=selected)return 0;
            if(!model[d] && (!choice[d] || (choice[d]<0 && shape[d]==2)) &&
               !pendingSource && !arranging && drawer<0 && record<0){
                model[d]=lp==MX_CID?MASTER3S:M720;shape[d]=2;fillPreset(d);
                update(L"已识别鼠标。顶键仅切换滚轮模式。");
            }
            if(learning && !pendingSource)hint(L"拇指键已就绪，请按下手势键。");
        }
        return 0;
    case WM_ACTIVATE:
        PostMessageW(w,GESTURE_SYNC,LOWORD(wp)!=WA_INACTIVE,0);
        if(LOWORD(wp)==WA_INACTIVE){
            for(int d=1;d<SLOTS;d++)if(dev[d].handle){
                if(!extraRaw){ext[d].raw=0;for(unsigned i=0;i<ext[d].layout.n;i++)
                    if((ext[d].layout.items[i].source&SOURCE_MASK)==RAWKEY)ext[d].held&=~(1u<<i);}
                if(!logiBackground() && dev[d].logiPid)resetLogi(d);
            }
        }
        if(LOWORD(wp)==WA_INACTIVE && learning){stopLearn();update(L"切换窗口，已结束学习。");}
        if(LOWORD(wp)==WA_INACTIVE){clearPressed();InvalidateRect(w,&pad,FALSE);}
        if(LOWORD(wp)==WA_INACTIVE && record>=0){cancel();update(L"已取消录制。");}
        break;
    case WM_TIMER:
        if(wp==11 || wp==12){KillTimer(w,wp);gestureSync();return 0;}
        if(wp==10){accessTick();return 0;}
        if(wp==9){startOptions(TRUE);return 0;}
        if(wp==8){optionsTick();return 0;}
        if(wp==6 && learning && !pendingSource){stopLearn();update(L"未收到新按键。如果驱动能设置快捷键，请改用组合键学习。");return 0;}
        if(wp==7){fireHotkey();return 0;}
        if(wp==2){expire(FALSE);return 0;}
        if(wp==3){KillTimer(w,3);InvalidateRect(w,&pad,FALSE);return 0;}
        if(wp==4){
            KillTimer(w,4);hidePanel();cancel();scan();refresh();
            if(arranging && !shown){endDrag(FALSE);arranging=FALSE;}
            if(!selected)restoreSelection();
            update(arranging?L"拖动扩展键，双击改名。完成后请保存布局。":L"鼠标列表已更新。在图中掌心处单击可确认设备。");return 0;
        }
        if(wp==1){BOOL was=until!=0;cancel();update(was?L"未识别到按键。请检查厂商软件是否已把侧键改成了键盘快捷键。":L"录制已结束，原设置未改变。");}
        return 0;
    case INPUT_CHANGED:
        if((wp==2 || wp==3 || wp==4) && detected>=0) {
            KillTimer(w,1);testOnly=FALSE;focusRow=detected;
            if(lp>0 && lp<SLOTS && dev[lp].logiPid)selectMouse((int)lp);
            WCHAR msg[128];wsprintfW(msg,wp==3?L"根据快捷键推断为「%s」。Options+ 仍管理该操作。":
                lp && wp!=4?L"已识别罗技「%s」。Options+ 可能仍会执行原操作。":
                   L"已识别为「%s」。点击高亮的按键设置动作。",names[detected]);update(msg);
        } else if(wp==1)update(L"发送按键失败，请检查目标窗口的权限。");
        refresh();return 0;
    case TRAY:
        if(lp==WM_LBUTTONUP)show();
        if(lp==WM_RBUTTONUP){
            HMENU menu=CreatePopupMenu();POINT p;GetCursorPos(&p);
            AppendMenuW(menu,MF_STRING,100,L"打开轻键");
            AppendMenuW(menu,MF_STRING|(arranging?MF_GRAYED:0),PAUSE,paused?L"恢复映射":L"暂停映射");
            optionsMenu(menu);
            AppendMenuW(menu,MF_SEPARATOR,0,NULL);
            AppendMenuW(menu,MF_STRING,EXITAPP,L"退出轻键");
            SetForegroundWindow(w);
            int item=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,w,NULL);
            DestroyMenu(menu);PostMessageW(w,WM_NULL,0,0);
            if(item==100)show();else if(item)command(item);
        }
        return 0;
    case WM_POWERBROADCAST:
#ifndef MOUSELITE_TEST
        if(wp==PBT_APMRESUMEAUTOMATIC)gestureWake();
#endif
        if(wp==PBT_APMSUSPEND){countPending=0;KillTimer(w,2);for(int d=0;d<SLOTS;d++)dropDevice(d);}
        if(wp==PBT_APMRESUMEAUTOMATIC)SetTimer(w,4,300,NULL);
        return TRUE;
    case WM_CLOSE:command(HIDE);return 0;
    case WM_ENDSESSION:if(wp){quitting=TRUE;gestureSync();releaseAll();}return 0;
    case WM_DESTROY:
        quitting=TRUE;countPending=0;until=0;freeGraphic();
        closeAccess();optionsClear();stopAux();syncExtras();
        for(UINT timer=1;timer<=7;timer++)KillTimer(w,timer);
        for(int d=0;d<SLOTS;d++)dropDevice(d);
        if(hook)UnhookWindowsHookEx(hook);
        tray(NIM_DELETE);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,m,wp,lp);
}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int mode) {
    (void)prev;(void)mode;(void)args;
    int argc=0;
    LPWSTR *argv=CommandLineToArgvW(GetCommandLineW(),&argc);
#ifndef MOUSELITE_TEST
    if(argv && argc==3 && (!lstrcmpW(argv[1],L"--options-allow") || !lstrcmpW(argv[1],L"--options-revoke"))){
        DWORD pid=wcstoul(argv[2],NULL,10);BOOL grant=!lstrcmpW(argv[1],L"--options-allow");
        LocalFree(argv);return accessHelper(pid,grant);
    }
    if(argv && argc==3 && !lstrcmpW(argv[1],L"--options-session")){
        DWORD pid=wcstoul(argv[2],NULL,10);LocalFree(argv);
        return (int)optionsHelper(pid);
    }
#endif
    testing=argv && argc==2 && !lstrcmpW(argv[1],L"--preview");
    BOOL trayOnly=argv && argc==2 && !lstrcmpW(argv[1],L"--tray");
    if(argv)LocalFree(argv);
    LPCWSTR name=testing?CLS L".preview":CLS;
    HANDLE guard=CreateMutexW(NULL,FALSE,name);
    if(!guard)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){
        HWND old=FindWindowW(name,NULL);if(old)PostMessageW(old,OPEN,0,0);return 0;
    }
    if(testing)lstrcpyW(root,L"preview-");
    else {
        if(FAILED(SHGetFolderPathW(NULL,CSIDL_LOCAL_APPDATA,NULL,0,root)))return 1;
        lstrcatW(root,L"\\MouseLite");CreateDirectoryW(root,NULL);lstrcatW(root,L"\\");
    }
    if(testing)GetFullPathNameW(L"preview-styles.ini",ARRAYSIZE(styleFile),styleFile,NULL);
    else {lstrcpyW(styleFile,root);lstrcatW(styleFile,L"styles.ini");}
    selectMouse(0);rebuild();
    if(!testing){
        lstrcpyW(optionsFile,root);lstrcatW(optionsFile,L"optionsplus.ini");
    }
    autoRun=startup(FALSE);
    HDC dc=GetDC(NULL);dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(NULL,dc);
    bg=CreateSolidBrush(BG);
    WNDCLASSW wc={0};wc.lpfnWndProc=proc;wc.lpszClassName=name;wc.hInstance=inst;
    wc.style=CS_DBLCLKS;
    wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(1));wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.hbrBackground=bg;
    RegisterClassW(&wc);
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT work={0},frame={0};AdjustWindowRect(&frame,style,FALSE);
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    int fitX=(work.right-work.left-frame.right+frame.left-20)*96/WIDTH;
    int fitY=(work.bottom-work.top-frame.bottom+frame.top-20)*96/HEIGHT;
    if(fitX>0 && fitY>0)dpi=min(dpi,min(fitX,fitY));
    RECT r={0,0,px(WIDTH),px(HEIGHT)};AdjustWindowRect(&r,style,FALSE);
    int width=r.right-r.left,height=r.bottom-r.top;
    window=CreateWindowW(name,testing?TITLE L" · 预览":TITLE,style,(work.left+work.right-width)/2,
        max(work.top,(work.top+work.bottom-height)/2),width,height,NULL,NULL,inst,NULL);
    if(!window)return 1;
    buildView();
    ni.cbSize=sizeof ni;ni.hWnd=window;ni.uID=1;ni.uCallbackMessage=TRAY;
    ni.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;ni.hIcon=wc.hIcon;
    restart=RegisterWindowMessageW(L"TaskbarCreated");
    scan();
    if(!testing)restoreSelection();
    if(!refresh())paused=TRUE;
    tray(NIM_ADD);
    update(paused?L"无法启动鼠标监听，请点击恢复映射。":L"");
    if(!trayOK || !trayOnly || paused)show();
    if(!testing){scheduleOptions();syncPanel();}
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0) {
        if(msg.message==WM_SYSKEYDOWN && msg.wParam==VK_F4 && (msg.lParam&(1L<<29))){
            command(EXITAPP);continue;
        }
        if(arranging && msg.message==WM_KEYDOWN && (msg.wParam==VK_ESCAPE || msg.wParam==VK_F2)){
            if(msg.wParam==VK_ESCAPE && drag>=0)endDrag(FALSE);
            else command(msg.wParam==VK_F2?PAIR:LEARN);
            continue;
        }
        BOOL inPanel=msg.hwnd==searchBox || msg.hwnd==actionList;
        if((drawer>=0 || settingsPage || inPanel) && msg.message==WM_KEYDOWN && record<0 && !learning && !until && !testOnly && !arranging){
            if(msg.wParam==VK_ESCAPE){hidePanel();hint(L"");continue;}
            if(msg.hwnd==actionList && msg.wParam==VK_RETURN){selectAction();continue;}
            if((msg.hwnd==searchBox || msg.hwnd==actionList) && (msg.wParam==VK_UP || msg.wParam==VK_DOWN)){
                int current=(int)SendMessageW(actionList,LB_GETCURSEL,0,0);
                int step=msg.wParam==VK_DOWN?1:-1,next=current+step;
                while(next>=0 && next<rowCount && !rows[next].code)next+=step;
                SendMessageW(actionList,LB_SETCURSEL,max(0,min(next,rowCount-1)),0);
                SetFocus(actionList);continue;
            }
            if(msg.hwnd==searchBox && msg.wParam==VK_RETURN && (drawer>=0 || *query)){
                SendMessageW(actionList,LB_SETCURSEL,0,0);
                if(drawer>=0)selectAction();else SetFocus(actionList);
                continue;
            }
        }
        if(!inPanel && drawer<0 && record<0 && (msg.message==WM_KEYDOWN || msg.message==WM_SYSKEYDOWN) &&
           !(msg.lParam&(1L<<30)) && GetForegroundWindow()==window){
            POINT pt;GetCursorPos(&pt);
            if(learnChord((unsigned)msg.wParam,inside(pt)))continue;
        }
        if(record>=0 && (msg.message==WM_KEYDOWN || msg.message==WM_SYSKEYDOWN)){
            if(!(msg.lParam&(1L<<30))) capture((UINT)msg.wParam);
            continue;
        }
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE && until){command(DETECT);continue;}
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE && testOnly){command(TEST);continue;}
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_TAB){
            SetFocus(GetNextDlgTabItem(window,msg.hwnd==window?NULL:msg.hwnd,GetKeyState(VK_SHIFT)<0));continue;
        }
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    return 0;
}
