// The drawing and all callouts share the same input indices as the remapper.
#define SUCCESS RGB(6,139,109)
static COLORREF inkFor(int state){
    return state==TRIGGERED?BLUE:state==VERIFIED?SUCCESS:RGB(152,165,186);
}
static COLORREF fillFor(int state){
    return state==TRIGGERED?RGB(85,94,239):state==VERIFIED?RGB(187,242,222):RGB(237,241,248);
}
static void lineV(HDC g,COLORREF c,int w,int x,int y,int x2,int y2){
    HPEN p=CreatePen(PS_SOLID,w,c);
    HGDIOBJ old=SelectObject(g,p);
    MoveToEx(g,x,y,NULL);LineTo(g,x2,y2);
    SelectObject(g,old);DeleteObject(p);
}
static void shapeV(HDC g,COLORREF c,COLORREF edge,int w){
    HPEN p=CreatePen(PS_SOLID,w,edge);
    HGDIOBJ old=SelectObject(g,p);
    SetDCBrushColor(g,c);StrokeAndFillPath(g);
    SelectObject(g,old);DeleteObject(p);
}
static void pillV(HDC g,int l,int t,int r,int b,int radius,COLORREF c,COLORREF edge){
    SetDCBrushColor(g,c);SetDCPenColor(g,edge);
    RoundRect(g,l,t,r,b,radius*2,radius*2);
}
static void dotV(HDC g,int x,int y,int r,COLORREF c){
    SetDCBrushColor(g,c);SetDCPenColor(g,c);
    Ellipse(g,x-r,y-r,x+r,y+r);
}
static BOOL presentSwitch(int i){
    if(!shown || !dev[shown].declared || i>=2 || (dev[shown].observed&(1u<<i)))return TRUE;
    return dev[shown].declared>=4u+(unsigned)i;
}
// Preserve legacy coordinates for keys saved by earlier versions.
static int hx(int x){return px(canvasX())+MulDiv(x-254,dpi*11,768);}
static int hy(int y){return px(372)+MulDiv(y-302,dpi*7,384);}
static int logicalX(int x){return 254+MulDiv(x-px(canvasX()),768,dpi*11);}
static int logicalY(int y){return 302+MulDiv(y-px(372),384,dpi*7);}
static const POINT arrows[]={{254,210},{254,266},{228,238},{280,238}};
static int slotCount(void){
    const int counts[]={0,1,2,8};
    return fixedMode()?1:counts[shape[shown]];
}
static POINT slotPoint(int i){
    if(fixedMode())return (POINT){185,342};
    if(!i)return (POINT){254,296};
    if(shape[shown]!=3)return (POINT){185,342};
    const POINT grid[]={{188,270},{212,270},{188,296},{212,296},{164,322},{188,322},{212,322}};
    return grid[i-1];
}
// Top views in diagram coordinates. The main drawing, thumbnails, button
// regions and callout anchors use the same geometry.
typedef struct {
    POINT back,forward,left,right;
    int sideW,sideH;
} Geometry;
static const Geometry models[]={
    {{195,301},{195,266},{211,225},{297,225},6,15},
    {{185,305},{186,270},{208,228},{300,228},7,15},
    {{185,304},{189,272},{217,223},{292,223},6,14},
    {{164,296},{164,270},{212,225},{298,225},11,11}
};
static POINT pinFor(int n,int k){
    const Geometry *m=models+n;
    return k==0?m->back:k==1?m->forward:k==2?(POINT){254,238}:k==3?m->right:m->left;
}
static POINT pin(int k){return pinFor(shape[shown],k);}
static const POINT sport[]={
    {254,192},{204,192},{187,211},{189,257},
    {190,284},{196,287},{187,325},
    {175,375},{201,410},{254,412},
    {307,410},{333,375},{321,325},
    {312,287},{318,284},{319,257},
    {321,211},{304,192},{254,192}};
static const POINT travel[]={
    {254,198},{196,198},{180,216},{180,263},
    {181,289},{176,310},{176,343},
    {176,386},{193,404},{254,404},
    {315,404},{332,386},{332,343},
    {332,310},{327,289},{328,263},
    {328,216},{312,198},{254,198}};
static const POINT ergo[]={
    {254,192},{212,192},{193,213},{184,251},
    {179,276},{180,286},{165,321},
    {148,362},{165,373},{196,386},
    {222,397},{232,411},{266,411},
    {322,411},{338,369},{335,312},
    {333,280},{327,245},{314,222},
    {302,201},{282,192},{254,192}};
