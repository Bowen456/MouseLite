// A temporary lease on one service. Only the helper requests elevation.
// The controller owns the stop signal. Losing the controller also ends the lease.
#include <winsvc.h>
#include <tlhelp32.h>
#define LOGI_SERVICE L"OptionsPlusUpdaterService"
#define LOGI_AGENT L"logioptionsplus_agent.exe"
enum { OP_OK, OP_FAILED, OP_RESTORE_FAILED, OP_EXTERNAL };
enum { OP_IDLE, OP_STARTING, OP_ON, OP_ENDING };
static WCHAR optionsFile[MAX_PATH+64];
static struct {
    HANDLE helper,ready,restore;
    int state;
    DWORD since;
    BOOL attempted;
    LPCWSTR reason;
} logiSession;

static void eventNames(DWORD pid,WCHAR *ready,WCHAR *restore){
    wsprintfW(ready,CLS L".Ready.%lu",pid);
    wsprintfW(restore,CLS L".Restore.%lu",pid);
}
#ifndef MOUSELITE_TEST
static BOOL logiPath(WCHAR *buf,LPCWSTR leaf){
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_PROGRAM_FILES,NULL,SHGFP_TYPE_CURRENT,buf)))return FALSE;
    lstrcatW(buf,L"\\LogiOptionsPlus\\");lstrcatW(buf,leaf);return TRUE;
}
static SC_HANDLE verifiedOptionsService(DWORD rights){
    SC_HANDLE scm=OpenSCManagerW(NULL,NULL,SC_MANAGER_CONNECT);
    if(!scm)return NULL;
    SC_HANDLE svc=OpenServiceW(scm,LOGI_SERVICE,SERVICE_QUERY_STATUS|SERVICE_QUERY_CONFIG|rights);
    CloseServiceHandle(scm);
    if(!svc)return NULL;
    union { QUERY_SERVICE_CONFIGW config;BYTE data[8192]; } cfg;
    WCHAR expected[MAX_PATH+80];DWORD needed;
    if(QueryServiceConfigW(svc,&cfg.config,sizeof cfg,&needed) &&
       logiPath(expected,L"logioptionsplus_updater.exe")){
        int n=0;LPWSTR *args=CommandLineToArgvW(cfg.config.lpBinaryPathName,&n);
        BOOL match=args && n && !lstrcmpiW(args[0],expected) && cfg.config.dwStartType!=SERVICE_DISABLED;
        if(args)LocalFree(args);
        if(match)return svc;
    }
    CloseServiceHandle(svc);return NULL;
}
static SC_HANDLE optionsService(BOOL control){
    return verifiedOptionsService(control?SERVICE_STOP|SERVICE_START:0);
}
static DWORD serviceState(SC_HANDLE s){
    SERVICE_STATUS st;return QueryServiceStatus(s,&st)?st.dwCurrentState:0;
}
static BOOL serviceStop(SC_HANDLE s){
    SERVICE_STATUS st;return ControlService(s,SERVICE_CONTROL_STOP,&st);
}
static BOOL serviceStart(SC_HANDLE s){
    return StartServiceW(s,0,NULL) || GetLastError()==ERROR_SERVICE_ALREADY_RUNNING;
}
static void serviceClose(SC_HANDLE s){CloseServiceHandle(s);}

