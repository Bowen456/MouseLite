// Passive button notifications. Thumb wheel discovery only queries
// feature metadata and status. No diversion or profile changes.
typedef struct {HANDLE source;int mouse;} Channel;
static Channel channels[2*SLOTS];
static int channelCount;
static void logiScan(const RAWINPUTDEVICELIST *list,UINT n){
    channelCount=0;
    for(UINT j=0;j<n && channelCount<2*SLOTS;j++){
        if(list[j].dwType!=RIM_TYPEHID)continue;
        RID_DEVICE_INFO info={0};UINT size=sizeof info;info.cbSize=size;
        if(GetRawInputDeviceInfoW(list[j].hDevice,RIDI_DEVICEINFO,&info,&size)==(UINT)-1 ||
            info.dwType!=RIM_TYPEHID || info.hid.dwVendorId!=0x046d ||
            info.hid.usUsagePage!=0xff00 || (info.hid.usUsage!=1 && info.hid.usUsage!=2))continue;
        int target=0;
        for(int d=1;d<SLOTS;d++)if(dev[d].handle && dev[d].logiPid && dev[d].logiPid==info.hid.dwProductId){
            if(target){target=0;break;} // don't guess between identical receivers
            target=d;
        }
        if(target){
            channels[channelCount++]=(Channel){list[j].hDevice,target};
            if(info.hid.usUsage==2 && dev[target].thumb.source!=list[j].hDevice)
                dev[target].thumb=(Thumb){.source=list[j].hDevice};
        }
    }
}
static BOOL directSides;
static BOOL logiBackground(void){
    return !paused && ((mask&0xc0) || extraLogi || (directSides && channelCount));
}
static BOOL logiListen(void){
    RAWINPUTDEVICE reg[2]={{0xff00,1,0,window},{0xff00,2,0,window}};
    if(logiBackground())reg[0].dwFlags=reg[1].dwFlags=RIDEV_INPUTSINK;
    return RegisterRawInputDevices(reg,2,sizeof reg[0]);
}
static int receiverDevice(HANDLE h){
    for(int j=0;j<channelCount;j++)if(channels[j].source==h)return channels[j].mouse;
    return 0;
}
#include "thumb-wheel.h"
static BOOL controlReport(Device *devp,const BYTE *p,UINT size,BYTE *bits){
    if(size<7 || !((p[0]==0x11 && size>=20) || p[0]==0x10) ||
       (!p[1] || (p[1]>6 && p[1]!=255)) || !p[2] || p[2]>=0x80 || p[3])return FALSE;
    BYTE pressed=0;
    for(UINT j=4;j+1<size && j<12;j+=2){
        unsigned id=(p[j]<<8)|p[j+1];
        if(!id)break;
        if(id==0x53)pressed|=1;
        if(id==0x56)pressed|=2;
        if(id==0x5b || id==0x5a)pressed|=1u<<6;
        if(id==0x5d || id==0x5c)pressed|=1u<<7;
    }
    if(!pressed && (!devp->logiPressed || devp->logiUnit!=p[1] || devp->logiIndex!=p[2]))return FALSE;
    if(pressed){
        devp->logiUnit=p[1];devp->logiIndex=p[2];
    }
    if(pressed==devp->logiPressed)return FALSE;
    *bits=pressed;return TRUE;
}
static void logiSide(int d,int i,BOOL up,BOOL inPad){
    Device *v=dev+d;unsigned bit=1u<<i;
    int j=4*d+i;
    if(up){
        if(v->logiMapped&bit){
            v->logiMapped&=~bit;
            releaseOne(j);
        }
        return;
    }
    unsigned op=bindings(d)[i];
    if(!directSides || paused || inPad || learning || record>=0 || !op ||
       swallowed[j] || sideDuplicate(v,i,TRUE))return;
    v->logiMapped|=bit;
    action(op,j);
}
static void logiEvent(int d,const BYTE *p,UINT size,BOOL inPad){
    if(d && thumbReport(d,p,size,inPad))return;
    if(d && (inPad || learning || until || extraLogi || ext[d].logiGroup))logiExtra(d,p,size,inPad);
    if(!d || !(inPad || until || dev[d].logiPressed || dev[d].logiMapped || logiBackground()))return;
    Device *v=dev+d;BYTE bits;
    if(!controlReport(v,p,size,&bits))return;
    unsigned changed=v->logiPressed^bits;
    v->logiPressed=bits;active=d;
    if(changed&3)v->logiLast=GetTickCount64();
    for(int i=0;i<COUNT;i++)if(changed&(1u<<i)){
        BOOL up=!(bits&(1u<<i));
        if(!up && until && GetTickCount64()<until){
            detected=i;until=0;PostMessageW(window,INPUT_CHANGED,2,d);
        }else if(i==6 || i==7){
            unsigned bit=1u<<i;
            if(up){
                if(v->meter.pressed&bit)testEvent(d,i,TRUE,inPad);
            }else if(inPad){
                testEvent(d,i,FALSE,TRUE);
                v->meter.pressed|=bit;
                update(i==6?L"已收到罗技滚轮左拨信号。":L"已收到罗技滚轮右拨信号。");
            }else tiltAction(d,i,TRUE);
        }else{
            logiSide(d,i,up,inPad);
            testEvent(d,i,up,inPad);
            if(inPad && !up && !learning)
                update(directSides?L"已收到罗技侧键信号。请在其他窗口测试映射。":
                    L"已收到罗技侧键信号。若要由轻键执行，请在更多设置中临时停用 Options+。");
        }
    }
}
static int logiTarget(void){
    if(active)return dev[active].logiPid?active:0;
    if(selected && dev[selected].logiPid)return selected;
    int target=0;
    for(int d=1;d<SLOTS;d++)if(dev[d].logiPid){if(target)return 0;target=d;}
    return target;
}
// Only inspect input addressed to this window, never the system keyboard.
// On this installation, Options+ back is Paste, forward is Copy.
static int aliasFor(UINT vk,BOOL ctrl,BOOL alt,BOOL injected){
    if(!injected)return -1;
    if(ctrl && !alt)return vk=='V'?0:vk=='C'?1:-1;
    if(alt && !ctrl)return vk==VK_LEFT?0:vk==VK_RIGHT?1:-1;
    if(!ctrl && !alt)return vk==VK_BROWSER_BACK?0:vk==VK_BROWSER_FORWARD?1:-1;
    return -1;
}
static BOOL logiAlias(int i,BOOL inPad){
    if(i<0 || i>1 || !(until || (inPad)))return FALSE;
    int d=logiTarget();
    if(!d)return FALSE;
    if(until){
        detected=i;until=0;PostMessageW(window,INPUT_CHANGED,3,d);
    }else{
        Device *v=&dev[d];
        if((v->logiPressed&3) || (v->logiLast && GetTickCount64()-v->logiLast<250))return TRUE;
        if(v->meter.pressed&(1u<<i))return TRUE;
        testEvent(d,i,FALSE,TRUE);testEvent(d,i,TRUE,TRUE);
        update(i?L"快捷键推断为前进按钮（复制 / 前进），未验证实体按键松开。":
                 L"快捷键推断为后退按钮（粘贴 / 后退），未验证实体按键松开。");
    }
    return TRUE;
}
static BOOL localSide(UINT m,WPARAM wp,LPARAM lp){
    if(record>=0 || GetForegroundWindow()!=window ||
        (ULONG_PTR)GetMessageExtraInfo()==OUTPUT_TAG)return FALSE;
    POINT p;GetCursorPos(&p);
    BOOL zone=inside(p);
    if(!zone && !until)return FALSE;
    INPUT_MESSAGE_SOURCE src={0};
    BOOL injected=GetCurrentInputMessageSource(&src) && src.originId==IMO_INJECTED;
    if(m==WM_KEYDOWN || m==WM_SYSKEYDOWN){
        if(learning)return FALSE;
        if((lp&(1L<<30)) || GetKeyState(VK_SHIFT)<0 || GetKeyState(VK_LWIN)<0 || GetKeyState(VK_RWIN)<0)return FALSE;
        return logiAlias(aliasFor((UINT)wp,GetKeyState(VK_CONTROL)<0,GetKeyState(VK_MENU)<0,injected),zone);
    }
    if(m==WM_APPCOMMAND && (injected || GET_DEVICE_LPARAM(lp)==FAPPCOMMAND_MOUSE)){
        int c=GET_APPCOMMAND_LPARAM(lp);
        if(c==APPCOMMAND_BROWSER_BACKWARD || c==APPCOMMAND_BROWSER_FORWARD)
            return logiAlias(c==APPCOMMAND_BROWSER_FORWARD,zone);
    }
    if(m==WM_XBUTTONDOWN || m==WM_XBUTTONUP){
        int d=logiTarget(),i=source(m,(DWORD)wp);
        if(!d || i<0 || !injected)return FALSE;
        if(until && m==WM_XBUTTONDOWN){
            detected=i;until=0;PostMessageW(window,INPUT_CHANGED,2,d);
        }else if(!dev[d].logiPressed)testEvent(d,i,m==WM_XBUTTONUP,zone);
        return TRUE;
    }
    return FALSE;
}