static const POINT mmo[]={
    {254,195},{230,192},{203,190},{191,203},
    {182,214},{178,246},{171,255},
    {148,269},{148,315},{153,334},
    {155,344},{169,352},{180,354},
    {190,358},{193,398},{235,406},
    {277,416},{314,406},{328,379},
    {342,348},{356,332},{347,287},
    {343,267},{334,261},{330,232},
    {325,195},{315,189},{254,195}};
// Start point followed by cubic Bezier segments, then close the seam.
static const POINT sportKey[]={
    {253,194},{205,194},{189,212},{191,257},
    {191,268},{194,283},{196,284},
    {212,286},{230,285},{253,286}};
static const POINT travelKey[]={
    {253,200},{203,200},{185,219},{185,255},
    {185,272},{190,288},{200,289},
    {226,293},{236,291},{240,286},
    {245,280},{240,263},{253,259}};
static const POINT ergoLeft[]={
    {253,193},{217,193},{198,212},{198,235},
    {198,245},{201,272},{205,282},
    {208,289},{219,287},{233,283},
    {249,279},{239,255},{253,251}};
static const POINT ergoRight[]={
    {255,193},{301,194},{318,228},{325,282},
    {327,295},{316,294},{292,286},
    {262,278},{273,255},{255,251}};
static const POINT mmoKey[]={
    {248,197},{226,196},{202,191},{193,206},
    {187,217},{182,242},{187,247},
    {195,252},{220,254},{229,267},
    {242,287},{240,280},{247,275}};