// The caller is never the privileged helper. Only the exact current-session
// agent may be ended, once, if it survives a normal service stop.
static BOOL agentGone(BOOL end){
    DWORD session;
    WCHAR expected[MAX_PATH+80];
    if(!ProcessIdToSessionId(GetCurrentProcessId(),&session) || !logiPath(expected,LOGI_AGENT))return FALSE;
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snap==INVALID_HANDLE_VALUE)return FALSE;
    PROCESSENTRY32W e={0};e.dwSize=sizeof e;
    BOOL more=Process32FirstW(snap,&e),ok=more;
    for(;more;more=Process32NextW(snap,&e)){
        if(lstrcmpiW(e.szExeFile,LOGI_AGENT))continue;
        DWORD sid;
        if(!ProcessIdToSessionId(e.th32ProcessID,&sid)){ok=FALSE;break;}
        if(sid!=session)continue;
        HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|(end?PROCESS_TERMINATE:0),FALSE,e.th32ProcessID);
        if(!h){ok=FALSE;break;}
        WCHAR file[MAX_PATH+80];DWORD len=ARRAYSIZE(file);
        if(!QueryFullProcessImageNameW(h,0,file,&len) || lstrcmpiW(file,expected) ||
           !end || !TerminateProcess(h,0))ok=FALSE;
        CloseHandle(h);
        if(!ok)break;
    }
    CloseHandle(snap);return ok;
}
#else
// Tests never open an installed service or touch a real agent.
static volatile LONG fakeService,fakeStops,fakeStarts,fakeAgent,fakeEnds;
static BOOL fakeDeny,fakeCancel,fakeRestartFail;
static SC_HANDLE optionsService(BOOL control){return control && fakeDeny?NULL:(SC_HANDLE)&fakeService;}
static DWORD serviceState(SC_HANDLE s){(void)s;return fakeService;}
static BOOL serviceStop(SC_HANDLE s){(void)s;fakeStops++;fakeService=SERVICE_STOPPED;return TRUE;}
static BOOL serviceStart(SC_HANDLE s){(void)s;fakeStarts++;if(fakeRestartFail)return FALSE;fakeService=SERVICE_RUNNING;return TRUE;}
static void serviceClose(SC_HANDLE s){(void)s;}
static BOOL agentGone(BOOL end){if(end && fakeAgent){fakeEnds++;fakeAgent=0;}return !fakeAgent;}
#endif

#include "service-access.h"
static BOOL awaitService(SC_HANDLE s,DWORD wanted){
    for(int i=0;i<150;i++){
        if(serviceState(s)==wanted)return TRUE;
        Sleep(100);
    }
    return FALSE;
}
static DWORD holdOptions(SC_HANDLE s,HANDLE owner,HANDLE ready,HANDLE restore){
    HANDLE signals[]={owner,restore};
    if(serviceState(s)!=SERVICE_RUNNING || WaitForMultipleObjects(2,signals,FALSE,0)!=WAIT_TIMEOUT ||
       !serviceStop(s))return OP_FAILED;
    DWORD result=OP_FAILED;
    if(awaitService(s,SERVICE_STOPPED) && SetEvent(ready)){
        for(;;){
            DWORD wait=WaitForMultipleObjects(2,signals,FALSE,4000);
            if(wait!=WAIT_TIMEOUT){result=wait==WAIT_FAILED?OP_FAILED:OP_OK;break;}
            if(serviceState(s)!=SERVICE_STOPPED){result=OP_EXTERNAL;break;}
        }
    }
    // Never change startup type or re-stop a service restarted by the user.
    if(serviceState(s)==SERVICE_STOP_PENDING)awaitService(s,SERVICE_STOPPED);
    if(serviceState(s)==SERVICE_STOPPED && !serviceStart(s))return OP_RESTORE_FAILED;
    return awaitService(s,SERVICE_RUNNING)?result:OP_RESTORE_FAILED;
}
static DWORD optionsHelper(DWORD pid){
    WCHAR a[96],b[96];eventNames(pid,a,b);
    HANDLE owner=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!owner)return OP_FAILED;
    DWORD rc=OP_FAILED,len=MAX_PATH;
    WCHAR file[MAX_PATH],self[MAX_PATH];
    if(QueryFullProcessImageNameW(owner,0,file,&len) && GetModuleFileNameW(NULL,self,MAX_PATH) &&
       !lstrcmpiW(file,self)){
        HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,a),restore=OpenEventW(SYNCHRONIZE,FALSE,b);
        if(ready && restore){
            SC_HANDLE svc=optionsService(TRUE);
            if(svc){rc=holdOptions(svc,owner,ready,restore);serviceClose(svc);}
        }
        if(ready)CloseHandle(ready);
        if(restore)CloseHandle(restore);
    }
    CloseHandle(owner);
#ifndef MOUSELITE_TEST
    if(rc==OP_RESTORE_FAILED)
        MessageBoxW(NULL,L"Logi Options+ 未能自动恢复。请在 Windows 服务中启动「Logi Options+」，或重启电脑。",TITLE,MB_OK|MB_ICONWARNING);
#endif
    return rc;
}
#ifdef MOUSELITE_TEST
static DWORD WINAPI mockHelper(void *arg){(void)arg;return optionsHelper(GetCurrentProcessId());}
#endif

