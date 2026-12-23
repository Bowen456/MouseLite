static unsigned freeSlots(RECT *badges){
    unsigned slots=0;
    for(int i=0;i<slotCount();i++){
        POINT p=slotPoint(i);
        RECT r=boundsFor(p.x,p.y,&(Badge){0});
        if(fits(r,badges,visibleLayout()->n))slots|=1u<<i;
    }
    return slots;
}
// Positions are in the same logical units as the native button callouts.
static void extraCards(const RECT *pins,POINT *cards){
    int n=(int)visibleLayout()->n;
    int highlight=drawer>=0?drawer-COUNT:homeHover-KEYS;
    int right=canvasX()+132;
    for(int i=0;i<n;i++)right=max(right,MulDiv(pins[i].right,96,dpi)+18);
    for(int i=0;i<n;i++){
        cards[i]=(POINT){0};
        if(arranging || (n>2 && highlight!=i))continue;
        int cx=MulDiv((pins[i].left+pins[i].right)/2,96,dpi);
        int cy=MulDiv((pins[i].top+pins[i].bottom)/2,96,dpi);
        BOOL left=cx<canvasX()-48 && cx>leftColumn()+CARD_W+18;
        int y=max(197,min(cy,553));
        if(left)y=cy<340?sideY(1)-CARD_STEP:sideY(0)+CARD_STEP;
        int x=left?leftColumn():right;
        cards[i]=(POINT){x,y-CARD_H/2};
        if(i && cards[0].x==x && abs(cards[i].y-cards[0].y)<CARD_STEP){
            int upper=pins[i].top<pins[0].top?i:0,lower=upper?0:i;
            int top=cards[upper].y;
            if(left && cy<340)top-=CARD_STEP;
            top=min(top,553-CARD_H/2-CARD_STEP);
            cards[upper].y=top;cards[lower].y=top+CARD_STEP;
        }
    }
}
static void drawExtraCards(HDC dc,const RECT *pins){
    POINT cards[EXTRA_MAX];extraCards(pins,cards);
    for(int i=0;i<(int)ext[shown].layout.n;i++)if(cards[i].x){
        WCHAR name[128],desc[128];extraLabel(i,name,desc);
        BOOL on=home() && (drawer>=0?drawer==COUNT+i:homeHover==KEYS+i || record==COUNT+i);
        drawCallout(dc,cards[i].x,cards[i].y,name,desc,on);
    }
}
static int hitHome(POINT pt){
    if(!selected || !home() || arranging || !PtInRect(&pad,pt))return -1;
    RECT b[EXTRA_MAX];badgeRects(b);
    for(int j=(int)ext[selected].layout.n-1;j>=0;j--)if(PtInRect(b+j,pt))return KEYS+j;
    if(!learning && ext[selected].layout.n<=2){
        POINT cards[EXTRA_MAX];extraCards(b,cards);
        for(int j=0;j<(int)ext[selected].layout.n;j++){
            RECT card=rect(cards[j].x+3,cards[j].y+3,CARD_W-6,49);
            if(PtInRect(&card,pt))return KEYS+j;
        }
    }
    int x=logicalX(pt.x),y=logicalY(pt.y);
    unsigned available=pendingSource || (model[shown] && shape[shown]==1 && !learning)?freeSlots(b):0;
    for(int j=0;j<slotCount();j++)if(available&(1u<<j)){
        POINT p=slotPoint(j);
        if(abs(x-p.x)<=11 && abs(y-p.y)<=11)return PLUS_LINK+j;
    }
    for(int i=0;i<2;i++){
        POINT p=pin(i);
        const Geometry *g=models+shape[shown];
        if(abs(x-p.x)<=g->sideW+1 && abs(y-p.y)<=g->sideH+1)return i;
    }
    for(int i=0;i<(horizontalLayout()?4:2);i++)if(abs(x-arrows[i].x)<=12 && abs(y-arrows[i].y)<=12)return 4+i;
    if(abs(x-254)<=13 && y>=221 && y<=255)return 2;
    return keyAt(shape[shown],x,y);
}
static void choosePosition(POINT pt){
    if(fixedMode() && abs(logicalX(pt.x)-254)<21 && abs(logicalY(pt.y)-295)<21){
        hint(L"此处是 M720 的机械滚轮切换键，不能改绑。");return;
    }
    int key=hitHome(pt);
    POINT spot={logicalX(pt.x),logicalY(pt.y)};
    if(key>=PLUS_LINK)spot=slotPoint(key-PLUS_LINK);
    else{
        RECT area=rect(canvasX()-226,173,452,399);
        if(!PtInRect(&area,pt)){hint(L"请在鼠标示意图附近选择位置，Esc 取消。");return;}
        if(key>=0){hint(L"这里已有按键，请点空白处或 ＋。");return;}
    }
    RECT placed[EXTRA_MAX];badgeRects(placed);
    RECT r=boundsFor(spot.x,spot.y,&(Badge){0});
    if(!fits(r,placed,ext[selected].layout.n)){
        hint(L"位置与已有标记重叠，请另选位置。");return;
    }
    confirmPlacement(spot);
}
static void setHover(int key){
    if(homeHover==key)return;
    int prev=homeHover;homeHover=key;
    RECT area=rect(canvasX()-365,145,730,508);InvalidateRect(window,&area,FALSE);
    for(int j=0;j<3;j++)if(j==key || j==prev)InvalidateRect(child[LINK0+j],NULL,FALSE);
}
static void hoverText(HDC dc){
    WCHAR msg[384],action[128],src[128];int k=homeHover;
    LPCWSTR s=L"";
    if(pendingSource){
        sourceName(pendingSource,src);
        wsprintfW(msg,slotCount()?L"已识别 %s    ·    左键点击空白处或 ＋ 选择位置":L"已识别 %s    ·    左键点击空白处选择位置",src);s=msg;
    }else if(learning)s=L"按下要学习的扩展键，Esc 取消";
    else if(k<0 && fixedMode())s=L"M720   ·   顶键仅切换滚轮模式";
    else if(k>=3 && k<KEYS){
        linkText(k,action);wsprintfW(msg,L"%s   ·   %s",k==LEFT_TEST?L"左键":names[k],action);s=msg;
    }
    textAt(dc,rect(canvasX()-280,601,560,40),s,small,k>=0 || learning?BLUE:MUTED,DT_CENTER);
}
static void extensions(void){
    int d=selected;Layout *v=&ext[d].layout;
    if(!v->n){command(LEARN);return;}
    HMENU m=CreatePopupMenu();WCHAR key[20];lstrcpyW(key,dev[d].key);
    AppendMenuW(m,MF_STRING,LEARN,L"学习新按键");
    AppendMenuW(m,MF_STRING,EDITLAY,L"编辑布局和名称…");
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    for(unsigned i=0;i<v->n;i++){
        WCHAR src[128],act[128],item[320];sourceName(v->items[i].source,src);
        if(v->items[i].op)compactAction(v->items[i].op,act);else lstrcpyW(act,L"选择动作");
        wsprintfW(item,L"E%u    %s\t%s",i+1,v->badges[i].name[0]?v->badges[i].name:src,act);
        AppendMenuW(m,MF_STRING,KEYCMD+COUNT+i,item);
    }
    RECT r;GetWindowRect(child[EXTBTN],&r);
    int id=TrackPopupMenu(m,TPM_RETURNCMD,r.left,r.bottom,0,window,NULL);DestroyMenu(m);
    if(id && selected==d && !lstrcmpW(key,dev[d].key))command(id);
}
static void homePress(int key){
    if(testButton(key)){if(until || record>=0 || learning){cancel();update(L"已取消。");return;}hint(key==LEFT_TEST?L"左键保留单击功能。":L"右键保留系统快捷菜单。");return;}
    if(key==EXTRA_LINK){extensions();return;}
    if(key==PLUS_LINK && model[shown] && shape[shown]==1){
        command(LEARN);hint(L"请按下顶键。若鼠标未上报信号，可在厂商软件里将它设为独立快捷键。");return;
    }
    if(key>=KEYS){
        int i=key-KEYS;
        if(i>=(int)ext[selected].layout.n)return;
        focusExtra=i;hint(L"右键点击扩展键标记设置动作。");InvalidateRect(window,&pad,FALSE);
    }else if(key>=0)command(KEYCMD+key);
}
static void homeCanvas(HDC dc){
    const Meter *meter=shown?&dev[shown].meter:&unknown;
    ULONGLONG now=GetTickCount64();

    int w=hx(X+W)-hx(X),h=hy(Y+H)-hy(Y);
    int state[KEYS]={0};
    unsigned maskOn=0;
    for(int i=0;i<KEYS;i++)state[i]=unknown.flash[i]>now?TRIGGERED:signalState(meter,i,now);
    for(int i=0;i<COUNT;i++)if(map[i])maskOn|=1u<<i;
    RECT b[EXTRA_MAX];badgeRects(b);
    unsigned slots=!arranging?freeSlots(b):0;
    int hover=drawer>=0?(drawer<COUNT?drawer:KEYS+drawer-COUNT):homeHover;
    static int prev[KEYS+8];
    int cache[KEYS+8]={shape[shown],model[shown],slots,hover,maskOn,testOnly,(int)pendingSource,0};
    memcpy(cache+8,state,sizeof state);
    if(!graphic || memcmp(prev,cache,sizeof cache)){
        HDC g=CreateCompatibleDC(dc);
        BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=DX;bi.bmiHeader.biHeight=-DY;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
        DWORD *pixels=NULL;
        HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&pixels,NULL,0);
        if(g && bmp){
            HGDIOBJ old=SelectObject(g,bmp);
            SelectObject(g,GetStockObject(DC_BRUSH));SelectObject(g,GetStockObject(DC_PEN));
            RECT all={0,0,W*SCALE,H*SCALE};FillRect(g,&all,bg);
            SetMapMode(g,MM_ANISOTROPIC);SetWindowExtEx(g,1,1,NULL);
            SetViewportExtEx(g,SCALE,SCALE,NULL);SetViewportOrgEx(g,-X*SCALE,-Y*SCALE,NULL);
            drawShell(g,shape[shown],state,hover,FALSE);
            finishShell(pixels,shape[shown]);
            drawMouse(g,shape[shown],state,slots,hover,FALSE);
            for(int k=0;k<3;k++){
                POINT p=pin(k);
                COLORREF c=!state[k] && hover==k?BLUE:WHITE;
                SetMapMode(g,MM_TEXT);SetViewportOrgEx(g,0,0,NULL);
                int x=(p.x-X)*SCALE,y=(p.y-Y)*SCALE;
                HGDIOBJ brush=SelectObject(g,GetStockObject(NULL_BRUSH));
                HPEN pen=CreatePen(PS_SOLID,3,c);HGDIOBJ oldPen=SelectObject(g,pen);
                Ellipse(g,x-14,y-11,x+14,y+11);
                SelectObject(g,oldPen);SelectObject(g,brush);DeleteObject(pen);
                SetMapMode(g,MM_ANISOTROPIC);SetWindowExtEx(g,1,1,NULL);
                SetViewportExtEx(g,SCALE,SCALE,NULL);SetViewportOrgEx(g,-X*SCALE,-Y*SCALE,NULL);
            }
            SetMapMode(g,MM_TEXT);SetViewportOrgEx(g,0,0,NULL);
            if(!graphic){
                graphic=CreateCompatibleDC(dc);graphicBmp=CreateCompatibleBitmap(dc,w,h);
                if(graphic && graphicBmp)savedBmp=SelectObject(graphic,graphicBmp);
                else{
                    if(graphic)DeleteDC(graphic);
                    if(graphicBmp)DeleteObject(graphicBmp);
                    graphic=NULL;
                }
            }
            if(graphic){
                SetStretchBltMode(graphic,HALFTONE);SetBrushOrgEx(graphic,0,0,NULL);
                StretchBlt(graphic,0,0,w,h,g,0,0,W*SCALE,H*SCALE,SRCCOPY);
                memcpy(prev,cache,sizeof prev);
            }
            SelectObject(g,old);
        }
        if(bmp)DeleteObject(bmp);if(g)DeleteDC(g);
    }
    if(graphic)BitBlt(dc,hx(X),hy(Y),w,h,graphic,0,0,SRCCOPY);
    drawBadges(dc,meter,now,b);
    if(!arranging)drawExtraCards(dc,b);
}
static void paintHomeBuffered(HDC dc,const RECT *r){
    int w=r->right-r->left,h=r->bottom-r->top;
    if(!w || !h)return;
    HDC mem=CreateCompatibleDC(dc);HBITMAP b=CreateCompatibleBitmap(dc,w,h);
    if(mem && b){
        HGDIOBJ old=SelectObject(mem,b);SetViewportOrgEx(mem,-r->left,-r->top,NULL);
        paint(mem);
        BitBlt(dc,r->left,r->top,w,h,mem,r->left,r->top,SRCCOPY);SelectObject(mem,old);
    }else paint(dc);
    if(b)DeleteObject(b);if(mem)DeleteDC(mem);
}
