// Separate storage preserves the 8-action v1 files, for each device.
enum { RAWKEY=0x10000000, LOGIKEY=0x20000000, HOTKEYSRC=0x30000000, HIDKEY=0x40000000,
       SOURCE_MASK=0x70000000, HOT_BASE=1100 };
typedef struct {unsigned source,op;} Binding;
typedef struct {SHORT x,y;WCHAR name[17];} Badge;
typedef struct {DWORD version,n;Binding items[EXTRA_MAX];Badge badges[EXTRA_MAX];} Layout;
static BOOL arranging;
static Layout draft;
static int pick,drag=-1;
static void selectionChanged(void);
static void endDrag(BOOL commit);
static void editCommand(int id);
static void renameExtra(int i);
typedef struct {
    Layout layout;
    BOOL presetOnly,savedLayout,fixedTop;
    Binding hiddenMode;
    Badge hiddenBadge;
    DWORD raw,held,hot;
    unsigned logi[4],logiGroup;
} Extension;
static Extension ext[SLOTS];
static BOOL extraRaw,extraLogi;
static void extraOutput(unsigned op){
#ifdef MOUSELITE_TEST
    extern unsigned mockOutput;
    mockOutput=op;
#else
    if(!testing)action(op,0);
#endif
}
static int focusExtra=-1;
static int pendingKey;
static ULONGLONG keyDeadline;
static void rawRegistration(void);
static unsigned pendingSource;
static BOOL pendingDown;
static int learnDevice;
static void stopLearn(void){pendingSource=0;pendingDown=FALSE;learnDevice=0;learning=FALSE;KillTimer(window,6);}
static BOOL chordAllowed(unsigned code){
    unsigned v=code&255,mods=code&0xf00;
    if(code>=4096 || v==VK_F12 || v==VK_ESCAPE || v==VK_TAB || v<8 ||
       v==VK_CONTROL || v==VK_SHIFT || v==VK_MENU || v==VK_LWIN || v==VK_RWIN ||
       v==255 || (mods&2048) || (v==VK_F4 && (mods&512)))return FALSE;
    if(v>=VK_F13 && v<=VK_F24)return TRUE;
    if(v>=VK_F1 && v<=VK_F11 && (mods&768))return TRUE;
    return (mods==768 || mods==1280 || mods==1536 || mods==1792);
}
static BOOL gestureCid(unsigned cid){return cid==0xc3 || cid==0xd0 || cid==0xd7;}
static void sourceName(unsigned id,WCHAR *s){
    unsigned n=id&0xffff;
    switch(id&SOURCE_MASK){
    case RAWKEY:wsprintfW(s,L"鼠标键 %u",n);break;
    case LOGIKEY:
        if(gestureCid(n))lstrcpyW(s,L"手势键");
        else if(n==0xed || n==0xfd)lstrcpyW(s,L"DPI 切换");
        else if(n==0xc4)lstrcpyW(s,L"模式切换");
        else wsprintfW(s,L"罗技 %u",n);
        break;
    case HOTKEYSRC:label(n,s,FALSE);break;
    default:wsprintfW(s,L"HID 键 %u",n);
    }
}
static int findSource(int d,unsigned id){
    Layout *p=&ext[d].layout;
    for(unsigned i=0;i<p->n;i++)if(p->items[i].source==id)return i;
    return -1;
}
static void layoutPath(int d,WCHAR *s){
    lstrcpyW(s,root);lstrcatW(s,L"x-");lstrcatW(s,dev[d].key);lstrcatW(s,L".bin");
}
static BOOL saveLayout(int d,Layout *v){
    if(!d || !dev[d].handle || v->n>EXTRA_MAX)return FALSE;
    WCHAR name[MAX_PATH+70],temp[MAX_PATH+76];layoutPath(d,name);
    lstrcpyW(temp,name);lstrcatW(temp,L".tmp");v->version=2;
    HANDLE f=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE)return FALSE;
    // Keep a legacy mode binding on disk when editing other buttons.
    Layout disk=*v;
    if(ext[d].hiddenMode.source && disk.n<EXTRA_MAX){
        disk.items[disk.n]=ext[d].hiddenMode;
        disk.badges[disk.n++]=ext[d].hiddenBadge;
    }
    DWORD bytes=0;BOOL ok=WriteFile(f,&disk,sizeof disk,&bytes,NULL);
    CloseHandle(f);
    if(!ok || bytes!=sizeof *v || !MoveFileExW(temp,name,MOVEFILE_REPLACE_EXISTING))return FALSE;
    ext[d].layout=*v;ext[d].presetOnly=FALSE;ext[d].savedLayout=TRUE;return TRUE;
}
static void loadLayout(int d){
    ZeroMemory(&ext[d],sizeof ext[d]);
    WCHAR name[MAX_PATH+70];layoutPath(d,name);
    HANDLE f=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE)return;
    Layout v={0};DWORD bytes=0,size=GetFileSize(f,NULL);
    BOOL ok=(size==sizeof v || size==offsetof(Layout,badges)) && ReadFile(f,&v,size,&bytes,NULL);
    CloseHandle(f);
    if(!ok || bytes!=size || v.version!=(size==sizeof v?2u:1u) || v.n>EXTRA_MAX)return;
    for(unsigned i=0;i<v.n;i++){
        unsigned id=v.items[i].source,type=id&SOURCE_MASK;
        if(type<RAWKEY || type>HIDKEY || (id&0x80000000) ||
           (type==HOTKEYSRC && !chordAllowed(id^HOTKEYSRC)) ||
           !valid(v.items[i].op,COUNT) || v.items[i].op==BLOCK)return;
        for(unsigned j=0;j<i;j++)if(v.items[j].source==id)return;
        v.badges[i].name[16]=0;
    }
    ext[d].layout=v;ext[d].savedLayout=TRUE;
}
static void detachKeys(int d){
    for(int i=0;i<EXTRA_MAX;i++)if(ext[d].hot&(1u<<i)){
        if(!testing)UnregisterHotKey(window,HOT_BASE+d*EXTRA_MAX+i);
    }
    ext[d].hot=0;
    if(pendingKey && pendingKey/EXTRA_MAX==d)pendingKey=0;
}
static BOOL attachKey(int d,int i,unsigned src){
    unsigned v=src&0xff;
    UINT mods=MOD_NOREPEAT|((src&256)?MOD_CONTROL:0)|((src&512)?MOD_ALT:0)|((src&1024)?MOD_SHIFT:0);
    if(!testing && !RegisterHotKey(window,HOT_BASE+d*EXTRA_MAX+i,mods,v))return FALSE;
    ext[d].hot|=1u<<i;return TRUE;
}
static void syncExtras(void){
    extraRaw=extraLogi=FALSE;
    for(int d=1;d<SLOTS;d++)detachKeys(d);
    if(paused || quitting)return;
    for(int d=1;d<SLOTS;d++)if(dev[d].handle){
        Layout *p=&ext[d].layout;
        for(unsigned j=0;j<p->n;j++)if(p->items[j].op){
            unsigned src=p->items[j].source;
            if((src&SOURCE_MASK)==HOTKEYSRC)attachKey(d,j,src);
            else if((src&SOURCE_MASK)==LOGIKEY)extraLogi=TRUE;
            else extraRaw=TRUE;
        }
    }
}
static void selectExtra(int d,int i){
    selectMouse(d);shown=d;testOnly=FALSE;
    focusExtra=i;focusRow=-1;
}
// No binding or config write until the user chooses a position.
static void requestPlacement(int d,unsigned id){
    if(ext[d].layout.n+!!ext[d].hiddenMode.source>=EXTRA_MAX){
        stopLearn();update(L"已达 16 个扩展键上限，请先移除不用的键。");return;
    }
    selectExtra(d,-1);
    learnDevice=d;learning=TRUE;pendingSource=id;pendingDown=TRUE;
    KillTimer(window,6);SetFocus(window);
    update(L"左键选择位置，放好后右键点击标记设置动作。Esc 取消。");
}
static void confirmPlacement(POINT spot){
    int d=learnDevice;
    if(!pendingSource || !d || d!=selected || !dev[d].handle)return;
    Layout v=ext[d].layout;
    if(v.n+!!ext[d].hiddenMode.source>=EXTRA_MAX || findSource(d,pendingSource)>=0){stopLearn();update(L"按键已变更，请重新识别。");return;}
    int i=v.n++;
    v.items[i]=(Binding){pendingSource,0};
    v.badges[i]=(Badge){(SHORT)spot.x,(SHORT)spot.y,{0}};
    if(!saveLayout(d,&v)){update(L"位置保存失败，请重试或按 Esc 取消。");return;}
    BOOL down=pendingDown;
    stopLearn();focusExtra=i;
    if(down)ext[d].held|=1u<<i;
    testEvent(d,KEYS+i,FALSE,TRUE);
    if(!down)testEvent(d,KEYS+i,TRUE,TRUE);
    update(L"位置已保存。右键点击标记设置动作。");
}
static void extraEvent(int d,unsigned id,BOOL up,BOOL zone){
    if(!d || !dev[d].handle)return;
    if(learning && learnDevice && learnDevice!=d && !up)return;
    if(pendingSource){
        if(d==learnDevice && id==pendingSource)pendingDown=!up;
        if(!up)return;
    }
    BOOL learnHere=drawer<0 && record<0 && (learning || zone) && !up && (testing || GetForegroundWindow()==window);
    int i=findSource(d,id);BOOL added=i<0;
    if(testOnly && zone && !learning && !added){
        if(up)ext[d].held&=~(1u<<i);
        testEvent(d,KEYS+i,up,TRUE);return;
    }
    if(arranging && zone && !up){
        if(!added && d==shown && drag<0){pick=i;selectionChanged();testEvent(d,KEYS+i,FALSE,TRUE);}
        return;
    }
    BOOL identifying=until && !up && GetTickCount64()<until;
    if(added){
        if(!learnHere && !identifying)return;
        if(testOnly && !learning && !identifying){
            WCHAR desc[128],message[180];sourceName(id,desc);
            wsprintfW(message,L"收到 %s。恢复编辑后再按一次可选择位置。",desc);update(message);return;
        }
        if(identifying){until=0;KillTimer(window,1);PostMessageW(window,INPUT_CHANGED,0,0);}
        requestPlacement(d,id);return;
    }
    Extension *e=&ext[d];unsigned bit=1u<<i;
    if(up){
        e->held&=~bit;
        if(dev[d].meter.pressed&(1u<<(KEYS+i)))testEvent(d,KEYS+i,TRUE,zone);
        return;
    }
    if(e->held&bit)return;
    e->held|=bit;
    if(learnHere){
        BOOL notify=learning || i!=focusExtra || selected!=d;
        stopLearn();testEvent(d,KEYS+i,FALSE,TRUE);
        focusExtra=i;
        if(notify){
            WCHAR msg[180];wsprintfW(msg,L"已识别 E%u %s。右键点击标记设置动作。",i+1,e->layout.badges[i].name);
            update(msg);
        }
    }else if(identifying){
        until=0;KillTimer(window,1);selectExtra(d,i);update(L"已选中这个扩展键。");PostMessageW(window,INPUT_CHANGED,0,0);
    }else if(!paused && !learning && record<0 && !(zone)){
        unsigned op=e->layout.items[i].op;
        if(op)extraOutput(op);
    }
}
static void rawExtra(int d,DWORD state,BOOL zone){
    if(!d)return;
    DWORD next=state&~31u,diff=ext[d].raw^next;
    if(!diff)return;
    ext[d].raw=next;
    for(int j=5;j<32;j++)if(diff&(1u<<j))
        extraEvent(d,RAWKEY|(j+1),!(next&(1u<<j)),zone);
}
static BOOL mouseCid(unsigned id){
    return id==0x59 || (id>=0x5e && id<=0x6d) || gestureCid(id) || id==0xc4 ||
           id==0xed || id==0xfd;
}
static void logiExtra(int d,const BYTE *p,UINT size,BOOL zone){
    if(!d || size<7 || !(p[0]==0x10 || (p[0]==0x11 && size>=20)) ||
       !p[1] || (p[1]>6 && p[1]!=255) || !p[2] || p[2]>=128 || p[3])return;
    Extension *e=&ext[d];unsigned group=p[1]*256+p[2];
    if(e->logiGroup && e->logiGroup!=group)return;
    unsigned keys[4]={0};int n=0;
    for(UINT j=4;j+1<size && j<12;j+=2){
        unsigned cid=(p[j]<<8)|p[j+1];if(!cid)break;
        if(cid==0xc4 && e->fixedTop)continue;
        if(mouseCid(cid))keys[n++]=cid;
        else if(cid!=0x52 && cid!=0x53 && cid!=0x56 && !(cid>=0x5a && cid<=0x5d))return;
    }
    if(!n && !e->logiGroup)return;
    for(int i=0;i<4;i++){
        unsigned old=e->logi[i];if(!old)continue;
        int j=0;while(j<n && keys[j]!=old)j++;
        if(j==n)extraEvent(d,LOGIKEY|old,TRUE,zone);
    }
    for(int i=0;i<n;i++){
        int j=0;while(j<4 && e->logi[j]!=keys[i])j++;
        if(j==4)extraEvent(d,LOGIKEY|keys[i],FALSE,zone);
    }
    memcpy(e->logi,keys,sizeof keys);e->logiGroup=n?group:0;
}

