// Optional, explicit two-shortcut handoff. Never hook the keyboard or change
// Options+ settings. Do not reserve anything until the user chooses a device.
static int relayDevice;
static WCHAR relayFile[MAX_PATH+64],relayKey[24];
static unsigned pendingRelay;
static ULONGLONG relayTimeout;
static void stopRelay(void){
    if(relayDevice && !testing){
        UnregisterHotKey(window,710);UnregisterHotKey(window,711);
    }
    relayDevice=0;pendingRelay=0;KillTimer(window,5);
}
static BOOL startRelay(int d){
    if(!d || !dev[d].logiPid)return FALSE;
    if(!testing){
        UINT mods=MOD_CONTROL|MOD_ALT|MOD_SHIFT|MOD_NOREPEAT;
        if(!RegisterHotKey(window,710,mods,VK_F9))return FALSE;
        if(!RegisterHotKey(window,711,mods,VK_F10)){
            UnregisterHotKey(window,710);return FALSE;
        }
    }
    relayDevice=d;return TRUE;
}
static void syncRelay(void){
    stopRelay();
    if(paused || testing || !relayKey[0])return;
    for(int d=1;d<SLOTS;d++)if(dev[d].handle && !lstrcmpW(relayKey,dev[d].key)){
        if(!startRelay(d))update(L"罗技转接快捷键已被占用。请在「罗技兼容」中重新启用。");
        return;
    }
}
static void setupRelay(void){
    int d=selected;
    if(!d || !dev[d].logiPid){
        MessageBoxW(window,L"请先在图中掌心空白处用罗技鼠标点一下左键，再打开「罗技兼容」。\n\n测试侧键无需开启转接。若要在 Options+ 运行时由轻键执行自定义操作，可为这只鼠标开启快捷键转接。",TITLE,MB_OK);return;
    }
    BOOL off=!lstrcmpW(relayKey,dev[d].key);
    if(!off && paused){update(L"请先恢复映射，再开启罗技转接。");return;}
    LPCWSTR prompt=off?L"关闭这只鼠标的快捷键转接？\n\n如已在 Options+ 指定转接快捷键，请同时将它们改回原操作。":
        L"仅测试侧键无需开启。需要用轻键改键时，可开启转接，然后在 Options+ 为这只鼠标指定以下键盘快捷键：\n\n后退按钮    Ctrl + Alt + Shift + F9\n前进按钮    Ctrl + Alt + Shift + F10\n\n开启后会在系统中占用这两个组合键。限一只鼠标，支持单次触发，不支持按住。轻键不会修改 Options+。\n\n现在为选中的鼠标开启转接？";
    if(MessageBoxW(window,prompt,TITLE,MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    if(!dev[d].handle || selected!=d)return;
    stopRelay();
    if(!off && !startRelay(d)){
        syncRelay();update(L"快捷键已被其他应用占用，未开启转接。");return;
    }
    if(!WritePrivateProfileStringW(L"OptionsPlus",L"Receiver",off?NULL:dev[d].key,relayFile)){
        syncRelay();update(L"无法保存转接设置。");return;
    }
    lstrcpyW(relayKey,off?L"":dev[d].key);
    update(off?L"已关闭转接。请在 Options+ 恢复原侧键功能。":L"已开启转接。请在 Options+ 设置 Ctrl + Alt + Shift + F9 / F10。");
}
static void relayInput(unsigned i,BOOL zone){
    if(i>1 || !relayDevice || paused)return;
    int d=relayDevice;
    if(until){
        detected=i;until=0;PostMessageW(window,INPUT_CHANGED,2,d);return;
    }
    if(zone){
        if(!(dev[d].logiPressed&(1u<<i))){
            testEvent(d,i,FALSE,TRUE);testEvent(d,i,TRUE,TRUE);
        }
        update(i?L"已收到前进按钮转接信号。":L"已收到后退按钮转接信号。");return;
    }
    pendingRelay|=1u<<i;relayTimeout=GetTickCount64()+800;SetTimer(window,5,10,NULL);
}
static void flushRelay(void){
    if(GetTickCount64()>relayTimeout || !relayDevice || paused)pendingRelay=0;
    if(pendingRelay && ((GetAsyncKeyState(VK_CONTROL)|GetAsyncKeyState(VK_SHIFT)|
       GetAsyncKeyState(VK_MENU)|GetAsyncKeyState(VK_F9)|GetAsyncKeyState(VK_F10))&0x8000))return;
    unsigned pending=pendingRelay;pendingRelay=0;KillTimer(window,5);
    for(int i=0;i<2;i++)if(pending&(1u<<i)){
        unsigned a=bindings(relayDevice)[i];
        if(!a)a=i?NEXT:BACK;
        if(a&HOLD){update(L"转接模式只支持单次按键，请将按住操作改为单击。");continue;}
        if(a==(256+512+1024+VK_F9) || a==(256+512+1024+VK_F10))continue;
        action(a,4*relayDevice+i);
    }
}
