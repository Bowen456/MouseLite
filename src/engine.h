// Included by main.c. All mutable input state belongs to the hook thread.
// Action = vk | Ctrl<<8 | Alt<<9 | Shift<<10 | Win<<11 | hold<<12.
// 0 means pass through. Special actions start at 8192.
enum { BLOCK=8192, CLICK, DBL, RIGHT, MIDDLE, UP, DOWN, BACK, NEXT };
enum { COUNT=8, HOLD=4096 };
enum { SLOTS=33, RIGHT_TEST=3, LEFT_TEST=8, KEYS=9, EXTRA_MAX=16 };
typedef struct {
    unsigned pressed,completed;
    ULONGLONG flash[KEYS+EXTRA_MAX];
} Meter;
typedef struct {
    HANDLE source;
    BYTE unit,index;
    BOOL pending;
    int dir,step,carry;
    ULONGLONG last,retry;
} Thumb;
typedef struct {
    Thumb thumb;
    unsigned wheelFlip;
    HANDLE handle;
    WCHAR key[20], name[100];
    WCHAR alias[25];
    BOOL own;
    DWORD logiPid,product,declared;
    unsigned observed;
    BYTE logiIndex,logiUnit,logiPressed,logiMapped;
    ULONGLONG sideHid[2],sideNative[2];
    ULONGLONG logiLast;
    ULONGLONG tiltNative[2],tiltHid[2];
    unsigned vals[COUNT];
    Meter meter;
} Device;
static Device dev[SLOTS];
static int selected,active;
static unsigned map[COUNT], held[4*SLOTS], swallowed[4*SLOTS];
static BOOL split, rawOK, testOnly, learning;
static RECT pad;
static int drawer=-1;
static unsigned *bindings(int d){return dev[d].vals;}
static void selectMouse(int d){
    selected=d;memcpy(map,bindings(d),sizeof map);
}
static BOOL paused;
static ULONGLONG until;
static int detected=-1;
static unsigned failed;
static HHOOK hook;
static HWND window;
#define INPUT_CHANGED (WM_APP+7)
static BOOL testButton(int i){return i==LEFT_TEST || i==RIGHT_TEST;}
static BOOL valid(unsigned a,int i) {
    if (!a || (a>=BLOCK && a<=NEXT)) return TRUE;
    unsigned v=a&255;
    return a<8192 && v>=8 && v<=254 && (!(a&HOLD) || (i<4 && !(a&3840)));
}
static int source(UINT m,DWORD data) {
    switch(m) {
    case WM_XBUTTONDOWN: case WM_XBUTTONUP:
        return HIWORD(data)==1?0:HIWORD(data)==2?1:-1;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP:return 2;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP:return RIGHT_TEST;
    case WM_MOUSEWHEEL:return (SHORT)HIWORD(data)>0?4:5;
    case WM_MOUSEHWHEEL:return !HIWORD(data)?-1:(SHORT)HIWORD(data)<0?6:7;
    }
    return -1;
}
static void key(INPUT *a,UINT vk,BOOL release) {
    a->type=INPUT_KEYBOARD;
    a->ki.wVk=(WORD)vk;
    UINT sc=MapVirtualKeyW(vk,MAPVK_VK_TO_VSC_EX);
    a->ki.wScan=LOBYTE(sc);
    if ((sc&0xff00)==0xe000 || (vk>=VK_PRIOR && vk<=VK_DOWN) ||
        vk==VK_INSERT || vk==VK_DELETE || vk==VK_SNAPSHOT ||
        (vk>=VK_BROWSER_BACK && vk<=VK_LAUNCH_APP2))
        a->ki.dwFlags|=KEYEVENTF_EXTENDEDKEY;
    if(release) a->ki.dwFlags|=KEYEVENTF_KEYUP;
}
#define OUTPUT_TAG 0x4d4c3201
static void output(INPUT *a,UINT n) {
    for(UINT j=0;j<n;j++){
        if(a[j].type==INPUT_MOUSE)a[j].mi.dwExtraInfo=OUTPUT_TAG;
        else if(a[j].type==INPUT_KEYBOARD)a[j].ki.dwExtraInfo=OUTPUT_TAG;
    }
    if(n && SendInput(n,a,sizeof(INPUT))!=n) {
        ++failed;
        PostMessageW(window,INPUT_CHANGED,1,0);
    }
}
static void action(unsigned a,int i) {
    if (a==BLOCK || !a) return;
    INPUT b[10]={0};
    UINT n=0;
    if (a>=CLICK) {
        if(a==UP || a==DOWN) {
            b[0].mi.dwFlags=MOUSEEVENTF_WHEEL;
            b[0].mi.mouseData=(DWORD)(a==UP?120:-120);
            n=1;
        } else {
            DWORD f=a==RIGHT?MOUSEEVENTF_RIGHTDOWN:a==MIDDLE?MOUSEEVENTF_MIDDLEDOWN:
                a>=BACK?MOUSEEVENTF_XDOWN:MOUSEEVENTF_LEFTDOWN;
            n=a==DBL?4:2;
            for(UINT j=0;j<n;j++) {
                b[j].mi.dwFlags=f<<(j%2);
                if(a>=BACK) b[j].mi.mouseData=a==BACK?1:2;
            }
        }
    } else {
        unsigned v=a&255;
        if(a&HOLD) {
            for(int j=0;j<4*SLOTS;j++) if(held[j]==v) {held[i]=v;return;}
            if(GetAsyncKeyState(v)&0x8000) return;
            held[i]=v;
            key(b,v,FALSE);
            n=1;
        } else {
            const unsigned mods[]={VK_CONTROL,VK_MENU,VK_SHIFT,VK_LWIN};
            unsigned add=0;
            for(int j=0;j<4;j++) if((a&(256u<<j)) &&
                 !(GetAsyncKeyState(mods[j])&0x8000) &&
                 !(j==3 && (GetAsyncKeyState(VK_RWIN)&0x8000))) {
                add|=1u<<j;
                key(&b[n++],mods[j],FALSE);
            }
            if(!(GetAsyncKeyState(v)&0x8000)) {
                key(&b[n++],v,FALSE);
                key(&b[n++],v,TRUE);
            }
            for(int j=3;j>=0;j--) if(add&(1u<<j)) key(&b[n++],mods[j],TRUE);
        }
    }
    output(b,n);
}
static void releaseOne(int i) {
    unsigned v=held[i]; held[i]=0;
    if(!v) return;
    for(int j=0;j<4*SLOTS;j++) if(held[j]==v) return;
    INPUT a={0}; key(&a,v,TRUE); output(&a,1);
}
static void releaseAll(void) {
    for(int i=0;i<4*SLOTS;i++) releaseOne(i);
}
#include "route.h"