// The preference survives exit. A check mark always means the current lease
// is active, never merely that the user requested one at startup.
static BOOL autoDisable;
static int startupChecks;
static BOOL readAutoDisable(void){
    return optionsFile[0] && GetPrivateProfileIntW(L"OptionsPlus",L"AutoDisable",0,optionsFile)==1;
}
static BOOL rememberDisable(BOOL on){
    if(autoDisable==on)return TRUE;
    if(!optionsFile[0] || !WritePrivateProfileStringW(L"OptionsPlus",L"AutoDisable",on?L"1":L"0",optionsFile))return FALSE;
    autoDisable=on;return TRUE;
}
static void cancelStartupCheck(void){
    startupChecks=0;KillTimer(window,9);
}
static void forgetDisable(void){
    if(logiSession.state!=OP_IDLE)return;
    cancelStartupCheck();
    update(rememberDisable(FALSE)?L"下次启动轻键时将保留 Logi Options+ 运行。":
        L"无法保存设置，请检查轻键配置目录的写入权限。");
}
// Access setup runs once, separately from the non-elevated session helper.
static HANDLE accessProcess;
static BOOL granting,resumeAfterGrant;
static BOOL accessManaged(void){
    return optionsFile[0] && GetPrivateProfileIntW(L"OptionsPlus",L"StopAccess",0,optionsFile)==1;
}
static void startOptions(BOOL automatic);
static void accessDone(BOOL success){
    BOOL resume=resumeAfterGrant;
    resumeAfterGrant=FALSE;
    if(!success || canManageOptions()!=granting){
        update(granting?L"一次授权未生效。请使用同一 Windows 账户授权，或在右侧设置中重试。":
            L"未能确认撤销。请检查服务权限是否已被其他程序更改。");
        return;
    }
    if(!WritePrivateProfileStringW(L"OptionsPlus",L"StopAccess",granting?L"1":L"0",optionsFile)){
        update(L"权限已更改，但未能保存授权记录，请检查配置目录。");return;
    }
    update(granting?L"已完成一次授权。以后启停 Logi Options+ 无需重复确认。":
        L"已撤销一次授权。下次停用 Logi Options+ 时将请求管理员确认。");
    if(granting && resume && !quitting){
        startupChecks=1;startOptions(TRUE);
    }
}
static void accessTick(void){
    if(!accessProcess || WaitForSingleObject(accessProcess,0)!=WAIT_OBJECT_0)return;
    DWORD rc=1;GetExitCodeProcess(accessProcess,&rc);
    CloseHandle(accessProcess);accessProcess=NULL;KillTimer(window,10);
    accessDone(!rc);
}
static void closeAccess(void){
    KillTimer(window,10);
    if(accessProcess){CloseHandle(accessProcess);accessProcess=NULL;}
}
static void beginAccess(BOOL grant,BOOL resume){
    if(accessProcess || quitting)return;
    granting=grant;resumeAfterGrant=resume;
#ifdef MOUSELITE_TEST
    fakeAccess=grant;
    accessDone(TRUE);
#else
    if(testing)return;
    if(!SetTimer(window,10,150,NULL)){update(L"无法开始授权，请重试。");return;}
    accessProcess=launchOptionsProcess(grant?L"--options-allow":L"--options-revoke",TRUE);
    if(!accessProcess){
        KillTimer(window,10);resumeAfterGrant=FALSE;
        update(L"Windows 未批准权限更改。可在右侧设置中重试。");return;
    }
    update(grant?L"正在验证一次授权…":L"正在撤销一次授权…");
#endif
}
static void changeAccess(void){
    if(accessProcess || startupChecks || logiSession.state==OP_STARTING || logiSession.state==OP_ENDING)return;
    BOOL grant=!canManageOptions();
    if(!grant && !accessManaged()){update(L"账户原本已有权限，轻键不会撤销它。");return;}
#ifndef MOUSELITE_TEST
    if(testing || MessageBoxW(window,grant?
        L"允许当前 Windows 账户停止 Logi Options+ 服务？\n\n同一账户下的其他程序也可以停止这项服务。仅增加停止权限，日后可在右侧设置中撤销。":
        L"撤销轻键为当前账户添加的 Logi Options+ 停止权限？\n\n当前会话保持不变。下次停用时将重新请求管理员确认。",
        TITLE,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
#endif
    beginAccess(grant,grant && autoDisable && logiSession.state==OP_IDLE);
}
static void optionsMenu(HMENU menu){
    UINT flags=MF_STRING;
    if(logiSession.state==OP_ON || logiSession.state==OP_ENDING)flags|=MF_CHECKED;
    if(accessProcess || logiSession.state==OP_STARTING || logiSession.state==OP_ENDING || arranging || testing)flags|=MF_GRAYED;
    AppendMenuW(menu,flags|(startupChecks?MF_GRAYED:0),LOGI_TOGGLE,logiSession.state==OP_STARTING?L"正在停用 Logi Options+…":
        logiSession.state==OP_ENDING?L"正在恢复 Logi Options+…":
        startupChecks?L"正在等待 Logi Options+ 启动…":
        (logiSession.state==OP_IDLE && autoDisable)?L"重试停用 Logi Options+":L"停用 Logi Options+");
    if(logiSession.state==OP_IDLE && autoDisable)
        AppendMenuW(menu,flags,LOGI_FORGET,L"取消启动时自动停用");
    BOOL can=canManageOptions();
    if(!can || accessManaged())
        AppendMenuW(menu,(flags&~MF_CHECKED)|(startupChecks?MF_GRAYED:0),LOGI_ACCESS,
            can?L"撤销 Logi Options+ 一次授权…":L"Logi Options+ 一次授权…");
}
static void optionsClear(void){
    directLogi(FALSE);
    cancelStartupCheck();KillTimer(window,8);
    if(logiSession.restore){SetEvent(logiSession.restore);CloseHandle(logiSession.restore);}
    if(logiSession.ready)CloseHandle(logiSession.ready);
    if(logiSession.helper)CloseHandle(logiSession.helper);
    ZeroMemory(&logiSession,sizeof logiSession);
}
static void restoreOptions(LPCWSTR reason){
    directLogi(FALSE);
    logiSession.reason=reason;logiSession.state=OP_ENDING;
    SetEvent(logiSession.restore);
    SetTimer(window,8,200,NULL);
    update(L"正在恢复 Logi Options+…");
}
static BOOL stopSurvivingAgent(void){
    SC_HANDLE s=optionsService(FALSE);
    if(!s)return FALSE;
    BOOL stopped=serviceState(s)==SERVICE_STOPPED;
    serviceClose(s);
    return stopped && agentGone(TRUE);
}
static void optionsTick(void){
    if(!logiSession.helper)return;
    if(WaitForSingleObject(logiSession.helper,0)==WAIT_OBJECT_0){
        DWORD rc=OP_FAILED;
#ifdef MOUSELITE_TEST
        GetExitCodeThread(logiSession.helper,&rc);
#else
        GetExitCodeProcess(logiSession.helper,&rc);
#endif
        LPCWSTR msg=rc==OP_RESTORE_FAILED?L"恢复失败，请在 Windows 服务中启动 Logi Options+。":
            rc==OP_EXTERNAL?L"Logi Options+ 已在外部启动，临时停用已结束。":
            rc!=OP_OK?L"未能停用 Logi Options+。请检查服务状态和权限。":
            logiSession.reason?logiSession.reason:L"已恢复 Logi Options+ 服务。";
        optionsClear();update(msg);return;
    }
    if(logiSession.state==OP_STARTING){
        if(WaitForSingleObject(logiSession.ready,0)!=WAIT_OBJECT_0)return;
        // Give the service time to release its agent before the one-time fallback.
        if(!logiSession.since)logiSession.since=GetTickCount();
        DWORD elapsed=GetTickCount()-logiSession.since;
        if(elapsed<1200)return;
        if(!agentGone(FALSE)){
            if((logiSession.attempted && elapsed>=3500) || (!logiSession.attempted && !stopSurvivingAgent())){
                restoreOptions(L"按键代理仍在运行，已恢复 Logi Options+ 服务。");return;
            }
            logiSession.attempted=TRUE;return;
        }
        logiSession.reason=NULL;logiSession.state=OP_ON;SetTimer(window,8,5000,NULL);
        directLogi(TRUE);
        if(!rememberDisable(TRUE)){
            update(L"本次已停用，但设置保存失败。下次启动需重新勾选。");return;
        }
        update(!testing && channelCount && registeredLogi<0?L"罗技信号监听未启动，请重新连接接收器。":
            L"Options+ 已停用，轻键正在接收罗技按键。请在其他应用中测试。");
    }else if(logiSession.state==OP_ON && !agentGone(FALSE)){
        restoreOptions(L"检测到按键代理重新运行，已结束临时停用。");
    }
}
static void startOptions(BOOL automatic){
    if(quitting || accessProcess || logiSession.state!=OP_IDLE || (automatic && !startupChecks))return;
#ifndef MOUSELITE_TEST
    if(testing)return;
#endif
    SC_HANDLE s=optionsService(FALSE);
    DWORD state=s?serviceState(s):0;
    if(s)serviceClose(s);
    // The last helper may still be restoring the service on a fast relaunch.
    // Retry only this initial status check, never the elevation prompt.
    if(automatic && (state==SERVICE_START_PENDING || state==SERVICE_STOP_PENDING || state==SERVICE_STOPPED)
       && --startupChecks>0)return;
    cancelStartupCheck();
    if(state!=SERVICE_RUNNING){
        update(state==SERVICE_STOPPED?L"Logi Options+ 服务原本就已停止，轻键不会接管或启动它。":
               L"未找到可控制的 Logi Options+ 服务，请检查安装位置和服务状态。");
        return;
    }
#ifndef MOUSELITE_TEST
    if(!automatic && (MessageBoxW(window,L"在轻键运行期间停用 Logi Options+？\n\n"
        L"底部 Easy-Switch 实体键仍可切换已配对的设备。Flow 自动切换、跨电脑复制粘贴和部分手势将暂停。\n\n"
        L"请先保存设置并关闭 Options+ 窗口。授权后会停止本机服务，必要时结束当前会话的按键代理，影响其他罗技设备和用户。\n\n"
        L"轻键会记住此选择，下次启动时自动请求停用。退出时恢复服务，关闭该开关后不再自动停用。",TITLE,
        MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES || quitting))return;
#endif
    BOOL elevate=!canManageOptions();
#ifndef MOUSELITE_TEST
    if(elevate && GetPrivateProfileIntW(L"OptionsPlus",L"StopAccess",2,optionsFile)==2){
        int choice=MessageBoxW(window,L"以后启动轻键时，是否免去重复的管理员确认？\n\n"
            L"选「是」为当前 Windows 账户一次授权，只增加停止 Logi Options+ 服务的权限。同一账户下的其他程序也会获得这项权限，可在右侧「设置」中撤销。\n\n"
            L"选「否」保留每次确认。选「取消」则本次不停用。",TITLE,MB_YESNOCANCEL|MB_ICONQUESTION|MB_DEFBUTTON3);
        if(quitting || choice==IDCANCEL || !choice)return;
        if(choice==IDYES){beginAccess(TRUE,TRUE);return;}
        WritePrivateProfileStringW(L"OptionsPlus",L"StopAccess",L"0",optionsFile);
    }
#endif
    WCHAR a[96],b[96];eventNames(GetCurrentProcessId(),a,b);
    logiSession.state=OP_STARTING;
    logiSession.ready=CreateEventW(NULL,TRUE,FALSE,a);
    if(!logiSession.ready || GetLastError()==ERROR_ALREADY_EXISTS)goto fail;
    logiSession.restore=CreateEventW(NULL,TRUE,FALSE,b);
    if(!logiSession.restore || GetLastError()==ERROR_ALREADY_EXISTS)goto fail;
    if(!SetTimer(window,8,200,NULL))goto fail;
#ifdef MOUSELITE_TEST
    if(elevate)fakeElevations++;
    if(!elevate || !fakeCancel)logiSession.helper=CreateThread(NULL,0,mockHelper,NULL,0,NULL);
#else
    logiSession.helper=launchOptionsProcess(L"--options-session",elevate);
#endif
    if(logiSession.helper){update(L"正在停用 Logi Options+…");return;}
fail:
    optionsClear();update(autoDisable?L"本次未获授权。可在右侧设置中重试或取消启动时自动停用。":
        L"已取消或未能启动管理员授权，未停用 Logi Options+。");
}
static void scheduleOptions(void){
    autoDisable=readAutoDisable();
    if(!autoDisable || quitting || logiSession.state!=OP_IDLE)return;
    startupChecks=30;
    if(!SetTimer(window,9,500,NULL)){
        startupChecks=0;update(L"无法自动停用 Logi Options+，请在右侧设置中重试。");
    }
}
static void toggleOptions(void){
    if(logiSession.state==OP_ON){
        BOOL saved=rememberDisable(FALSE);
        restoreOptions(saved?NULL:L"已恢复服务，但未能保存设置。下次启动仍会请求停用。");
    }else if(!startupChecks)startOptions(FALSE);
}
