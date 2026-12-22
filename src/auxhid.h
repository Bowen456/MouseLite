// Parse only collections with a real Button usage page on a matching mouse.
// Never infer a key from changes in arbitrary vendor report bytes.
#include <hidsdi.h>
typedef struct {
    HANDLE handle;
    int device;
    USHORT page,usage;
    unsigned salt;
    PHIDP_PREPARSED_DATA data;
    BYTE reports[32];
    int nr;
    unsigned held[EXTRA_MAX];
} Aux;
static Aux aux[32];
static int nAux;
static void stopAux(void){
    for(int i=0;i<nAux;i++){
        RAWINPUTDEVICE off={aux[i].page,aux[i].usage,RIDEV_REMOVE,NULL};
        RegisterRawInputDevices(&off,1,sizeof off);
        HeapFree(GetProcessHeap(),0,aux[i].data);
    }
    nAux=0;
}
static void listenAux(void){
    if(testing)return;
    for(int i=0;i<nAux;i++){
        RAWINPUTDEVICE spec={aux[i].page,aux[i].usage,extraRaw && !paused?RIDEV_INPUTSINK:0,window};
        RegisterRawInputDevices(&spec,1,sizeof spec);
    }
}
static void scanAux(RAWINPUTDEVICELIST *list,UINT n){
    stopAux();
    for(UINT i=0;i<n && nAux<(int)ARRAYSIZE(aux);i++){
        if(list[i].dwType!=RIM_TYPEHID)continue;
        HANDLE h=list[i].hDevice;
        RID_DEVICE_INFO info={0};UINT bytes=sizeof info;info.cbSize=bytes;
        if(GetRawInputDeviceInfoW(h,RIDI_DEVICEINFO,&info,&bytes)==(UINT)-1 || info.dwType!=RIM_TYPEHID)continue;
        USHORT pg=info.hid.usUsagePage,usage=info.hid.usUsage;
        if(!usage || (pg!=9 && pg!=12 && pg<0xff00) || (pg==0xff00 && usage<=2 && info.hid.dwVendorId==0x046d))continue;
        DWORD product=MAKELONG(info.hid.dwProductId,info.hid.dwVendorId);
        if(!product)continue;
        int d=0;
        for(int j=1;j<SLOTS;j++)if(dev[j].handle && dev[j].product==product){
            if(d){d=0;break;}d=j;
        }
        if(!d)continue;
        bytes=0;
        if(GetRawInputDeviceInfoW(h,RIDI_PREPARSEDDATA,NULL,&bytes)==(UINT)-1 || !bytes || bytes>65536)continue;
        PHIDP_PREPARSED_DATA data=HeapAlloc(GetProcessHeap(),0,bytes);
        if(!data)continue;
        Aux next={0};
        HIDP_CAPS caps;
        if(GetRawInputDeviceInfoW(h,RIDI_PREPARSEDDATA,data,&bytes)!=(UINT)-1 &&
           HidP_GetCaps(data,&caps)==HIDP_STATUS_SUCCESS && caps.NumberInputButtonCaps &&
           caps.NumberInputButtonCaps<=32 && caps.InputReportByteLength<=512){
            HIDP_BUTTON_CAPS buttons[32];USHORT count=32;
            if(HidP_GetButtonCaps(HidP_Input,buttons,&count,data)==HIDP_STATUS_SUCCESS)
                for(USHORT j=0;j<count;j++)if(buttons[j].UsagePage==9)
                    next.reports[next.nr++]=buttons[j].ReportID;
        }
        if(!next.nr){HeapFree(GetProcessHeap(),0,data);continue;}
        next.handle=h;next.data=data;next.page=pg;next.usage=usage;next.device=d;
        next.salt=(pg*137u+usage*251u)&0xfffu;
        aux[nAux++]=next;
    }
}
static void auxButtons(Aux *a,BYTE rid,const USAGE *list,ULONG n,BOOL zone){
    unsigned ids[EXTRA_MAX]={0};int count=0;
    for(ULONG i=0;i<n && count<EXTRA_MAX;i++)if(list[i] && list[i]<4096)
        ids[count++]=HIDKEY|(((a->salt^rid)&0xfffu)<<16)|list[i];
    for(int i=0;i<EXTRA_MAX;i++)if(a->held[i] &&
        ((a->held[i]>>16)&0xfff)==(a->salt^rid)){
        int j=0;while(j<count && ids[j]!=a->held[i])j++;
        if(j==count){extraEvent(a->device,a->held[i],TRUE,zone);a->held[i]=0;}
    }
    for(int j=0;j<count;j++){
        int freeSlot=-1,i=0;
        for(;i<EXTRA_MAX;i++){
            if(a->held[i]==ids[j])break;
            if(!a->held[i])freeSlot=i;
        }
        if(i==EXTRA_MAX && freeSlot>=0){
            a->held[freeSlot]=ids[j];extraEvent(a->device,ids[j],FALSE,zone);
        }
    }
}
static void readAux(HANDLE h,BYTE *p,UINT length,BOOL zone){
    for(int i=0;i<nAux;i++)if(aux[i].handle==h && length){
        Aux *a=aux+i;int j=0;
        while(j<a->nr && a->reports[j]!=p[0])j++;
        if(j==a->nr)return;
        USAGE list[64];ULONG n=ARRAYSIZE(list);
        if(HidP_GetUsages(HidP_Input,9,0,list,&n,a->data,(PCHAR)p,length)==HIDP_STATUS_SUCCESS)
            auxButtons(a,p[0],list,n,zone);
        return;
    }
}
