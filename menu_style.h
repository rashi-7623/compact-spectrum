#pragma once
// Native popup semantics and accessible strings stay in HMENU. Own only the
// look of this app's temporary items, not Windows' menu style or input loop.
enum { MENU_METERS=100, MENU_APPEARANCE=40, MENU_THEME=41, MENU_BACKGROUND=42 };
typedef struct MenuSkin MenuSkin;
typedef struct MenuItemVisual MenuItemVisual;
struct MenuSkin {
    HMENU menu;
    HBRUSH brush;
    HFONT font;
    int light,contrast,limit;
    double factor;
    MenuSkin *next;
};
struct MenuItemVisual {
    MenuSkin *skin;
    unsigned command, position;
    int submenu, separator;
    HBITMAP ramp;
    char text[128];
    MenuItemVisual *next;
};
static MenuSkin *menuSkins;
static MenuItemVisual *menuItems;
static double activeMenuScale;
static int activeMenuLimit;
static double menuScale(void) {return activeMenuScale>0?activeMenuScale:dpi;}
static int menuPx(const MenuSkin *s,int v){return max(1,(int)round(s->factor*v));}
static MenuItemVisual *visualItem(ULONG_PTR token){
    for(MenuItemVisual *p=menuItems;p;p=p->next)if((ULONG_PTR)p==token)return p;
    return NULL;
}
static MenuSkin *menuSkin(HMENU menu){
    for(MenuSkin *s=menuSkins;s;s=s->next)if(s->menu==menu)return s;
    return NULL;
}
static COLORREF menuFace(const MenuSkin *s,int selected){
    if(s->contrast)return GetSysColor(selected?COLOR_HIGHLIGHT:COLOR_MENU);
    return s->light?(selected?RGB(221,234,232):RGB(249,250,251)):
                    (selected?RGB(48,62,61):RGB(31,33,37));
}
static COLORREF menuInk(const MenuSkin *s,int selected,int disabled){
    if(s->contrast)return GetSysColor(disabled?COLOR_GRAYTEXT:selected?COLOR_HIGHLIGHTTEXT:COLOR_MENUTEXT);
    return s->light?(disabled?RGB(130,136,143):RGB(27,34,42)):
                    (disabled?RGB(139,145,153):RGB(235,239,244));
}
static MenuSkin *styleNativeMenu(HMENU menu){
    if(!menu)return NULL;
    MenuSkin *s=menuSkin(menu);
    if(!s){
        s=calloc(1,sizeof *s);if(!s)return NULL;
        s->menu=menu;s->light=opt.light;s->factor=menuScale();
        s->limit=activeMenuLimit;
        HIGHCONTRASTW hc={sizeof hc};
        s->contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0)&&
                    (hc.dwFlags&HCF_HIGHCONTRASTON);
        s->brush=CreateSolidBrush(menuFace(s,0));
        s->font=CreateFontW(-menuPx(s,13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        if(!s->brush||!s->font){if(s->brush)DeleteObject(s->brush);if(s->font)DeleteObject(s->font);free(s);return NULL;}
        MENUINFO info={.cbSize=sizeof info,.fMask=MIM_BACKGROUND,.hbrBack=s->brush};
        if(!SetMenuInfo(menu,&info)){DeleteObject(s->brush);DeleteObject(s->font);free(s);return NULL;}
        s->next=menuSkins;menuSkins=s;
    }
    for(int pos=0;pos<GetMenuItemCount(menu);pos++){
        char title[128]={0};
        MENUITEMINFOA info={.cbSize=sizeof info,.fMask=MIIM_FTYPE|MIIM_ID|MIIM_SUBMENU|MIIM_DATA|MIIM_BITMAP|MIIM_STRING,
                            .dwTypeData=title,.cch=ARRAYSIZE(title)-1};
        if(!GetMenuItemInfoA(menu,pos,TRUE,&info))continue;
        if(info.hSubMenu)styleNativeMenu(info.hSubMenu);
        if(visualItem(info.dwItemData))continue;
        // Preserve the native separator and its role. Every actionable item
        // remains a real menu string with an owner-drawn surface.
        if(info.fType&MFT_SEPARATOR)continue;
        MenuItemVisual *item=calloc(1,sizeof *item);if(!item)continue;
        item->skin=s;item->command=info.wID;item->position=pos;item->submenu=info.hSubMenu!=NULL;
        item->ramp=info.hbmpItem;lstrcpynA(item->text,title,ARRAYSIZE(item->text));
        // A native hbmpItem can bypass WM_MEASUREITEM even with
        // MFT_OWNERDRAW, sizing the row from the bitmap instead of our text.
        // Transfer the ramp to the owner-drawn item and clear the system
        // bitmap in the same update. Unstyled fallback retains its bitmap.
        MENUITEMINFOA update={.cbSize=sizeof update,.fMask=MIIM_FTYPE|MIIM_DATA|MIIM_STRING|MIIM_BITMAP,
            .fType=(info.fType&~MFT_BITMAP)|MFT_OWNERDRAW,.dwItemData=(ULONG_PTR)item,
            .dwTypeData=item->text,.cch=(UINT)strlen(item->text),.hbmpItem=NULL};
        item->next=menuItems;menuItems=item;
        if(!SetMenuItemInfoA(menu,pos,TRUE,&update)){menuItems=item->next;free(item);continue;}
        if(flowRecords)flowEvent("menu_register",(ULONG_PTR)menu,(ULONG_PTR)item,item->command,update.fType);
    }
    return s;
}
static void releaseNativeStyle(HMENU menu){
    if(!menu)return;
    for(int i=0;i<GetMenuItemCount(menu);i++){
        MENUITEMINFOA info={.cbSize=sizeof info,.fMask=MIIM_DATA|MIIM_SUBMENU};
        if(!GetMenuItemInfoA(menu,i,TRUE,&info))continue;
        if(info.hSubMenu)releaseNativeStyle(info.hSubMenu);
        MenuItemVisual *item=visualItem(info.dwItemData);
        if(item){
            MenuItemVisual **p=&menuItems;
            while(*p&&*p!=item)p=&(*p)->next;
            if(*p)*p=item->next;
            MENUITEMINFOA clear={.cbSize=sizeof clear,.fMask=MIIM_DATA,.dwItemData=0};
            SetMenuItemInfoA(menu,i,TRUE,&clear);
            if(item->ramp)DeleteObject(item->ramp);
            free(item);
        }
    }
    MenuSkin **p=&menuSkins;
    while(*p&&(*p)->menu!=menu)p=&(*p)->next;
    if(*p){
        MenuSkin *s=*p;*p=s->next;
        MENUINFO info={.cbSize=sizeof info,.fMask=MIM_BACKGROUND,.hbrBack=NULL};
        SetMenuInfo(menu,&info);DeleteObject(s->brush);DeleteObject(s->font);free(s);
    }
}
static void menuPath(HDC d,const MenuSkin *s,int x,int y,const int *xy,int n){
    POINT points[12];
    if(n>12)return;
    for(int i=0;i<n;i++)points[i]=(POINT){x+(int)round(xy[i*2]*s->factor),y+(int)round(xy[i*2+1]*s->factor)};
    Polyline(d,points,n);
}
static void menuGlyph(HDC d,const MenuItemVisual *v,int x,int y,COLORREF ink) {
    const MenuSkin *s=v->skin;int id=v->command;
    HPEN pen=CreatePen(PS_SOLID,menuPx(s,1),ink);HGDIOBJ oldPen=SelectObject(d,pen);
    HGDIOBJ oldBrush=SelectObject(d,GetStockObject(NULL_BRUSH));
#define PATH(...) do{const int p[]={__VA_ARGS__};menuPath(d,s,x,y,p,ARRAYSIZE(p)/2);}while(0)
    if(id>=MENU_METERS&&id<MENU_METERS+MODE_COUNT){
        switch(id-MENU_METERS){
        case SPECTRUM:PATH(-6,6,-6,1);PATH(-2,6,-2,-5);PATH(2,6,2,-1);PATH(6,6,6,-7);break;
        case WAVEFORM:PATH(-7,0,-5,0,-3,-4,-1,5,1,-6,3,4,5,0,7,0);break;
        case SPECTROGRAM:PATH(-6,-5,6,-5);PATH(-6,-1,6,-1);PATH(-6,3,6,3);PATH(-3,-7,-3,6);PATH(3,-7,3,6);break;
        case STEREO:PATH(-6,0,6,0);PATH(0,-6,0,6);PATH(-4,4,4,-4);break;
        case LEVELS:PATH(-4,6,-4,-5,-1,-5,-1,6);PATH(2,6,2,-1,5,-1,5,6);break;
        case SCOPE:PATH(-7,0,-5,-4,-2,-5,0,0,2,5,5,4,7,0);break;
        case VU:PATH(-7,3,-6,-1,-3,-4,0,-6,3,-4,6,-1,7,3);PATH(0,5,4,-2);break;
        case LONG_TRACE:PATH(-7,4,-5,-5,-1,4,3,-2,7,0);break;
        }
    } else if(id==31||id==30||id==32){
        PATH(-6,6,-4,1,4,-7,7,-4,-1,4,-6,6);
    } else if(id==9||id==6){
        PATH(-6,-6,6,-6,6,6,-6,6,-6,-6);PATH(0,-6,0,6);PATH(0,0,6,0);
    } else if(id==7){
        PATH(-5,-5,5,5);PATH(-5,5,5,-5);
    } else if(id==MENU_BACKGROUND){
        PATH(-7,-5,7,-5,7,5,-7,5,-7,-5);PATH(-6,4,-2,-1,1,2,4,-2,6,4);
    } else if(id==MENU_THEME){
        Ellipse(d,x-menuPx(s,6),y-menuPx(s,6),x+menuPx(s,6),y+menuPx(s,6));
        PATH(0,-6,0,6);
    } else if(id==1||id==8||id==MENU_APPEARANCE){
        PATH(-6,-4,6,-4);PATH(-6,0,6,0);PATH(-6,4,6,4);
        PATH(-2,-6,-2,-2);PATH(3,-2,3,2);PATH(-4,2,-4,6);
    } else if(v->ramp||v->submenu){
        PATH(-6,-5,6,-5,6,5,-6,5,-6,-5);PATH(-2,-5,-2,5);PATH(2,-5,2,5);
    } else {
        PATH(-5,0,5,0);PATH(0,-5,0,5);
    }
#undef PATH
    SelectObject(d,oldBrush);SelectObject(d,oldPen);DeleteObject(pen);
}
static int measureNativeMenu(MEASUREITEMSTRUCT *item){
    if(!item||item->CtlType!=ODT_MENU)return 0;
    MenuItemVisual *v=visualItem(item->itemData);if(!v)return 0;
    MenuSkin *s=v->skin;HDC d=CreateCompatibleDC(NULL);SIZE text={0};
    HGDIOBJ old=SelectObject(d,s->font);
    GetTextExtentPoint32A(d,v->text,(int)strlen(v->text),&text);
    SelectObject(d,old);DeleteDC(d);
    int w=max(menuPx(s,205),text.cx+menuPx(s,v->ramp?126:88));
    if(s->limit>0)w=min(w,max(menuPx(s,140),s->limit-menuPx(s,12)));
    item->itemWidth=w;item->itemHeight=menuPx(s,30);
    return 1;
}
static int drawNativeMenu(DRAWITEMSTRUCT *item){
    if(!item||item->CtlType!=ODT_MENU)return 0;
    MenuItemVisual *v=visualItem(item->itemData);if(!v)return 0;
    MenuSkin *s=v->skin;HDC d=item->hDC;RECT r=item->rcItem;
    int selected=!!(item->itemState&ODS_SELECTED),disabled=!!(item->itemState&(ODS_DISABLED|ODS_GRAYED));
    COLORREF fg=menuInk(s,selected,disabled),bg=menuFace(s,selected);
    int saved=SaveDC(d);IntersectClipRect(d,r.left,r.top,r.right,r.bottom);
    HBRUSH brush=CreateSolidBrush(bg);FillRect(d,&r,brush);DeleteObject(brush);
    int y=(r.top+r.bottom)/2;
    menuGlyph(d,v,r.left+menuPx(s,32),y,fg);
    if(item->itemState&ODS_CHECKED){
        HPEN pen=CreatePen(PS_SOLID,menuPx(s,2),s->contrast?fg:disabled?fg:s->light?RGB(0,122,91):RGB(96,215,183));
        HGDIOBJ old=SelectObject(d,pen);
        const int path[]={-5,0,-1,4,6,-4};
        menuPath(d,s,r.left+menuPx(s,12),y,path,3);
        SelectObject(d,old);DeleteObject(pen);
    }
    int end=r.right-menuPx(s,v->submenu?22:10);
    if(v->ramp){
        BITMAP b={0};if(GetObject(v->ramp,sizeof b,&b)){
            int x=end-b.bmWidth;
            if(x>r.left+menuPx(s,58)){
                HDC src=CreateCompatibleDC(d);HGDIOBJ old=SelectObject(src,v->ramp);
                BitBlt(d,x,y-b.bmHeight/2,b.bmWidth,b.bmHeight,src,0,0,SRCCOPY);
                SelectObject(src,old);DeleteDC(src);end=x-menuPx(s,8);
            }
        }
    }
    if(v->submenu){
        HPEN pen=CreatePen(PS_SOLID,menuPx(s,1),fg);HGDIOBJ old=SelectObject(d,pen);
        const int path[]={-2,-4,2,0,-2,4};menuPath(d,s,r.right-menuPx(s,9),y,path,3);
        SelectObject(d,old);DeleteObject(pen);
    }
    SelectObject(d,s->font);SetBkMode(d,TRANSPARENT);SetTextColor(d,fg);
    RECT text={r.left+menuPx(s,48),r.top,end,r.bottom};
    if(text.right>text.left)DrawTextA(d,v->text,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|
        ((item->itemState&ODS_NOACCEL)?DT_HIDEPREFIX:0));
    if((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT)){
        RECT focus={r.left+1,r.top+1,r.right-1,r.bottom-1};DrawFocusRect(d,&focus);
    }
    RestoreDC(d,saved);return 1;
}
// Optional real native routing diagnostics in the existing bounded flow
// trace. No instrumentation work or persistent log in ordinary use.
static int routeMenuMeasure(HWND owner,MEASUREITEMSTRUCT *item){
    int ok=measureNativeMenu(item);
    if(flowRecords&&item&&item->CtlType==ODT_MENU)
        flowEvent(ok?"menu_measure":"menu_measure_miss",(ULONG_PTR)owner,item->itemData,item->itemWidth,item->itemHeight);
    return ok;
}
static int routeMenuDraw(HWND owner,DRAWITEMSTRUCT *item){
    int ok=drawNativeMenu(item);
    if(flowRecords&&item&&item->CtlType==ODT_MENU){
        flowEvent(ok?"menu_draw":"menu_draw_miss",(ULONG_PTR)owner,item->itemData,
                  item->rcItem.right-item->rcItem.left,item->rcItem.bottom-item->rcItem.top);
        MenuItemVisual *v=visualItem(item->itemData);RECT r;
        if(v&&GetMenuItemRect(NULL,v->skin->menu,v->position,&r))
            flowEvent("menu_os_rect",(ULONG_PTR)owner,item->itemData,r.right-r.left,r.bottom-r.top);
    }
    return ok;
}
static int menuMnemonic(const char *s,int key){
    for(;*s;s++)if(*s=='&'&&s[1]){
        if(s[1]=='&'){s++;continue;}
        int a=(unsigned char)s[1],b=key;
        if(a>='a'&&a<='z')a-=32;if(b>='a'&&b<='z')b-=32;
        return a==b;
    }
    return 0;
}
static LRESULT nativeMenuChar(HMENU menu,int key){
    if(!menuSkin(menu))return MAKELRESULT(0,MNC_IGNORE);
    int first=-1,selected=-1,count=0;
    for(int i=0;i<GetMenuItemCount(menu);i++){
        MENUITEMINFOA info={.cbSize=sizeof info,.fMask=MIIM_DATA|MIIM_STATE};
        if(!GetMenuItemInfoA(menu,i,TRUE,&info))continue;
        if(info.fState&MFS_HILITE)selected=i;
        MenuItemVisual *p=visualItem(info.dwItemData);
        if(p&&!(info.fState&(MFS_DISABLED|MFS_GRAYED))&&menuMnemonic(p->text,key)){
            if(first<0)first=i;count++;
        }
    }
    if(!count)return MAKELRESULT(0,MNC_IGNORE);
    if(count==1)return MAKELRESULT(first,MNC_EXECUTE);
    // Cycle duplicate letters after the currently highlighted item.
    for(int i=selected+1;i<GetMenuItemCount(menu);i++){
        MENUITEMINFOA info={.cbSize=sizeof info,.fMask=MIIM_DATA|MIIM_STATE};
        if(GetMenuItemInfoA(menu,i,TRUE,&info)){
            MenuItemVisual *p=visualItem(info.dwItemData);
            if(p&&!(info.fState&(MFS_DISABLED|MFS_GRAYED))&&menuMnemonic(p->text,key))
                return MAKELRESULT(i,MNC_SELECT);
        }
    }
    return MAKELRESULT(first,MNC_SELECT);
}
