// MX Master family on a Bolt receiver. Discover the live HID++ feature
// index and resolution, never change diversion or the firmware direction.
#define THUMB_READY (WM_APP+12)
#ifndef MOUSELITE_TEST
// RIDI_DEVICENAME requires a DWORD-aligned buffer.
typedef struct { HWND target;HANDLE channel;WCHAR path[1024];BYTE first; } ThumbQuery;
_Static_assert(offsetof(ThumbQuery,path)%sizeof(DWORD)==0,"Raw Input path must be DWORD-aligned");
static BOOL thumbIO(HANDLE file,BYTE *packet,BOOL read){
    OVERLAPPED ov={0};DWORD size=0;
    ov.hEvent=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!ov.hEvent)return FALSE;
    BOOL ok=read?ReadFile(file,packet,20,&size,&ov):WriteFile(file,packet,20,&size,&ov);
    if(!ok && GetLastError()==ERROR_IO_PENDING){
        if(WaitForSingleObject(ov.hEvent,320)!=WAIT_OBJECT_0)CancelIoEx(file,&ov);
        ok=GetOverlappedResult(file,&ov,&size,TRUE);
    }
    CloseHandle(ov.hEvent);
    return ok && size==20;
}
// Separate software IDs keep concurrent wheel and gesture replies distinct.
static BOOL hidppRequest(HANDLE file,BYTE unit,BYTE index,BYTE fn,WORD arg,BYTE flags,BYTE sw,BYTE *reply){
    BYTE req[20]={0x11,unit,index,(BYTE)(fn|sw),HIBYTE(arg),LOBYTE(arg),flags};
    if(!thumbIO(file,req,FALSE))return FALSE;
    for(int k=0;k<32 && thumbIO(file,reply,TRUE);k++){
        if(reply[0]!=0x11 || reply[1]!=unit)continue;
        if(reply[2]==0xff && reply[3]==index && reply[4]==req[3])return FALSE;
        if(reply[2]==index && reply[3]==req[3])return TRUE;
    }
    return FALSE;
}
static BOOL thumbRead(HANDLE file,BYTE unit,BYTE index,BYTE fn,BYTE *reply){
    return hidppRequest(file,unit,index,fn,index?0:0x2150,0,0x0e,reply);
}
static DWORD WINAPI thumbQuery(void *ptr){
    ThumbQuery *q=ptr;DWORD result=0;
    HANDLE file=CreateFileW(q->path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            NULL,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,NULL);
    if(file!=INVALID_HANDLE_VALUE){
        for(unsigned k=0;k<6;k++){
            BYTE unit=(q->first-1+k)%6+1,p[20];
            // A waking receiver may miss the first feature query.
            if(!thumbRead(file,unit,0,0,p) && (k || !thumbRead(file,unit,0,0,p)))continue;
            if(!p[4])continue;
            BYTE idx=p[4];
            if(!thumbRead(file,unit,idx,0,p))continue;
            unsigned native=(p[4]<<8)|p[5],fine=(p[6]<<8)|p[7];
            if(!native || !fine || !thumbRead(file,unit,idx,0x10,p) || p[4]!=1)continue;
            unsigned step=(fine+native/2)/native;
            result=MAKELONG(MAKEWORD(unit,idx),max(1u,min(255u,step)));break;
        }
        CloseHandle(file);
    }
    PostMessageW(q->target,THUMB_READY,(WPARAM)q->channel,result);
    HeapFree(GetProcessHeap(),0,q);return 0;
}
#endif
static void findThumb(int d,BYTE first){
#ifndef MOUSELITE_TEST
    Thumb *t=&dev[d].thumb;
    if(testing || !directSides || dev[d].logiPid!=0xc548 || !t->source ||
       t->pending || t->index || GetTickCount64()<t->retry)return;
    ThumbQuery *q=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof *q);
    if(!q)return;
    q->target=window;q->channel=t->source;q->first=first;
    UINT size=ARRAYSIZE(q->path)-1;
    if(GetRawInputDeviceInfoW(q->channel,RIDI_DEVICENAME,q->path,&size)!=(UINT)-1 && q->path[0]){
        HANDLE job=CreateThread(NULL,0,thumbQuery,q,0,NULL);
        if(job){CloseHandle(job);t->pending=TRUE;return;}
    }
    HeapFree(GetProcessHeap(),0,q);t->retry=GetTickCount64()+3000;
#else
    (void)d;(void)first;
#endif
}
static void thumbReady(HANDLE source,DWORD result){
    int d=receiverDevice(source);
    if(!d || dev[d].thumb.source!=source)return;
    Thumb *t=&dev[d].thumb;
    t->pending=FALSE;
    if(!result){t->retry=GetTickCount64()+2500;return;}
    t->unit=LOBYTE(result);t->index=HIBYTE(result);t->step=HIWORD(result);
    t->last=0;
}
// A single fine tick moves immediately. Further motion uses the wheel's
// resolution, not a per-packet key repeat or a fixed time debounce.
static BOOL thumbReport(int d,const BYTE *p,UINT size,BOOL zone){
    if(size<20 || p[0]!=0x11 || !p[1] || p[1]>6 || p[3] || !p[2])return FALSE;
    Device *v=dev+d;Thumb *t=&v->thumb;
    if(!t->index){
        if(p[8]==1 || p[8]==2)findThumb(d,p[1]);
        return FALSE;
    }
    if(p[1]!=t->unit || p[2]!=t->index)return FALSE;
    int delta=(SHORT)((p[4]<<8)|p[5]);
    if(!delta || p[8]>3){
        if(p[8]==3 || !(p[9]&2))t->last=0;
        return TRUE;
    }
    // On the dedicated MX channel, forward is negative in the user's
    // scroll test. Windows horizontal-wheel events have their own sign.
    BOOL forward=delta<0;
    int dir=(forward==!!(v->wheelFlip&2))?6:7;
    ULONGLONG now=GetTickCount64();
    active=d;
    if(until && now<until){
        detected=dir;until=0;PostMessageW(window,INPUT_CHANGED,4,d);t->last=0;return TRUE;
    }
    if(zone){
        v->meter.flash[dir^1]=0;
        testEvent(d,dir,FALSE,TRUE);t->last=0;return TRUE;
    }
    if(!directSides || paused || learning || record>=0 || !t->step){t->last=0;return TRUE;}
    BOOL first=!t->last || t->dir!=dir || now-t->last>180 || p[8]==1;
    t->dir=dir;t->last=p[8]==3?0:now;
    t->carry=(first?0:t->carry)+abs(delta)-first;
    int steps=min(6,first+t->carry/t->step);
    t->carry%=t->step;
    if(steps){
        unsigned op=bindings(d)[dir];
        if(op)action(op,dir);
        else original(dir,FALSE,(SHORT)((dir==6?-1:1)*WHEEL_DELTA*steps));
    }
    return TRUE;
}