static void curve(HDC g,const POINT *p,int count,BOOL mirror){
    POINT v[40];
    if(mirror){
        for(int i=0;i<count;i++)v[i]=(POINT){508-p[i].x,p[i].y};
        p=v;
    }
    BeginPath(g);MoveToEx(g,p[0].x,p[0].y,NULL);
    PolyBezierTo(g,p+1,count-1);CloseFigure(g);EndPath(g);
}
#define CURVE(g,p,m) curve(g,p,ARRAYSIZE(p),m)
static void keyPath(HDC g,int n,BOOL right){
    switch(n){
    case 0:CURVE(g,sportKey,right);break;
    case 1:CURVE(g,travelKey,right);break;
    case 2:if(right)CURVE(g,ergoRight,FALSE);else CURVE(g,ergoLeft,FALSE);break;
    default:CURVE(g,mmoKey,right);
    }
}
static HRGN keyRegions[4][2];
static int keyAt(int n,int x,int y){
    for(int i=0;i<2;i++){
        if(!keyRegions[n][i]){
            HDC g=CreateCompatibleDC(NULL);
            if(!g)continue;
            keyPath(g,n,i);keyRegions[n][i]=PathToRegion(g);DeleteDC(g);
        }
        if(PtInRegion(keyRegions[n][i],x,y))return i?RIGHT_TEST:LEFT_TEST;
    }
    return -1;
}
static void shellPath(HDC g,int n){
    switch(n){
    case 0:CURVE(g,sport,FALSE);break;
    case 1:CURVE(g,travel,FALSE);break;
    case 2:CURVE(g,ergo,FALSE);break;
    default:CURVE(g,mmo,FALSE);
    }
}
static void drawShell(HDC g,int n,const int *s,int hover,BOOL mini){
    COLORREF rim=RGB(33,35,41),seam=RGB(26,28,32);
    const COLORREF casing[]={RGB(59,62,69),RGB(72,75,81),RGB(53,56,61),RGB(48,51,60)};

    shellPath(g,n);shapeV(g,casing[n],rim,1);
    if(n==0){
        const POINT heel[]={{197,288},{208,291},{300,291},{311,288},
            {316,327},{342,397},{254,409},{166,397},{192,327},{197,288}};
        CURVE(g,heel,FALSE);shapeV(g,RGB(71,74,81),RGB(75,78,85),1);
    }else if(n==1){
        const POINT palm[]={{191,278},{197,304},{227,282},{254,289},
            {281,282},{311,304},{317,278},{318,362},{319,397},{254,398},
            {189,397},{190,362},{191,278}};
        CURVE(g,palm,FALSE);shapeV(g,RGB(90,93,100),RGB(36,38,43),1);
        for(int i=0;i<6;i++){
            lineV(g,RGB(106,109,116),1,180,328+i*6,189,321+i*6);
            lineV(g,RGB(106,109,116),1,328,328+i*6,319,321+i*6);
        }
        pillV(g,240,214,268,315,13,rim,seam);
    }else if(n==2){
        const POINT wing[]={{185,256},{178,307},{145,349},{169,369},
            {194,388},{206,387},{229,399},{210,373},{204,324},{197,277}};
        CURVE(g,wing,FALSE);shapeV(g,RGB(71,73,79),RGB(47,48,54),1);
        const POINT palm[]={{200,255},{220,248},{259,258},{279,260},
            {316,270},{323,283},{328,294},{350,448},{199,452},{200,255}};
        CURVE(g,palm,FALSE);shapeV(g,RGB(67,70,76),RGB(53,55,61),1);
        if(model[shown]!=M720 || mini){
            pillV(g,187,243,200,254,5,rim,seam);
            for(int j=0;j<4;j++)lineV(g,RGB(155,160,165),1,190+j*2,245,190+j*2,252);
        }
    }else{
        const POINT flank[]={{309,223},{335,234},{348,295},{344,318},
            {340,350},{327,347},{321,352},{317,341},{315,314},{304,305}};
        CURVE(g,flank,FALSE);shapeV(g,RGB(78,81,91),rim,1);
        const POINT palm[]={{227,270},{249,297},{267,291},{280,266},
            {319,253},{328,340},{313,377},{300,411},{222,415},{208,377},
            {199,355},{198,303},{227,270}};
        CURVE(g,palm,FALSE);shapeV(g,RGB(66,69,79),seam,1);
        lineV(g,RGB(157,133,247),2,215,368,228,391);
        lineV(g,RGB(157,133,247),2,228,391,248,397);
        pillV(g,148,254,228,339,10,RGB(31,33,40),rim);
    }
    for(int j=0;j<2;j++){
        int k=j?RIGHT_TEST:LEFT_TEST,st=s[k];
        keyPath(g,n,j);
        shapeV(g,st?fillFor(st):n==1?RGB(92,95,103):RGB(70,73,80),seam,1);
    }
    pillV(g,244,218,264,257,9,RGB(17,19,22),RGB(39,40,43));
    COLORREF steel=RGB(171,176,182);
    pillV(g,247,221,261,254,6,s[2]?inkFor(s[2]):hover==2?TINT:steel,RGB(122,126,131));
    if(!mini && !s[2]){
        for(int x=248;x<=260;x++){
            int c=205-abs(x-251)*10;
            lineV(g,RGB(c,c+3,c+7),1,x,224,x,251);
        }
        for(int y=224;y<=251;y+=3)lineV(g,RGB(107,110,118),1,248,y,260,y);
    }
}
// Apply soft lighting to the vector shell only. Keep the input overlays crisp.
enum { X=117,Y=178,W=274,H=252,SCALE=3,DX=W*SCALE,DY=H*SCALE };
static DWORD tone(int v){
    v=max(8,min(244,v));return (DWORD)((v<<16)|((v+2)<<8)|(v+6));
}
static void finishShell(DWORD *pixels,int model){
    int left[DY],right[DY];const DWORD blank=0xfafafb;
    GdiFlush();
    for(int y=0;y<DY;y++){
        DWORD *row=pixels+y*DX;int l=0,r=DX-1;
        while(l<DX && (row[l]&0xffffff)==blank)l++;
        while(r>=l && (row[r]&0xffffff)==blank)r--;
        left[y]=l;right[y]=r;
    }
    unsigned seed=97531;
    for(int y=0;y<DY;y++){
        DWORD *row=pixels+y*DX;int l=left[y],r=right[y];
        int v=(y-139*SCALE)/SCALE;
        for(int x=l;x<=r;x++){
            DWORD c=row[x]&0xffffff;
            if(c==blank)continue;
            int red=c>>16,green=(c>>8)&255,blue=c&255;
            if(blue-red>18 || green-red>20 || red>220)continue;
            int u=(x-l)*200/max(1,r-l)-100;
            int edge=min(x-l,r-x);
            int fall=(u+30)*(u+30)/470 + v*v/630;
            int light=19-fall;
            if(edge<23)light-=(23-edge)*(23-edge)/24;
            if(u<-72)light+=(28-abs(u+84)*2)/2;
            if(u>79)light+=max(0,12-abs(u-89)*2);
            if(model==2 && y>(260-Y)*SCALE)
                light-=max(0,19-abs(x-(189-X)*SCALE)/3);
            if(y>180*SCALE)light-=(y-180*SCALE)/13;
            if(red<38)light/=3;
            if(red>=125)light=0;
            seed=seed*1664525u+1013904223u;
            int grain=(int)(seed>>29)-4;
            int base=red>=125?red:red*4/5;
            row[x]=tone(base+light+grain);
        }
    }
    // Gaussian-like contact shadow from the scanline extents of the shell.
    for(int y=0;y<DY;y++){
        DWORD *row=pixels+y*DX;
        int yy=y-6*SCALE;
        int lo=DX,hi=0;
        for(int j=max(0,yy-45);j<=min(DY-1,yy+45);j+=3){
            lo=min(lo,left[j]);hi=max(hi,right[j]);
        }
        for(int x=max(0,lo-42);x<=min(DX-1,hi+42);x++){
            if(x>=left[y] && x<=right[y]){x=right[y];continue;}
            int shade=0;
            for(int k=-14;k<=14;k++){
                int j=yy+3*k;
                if(j<0 || j>=DY || left[j]>right[j])continue;
                int distance=max(left[j]-x,x-right[j]);
                int f=max(0,min(84,42-distance));
                f=f<42?f*f/42:84-(84-f)*(84-f)/42;
                shade+=(15-abs(k))*f;
            }
            int a=shade/300;row[x]=blank-0x010101*a;
        }
    }
}

