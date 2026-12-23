// Raw input has the device identity. WH_MOUSE_LL alone has no device handle.
// Defer only events where a device-specific decision is needed.
typedef struct {
    int i, hint;
    BOOL up;
    SHORT delta;
    DWORD time;
    ULONGLONG expiry;
} Pending;
static Pending queue[96];
static int countPending;
static unsigned mask;
static void rebuild(void){
    split=FALSE;mask=0;
    for(int d=1;d<SLOTS;d++){
        if(!dev[d].handle || (!dev[d].own && !dev[d].wheelFlip))continue;
        split=TRUE;
        if(dev[d].wheelFlip&1)mask|=0x30;
        if(dev[d].wheelFlip&2)mask|=0xc0;
        for(int i=0;i<COUNT;i++)if(!testButton(i) && dev[d].vals[i])mask|=1u<<i;
    }
}
static BOOL overApp(POINT p){
    if(!IsWindowVisible(window) || IsIconic(window))return FALSE;
    HWND target=WindowFromPoint(p);
    return target==window || (target && IsChild(window,target));
}
static BOOL inside(POINT p){
    if(testOnly)return overApp(p);
    if(!IsWindowVisible(window) || IsIconic(window))return FALSE;
    POINT client=p; ScreenToClient(window,&client);
    return PtInRect(&pad,client) && WindowFromPoint(p)==window;
}
// Let native controls consume scrolling while choosing an assignment.
static BOOL localWheel(POINT p){
    if(drawer<0 || !IsWindowVisible(window) || IsIconic(window))return FALSE;
    HWND target=WindowFromPoint(p);
    return target==window || IsChild(window,target);
}
static BOOL isUp(UINT m){
    return m==WM_XBUTTONUP || m==WM_MBUTTONUP || m==WM_RBUTTONUP || m==WM_LBUTTONUP;
}
static int owner(int i,int hint){
    if(i>=4 || swallowed[4*hint+i])return hint;
    for(int d=0;d<SLOTS;d++) if(swallowed[4*d+i])return d;
    return hint;
}
static BOOL anyDown(void){
    for(int j=0;j<4*SLOTS;j++)if(swallowed[j])return TRUE;
    return FALSE;
}
// Some receivers report one tilt twice: a HID++ button transition and
// a horizontal wheel message. Only coalesce across these two paths.
static BOOL tiltAction(int d,int i,BOOL fromHid){
    if(paused || i<6 || i>7 || !bindings(d)[i])return FALSE;
    Device *v=&dev[d];int k=i-6;
    ULONGLONG now=GetTickCount64();
    if(fromHid){
        if(v->tiltNative[k] && now-v->tiltNative[k]<=60){
            v->tiltNative[k]=0;return TRUE;
        }
        v->tiltHid[k]=now;
    }else{
        if(v->tiltHid[k] && ((v->logiPressed&(1u<<i)) || now-v->tiltHid[k]<=60)){
            if(!(v->logiPressed&(1u<<i)))v->tiltHid[k]=0;
            return TRUE;
        }
        v->tiltNative[k]=now;
    }
    action(bindings(d)[i],i);return TRUE;
}
// Pair only different transports for the same mouse and same button.
static BOOL sideDuplicate(Device *v,int i,BOOL hid){
    ULONGLONG now=GetTickCount64();
    ULONGLONG *other=hid?v->sideNative:v->sideHid;
    if(other[i] && now-other[i]<=60){other[i]=0;return TRUE;}
    (hid?v->sideHid:v->sideNative)[i]=now;
    return FALSE;
}
static void original(int i,BOOL up,SHORT delta){
    INPUT b={0};
    b.mi.dwExtraInfo=OUTPUT_TAG;
    if(i<4){
        b.mi.dwFlags=(i<2?MOUSEEVENTF_XDOWN:i==2?MOUSEEVENTF_MIDDLEDOWN:MOUSEEVENTF_RIGHTDOWN)<<(up?1:0);
        if(i<2)b.mi.mouseData=i+1;
    }else{
        b.mi.dwFlags=i<6?MOUSEEVENTF_WHEEL:MOUSEEVENTF_HWHEEL;
        b.mi.mouseData=(DWORD)(LONG)delta;
    }
    output(&b,1);
}
static void dropDevice(int d){
    for(int i=0;i<4;i++){
        int j=4*d+i;
        if(swallowed[j]==2)original(i,TRUE,0);
        releaseOne(j);swallowed[j]=0;
    }
    dev[d].logiMapped=dev[d].logiPressed=0;
    dev[d].meter.pressed=0;
}
static int wheelDirection(int d,int i){
    if(!d || i<4 || i>7 || paused)return i;
    if(i<6)return (dev[d].wheelFlip&1)?i^1:i;
    // Keep tilt independent when a dedicated thumb channel exists.
    return (dev[d].wheelFlip&2) && !dev[d].thumb.index?i^1:i;
}
static BOOL dispatch(int d,int i,BOOL up,SHORT delta,BOOL replay){
    if(testButton(i))return FALSE;
    int j=4*d+i;
    if(up){
        if(i>=4 || !swallowed[j]){
            if(replay)original(i,TRUE,0);
            return replay;
        }
        if(swallowed[j]==2)original(i,TRUE,0);
        swallowed[j]=0;releaseOne(j);
        if(paused || !mask)PostMessageW(window,INPUT_CHANGED,0,0);
        return TRUE;
    }
    if(i<4 && swallowed[j])return TRUE;
    int mapped=wheelDirection(d,i);
    BOOL flipped=mapped!=i;
    if(flipped){i=mapped;delta=(SHORT)-delta;}
    if(until && GetTickCount64()<until){
        detected=i;until=0;PostMessageW(window,INPUT_CHANGED,2,0);
    }else{
        unsigned a=bindings(d)[i];
        if(paused || !a){
            if(flipped){original(i,FALSE,delta);return TRUE;}
            if(replay){
                if(i<4)swallowed[j]=2;
                original(i,FALSE,delta);
            }
            return replay;
        }
        if(i<2 && dev[d].logiPid && sideDuplicate(dev+d,i,FALSE)){
            swallowed[j]=1;return TRUE;
        }
        if(i==6 || i==7)tiltAction(d,i,FALSE);
        else action(a,j);
    }
    if(i<4)swallowed[j]=1;
    return TRUE;
}
static void finish(int k,int d){
    Pending p=queue[k];
    --countPending;
    memmove(queue+k,queue+k+1,(countPending-k)*sizeof(Pending));
    if(!countPending)KillTimer(window,2);
    if(d<0)d=p.up?owner(p.i,p.hint):p.hint;
    dispatch(d,p.i,p.up,p.delta,TRUE);
}
static void expire(BOOL all){
    while(countPending && (all || queue[0].expiry<=GetTickCount64()))finish(0,-1);
}
static BOOL matchRaw(int d,int i,BOOL up,DWORD time){
    for(int k=0;k<countPending;k++){
        Pending *p=&queue[k];
        LONG dt=(LONG)(time-p->time);
        if(p->i==i && p->up==up && dt>=-3 && dt<=40){
            finish(k,d);return TRUE;
        }
    }
    return FALSE;
}
static BOOL route(int i,BOOL up,SHORT delta,DWORD time){
    if(testButton(i))return FALSE;
    int d=active;
    if(!split || !rawOK){
        if(!rawOK)d=0;
        if(up)d=owner(i,d);
        return dispatch(d,i,up,delta,FALSE);
    }
    BOOL need=until || (!paused && (mask&(1u<<i)));
    if(up){
        need=FALSE;
        for(int j=i;j<4*SLOTS;j+=4)if(swallowed[j])need=TRUE;
        for(int k=0;k<countPending;k++)if(queue[k].i==i && !queue[k].up)need=TRUE;
    }
    if(!need)return FALSE;
    if(countPending==(int)ARRAYSIZE(queue))finish(0,-1);
    if(!countPending && !SetTimer(window,2,10,NULL))return dispatch(up?owner(i,d):d,i,up,delta,FALSE);
    queue[countPending++]=(Pending){i,d,up,delta,time,GetTickCount64()+10};
    return TRUE;
}
static void meterEvent(Meter *m,int i,BOOL up){
    unsigned bit=1u<<i;
    if(up){
        if(m->pressed&bit)m->completed|=bit;
        m->pressed&=~bit;
    }else{
        if(i<4 || i>=LEFT_TEST)m->pressed|=bit;
        else m->completed|=bit;
        m->flash[i]=GetTickCount64()+150;
    }
}
enum {UNTESTED,TRIGGERED,VERIFIED};
static int signalState(const Meter *m,int i,ULONGLONG now){
    if((m->pressed&(1u<<i)) || m->flash[i]>now)return TRIGGERED;
    return m->completed&(1u<<i)?VERIFIED:UNTESTED;
}
#define TEST_SIGNAL (WM_APP+14)
static unsigned testSwallowed;
static LRESULT CALLBACK mouse(int code,WPARAM w,LPARAM l) {
    if(code==HC_ACTION && w!=WM_MOUSEMOVE && w!=WM_LBUTTONDOWN && w!=WM_LBUTTONUP && w!=WM_RBUTTONDOWN && w!=WM_RBUTTONUP) {
        MSLLHOOKSTRUCT *p=(MSLLHOOKSTRUCT*)l;
        int key=source((UINT)w,p->mouseData);
        if(key>=0 && !testButton(key) && p->dwExtraInfo!=OUTPUT_TAG){
            BOOL up=isUp((UINT)w);
            unsigned bit=1u<<key;
            if((up && (testSwallowed&bit)) || (!up && testOnly && overApp(p->pt))){
                if(key<4){
                    if(up)testSwallowed&=~bit;
                    else testSwallowed|=bit;
                }
                PostMessageW(window,TEST_SIGNAL,key,up);return 1;
            }
        }
        if((w==WM_MOUSEHWHEEL || w==WM_MOUSEWHEEL) && localWheel(p->pt))return CallNextHookEx(NULL,code,w,l);
        if(w==WM_MOUSEHWHEEL && (p->flags&LLMHF_INJECTED) && p->dwExtraInfo!=OUTPUT_TAG){
            int i=source((UINT)w,p->mouseData);
            if(i>=0 && !inside(p->pt) && dispatch(active,i,FALSE,(SHORT)HIWORD(p->mouseData),FALSE))return 1;
        }else if(!(p->flags&LLMHF_INJECTED)){
            int i=source((UINT)w,p->mouseData);
            if(i>=0 && (!inside(p->pt) || (isUp((UINT)w) && anyDown())) &&
              route(i,isUp((UINT)w),(SHORT)HIWORD(p->mouseData),p->time))return 1;
        }
    }
    return CallNextHookEx(NULL,code,w,l);
}
