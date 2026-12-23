// Device zero is an unassigned input source. It never has a profile.
static WCHAR root[MAX_PATH+36];
static int shown;
static Meter unknown;
static void profilePath(int d){
    lstrcpyW(path,root);
    lstrcatW(path,L"m-");lstrcatW(path,dev[d].key);lstrcatW(path,L".bin");
    lstrcpyW(tmp,path);lstrcatW(tmp,L".tmp");
}
static void profileKey(LPCWSTR s,WCHAR *dest){
    unsigned long long id=14695981039346656037ULL;
    for(;*s;s++){
        WCHAR c=*s;if(c>='a' && c<='z')c-=32;
        id=(id^c)*1099511628211ULL;
    }
    wsprintfW(dest,L"%08X%08X",(DWORD)(id>>32),(DWORD)id);
}
// Device names are independent of mappings and learned keys.
static LPCWSTR deviceName(int d){
    return dev[d].alias[0]?dev[d].alias:dev[d].name;
}
static void aliasFile(int d,WCHAR *file){
    lstrcpyW(file,root);lstrcatW(file,L"n-");lstrcatW(file,dev[d].key);lstrcatW(file,L".bin");
}
static void loadAlias(int d){
    WCHAR file[MAX_PATH+70];aliasFile(d,file);
    dev[d].alias[0]=0;
    HANDLE f=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return;
    DWORD n=0,size=sizeof dev[d].alias;
    BOOL ok=GetFileSize(f,NULL)==size && ReadFile(f,dev[d].alias,size,&n,NULL);
    CloseHandle(f);
    if(!ok || n!=size || dev[d].alias[24])dev[d].alias[0]=0;
}
static BOOL saveAlias(int d,LPCWSTR text){
    if(!d || !dev[d].handle || lstrlenW(text)>24)return FALSE;
    WCHAR file[MAX_PATH+70],temp[MAX_PATH+76],buf[25]={0};aliasFile(d,file);
    if(!*text){
        if(!DeleteFileW(file) && GetLastError()!=ERROR_FILE_NOT_FOUND)return FALSE;
    }else{
        lstrcpyW(buf,text);lstrcpyW(temp,file);lstrcatW(temp,L".tmp");
        HANDLE f=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(f==INVALID_HANDLE_VALUE)return FALSE;
        DWORD n=0;BOOL ok=WriteFile(f,buf,sizeof buf,&n,NULL);CloseHandle(f);
        if(!ok || n!=sizeof buf || !MoveFileExW(temp,file,MOVEFILE_REPLACE_EXISTING)){
            DeleteFileW(temp);return FALSE;
        }
    }
    lstrcpyW(dev[d].alias,buf);return TRUE;
}
static void loadProfile(int d){
    if(!d || !dev[d].handle)return;
    profilePath(d);
    unsigned vals[COUNT]={0};
    dev[d].own=config(vals,FALSE);
    if(dev[d].own)memcpy(dev[d].vals,vals,sizeof vals);
    else ZeroMemory(dev[d].vals,sizeof vals);
}
static BOOL saveProfile(int d,unsigned *vals){
    if(!d || !dev[d].handle || !vals || vals[RIGHT_TEST])return FALSE;
    profilePath(d);
    if(!config(vals,TRUE))return FALSE;
    memcpy(dev[d].vals,vals,sizeof map);dev[d].own=TRUE;
    selectMouse(d);rebuild();return TRUE;
}
static int lookup(HANDLE h){
    if(h)for(int d=1;d<SLOTS;d++)if(dev[d].handle==h)return d;
    return 0;
}
static void update(LPCWSTR message);
static void testEvent(int d,int i,BOOL up,BOOL inPad);
#include "learn.h"
#include "auxhid.h"
static void describe(int d,WCHAR *id){
    // Only request the product string, no device reports or serial numbers.
    WCHAR product[128]={0};
    HANDLE file=CreateFileW(id,0,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
    if(file!=INVALID_HANDLE_VALUE){
        HMODULE hid=LoadLibraryExW(L"hid.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(hid){
            typedef BOOLEAN (WINAPI *GetName)(HANDLE,PVOID,ULONG);
            GetName readName=(GetName)(void*)GetProcAddress(hid,"HidD_GetProductString");
            if(!readName || !readName(file,product,sizeof product-2))product[0]=0;
            FreeLibrary(hid);
        }
        CloseHandle(file);
    }
    CharUpperBuffW(id,lstrlenW(id));
    WCHAR *v=wcsstr(id,L"VID_"),*p=wcsstr(id,L"PID_");
    WCHAR vid[5]={0},pid[5]={0};
    BOOL bluetooth=FALSE;
    if(!v && !p && (v=wcsstr(id,L"VID&")) && (p=wcsstr(id,L"PID&")) && p-v>=12){
        v+=4;bluetooth=TRUE;
    }
    if(v)lstrcpynW(vid,v+4,5);
    if(p)lstrcpynW(pid,p+4,5);
    if(vid[0] && pid[0])dev[d].product=MAKELONG(wcstoul(pid,NULL,16),wcstoul(vid,NULL,16));
    if(!lstrcmpW(vid,L"046D") && pid[0])dev[d].logiPid=wcstoul(pid,NULL,16);
    if(!product[0])lstrcpyW(product,wcsstr(id,L"SYNA")?L"触控板 / 内置指针":bluetooth?L"蓝牙鼠标":L"HID 鼠标");
    product[26]=0;
    if(!lstrcmpW(vid,L"046D") && !wcsstr(product,L"Logi"))
        wsprintfW(dev[d].name,L"罗技 %s · %s · #%s",product,pid,dev[d].key+12);
    else if(vid[0] && pid[0])wsprintfW(dev[d].name,L"%s · %s:%s · #%s",product,vid,pid,dev[d].key+12);
    else wsprintfW(dev[d].name,L"%s · #%s",product,dev[d].key+12);
}
static int addDevice(HANDLE h){
    int d=lookup(h);if(!h || d)return d;
    WCHAR id[1024]={0};UINT size=ARRAYSIZE(id)-1;
    if(GetRawInputDeviceInfoW(h,RIDI_DEVICENAME,id,&size)==(UINT)-1 || !id[0])return 0;
    for(d=1;d<SLOTS && dev[d].handle;d++);
    if(d==SLOTS)return 0;
    ZeroMemory(&dev[d],sizeof dev[d]);dev[d].handle=h;
    RID_DEVICE_INFO info={0};UINT bytes=sizeof info;info.cbSize=bytes;
    if(GetRawInputDeviceInfoW(h,RIDI_DEVICEINFO,&info,&bytes)!=(UINT)-1 && info.dwType==RIM_TYPEMOUSE)
        dev[d].declared=info.mouse.dwNumberOfButtons;
    profileKey(id,dev[d].key);describe(d,id);loadAlias(d);loadProfile(d);loadLayout(d);loadStyle(d);
    return d;
}
#include "logi.h"
static void gestureSync(void);
static void gestureActivity(int d);
static DWORD registeredMouse=~0u;
static int registeredAux=-1,registeredLogi=-1;
static void scan(void){
    if(testing)return;
    RAWINPUTDEVICELIST list[256];UINT cap=ARRAYSIZE(list);
    UINT n=GetRawInputDeviceList(list,&cap,sizeof list[0]);
    if(n==(UINT)-1)return;
    expire(TRUE);
    for(int d=1;d<SLOTS;d++)if(dev[d].handle){
        UINT j=0;while(j<n && list[j].hDevice!=dev[d].handle)j++;
        if(j==n){
            dropDevice(d);detachKeys(d);ZeroMemory(&ext[d],sizeof ext[d]);ZeroMemory(&dev[d],sizeof dev[d]);
            if(active==d)active=0;
            if(shown==d)shown=0;
            if(selected==d)selectMouse(0);
        }
    }
    for(UINT j=0;j<n;j++)if(list[j].dwType==RIM_TYPEMOUSE)addDevice(list[j].hDevice);
    logiScan(list,n);scanAux(list,n);syncExtras();
    for(int d=1;d<SLOTS;d++)if(dev[d].logiPid){
        dev[d].thumb.index=0;dev[d].thumb.retry=0;findThumb(d,1);
    }
    registeredAux=registeredLogi=-1;
    rebuild();
}
static void rawRegistration(void){
    if(testing)return;
    RAWINPUTDEVICE raw={1,2,RIDEV_DEVNOTIFY,window};
    if(extraRaw || (split && ((!paused && mask) || anyDown() || until)))raw.dwFlags|=RIDEV_INPUTSINK;
    // DEVNOTIFY can immediately announce all existing mice on registration.
    if(!rawOK || registeredMouse!=raw.dwFlags){
        rawOK=RegisterRawInputDevices(&raw,1,sizeof raw);
        if(rawOK)registeredMouse=raw.dwFlags;
    }
    int auxMode=extraRaw && !paused,logiMode=logiBackground();
    if(registeredAux!=auxMode){listenAux();registeredAux=auxMode;}
    if(channelCount && registeredLogi!=logiMode && logiListen())registeredLogi=logiMode;
}
static void testEvent(int d,int i,BOOL up,BOOL inPad){
    if(arranging && (d!=shown || i<KEYS))return;
    // Some middle clicks arrive without a Raw Input device. Flash only:
    // never switch profiles, save a selection, or mark another mouse verified.
    if(!d && shown){
        if(i>=KEYS)return;
        if(up && (dev[shown].meter.pressed&(1u<<i))){
            meterEvent(&dev[shown].meter,i,TRUE);
            InvalidateRect(window,&pad,FALSE);
        }else if(inPad && !up){
            unknown.flash[i]=GetTickCount64()+150;
            InvalidateRect(window,&pad,FALSE);SetTimer(window,3,165,NULL);
        }
        return;
    }
    if((drawer>=0 || record>=0 || (learning && learnDevice)) && d!=shown && !up)return;
    // Never change the edited profile when clicking a configuration hotspot.
    if(!testOnly && testButton(i) && d!=shown){
        DWORD pos=GetMessagePos();POINT pt={(SHORT)LOWORD(pos),(SHORT)HIWORD(pos)};
        ScreenToClient(window,&pt);
        if(pressedKey>=0 || hitHome(pt)>=0)inPad=FALSE;
    }
    Meter *m=d?&dev[d].meter:&unknown;
    if(up?!(m->pressed&(1u<<i)):!inPad)return;
    meterEvent(m,i,up);
    if(d && i<KEYS){
        if(i<2 && !(dev[d].observed&(1u<<i)))InvalidateRect(child[LINK0+i],NULL,FALSE);
        dev[d].observed|=1u<<i;
    }
    if(d && inPad && !up){
        BOOL changed=shown!=d || selected!=d;
        shown=d;
        if(changed){
            selectMouse(d);focusExtra=-1;ZeroMemory(&unknown,sizeof unknown);
            update(learning?L"已选中鼠标。现在按额外按键或驱动快捷键，Esc 结束。":L"已选中鼠标。按下新扩展键后选择位置，右键点击标记设置动作。");
        }
    }
    InvalidateRect(window,&pad,FALSE);
    if(!up)SetTimer(window,3,165,NULL);
}
// Options+ may send just a window scroll message, even with raw input enabled.
static BOOL horizontalMessage(UINT msg,WPARAM wp,BOOL inPad){
    int i=-1;
    if(msg==WM_MOUSEHWHEEL)i=source(msg,(DWORD)wp);
    if(msg==WM_HSCROLL){
        switch(LOWORD(wp)){
        case SB_LINELEFT:case SB_PAGELEFT:i=6;break;
        case SB_LINERIGHT:case SB_PAGERIGHT:i=7;break;
        }
    }
    if(i<0)return FALSE;
    int d=active?active:selected;
    if(until && GetTickCount64()<until){
        detected=i;until=0;PostMessageW(window,INPUT_CHANGED,4,d);return TRUE;
    }
    if(!inPad)return FALSE;
    if(!d || !(dev[d].logiPressed&(1u<<i)))testEvent(d,i,FALSE,TRUE);
    return TRUE;
}
static void rawButtons(int d,RAWMOUSE *m,BOOL inPad,DWORD time){
    USHORT f=m->usButtonFlags;
    const int idx[]={LEFT_TEST,RIGHT_TEST,2,0,1};
    for(int b=0;b<12;b++)if(f&(1u<<b)){
        int i=b<10?idx[b/2]:b==10?((SHORT)m->usButtonData>0?4:5):((SHORT)m->usButtonData<0?6:7);
        BOOL up=b<10 && (b&1);
        BOOL horizontal=b==11;
        if(horizontal && !m->usButtonData)continue;
        if(d && !testButton(i) && matchRaw(d,i,up,time))continue;
        int device=(!d && horizontal)?(active?active:selected):d;
        testEvent(device,wheelDirection(device,i),up,inPad);
    }
}
static void rawEvent(HRAWINPUT h){
    union { RAWINPUT r; BYTE bytes[1024]; } data;
    UINT size=sizeof data;
    UINT got=GetRawInputData(h,RID_INPUT,&data,&size,sizeof(RAWINPUTHEADER));
    if(got==(UINT)-1 || got<sizeof(RAWINPUTHEADER))return;
    if(data.r.header.dwType==RIM_TYPEHID){
        int d=receiverDevice(data.r.header.hDevice);
        UINT offset=offsetof(RAWINPUT,data.hid.bRawData);
        if((!d && !nAux) || got<offset)return;
        RAWHID *hid=&data.r.data.hid;
        if(!hid->dwSizeHid || hid->dwCount>(got-offset)/hid->dwSizeHid)return;
        DWORD pos=GetMessagePos();POINT p={(SHORT)LOWORD(pos),(SHORT)HIWORD(pos)};
        BOOL zone=inside(p);
        for(DWORD j=0;j<hid->dwCount;j++){
            BYTE *dataAt=data.bytes+offset+j*hid->dwSizeHid;
            if(d)logiEvent(d,dataAt,hid->dwSizeHid,zone);
            else readAux(data.r.header.hDevice,dataAt,hid->dwSizeHid,zone);
        }
        return;
    }
    if(data.r.header.dwType!=RIM_TYPEMOUSE || got<offsetof(RAWINPUT,data.mouse)+sizeof(RAWMOUSE))return;
    RAWMOUSE *m=&data.r.data.mouse;
    if(m->ulExtraInformation==OUTPUT_TAG)return;
    int d=lookup(data.r.header.hDevice);
    if(d && (m->lLastX || m->lLastY || m->usButtonFlags)){active=d;gestureActivity(d);}
    if(!m->usButtonFlags && (!d || (m->ulRawButtons&~31u)==ext[d].raw))return;
    DWORD pos=GetMessagePos();
    POINT p={(SHORT)LOWORD(pos),(SHORT)HIWORD(pos)};
    BOOL zone=inside(p);
    rawExtra(d,m->ulRawButtons,zone);
    rawButtons(d,m,zone,(DWORD)GetMessageTime());
}
// A transition between the two handlers can lose the last button-up report.
static void resetLogi(int d){
    Device *v=&dev[d];
    for(int i=0;i<2;i++)if(v->logiMapped&(1u<<i))releaseOne(d*4+i);
    v->logiPressed=v->logiMapped=0;v->thumb.last=0;
    ZeroMemory(v->sideNative,sizeof v->sideNative);
    ZeroMemory(v->sideHid,sizeof v->sideHid);
    Extension *e=ext+d;
    e->logiGroup=0;ZeroMemory(e->logi,sizeof e->logi);
    for(unsigned i=0;i<e->layout.n;i++){
        if((e->layout.items[i].source&SOURCE_MASK)!=LOGIKEY)continue;
        e->held&=~(1u<<i);
        v->meter.pressed&=~(1u<<(KEYS+i));
    }
    v->meter.pressed&=~3u;
}
static void directLogi(BOOL on){
    if(on==directSides)return;
    directSides=on;
    for(int d=1;d<SLOTS;d++)if(dev[d].logiPid){
        resetLogi(d);
        if(on){dev[d].thumb.index=0;dev[d].thumb.retry=0;findThumb(d,1);}
    }
    if(!quitting){registeredLogi=-1;rawRegistration();}
    gestureSync();
}
static void clearPressed(void){
    unknown.pressed=0;
    for(int d=1;d<SLOTS;d++){dev[d].meter.pressed=0;dev[d].logiPressed&=dev[d].logiMapped;}
}
static int deviceMenu(void){
    HMENU menu=CreatePopupMenu();
    int n=0;
    for(int d=1;d<SLOTS;d++)if(dev[d].handle){
        WCHAR title[204];int k=0;
        for(LPCWSTR c=deviceName(d);*c;c++){
            if(*c=='&')title[k++]='&';
            title[k++]=*c;
        }
        if(dev[d].alias[0])wsprintfW(title+k,L" · #%s",dev[d].key+12);
        else title[k]=0;
        AppendMenuW(menu,MF_STRING|(selected==d?MF_CHECKED:0),d+1,title);n++;
    }
    if(!n)AppendMenuW(menu,MF_GRAYED,0,L"未检测到鼠标");
    RECT r;GetWindowRect(child[DEVICE],&r);
    int x=TrackPopupMenu(menu,TPM_RETURNCMD,r.left,r.bottom,0,window,NULL);
    DestroyMenu(menu);
    return x-1;
}
