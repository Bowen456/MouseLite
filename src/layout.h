// Centres are stored in 96-DPI client coordinates. A zero centre means auto.
static POINT grab;
static void selectionChanged(void){
    RECT r=rect(0,601,1192,44);InvalidateRect(window,&r,FALSE);
}
static Badge beforeDrag;
static RECT dragRects[EXTRA_MAX];
static Layout *visibleLayout(void){return arranging?&draft:&ext[shown].layout;}
static RECT boundsFor(int x,int y,const Badge *b){
    int w=38;
    if(arranging && b->name[0]){
        int width=12;
        for(const WCHAR *p=b->name;*p;p++)width+=*p<128?9:15;
        w=max(w,min(100,width));
    }
    if(shape[shown]==3 && x<=224 && y>=258 && y<=334)w=29;
    int half=px(w)/2,h=px(17);
    int cx=max(px(canvasX()-226)+half,min(hx(x),px(canvasX()+226)-half));
    int cy=max(px(173)+h,min(hy(y),px(572)-h));
    return (RECT){cx-half,cy-h,cx+half,cy+h};
}
static BOOL fits(RECT r,RECT *placed,unsigned n){
    RECT overlap;
    InflateRect(&r,px(1),px(1));
    for(unsigned j=0;j<n;j++)if(IntersectRect(&overlap,&r,placed+j))return FALSE;
    return TRUE;
}
// Only the thumb layout has distinct mode and gesture positions.
static int preferredSlot(unsigned source){
    if(shape[shown]!=2 || (source&SOURCE_MASK)!=LOGIKEY)return -1;
    unsigned cid=source&0xffff;
    if(fixedMode())return gestureCid(cid)?0:-1;
    if(gestureCid(cid))return 1;
    return cid==0xc4?0:-1;
}
static void badgeRects(RECT *out){
    Layout *p=visibleLayout();int n=(int)p->n;
    if(!n)return;
    if(drag>=0){
        memcpy(out,dragRects,sizeof(RECT)*n);
        Badge *b=p->badges+drag;
        if(b->x)out[drag]=boundsFor(b->x,b->y,b);
        return;
    }
    ZeroMemory(out,sizeof(RECT)*n);
    for(int i=0;i<n;i++){
        Badge *b=p->badges+i;
        if(b->x)out[i]=boundsFor(b->x,b->y,b);
    }
    // Reserve known controls before generic inputs, leaving explicit positions intact.
    // Never reorder bindings: E numbers, actions and test lights use the same index.
    for(int i=0;i<n;i++){
        Badge *b=p->badges+i;if(b->x)continue;
        int slot=preferredSlot(p->items[i].source);
        if(slot<0)continue;
        POINT pos=slotPoint(slot);
        RECT r=boundsFor(pos.x,pos.y,b);
        if(fits(r,out,n))out[i]=r;
    }
    for(int i=0;i<n;i++){
        Badge *b=p->badges+i;if(out[i].right)continue;
        for(int j=0;j<slotCount();j++){
            POINT pos=slotPoint(j);
            RECT r=boundsFor(pos.x,pos.y,b);
            if(fits(r,out,n)){out[i]=r;break;}
        }
        if(out[i].right)continue;
        int best=INT_MAX;
        for(int y=342;y<=408;y+=22)for(int x=132;x<=376;x+=4){
            RECT r=boundsFor(x,y,b);
            int cost=abs(x-254)+abs(y-351);
            if(cost<best && fits(r,out,n)){best=cost;out[i]=r;}
        }
    }
}
// Keep the same clickable area as the layout editor. Only the keycap is smaller.
static void drawExtraPin(HDC dc,RECT hit,BOOL thumb,int state,BOOL active,int number){
    int x=(hit.left+hit.right)/2,y=(hit.top+hit.bottom)/2;
    int w=px(number?14:thumb?16:11),h=px(number?13:thumb?10:15);
    RECT key={x-w,y-h,x+w,y+h};
    COLORREF fill=state?inkFor(state):active?BLUE:RGB(37,39,46);
    box(dc,key,fill,state||active?fill:RGB(94,98,107),7);
    if(number){
        WCHAR num[8];wsprintfW(num,L"%d",number);
        textAt(dc,key,num,small,WHITE,DT_CENTER);
    }else{
        int r=px(6);
        RECT ring={x-r,y-r,x+r,y+r};
        box(dc,ring,WHITE,WHITE,6);
        InflateRect(&ring,-px(1),-px(1));box(dc,ring,fill,fill,5);
    }
}
static void drawBadges(HDC dc,const Meter *m,ULONGLONG now,const RECT *r){
    Layout *p=visibleLayout();int n=(int)p->n;
    for(int j=0;j<=n;j++){
        if(j==n && !arranging)break;
        if(arranging && j==pick)continue;
        int i=j==n?pick:j;
        int state=signalState(m,KEYS+i,now);
        if(!arranging){
            BOOL active=home() && (drawer>=0?drawer==COUNT+i:homeHover==KEYS+i || record==COUNT+i);
            BOOL thumb=(r[i].left+r[i].right)/2<px(canvasX()-48);
            drawExtraPin(dc,r[i],thumb,state,active,n>2?i+1:0);
            continue;
        }
        BOOL active=i==pick;
        COLORREF c=state?inkFor(state):active?BLUE:RGB(76,94,124);
        WCHAR num[12];wsprintfW(num,L"E%d",i+1);
        if(active){
            RECT ring=r[i];InflateRect(&ring,px(2),px(2));box(dc,ring,BLUE,BLUE,8);
        }
        box(dc,r[i],state==TRIGGERED?BLUE:state==VERIFIED?fillFor(state):active?TINT:WHITE,
            active?WHITE:state || home()?c:RGB(188,201,220),6);
        RECT label=r[i];if(p->badges[i].name[0])InflateRect(&label,-px(2),0);
        textAt(dc,label,p->badges[i].name[0] && r[i].right-r[i].left>px(39)?p->badges[i].name:num,small,state==TRIGGERED?WHITE:c,DT_CENTER);
    }
}
typedef struct {WCHAR *text;BOOL mouse;} NameInput;
static INT_PTR CALLBACK renameProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(w,DWLP_USER,lp);
        NameInput *in=(NameInput*)lp;
        WCHAR text[128];
        if(in->mouse){
            SetWindowTextW(w,L"修改鼠标名称");
            lstrcpyW(text,L"最多 24 个字符，留空恢复原名");
        }else wsprintfW(text,L"E%d  ·  最多 16 个字符，留空恢复编号",pick+1);
        SetDlgItemTextW(w,101,text);SendDlgItemMessageW(w,102,EM_SETLIMITTEXT,in->mouse?24:16,0);
        SetDlgItemTextW(w,102,in->text);SendDlgItemMessageW(w,102,EM_SETSEL,0,-1);
        return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==IDOK){
        NameInput *in=(NameInput*)GetWindowLongPtrW(w,DWLP_USER);
        WCHAR buf[25]={0};GetDlgItemTextW(w,102,buf,in->mouse?25:17);
        int n=lstrlenW(buf);
        while(n && (buf[n-1]<=32 || buf[n-1]==0x3000 || IS_HIGH_SURROGATE(buf[n-1])))buf[--n]=0;
        WCHAR *s=buf;while(*s && (*s<=32 || *s==0x3000))s++;
        for(WCHAR *p=s;*p;p++)if(*p<32)*p=L' ';
        lstrcpyW(in->text,s);
        EndDialog(w,IDOK);return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){EndDialog(w,IDCANCEL);return TRUE;}
    return FALSE;
}
static void renameMouse(void){
    int d=selected;
    if(!d || !dev[d].handle)return;
    WCHAR key[20],buf[25];lstrcpyW(key,dev[d].key);lstrcpyW(buf,dev[d].alias);
    NameInput in={buf,TRUE};
    INT_PTR res=DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(2),window,renameProc,(LPARAM)&in);
    if(!IsWindow(window))return;
    if(d!=selected || !dev[d].handle || lstrcmpW(key,dev[d].key)){
        update(L"鼠标已变更，未保存名称。");return;
    }
    if(res!=IDOK){update(res==-1?L"无法打开改名窗口。":L"已取消改名。");return;}
    if(!saveAlias(d,buf)){update(L"名称保存失败，原名称已保留。");return;}
    if(choice[d]==0){
        int n=model[d]?model[d]:detectedModel(d);
        if(n && writeLayoutCode(d,10+n))readModel(d,10+n);
    }
    update(*buf?L"已保存鼠标名称，仅在轻键中显示。":L"已恢复鼠标原名。");
}
static void renameExtra(int i){
    int d=selected;BOOL editing=arranging;
    Layout v=editing?draft:ext[d].layout;
    if(!d || i<0 || i>=(int)v.n)return;
    pick=i;
    WCHAR key[20];lstrcpyW(key,dev[d].key);
    NameInput in={v.badges[i].name,FALSE};
    INT_PTR res=DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(2),window,renameProc,(LPARAM)&in);
    if(res==-1){hint(L"无法打开重命名窗口。");return;}
    if(res!=IDOK || editing!=arranging || d!=selected || lstrcmpW(key,dev[d].key))return;
    if(editing){draft.badges[i]=v.badges[i];InvalidateRect(window,&pad,FALSE);selectionChanged();hint(L"名称已修改，点「保存布局」生效。");}
    else{
        if(!saveLayout(d,&v)){hint(L"名称保存失败，原设置已保留。");return;}
        focusExtra=i;update(L"名称已保存。点击「扩展按键」可编辑布局。");
    }
}
static void endDrag(BOOL commit){
    if(drag<0)return;
    int i=drag;drag=-1;
    if(!commit)draft.badges[i]=beforeDrag;
    if(GetCapture()==window)ReleaseCapture();
    InvalidateRect(window,&pad,FALSE);
}
static void editCommand(int id){
    if(!shown || selected!=shown || !ext[shown].layout.n)return;
    endDrag(FALSE);
    if(!arranging){
        if(id!=EDITLAY)return;
        clearPressed();draft=ext[shown].layout;arranging=TRUE;
        pick=focusExtra>=0 && focusExtra<(int)draft.n?focusExtra:0;
        update(L"拖动扩展键调整位置，双击改名。选中后也可按 F2。");return;
    }
    if(id==PAIR){renameExtra(pick);return;}
    if(id==RESET){
        for(unsigned i=0;i<draft.n;i++)draft.badges[i].x=draft.badges[i].y=0;
        InvalidateRect(window,&pad,FALSE);hint(L"已自动排列。名称和动作保留，点「保存布局」生效。");return;
    }
    if(id!=EDITLAY && id!=LEARN)return;
    if(id==EDITLAY && !saveLayout(shown,&draft)){hint(L"保存失败，布局仍可编辑。");return;}
    focusExtra=pick;arranging=FALSE;
    update(id==EDITLAY?L"已保存这只鼠标的布局和名称。按下实体按键即可测试。":L"已取消布局修改。");
}
static int hitBadge(POINT pt){
    RECT r[EXTRA_MAX];badgeRects(r);
    if(PtInRect(&r[pick],pt))return pick;
    for(int i=(int)draft.n-1;i>=0;i--)if(PtInRect(&r[i],pt))return i;
    return -1;
}
static BOOL editInput(UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_CANCELMODE || msg==WM_CAPTURECHANGED || (msg==WM_ACTIVATE && LOWORD(wp)==WA_INACTIVE)){
        endDrag(FALSE);return FALSE;
    }
    if(msg==WM_SETCURSOR && LOWORD(lp)==HTCLIENT && (HWND)wp==window){
        POINT pt;GetCursorPos(&pt);ScreenToClient(window,&pt);
        if(drag>=0 || hitBadge(pt)>=0){SetCursor(LoadCursorW(NULL,IDC_SIZEALL));return TRUE;}
    }
    POINT pt={(SHORT)LOWORD(lp),(SHORT)HIWORD(lp)};
    if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK){
        int i=hitBadge(pt);if(i<0)return TRUE;
        pick=i;selectionChanged();InvalidateRect(window,&pad,FALSE);
        if(msg==WM_LBUTTONDBLCLK){renameExtra(i);return TRUE;}
        RECT r[EXTRA_MAX];badgeRects(r);
        grab=(POINT){pt.x-(r[i].left+r[i].right)/2,pt.y-(r[i].top+r[i].bottom)/2};
        memcpy(dragRects,r,sizeof(RECT)*draft.n);
        beforeDrag=draft.badges[i];drag=i;SetCapture(window);
        SetCursor(LoadCursorW(NULL,IDC_SIZEALL));return TRUE;
    }
    if(drag>=0 && (msg==WM_MOUSEMOVE || msg==WM_LBUTTONUP)){
        Badge *b=&draft.badges[drag];
        int x=logicalX(pt.x-grab.x),y=logicalY(pt.y-grab.y);
        RECT r[EXTRA_MAX];badgeRects(r);
        if(abs(pt.x-grab.x-(r[drag].left+r[drag].right)/2)>1 ||
           abs(pt.y-grab.y-(r[drag].top+r[drag].bottom)/2)>1){
            if(!fixedMode() || abs(x-254)>=21 || abs(y-295)>=21){
                b->x=max(30,min(x,522));b->y=max(184,min(y,420));
            }
            InvalidateRect(window,&pad,FALSE);
        }
        if(msg==WM_LBUTTONUP)endDrag(TRUE);
        return TRUE;
    }
    return FALSE;
}
