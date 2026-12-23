// A model is a key layout, not a replacement for the user's mappings.
// Values 0..3 are legacy shapes. 4..7 mean explicit generic; 10+ is a preset.
enum { MODEL_AUTO, M720, MASTER3, ANYWHERE3, G305, G304, MASTER3S, ANYWHERE3S, MODEL_COUNT, MODEL_MENU=300 };
typedef struct {LPCWSTR label,match;int shape;} Model;
static const Model modelsByName[]={
    {L"自动识别",L"",0},{L"罗技 M720",L"M720",2},
    {L"罗技 MX Master 3",L"MXMASTER3",2},{L"罗技 MX Anywhere 3",L"MXANYWHERE3",1},
    {L"罗技 G305",L"G305",1},{L"罗技 G304",L"G304",1},
    {L"罗技 MX Master 3S",L"MXMASTER3S",2},{L"罗技 MX Anywhere 3S",L"MXANYWHERE3S",1}
};
static int model[SLOTS],choice[SLOTS];
static int matchModel(LPCWSTR name){
    WCHAR s[128];int j=0;
    for(;*name && j<127;name++)if(*name!=' ' && *name!='-')s[j++]=*name;
    s[j]=0;CharUpperBuffW(s,j);
    for(int i=MODEL_COUNT-1;i>0;i--)if(wcsstr(s,modelsByName[i].match))return i;
    return 0;
}
static int detectedModel(int d){
    int n=matchModel(dev[d].name);
    if(!n)n=matchModel(dev[d].alias);
    if(!n && dev[d].logiPid==0xc52b && findSource(d,LOGIKEY|0xd0)>=0)n=M720;
    return n;
}
static BOOL masterLayout(int n){return n==MASTER3 || n==MASTER3S;}
static BOOL horizontalLayout(void){
    int n=model[shown];
    return !n || n==M720 || masterLayout(n);
}
static BOOL fixedMode(void){return model[shown]==M720;}
static void fillPreset(int d){
    Layout *p=&ext[d].layout;
    if(ext[d].presetOnly){ZeroMemory(p,sizeof *p);ext[d].presetOnly=FALSE;}
    if(p->n || ext[d].savedLayout)return;
    if(model[d]==M720)p->items[p->n++].source=LOGIKEY|0xd0;
    if(masterLayout(model[d])){
        p->items[p->n++].source=LOGIKEY|0xc3;
        p->items[p->n++].source=LOGIKEY|0xc4;
    }
    ext[d].presetOnly=p->n!=0;
}
static void readModel(int d,unsigned value){
    choice[d]=value>=10 && value<10+MODEL_COUNT?(int)value-10:
              value>=4 && value<=7?-1:0;
    int n=choice[d]<0?0:choice[d]?choice[d]:detectedModel(d);
    if(value<4 && modelsByName[n].shape!=(int)value) n=0;
    model[d]=n;
    shape[d]=n?modelsByName[n].shape:value<=7?(int)(value%4):0;
    fillPreset(d);
}
static BOOL writeLayoutCode(int d,int code){
    WCHAR text[12];wsprintfW(text,L"%d",code);
    if(!WritePrivateProfileStringW(L"layouts",styleKey(d),text,styleFile)){
        update(L"布局保存失败，请检查配置目录。");return FALSE;
    }
    return TRUE;
}
static void usePreset(int n){
    int d=selected;
    if(!d || n<0 || n>=MODEL_COUNT || testOnly || !writeLayoutCode(d,10+n))return;
    readModel(d,10+n);resetLogi(d);focusExtra=-1;
    update(model[d]==M720?L"M720 · 顶键仅切换滚轮模式，右键点击拇指按钮可设置动作。":
        model[d]?L"已应用鼠标布局。已有按键动作和位置保持不变。":
        L"暂未匹配型号，可在「鼠标布局」中手动选择。");
}
static HMENU modelMenu(int d){
    HMENU m=CreatePopupMenu();
    int order[]={0,M720,MASTER3S,MASTER3,ANYWHERE3S,ANYWHERE3,G304,G305};
    for(unsigned j=0;j<ARRAYSIZE(order);j++){
        int n=order[j];if(j==1)AppendMenuW(m,MF_SEPARATOR,0,NULL);
        AppendMenuW(m,MF_STRING|(choice[d]==n?MF_CHECKED:0),MODEL_MENU+n,modelsByName[n].label);
    }
    return m;
}
