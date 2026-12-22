#define C 256
#define A 512
#define S 1024
#define W 2048
enum { SCREEN_CLIP=W+S+'S' };
static const unsigned quickActions[]={C+'C',C+'V',C+'X',SCREEN_CLIP};
typedef struct {unsigned code;LPCWSTR text;} Item;
static const Item options[]={
    {0,L"系统默认"},{BLOCK,L"禁用此键"},
    {0,L"编辑"},
    {C+'C',L"复制"},{C+'V',L"粘贴"},{C+'X',L"剪切"},{C+'A',L"全选"},
    {C+'Z',L"撤销"},{C+'Y',L"重做"},{C+'S',L"保存"},{C+'F',L"查找"},{C+S+'V',L"粘贴为纯文本"},
    {0,L"浏览与标签页"},
    {A+VK_LEFT,L"后退"},{A+VK_RIGHT,L"前进"},{VK_F5,L"刷新"},{C+'T',L"新建标签页"},
    {C+'W',L"关闭标签页"},{C+S+'T',L"恢复标签页"},{C+VK_TAB,L"下一标签页"},
    {C+S+VK_TAB,L"上一标签页"},{VK_PRIOR,L"向上翻页"},{VK_NEXT,L"向下翻页"},
    {C+VK_HOME,L"到顶部"},{C+VK_END,L"到底部"},
    {0,L"窗口与系统"},
    {SCREEN_CLIP,L"截图"},{W+'D',L"显示桌面"},{A+VK_TAB,L"切换窗口"},{W+VK_TAB,L"任务视图"},
    {W+'E',L"资源管理器"},{W+'V',L"剪贴板历史"},{W+C+VK_LEFT,L"上一个桌面"},{W+C+VK_RIGHT,L"下一个桌面"},
    {A+VK_F4,L"关闭窗口"},{C+S+VK_ESCAPE,L"任务管理器"},
    {0,L"媒体与音量"},
    {VK_VOLUME_UP,L"增大音量"},{VK_VOLUME_DOWN,L"减小音量"},{VK_VOLUME_MUTE,L"静音切换"},
    {VK_MEDIA_PLAY_PAUSE,L"播放 / 暂停"},{VK_MEDIA_PREV_TRACK,L"上一首"},{VK_MEDIA_NEXT_TRACK,L"下一首"},
    {0,L"鼠标操作"},
    {CLICK,L"左键单击"},{DBL,L"左键双击"},{RIGHT,L"右键单击"},{MIDDLE,L"中键单击"},
    {UP,L"向上滚动"},{DOWN,L"向下滚动"},{BACK,L"后退按钮"},{NEXT,L"前进按钮"},
    {0,L"键盘按键"},
    {VK_ESCAPE,L"Esc"},{VK_RETURN,L"Enter"},{VK_SPACE,L"空格"},{VK_TAB,L"Tab"},{VK_BACK,L"退格"},
    {VK_DELETE,L"删除"},{VK_SNAPSHOT,L"Print Screen"},{VK_F11,L"全屏"},
    {0,L"按住不放"},
    {HOLD+VK_CONTROL,L"按住 Ctrl"},{HOLD+VK_SHIFT,L"按住 Shift"},{HOLD+VK_MENU,L"按住 Alt"},
    {HOLD+VK_SPACE,L"按住空格"}
};
static void label(unsigned a, WCHAR *buf,BOOL compact) {
    LPCWSTR name=NULL;
    for(unsigned j=0;j<ARRAYSIZE(options);j++)
        if(options[j].code==a) {name=options[j].text;break;}
    if(name && (a==0 || a>=HOLD || !(a&3840))) {lstrcpyW(buf,name);return;}
    WCHAR k[64]={0}; unsigned v=a&255;
    if(v>=VK_F1 && v<=VK_F24) wsprintfW(k,L"F%u",v-VK_F1+1);
    else if((v>='A' && v<='Z') || (v>='0' && v<='9')) k[0]=(WCHAR)v;
    else if(v==VK_LEFT)lstrcpyW(k,L"←");
    else if(v==VK_RIGHT)lstrcpyW(k,L"→");
    else if(v==VK_ESCAPE)lstrcpyW(k,L"Esc");
    else {
        UINT sc=MapVirtualKeyW(v,MAPVK_VK_TO_VSC_EX);
        if(!GetKeyNameTextW((LONG)((LOBYTE(sc)<<16)|((sc&0xff00)?1<<24:0)),k,48))
            wsprintfW(k,L"VK %u",v);
    }
    *buf=0;
    if(name && compact) {lstrcatW(buf,name);lstrcatW(buf,L"    ");}
    if(a&HOLD)lstrcatW(buf,L"按住 ");
    if(a&C)lstrcatW(buf,L"Ctrl + ");
    if(a&A)lstrcatW(buf,L"Alt + ");
    if(a&W)lstrcatW(buf,L"Win + ");
    if(a&S)lstrcatW(buf,L"Shift + ");
    lstrcatW(buf,k);
}
#ifdef MOUSELITE_TEST
static int simulatedChoice;
#endif
#undef C
#undef A
#undef S
#undef W