#undef CURVE
static int preferredSlot(unsigned source);
static void drawMouse(HDC g,int n,const int *s,unsigned slots,int hover,BOOL mini){
    if(mini)drawShell(g,n,s,hover,TRUE);
    if(!mini && fixedMode()){
        pillV(g,245,284,263,306,5,RGB(33,35,41),RGB(19,20,22));
        pillV(g,248,287,260,301,4,RGB(67,70,76),RGB(78,81,91));
        lineV(g,RGB(170,174,182),1,251,294,257,294);
    }
    if(!mini && model[shown]!=M720 && n==2 && (s[6] || s[7])){
        int state=max(s[6],s[7]);
        if(s[6]==TRIGGERED || s[7]==TRIGGERED)state=TRIGGERED;
        pillV(g,187,243,200,254,5,inkFor(state),inkFor(state));
        for(int j=0;j<4;j++)lineV(g,WHITE,1,190+j*2,245,190+j*2,252);
    }
    if(!mini){
    for(int i=0;i<(horizontalLayout()?4:2);i++){
        int x=arrows[i].x,y=arrows[i].y,dx=(x-254)/26,dy=(y-238)/28;
        int state=s[4+i];COLORREF c=state?inkFor(state):WHITE;
        if(state || hover==4+i)dotV(g,x,y,8,state?c:BLUE);
        if(!state && map[4+i])dotV(g,x+7,y-6,2,BLUE);
        int tx=x+2*dx,ty=y+2*dy;
        lineV(g,WHITE,1,tx,ty,x-2*dx-4*dy,y-2*dy+4*dx);
        lineV(g,WHITE,1,tx,ty,x-2*dx+4*dy,y-2*dy-4*dx);
    }
    }
    const Geometry *geo=models+n;
    for(int i=0;i<2;i++){
        POINT pos=pinFor(n,i);int x=pos.x,y=pos.y;
        COLORREF c=s[i]?inkFor(s[i]):hover==i?BLUE:RGB(37,39,46);
        int w=geo->sideW,h=geo->sideH;
        pillV(g,x-w,y-h,x+w,y+h,5,mini?WHITE:c,RGB(87,90,97));
    }
    if(mini){
        if(n)pillV(g,245,285,263,307,5,WHITE,WHITE);
        if(n==2)pillV(g,172,331,198,352,5,WHITE,WHITE);
        if(n==3)for(int i=0;i<9;i++){
            int x=164+i%3*24,y=270+i/3*26;
            pillV(g,x-9,y-9,x+9,y+9,2,WHITE,WHITE);
        }
        return;
    }
    for(int j=0;j<slotCount();j++)if(slots&(1u<<j)){
        POINT pos=slotPoint(j);int x=pos.x,y=pos.y;
        BOOL on=pendingSource && (hover==PLUS_LINK+j || (hover<PLUS_LINK && preferredSlot(pendingSource)==j));
        COLORREF c=WHITE;
        int w=n==3?10:8,h=n==3?10:9;
        pillV(g,x-w,y-h,x+w,y+h,6,on?BLUE:RGB(38,40,45),on?BLUE:RGB(107,110,117));
        if(pendingSource){lineV(g,c,1,x-3,y,x+3,y);lineV(g,c,1,x,y-3,x,y+3);}
    }
}
#include "layout.h"
static HDC graphic;
static HBITMAP graphicBmp;
static HGDIOBJ savedBmp;
static void freeGraphic(void){
    for(int i=0;i<4;i++)for(int j=0;j<2;j++)if(keyRegions[i][j]){
        DeleteObject(keyRegions[i][j]);keyRegions[i][j]=NULL;
    }
    if(graphic){
        SelectObject(graphic,savedBmp);DeleteObject(graphicBmp);
        DeleteDC(graphic);graphic=NULL;
    }
}
