// Match the product on the same slot as the control. A receiver can also host a keyboard.
enum { M720_CID=0xd0, MX_CID=0xc3, M720_SOURCE=LOGIKEY|M720_CID, MX_SOURCE=LOGIKEY|MX_CID };
static BYTE receiverGesture(int d){
    return dev[d].logiPid==0xc52b?M720_CID:dev[d].logiPid==0xc548?MX_CID:0;
}
static BOOL gestureWanted(int d,BOOL front){
    BYTE cid=receiverGesture(d);
    if(!d || !directSides || paused || quitting || !cid)return FALSE;
    int i=findSource(d,LOGIKEY|cid);
    return (i>=0 && ext[d].layout.items[i].op) ||
           (front && selected==d && (shape[d]==2 || learning || until || testOnly || i>=0 || !choice[d]));
}
#define GESTURE_SYNC (WM_APP+13)
#ifndef MOUSELITE_TEST
typedef struct {
    HANDLE thread,stop,source,wake;
    HWND target;
    WCHAR path[1024];
    BYTE cid,hint;
    ULONGLONG last,check,retry;
} GestureSession;
static GestureSession sessions[2];
static BOOL gestureRequest(HANDLE f,BYTE u,BYTE idx,BYTE fn,WORD arg,BYTE *p){
    return hidppRequest(f,u,idx,fn,arg,0,0x0c,p);
}
static BYTE gestureIndex(HANDLE f,BYTE u,BYTE cid){
    BYTE p[20];
    if(!gestureRequest(f,u,0,0,5,p) || !p[4] ||
       !gestureRequest(f,u,p[4],0x10,0,p))return 0;
    if(cid==M720_CID){
        if(memcmp(p+4,"M720 ",5))return 0;
    }else if(cid!=MX_CID || memcmp(p+4,"MX Master 3S",12) || (p[16] && p[16]!=' '))return 0;
    if(!gestureRequest(f,u,0,0,0x1b04,p))return 0;
    return p[4];
}
static int gestureMode(HANDLE f,BYTE u,BYTE idx,BYTE cid){
    BYTE p[20];
    if(!idx || !gestureRequest(f,u,idx,0x20,cid,p) || p[4] || p[5]!=cid)return -1;
    return p[6];
}
static BOOL gestureSet(HANDLE f,BYTE u,BYTE idx,BYTE cid,BOOL on){
    BYTE p[20];
    // Bit 1 validates bit 0. No persistent flags, remap, motion or profile writes.
    return hidppRequest(f,u,idx,0x30,cid,on?3:2,0x0c,p) && !p[4] && p[5]==cid;
}
static DWORD WINAPI gestureWorker(void *ptr){
    GestureSession *s=ptr;
    HANDLE f=CreateFileW(s->path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                         NULL,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    BYTE cid=s->cid,first=s->hint?s->hint:1;
    for(int k=0;k<6 && WaitForSingleObject(s->stop,0)==WAIT_TIMEOUT;k++){
        BYTE unit=(first-1+k)%6+1;
        BYTE index=gestureIndex(f,unit,cid);
        if(!index && !k)index=gestureIndex(f,unit,cid);
        if(!index)continue;
        int before=gestureMode(f,unit,index,cid);
        if(before<0 || WaitForSingleObject(s->stop,0)!=WAIT_TIMEOUT)break;
        s->hint=unit;
        BOOL own=!(before&5);
        if(own)gestureSet(f,unit,index,cid,TRUE);
        int mode=gestureMode(f,unit,index,cid);
        if(mode>=0 && (mode&5)){
            PostMessageW(s->target,GESTURE_SYNC,(WPARAM)s->source,cid);
            HANDLE events[]={s->stop,s->wake};
            while(WaitForMultipleObjects(2,events,FALSE,INFINITE)==WAIT_OBJECT_0+1){
                if(gestureIndex(f,unit,cid)!=index)break;
                int status=gestureMode(f,unit,index,cid);
                if(status<0)break;
                if(!(status&5)){
                    if(WaitForSingleObject(s->stop,0)!=WAIT_TIMEOUT)break;
                    own=TRUE;
                    gestureSet(f,unit,index,cid,TRUE);
                    status=gestureMode(f,unit,index,cid);
                    if(status<0 || !(status&5))break;
                    PostMessageW(s->target,GESTURE_SYNC,(WPARAM)s->source,cid);
                }
            }
        }
        if(own){
            // Revalidate after a reconnect. Never undo someone else's diversion.
            for(int retry=0;retry<2;retry++){
                if(gestureIndex(f,unit,cid)!=index)continue;
                int current=gestureMode(f,unit,index,cid);
                if(current<0)continue;
                if(!(current&1) || gestureSet(f,unit,index,cid,FALSE))break;
            }
        }
        break;
    }
    CloseHandle(f);return 0;
}
static void gestureManage(GestureSession *s,HANDLE source,BYTE cid,UINT timer){
    if(s->thread){
        BOOL stopping=WaitForSingleObject(s->stop,0)==WAIT_OBJECT_0;
        BOOL closing=!source || source!=s->source || stopping;
        if(closing)SetEvent(s->stop);
        if(WaitForSingleObject(s->thread,closing && (quitting || !directSides)?2400:0)!=WAIT_OBJECT_0){
            if(closing && !quitting)SetTimer(window,timer,100,NULL);
            return;
        }
        CloseHandle(s->thread);CloseHandle(s->stop);CloseHandle(s->wake);
        s->thread=s->stop=s->wake=NULL;
        s->retry=closing?0:GetTickCount64()+1500;
    }
    if(!source){s->retry=0;return;}
    if(GetTickCount64()<s->retry)return;
    UINT len=ARRAYSIZE(s->path)-1;
    if(GetRawInputDeviceInfoW(source,RIDI_DEVICENAME,s->path,&len)==(UINT)-1)return;
    s->target=window;s->source=source;s->cid=cid;
    s->stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!s->stop)return;
    s->wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!s->wake){CloseHandle(s->stop);return;}
    s->thread=CreateThread(NULL,0,gestureWorker,s,0,NULL);
    if(!s->thread){CloseHandle(s->stop);CloseHandle(s->wake);return;}
    s->check=GetTickCount64();s->retry=0;
    SetTimer(window,timer,4500,NULL);
}
static void gestureSync(void){
    if(testing)return;
    BOOL front=IsWindowVisible(window) && !IsIconic(window) && GetForegroundWindow()==window;
    HANDLE sources[2]={0};
    for(int d=1;d<SLOTS;d++)if(gestureWanted(d,front) && dev[d].thumb.source &&
        receiverDevice(dev[d].thumb.source)==d)sources[receiverGesture(d)==MX_CID]=dev[d].thumb.source;
    gestureManage(&sessions[0],sources[0],M720_CID,11);
    gestureManage(&sessions[1],sources[1],MX_CID,12);
}
static void gestureCheck(int i){
    GestureSession *s=&sessions[i];
    s->retry=0;
    if(s->thread){
        s->check=GetTickCount64();
        SetEvent(s->wake);SetTimer(window,11+i,1800,NULL);
    }
}
static void gestureWake(void){
    if(testing)return;
    gestureCheck(0);gestureCheck(1);gestureSync();
}
static void gestureActivity(int d){
    BYTE cid=receiverGesture(d);if(!cid || testing)return;
    int i=cid==MX_CID;
    GestureSession *s=&sessions[i];
    ULONGLONG now=GetTickCount64();
    // Recheck after idle or during sustained use. No polling a sleeping mouse.
    if(s->thread && (now-s->last>3500 || now-s->check>30000)){
        if(WaitForSingleObject(s->thread,0)==WAIT_OBJECT_0){
            SetEvent(s->stop);gestureSync();
        }
        else gestureCheck(i);
    }
    s->last=now;
    if(s->retry && now>=s->retry){s->retry=0;gestureSync();}
}
#else
static void gestureSync(void){}
static void gestureWake(void){}
static void gestureActivity(int d){(void)d;}
#endif
