static void beginLearn(void){
    shown=selected;learnDevice=selected;testOnly=FALSE;
    learning=TRUE;SetTimer(window,6,20000,NULL);SetFocus(window);
    update(selected?L"请按额外按键或驱动快捷键。20 秒内有效，Esc 取消。":
        L"按下扩展键即可识别鼠标。学习驱动快捷键前请先选择鼠标。");
}
static BOOL learnChord(unsigned v,BOOL zone){
    if(arranging)return FALSE;
    if(!learning && !(zone))return FALSE;
    if(v==VK_ESCAPE && learning){stopLearn();update(L"已结束学习。");return TRUE;}
    if(pendingSource)return FALSE;
    if(v==VK_CONTROL || v==VK_SHIFT || v==VK_MENU || v==VK_LWIN || v==VK_RWIN)return FALSE;
    if(GetKeyState(VK_CONTROL)<0)v|=256;
    if(GetKeyState(VK_MENU)<0)v|=512;
    if(GetKeyState(VK_SHIFT)<0)v|=1024;
    if(GetKeyState(VK_LWIN)<0 || GetKeyState(VK_RWIN)<0)v|=2048;
    if(!chordAllowed(v)){
        if(learning)update(L"请用不常用的组合键，如 Ctrl + Alt + F6。普通文字键不参与学习。");
        return learning;
    }
    if(!selected){
        if(learning)update(L"请先在上方选择目标鼠标，再开始学习快捷键。");
        return learning;
    }
    int d=selected;unsigned src=HOTKEYSRC|v;
    if(!learning && findSource(d,src)<0)return FALSE;
    if(learning && findSource(d,src)<0){
        stopLearn();
        WCHAR desc[128],prompt[512],identity[20];label(v,desc,FALSE);
        lstrcpyW(identity,dev[d].key);
        wsprintfW(prompt,L"把 %s 记为这只鼠标的扩展键？\n\n%s\n\n驱动发出的快捷键与实体键盘无法区分。确认后请选择位置。设置动作后才会占用这个系统快捷键。",desc,deviceName(d));
        if(MessageBoxW(window,prompt,TITLE,MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES ||
           selected!=d || lstrcmpW(identity,dev[d].key)){
            update(L"没有新增快捷键。");return TRUE;
        }
        learnDevice=d;learning=TRUE;
    }
    extraEvent(d,src,FALSE,TRUE);extraEvent(d,src,TRUE,TRUE);
    if(!pendingSource)stopLearn();
    return TRUE;
}
static void setExtra(int i,unsigned op,BOOL remove){
    int d=selected;if(!d || i<0 || i>=(int)ext[d].layout.n)return;
    Layout v=ext[d].layout;Binding *b=&v.items[i];
    WCHAR identity[20];lstrcpyW(identity,dev[d].key);
    if(remove){
        if(MessageBoxW(window,L"移除此扩展键及其动作？后续按键将重新编号。",TITLE,
                    MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
        --v.n;memmove(b,b+1,(v.n-i)*sizeof *b);ZeroMemory(v.items+v.n,sizeof *b);
        memmove(v.badges+i,v.badges+i+1,(v.n-i)*sizeof(Badge));v.badges[v.n]=(Badge){0};
    }else{
        if(!valid(op,COUNT) || op==BLOCK){update(L"扩展按键仅支持单次动作。");return;}
        if(op && (b->source&SOURCE_MASK)==HOTKEYSRC){
            unsigned src=b->source^HOTKEYSRC;
            if(src==op){update(L"输入和输出快捷键不能相同。");return;}
            if(!b->op){
                WCHAR name[128],q[380];label(src,name,FALSE);
                wsprintfW(q,L"设置后，%s 将成为系统快捷键。鼠标和键盘发出此组合键都会触发动作。继续吗？",name);
                if(MessageBoxW(window,q,TITLE,MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
            }
        }
        b->op=op;
    }
    if(d!=selected || lstrcmpW(identity,dev[d].key))return;
    if(!remove && op){
        for(int k=1;k<SLOTS;k++)for(unsigned j=0;j<ext[k].layout.n;j++){
            Binding other=ext[k].layout.items[j];
            if((int)j==i && k==d)continue;
            if((other.source&SOURCE_MASK)==HOTKEYSRC && other.op &&
              (other.source==b->source || (other.source^HOTKEYSRC)==op)){
                update(L"与其他扩展快捷键冲突，请换一个组合键。");return;
            }
            if((b->source&SOURCE_MASK)==HOTKEYSRC && (b->source^HOTKEYSRC)==other.op){
                update(L"该组合键已被用于其他按键的输出。");return;
            }
        }
        if((b->source&SOURCE_MASK)==HOTKEYSRC && !(ext[d].hot&(1u<<i)) && !attachKey(d,i,b->source)){
            update(L"系统快捷键已被占用。请换一个驱动快捷键。");return;
        }
    }
    if(!saveLayout(d,&v)){syncExtras();update(L"无法保存扩展按键。");return;}
    if(remove){
        ext[d].held=0;dev[d].meter.pressed&=(1u<<KEYS)-1;dev[d].meter.completed&=(1u<<KEYS)-1;
        ZeroMemory(dev[d].meter.flash+KEYS,EXTRA_MAX*sizeof(ULONGLONG));
    }
    focusExtra=remove?-1:i;
    syncExtras();refresh();
    update(remove?L"已移除。再次在测试区按下它可以重新学习。":
      !op?L"已取消扩展动作。":paused?L"已保存，恢复映射后生效。":
      (b->source&SOURCE_MASK)==HOTKEYSRC?L"已启用此系统快捷键，键盘输入相同组合也会生效。":
      L"动作已保存。若厂商驱动也绑定了动作，原操作可能同时执行。");
}
static void extraHotkey(int id,BOOL zone){
    int k=id-HOT_BASE,d=k/EXTRA_MAX,j=k%EXTRA_MAX;
    if(k<EXTRA_MAX || d>=SLOTS || paused || !(ext[d].hot&(1u<<j)))return;
    if((zone) || learning){
        unsigned src=ext[d].layout.items[j].source;
        extraEvent(d,src,FALSE,TRUE);extraEvent(d,src,TRUE,TRUE);return;
    }
    pendingKey=k;keyDeadline=GetTickCount64()+1000;SetTimer(window,7,15,NULL);
}
static void fireHotkey(void){
    int d=pendingKey/EXTRA_MAX,j=pendingKey%EXTRA_MAX;
    Binding item=ext[d].layout.items[j];
    if(pendingKey && GetTickCount64()<=keyDeadline && !paused && (ext[d].hot&(1u<<j))){
        if((GetAsyncKeyState(VK_MENU)|GetAsyncKeyState(VK_SHIFT)|GetAsyncKeyState(VK_CONTROL)|
            GetAsyncKeyState(item.source&255))&0x8000)return;
        extraOutput(item.op);
    }
    pendingKey=0;KillTimer(window,7);
}
