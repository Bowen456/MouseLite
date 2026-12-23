// Unifying can multiplex a keyboard and a mouse. Verify the product and
// feature on the same slot before changing only D0's temporary report bit.
enum { M720_CID=0xd0, M720_SOURCE=LOGIKEY|M720_CID };
static BOOL gestureWanted(int d,BOOL front){
    if(!d || !directSides || paused || quitting || dev[d].logiPid!=0xc52b)return FALSE;
    int i=findSource(d,M720_SOURCE);
    return (i>=0 && ext[d].layout.items[i].op) ||
           (front && selected==d && (shape[d]==2 || learning || until || testOnly || i>=0 || !choice[d]));
}
#define GESTURE_SYNC (WM_APP+13)
#ifndef MOUSELITE_TEST
typedef struct {
    HANDLE thread,stop,source,wake;
    HWND target;
    WCHAR path[1024];
} GestureSession;
static GestureSession gesture;
static BYTE gestureHint;
static BOOL gestureRequest(HANDLE f,BYTE u,BYTE idx,BYTE fn,WORD arg,BYTE *p){
    return hidppRequest(f,u,idx,fn,arg,0,p);
}
static BYTE gestureIndex(HANDLE f,BYTE u){
    BYTE p[20];
    if(!gestureRequest(f,u,0,0,5,p) || !p[4] ||
       !gestureRequest(f,u,p[4],0x10,0,p) || memcmp(p+4,"M720 ",5))return 0;
    if(!gestureRequest(f,u,0,0,0x1b04,p))return 0;
    return p[4];
}
static int gestureMode(HANDLE f,BYTE u,BYTE idx){
    BYTE p[20];
    if(!idx || !gestureRequest(f,u,idx,0x20,M720_CID,p) || p[4] || p[5]!=M720_CID)return -1;
    return p[6];
}
static BOOL gestureSet(HANDLE f,BYTE u,BYTE idx,BOOL on){
    BYTE p[20];
    // Bit 1 validates bit 0. No persistent flags, remap, motion or profile writes.
    return hidppRequest(f,u,idx,0x30,M720_CID,on?3:2,p) && !p[4] && p[5]==M720_CID;
}
static DWORD WINAPI gestureWorker(void *ptr){
    GestureSession *s=ptr;
    HANDLE f=CreateFileW(s->path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                         NULL,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    BYTE first=gestureHint?gestureHint:1;
    for(int k=0;k<6 && WaitForSingleObject(s->stop,0)==WAIT_TIMEOUT;k++){
        BYTE unit=(first-1+k)%6+1;
        BYTE index=gestureIndex(f,unit);
        if(!index)continue;
        int before=gestureMode(f,unit,index);
        if(before<0 || WaitForSingleObject(s->stop,0)!=WAIT_TIMEOUT)break;
        gestureHint=unit;
        BOOL own=!(before&5);
        if(own)gestureSet(f,unit,index,TRUE);
        int mode=gestureMode(f,unit,index);
        if(mode>=0 && (mode&5)){
            PostMessageW(s->target,GESTURE_SYNC,(WPARAM)s->source,1);
            HANDLE events[]={s->stop,s->wake};
            while(WaitForMultipleObjects(2,events,FALSE,INFINITE)==WAIT_OBJECT_0+1){
                if(gestureIndex(f,unit)!=index)break;
                int status=gestureMode(f,unit,index);
                if(status<0)break;
                if(!(status&5)){
                    if(WaitForSingleObject(s->stop,0)!=WAIT_TIMEOUT)break;
                    own=TRUE;
                    if(!gestureSet(f,unit,index,TRUE))break;
                }
            }
        }
        if(own){
            // Revalidate after a reconnect. Never undo someone else's diversion.
            for(int retry=0;retry<2;retry++){
                if(gestureIndex(f,unit)!=index)continue;
                int current=gestureMode(f,unit,index);
                if(current<0)continue;
                if(!(current&1) || gestureSet(f,unit,index,FALSE))break;
            }
        }
        break;
    }
    CloseHandle(f);return 0;
}
static void gestureClose(void){
    CloseHandle(gesture.thread);CloseHandle(gesture.stop);CloseHandle(gesture.wake);
    ZeroMemory(&gesture,sizeof gesture);
}
static ULONGLONG gestureRetry;
static void gestureSync(void){
    if(testing)return;
    BOOL front=IsWindowVisible(window) && !IsIconic(window) && GetForegroundWindow()==window;
    HANDLE source=NULL;
    for(int d=1;d<SLOTS;d++)if(gestureWanted(d,front) && dev[d].thumb.source &&
        receiverDevice(dev[d].thumb.source)==d){source=dev[d].thumb.source;break;}
    if(gesture.thread){
        BOOL stopping=WaitForSingleObject(gesture.stop,0)==WAIT_OBJECT_0;
        if(!source || source!=gesture.source || stopping){
            SetEvent(gesture.stop);
            if(WaitForSingleObject(gesture.thread,quitting || !directSides?2400:0)!=WAIT_OBJECT_0){
                if(!quitting)SetTimer(window,11,100,NULL);
                return;
            }
            gestureClose();gestureRetry=0;
        }else if(WaitForSingleObject(gesture.thread,0)==WAIT_OBJECT_0){
            gestureClose();gestureRetry=GetTickCount64()+2000;
        }else return;
    }
    if(!source || GetTickCount64()<gestureRetry)return;
    UINT len=ARRAYSIZE(gesture.path)-1;
    if(GetRawInputDeviceInfoW(source,RIDI_DEVICENAME,gesture.path,&len)==(UINT)-1)return;
    gesture.target=window;gesture.source=source;
    gesture.stop=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!gesture.stop)return;
    gesture.wake=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!gesture.wake){CloseHandle(gesture.stop);return;}
    gesture.thread=CreateThread(NULL,0,gestureWorker,&gesture,0,NULL);
    if(!gesture.thread){CloseHandle(gesture.stop);CloseHandle(gesture.wake);return;}
    // No polling in the steady state. Failed discovery retries on activity.
    SetTimer(window,11,3500,NULL);
}
static void gestureActivity(int d){
    static ULONGLONG last;
    if(dev[d].logiPid!=0xc52b)return;
    ULONGLONG now=GetTickCount64();
    if(gesture.thread && last && now-last>15000){
        SetEvent(gesture.wake);SetTimer(window,11,1200,NULL);
    }
    last=now;
    if(gestureRetry && now>=gestureRetry){
        gestureRetry=0;gestureSync();
    }
}
#else
static void gestureSync(void){}
static void gestureActivity(int d){(void)d;}
#endif
