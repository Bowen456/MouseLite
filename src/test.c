#define UNICODE
#include <windows.h>
#include <stdio.h>
static INPUT seq[128];static unsigned n,physical;
static UINT capture(UINT count,INPUT *p,int size){
    memcpy(&seq[n],p,count*size);n+=count;return count;
}
#define GetAsyncKeyState(v) ((unsigned)(v)==physical?0x8000:0)
#define SendInput capture
#define PostMessageW(a,b,c,d) ((void)0)
#define SetTimer(a,b,c,d) (1)
#define KillTimer(a,b) ((void)0)
#include "engine.h"
#include "actions.h"
#define check(x) do{if(!(x)){printf("FAIL line %d\n",__LINE__);return 1;}}while(0)
static BOOL intercept(UINT m,DWORD data){
    int i=source(m,data);if(i<0)return FALSE;
    memcpy(dev[1].vals,map,sizeof map);
    return dispatch(1,i,isUp(m),(SHORT)HIWORD(data),FALSE);
}
int main(void){
    (void)window;(void)hook;(void)mouse;
    DWORD one=1u<<16,two=2u<<16;
    check(!intercept(WM_XBUTTONDOWN,one) && !intercept(WM_XBUTTONDOWN,3u<<16));
    check(!intercept(WM_LBUTTONDOWN,0) && !intercept(WM_MOUSEMOVE,0));
    map[0]=256+'C';map[1]=256+'V';
    check(intercept(WM_XBUTTONDOWN,one)&&intercept(WM_XBUTTONUP,one));
    check(n==4 && seq[0].ki.wVk==VK_CONTROL && seq[1].ki.wVk=='C' && (seq[2].ki.dwFlags&2) && seq[3].ki.wVk==VK_CONTROL && (seq[3].ki.dwFlags&2));
    physical=VK_CONTROL;
    check(intercept(WM_XBUTTONDOWN,two)&&intercept(WM_XBUTTONUP,two));
    check(n==6 && seq[4].ki.wVk=='V' && seq[5].ki.wVk=='V');
    physical=0;paused=1;
    check(!intercept(WM_XBUTTONDOWN,one));
    until=GetTickCount64()+5000;
    check(intercept(WM_XBUTTONDOWN,two)&&intercept(WM_XBUTTONUP,two)&&detected==1&&n==6);
    paused=0;map[RIGHT_TEST]=BLOCK;
    check(!intercept(WM_RBUTTONDOWN,0) && !intercept(WM_RBUTTONUP,0) && n==6);
    until=GetTickCount64()+5000;
    check(!route(RIGHT_TEST,FALSE,0,120) && !route(RIGHT_TEST,TRUE,0,121) && until && !countPending);
    until=0;map[2]=map[1]=HOLD+VK_SHIFT;
    check(intercept(WM_MBUTTONDOWN,0)&&intercept(WM_XBUTTONDOWN,two)&&n==7);
    check(intercept(WM_XBUTTONUP,two)&&n==7);
    releaseAll();check(n==8 && seq[7].ki.wVk==VK_SHIFT && (seq[7].ki.dwFlags&2));
    check(intercept(WM_MBUTTONUP,0)&&n==8);
    map[4]=DBL;map[5]=BLOCK;map[6]=BACK;map[7]=NEXT;
    check(intercept(WM_MOUSEWHEEL,one)&&n==12&&seq[11].mi.dwFlags==MOUSEEVENTF_LEFTUP);
    check(intercept(WM_MOUSEWHEEL,0xffff0000)&&n==12);
    check(intercept(WM_MOUSEHWHEEL,one)&&seq[12].mi.mouseData==2&&seq[13].mi.dwFlags==MOUSEEVENTF_XUP);
    check(intercept(WM_MOUSEHWHEEL,0xffff0000)&&seq[14].mi.mouseData==1);
    check(!valid(65535,0)&&!valid(HOLD+'A',4)&&!valid(256,0));
    for(unsigned i=0;i<ARRAYSIZE(options);i++) {
        WCHAR buf[128]; label(options[i].code,buf,TRUE);
        check(*buf && valid(options[i].code,0));
    }
    puts("PASS engine: pass-through, seven configurable sources, fixed right click, copy/paste, held modifiers, pause, detection, releases, mouse output, config validation, preset labels");
    n=0;rawOK=TRUE;ZeroMemory(dev,sizeof dev);
    dev[1].handle=(HANDLE)1;dev[2].handle=(HANDLE)2;
    dev[1].own=dev[2].own=TRUE;
    dev[1].vals[0]='A';dev[2].vals[0]='B';
    dev[1].vals[1]=256+'V';dev[1].vals[4]=DBL;
    rebuild();selectMouse(2);
    check(split && map[0]=='B');
    until=GetTickCount64()+5000;
    check(!route(RIGHT_TEST,FALSE,0,180) && !route(RIGHT_TEST,TRUE,0,181) && until && !countPending);
    until=0;
    active=2;
    check(route(0,FALSE,0,200) && n==0);
    check(!matchRaw(1,0,FALSE,160));
    check(matchRaw(1,0,FALSE,200) && n==2 && seq[0].ki.wVk=='A');
    check(route(0,FALSE,0,201) && matchRaw(2,0,FALSE,201) && n==4 && seq[2].ki.wVk=='B');
    check(route(0,TRUE,0,210) && matchRaw(2,0,TRUE,210) && anyDown());
    check(route(0,TRUE,0,211) && matchRaw(1,0,TRUE,211) && !anyDown());
    check(route(1,FALSE,0,220) && matchRaw(2,1,FALSE,220) && seq[4].mi.dwFlags==MOUSEEVENTF_XDOWN);
    check(route(1,TRUE,0,221) && matchRaw(2,1,TRUE,221) && seq[5].mi.dwFlags==MOUSEEVENTF_XUP);
    check(route(4,FALSE,30,231) && matchRaw(2,4,FALSE,231) && seq[6].mi.mouseData==30);
    dev[1].vals[0]=HOLD+'K';active=1;
    check(route(0,FALSE,0,240));expire(TRUE);check(seq[7].ki.wVk=='K');
    active=2;check(route(0,TRUE,0,241));expire(TRUE);
    check(seq[8].ki.wVk=='K' && (seq[8].ki.dwFlags&KEYEVENTF_KEYUP) && !anyDown());
    check(route(0,FALSE,0,250)&&matchRaw(1,0,FALSE,250));dropDevice(1);
    check(!anyDown() && seq[10].ki.wVk=='K' && (seq[10].ki.dwFlags&KEYEVENTF_KEYUP));
    for(int i=0;i<KEYS;i++){
        Meter *a=&dev[1].meter;meterEvent(a,i,FALSE);
        check(signalState(a,i,GetTickCount64())==TRIGGERED && !dev[2].meter.completed);
        if(i<4 || i==8){
            check(a->pressed==(1u<<i));meterEvent(a,i,TRUE);
            check(!a->pressed);
        }else check(!a->pressed);
        check(signalState(a,i,a->flash[i]+1)==VERIFIED);
    }
    dev[1].own=FALSE;ZeroMemory(dev[1].vals,sizeof map);selectMouse(1);
    check(!map[0] && !bindings(0)[0] && bindings(2)[0]=='B');
    check(!dispatch(0,0,FALSE,0,FALSE));
    Meter fresh={0};meterEvent(&fresh,0,TRUE);
    check(signalState(&fresh,0,GetTickCount64())==UNTESTED);
    meterEvent(&fresh,1,FALSE);meterEvent(&fresh,2,FALSE);
    check(signalState(&fresh,1,fresh.flash[1]+400)==TRIGGERED && fresh.pressed==6);
    meterEvent(&fresh,1,TRUE);
    check(signalState(&fresh,1,fresh.flash[1]+400)==VERIFIED && fresh.pressed==4);
    puts("PASS independent devices, concurrent presses, unplug release, nine live indicators, held keys, unmatched release");
    n=0;dev[1].own=TRUE;
    dev[1].vals[6]='L';dev[1].vals[7]='R';
    check(tiltAction(1,6,TRUE) && n==2 && seq[0].ki.wVk=='L');
    check(dispatch(1,6,FALSE,-120,FALSE) && n==2);
    check(dispatch(1,7,FALSE,120,FALSE) && n==4 && seq[2].ki.wVk=='R');
    check(tiltAction(1,7,TRUE) && n==4);
    check(tiltAction(1,7,TRUE) && n==6);
    check(!tiltAction(2,7,TRUE) && n==6);
    check(source(WM_MOUSEHWHEEL,0)==-1);
    puts("PASS wheel tilt left/right, separate mappings, duplicate suppression in both orders");
    return 0;
}
