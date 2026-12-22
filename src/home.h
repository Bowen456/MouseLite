static int homeHover=-1;
static WCHAR lastSelection[20];
static BOOL home(void){return !testOnly;}
static int shape[SLOTS];
static WCHAR styleFile[MAX_PATH+70];
static const LPCWSTR shapes[]={L"标准五键",L"五键＋顶键",L"拇指扩展",L"侧键阵列"};
static LPCWSTR styleKey(int d){return dev[d].key;}
static void loadStyle(int d){
    unsigned n=GetPrivateProfileIntW(L"layouts",styleKey(d),99,styleFile);
    shape[d]=n<ARRAYSIZE(shapes)?(int)n:0;
    dev[d].wheelFlip=GetPrivateProfileIntW(L"wheelDirection",styleKey(d),0,styleFile)&3;
}
static void setWheelDirection(int id){
    int d=selected;
    if(!d || !dev[d].handle || testOnly)return;
    unsigned flag=id>=THUMB_RIGHT?2:1;
    unsigned value=(dev[d].wheelFlip&~flag)|((id==WHEEL_DOWN || id==THUMB_LEFT)?flag:0);
    WCHAR text[2]={(WCHAR)('0'+value),0};
    if(!WritePrivateProfileStringW(L"wheelDirection",styleKey(d),text,styleFile)){
        update(L"无法保存滚轮方向，请检查配置目录。");return;
    }
    expire(TRUE);dev[d].wheelFlip=value;dev[d].thumb.last=0;
    rebuild();
    if(!refresh()){update(L"方向已保存，请重启轻键以应用设置。");return;}
    update(id==THUMB_LEFT?L"拇指滚轮向前滚动时向左，往掌心滚动时向右。":
        id==THUMB_RIGHT?L"拇指滚轮向前滚动时向右，往掌心滚动时向左。":
        id==WHEEL_UP?L"主滚轮向前滚动时向上。":L"主滚轮向前滚动时向下。");
}
static HMENU wheelMenu(int d){
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,WHEEL_UP,L"主滚轮向前  →  向上");
    AppendMenuW(m,MF_STRING,WHEEL_DOWN,L"主滚轮向前  →  向下");
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,THUMB_LEFT,L"拇指滚轮向前  →  向左");
    AppendMenuW(m,MF_STRING,THUMB_RIGHT,L"拇指滚轮向前  →  向右");
    CheckMenuRadioItem(m,WHEEL_UP,WHEEL_DOWN,(dev[d].wheelFlip&1)?WHEEL_DOWN:WHEEL_UP,MF_BYCOMMAND);
    CheckMenuRadioItem(m,THUMB_RIGHT,THUMB_LEFT,(dev[d].wheelFlip&2)?THUMB_LEFT:THUMB_RIGHT,MF_BYCOMMAND);
    return m;
}
static void chooseStyle(int n){
    if(!selected || n<0 || n>= (int)ARRAYSIZE(shapes))return;
    WCHAR v[2]={(WCHAR)('0'+n),0};
    if(!WritePrivateProfileStringW(L"layouts",styleKey(selected),v,styleFile)){
        update(L"布局保存失败，请检查配置目录。");return;
    }
    shape[selected]=n;
    update(!n?L"前进和后退按钮可分别设置。":L"按下实体扩展键，左键选位置，右键点击标记设置动作。");
}
static void pickDevice(int d){
    if(d<=0 || d>=SLOTS || !dev[d].handle)return;
    ZeroMemory(&unknown,sizeof unknown);
    selectMouse(d);shown=d;focusExtra=-1;homeHover=-1;
}
static void restoreSelection(void){
    GetPrivateProfileStringW(L"view",L"device",L"",lastSelection,ARRAYSIZE(lastSelection),styleFile);
    int best=0;
    for(int d=1;d<SLOTS;d++)if(dev[d].handle){
        if(!lstrcmpW(lastSelection,dev[d].key)){best=d;break;}
        if(!best || (dev[d].own && !dev[best].own))best=d;
    }
    if(best)pickDevice(best);
}
static int settingsMenu(void){
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING|(selected?0:MF_GRAYED),RENAME_MOUSE,L"修改鼠标名称…");
    if(selected && !testOnly)AppendMenuW(m,MF_STRING,DETECT,L"识别按键");
    if(selected && !testOnly)AppendMenuW(m,MF_POPUP,(UINT_PTR)wheelMenu(selected),L"滚轮方向");
    if(channelCount || dev[selected].logiPid)AppendMenuW(m,MF_STRING,RELAY,relayKey[0] && selected && !lstrcmpW(relayKey,dev[selected].key)?L"罗技转接设置…":L"罗技兼容…");
    optionsMenu(m);
    if(home() && selected){
        AppendMenuW(m,MF_SEPARATOR,0,NULL);
        AppendMenuW(m,MF_STRING,PAIR,L"侧键设为复制 / 粘贴");
        AppendMenuW(m,MF_STRING,RESET,L"恢复默认键位…");
    }
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING,PAUSE,paused?L"恢复映射":L"暂停映射");
    AppendMenuW(m,MF_STRING|(autoRun?MF_CHECKED:0),AUTO,L"开机启动");
    AppendMenuW(m,MF_STRING,HIDE,L"收起到托盘");
    AppendMenuW(m,MF_STRING,EXITAPP,L"彻底退出");
    RECT r;GetWindowRect(child[MORE],&r);int d=selected;WCHAR key[20];lstrcpyW(key,dev[d].key);
    int id=TrackPopupMenu(m,TPM_RIGHTALIGN|TPM_RETURNCMD,r.right,r.bottom,0,window,NULL);
    DestroyMenu(m);return selected==d && !lstrcmpW(dev[d].key,key)?id:0;
}
static void visible(int id,BOOL on){
    if(!!(GetWindowLongW(child[id],GWL_STYLE)&WS_VISIBLE)!=!!on)ShowWindow(child[id],on?SW_SHOWNA:SW_HIDE);
}
static void homePress(int key);
static int hitHome(POINT pt);
static void setHover(int key);
