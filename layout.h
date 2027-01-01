// A single geometry pass drives drawing, cursor feedback and drag targets.
typedef struct {
    int *position, axis, size, lower, upper;
    RECT strip;
} Divider;
static RECT panes[MAX_PANES];
static Divider dividers[MAX_PANES - 1];
static int dividerCount, dragSplit = -1, dragSource = -1, dragTarget = -1;
static int boundary(int *position, int axis, int size, int index, int count, int low, int start, int end) {
    int gap = min(px(axis ? 36 : 40), size / (count + 1));
    int high = size - (count - index) * gap;
    int value = *position ? MulDiv(*position, size, 1000) : size * index / count;
    int at = max(low + gap, min(high, value));
    // Short rows need a body as well as a divider. Keep the usual forgiving
    // target where there is space, but do not consume the entire small cell.
    int hit = max(1, min(px(5), gap / 3));
    dividers[dividerCount++] = (Divider){
        position, axis,
        size,     low + gap,
        high,     axis ? (RECT){start, at - hit, end, at + hit} : (RECT){at - hit, start, at + hit, end}};
    return at;
}
static int *linearSplit(int vertical, int i) {
    if (i < 5) return (vertical ? layout.vertical : layout.horizontal) + i;
    return (vertical ? work.vertical : work.horizontal) + i - 5;
}
static void legacyArrange(int w, int h) {
    dividerCount = 0;
    int across = layout.shape == ACROSS, down = layout.shape == DOWN;
    int count = meterCount;
    // Keep the compact trailing pair on existing layouts. It participates
    // in hit testing and ordering just like each of the other panes.
    if (count > 1 && meterList[count - 1] == LEVELS && !down) {
        int gap = min(px(38), w / (count + 1));
        int edge = work.rail ? MulDiv(work.rail, w, 1000) : w - px(46);
        int low = (count - 1) * gap;
        edge = max(low, min(w - gap, edge));
        int hit = max(1, min(px(5), gap / 3));
        dividers[dividerCount++] = (Divider){&work.rail, 0, w, low, w - gap, {edge - hit, 0, edge + hit, h}};
        panes[--count] = (RECT){edge, 0, w, h};
        w = edge;
    }
    int rows = across ? 1 : down ? count : (count + 1) / 2;
    int i = 0, y = 0;
    for (int row = 0; row < rows; row++) {
        int cols = across ? count : down ? 1 : min(2, count - i);
        int *split = down ? linearSplit(1, row) : row < 2 ? layout.rows + row : &work.row;
        int bottom = row == rows - 1 ? h : boundary(split, 1, h, row + 1, rows, y, 0, w);
        int x = 0;
        for (int col = 0; col < cols; col++) {
            int right = w;
            if (col < cols - 1) {
                int *p = across ? linearSplit(0, col) : row < 3 ? layout.columns + row : &work.column;
                right = boundary(p, 0, w, col + 1, cols, x, y, bottom);
            }
            panes[i++] = (RECT){x, y, right, bottom};
            x = right;
        }
        y = bottom;
    }
}
// The old flat layout is read once to recover the user's raw ratios.
// DTR2 is authoritative thereafter; hidden leaves stay in its canonical tree.
typedef struct {
    Arrangement arrangement;
    int primary, meters, extra[7], horizontal[2], vertical[2], column, row, rail;
} DockLegacy;
static DockLegacy dockLegacy;
static int dockLegacyValid;
static DTVProjection dockProjection;
static DTLayout dockGeom;
static DTPPolicy dockGeomPolicy;
static int dockGeomValid,dockChromeCompact,dockChromeLocked;
static RECT dockReveal,dockGrip;
static void chooseDockChrome(void);
static int toolbarAction(int,int,int);
static int captionAt(POINT,int);
static DTPPlan dragPlan;
static DTDrop dragIntent;
static int dragPlanValid, dragRejected, dragGesture, dragNode, dragID, dragAxis, dragZone;
static DTVState dragBase;
static DTPPolicy dragBasePolicy;
static DTRect dragArea;
static int dragScale;
static RECT dockMotionFrom[MODE_COUNT], dockMotionTo[MODE_COUNT];
static unsigned dockMotionMask;
static ULONGLONG dockMotionAt;
static int dockMotionID=-1;
static RECT rectFromDT(DTRect r) { return (RECT){r.l,r.t,r.r,r.b}; }
static DTRect rectToDT(RECT r) { return (DTRect){r.left,r.top,r.right,r.bottom}; }
static int dockScale(void) { return (int)round(scale*1000); }
static DTRect dockArea(void) {
    RECT r={0};
#ifdef COMPACT_DESKTOP_FIXTURE
    if(locked&&monitorRect.right>monitorRect.left&&monitorRect.bottom>monitorRect.top)r=(RECT){0,0,monitorRect.right-monitorRect.left,monitorRect.bottom-monitorRect.top};
    else if (window) GetClientRect(window,&r);
#else
    if (window) GetClientRect(window,&r);
#endif
    if (r.right<8 || r.bottom<8) {
        r.right=max(265,(int)round(opt.width*dpi));
        r.bottom=max(104,(int)round(opt.height*dpi));
    }
    return rectToDT(r);
}
static DockLegacy getDockLegacy(void) {
    DockLegacy a={0};
    a.arrangement=layout;a.primary=mode;a.meters=opt.meters;
    for(int i=0;i<7;i++) a.extra[i]=*extraSlot(i);
    memcpy(a.horizontal,work.horizontal,sizeof a.horizontal);
    memcpy(a.vertical,work.vertical,sizeof a.vertical);
    a.column=work.column;a.row=work.row;a.rail=work.rail;
    return a;
}
static void rememberDockLegacy(void) { dockLegacy=getDockLegacy();dockLegacyValid=1; }
static int legacyMatches(void) {
    DockLegacy a=getDockLegacy();
    return dockLegacyValid && !memcmp(&dockLegacy,&a,sizeof a);
}
static void publishDockOrder(void) {
    DTVProjection p;
    uint8_t ids[DT_METERS];
    if(dtv_project(&dockTree,&p)!=DT_OK)return;
    meterCount=dt_order(&p.visible,ids);
    for(int i=0;i<meterCount;i++)meterList[i]=ids[i];
    commitOrder();
    rememberDockLegacy();
}
static void dropLegacyDock(void) {
    dockTree=(DTVState){0};dockPolicy=(DTPPolicy){0};
    dockLegacyValid=dockGeomValid=0;
    dragPlanValid=dragGesture=0;
    dockMotionID=-1;
}
static void restoreDockRecord(const WCHAR *section,const WCHAR *key) {
    dropLegacyDock();
    selectMeters();
    unsigned mask=0;
    for(int i=0;i<meterCount;i++)mask|=1u<<meterList[i];
    DTVState saved;
    int status=readDockRecord(ini,section,key,&saved);
    dockOpaque=status<0;
    dockPersist=status==1 && dtv_validate(&saved,mask,NULL);
    if(dockPersist){dockTree=saved;publishDockOrder();}
    else if(status==1) dockOpaque=1; // Valid record, but not the accompanying legacy selection.
    int normal=!wcscmp(section,L"Compact");
    int ps=readDockPolicy(ini,section,key,normal?L"Compact":L"PresetDockPolicy1",
                          normal?L"dockPolicy1":key,dockPersist?&dockTree:NULL,&dockPolicy);
    dockPolicyOpaque=ps<0;dockPolicyKnown=ps==1;
    if(ps!=1)dockPolicy=(DTPPolicy){0};
}
static int ensureDock(DTRect a) {
    if(dockTree.active&&legacyMatches())return 1;
    selectMeters();
    unsigned mask=0;
    for(int i=0;i<meterCount;i++)mask|=1u<<meterList[i];
    legacyArrange(dt_w(a),dt_h(a));
    DTRect raw[DT_METERS]={0};
    for(int i=0;i<meterCount;i++)raw[meterList[i]]=rectToDT(panes[i]);
    DTTree tree;
    if(dt_from_legacy_rects(raw,mask,a,layout.shape,
                            meterCount>1&&meterList[meterCount-1]==LEVELS&&layout.shape!=DOWN,&tree)!=DT_OK){
        // Degenerate legacy fractions are recoverable with equal home splits.
        if(dt_one(meterList[0],&tree)!=DT_OK)return 0;
        for(int i=1;i<meterCount;i++){
            DTTree next;
            if(dt_dock(&tree,(DTDrop){meterList[i],-1,DT_ROOT_RIGHT,-1,DT_RATIO/(i+1)},&next)!=DT_OK)return 0;
            tree=next;
        }
    }
    if(dtv_from_tree(&tree,&dockTree)!=DT_OK)return 0;
    dockPolicy=(DTPPolicy){0}; // Legacy rebuild is a deliberate new tree.
    publishDockOrder();
    dockGeomValid=0;
    return 1;
}
static int dockSnapshot(DTVState *out) {
    if(!dockPersist||dockOpaque||!ensureDock(dockArea()))return 0;
    *out=dockTree;return 1;
}
static void applyDockGeometry(const DTLayout *g) {
    int geometryChanged=!dockGeomValid||memcmp(&dockGeom,g,sizeof *g);
    dockGeom=*g;dockGeomPolicy=dockPolicy;dockGeomValid=1;
    memset(panes,0,sizeof panes);
    for(int i=0;i<g->count;i++)panes[i]=rectFromDT(g->pane[g->order[i]]);
    dividerCount=g->divcount;
    for(int i=0;i<dividerCount;i++){
        DTDivider d=g->divider[i];
        dividers[i]=(Divider){NULL,d.axis,d.span,d.lo,d.hi,rectFromDT(d.hit)};
    }
    if(geometryChanged)chooseDockChrome();
}
static int currentGesture(DTRect a) {
    return dragGesture&&dragScale==dockScale()&&dt_same_rect(a,dragArea)&&dtv_equal(&dockTree,&dragBase)&&
           dtp_same(dockPolicy,dragBasePolicy);
}
static void arrange(int w,int h) {
    DTRect a={0,0,w,h};
    if(!dt_valid_rect(a)||!ensureDock(a)){dividerCount=0;return;}
    if(dragGesture&&!currentGesture(a)){
        dragPlanValid=dragGesture=0;dragRejected=1;dockGeomValid=0;
    }
    if(pressed==3&&dragPlanValid&&dragGesture){
        applyDockGeometry(&dragPlan.geom);return;
    }
    if(dockGeomValid&&dt_same_rect(dockGeom.area,a)&&dockGeom.scale1000==dockScale()
       &&dockGeom.mask==dockTree.active&&dtp_same(dockGeomPolicy,dockPolicy)&&!dragGesture){if(dockChromeLocked!=locked)chooseDockChrome();return;}
    DTLayout g;
    if(dtp_layout(&dockTree,dockPolicy,a,dockScale(),&dockProjection,&g)==DT_OK)applyDockGeometry(&g);
    else dividerCount=0;
}
static void dockBeginEdit(void) {
    DTRect a=dockArea();arrange(a.r,a.b);
    dragBase=dockTree;dragBasePolicy=dockPolicy;dragArea=a;dragScale=dockScale();
    dragGesture=dockGeomValid&&!dockOpaque;dragPlanValid=dragRejected=0;
    dragID=dragNode=-1;dockMotionID=-1;
}
static void dockCancelEdit(void) {
    dragPlanValid=dragRejected=dragGesture=0;
    dragID=dragNode=-1;dockGeomValid=0;
    repaint=1;
}
// If an optional future/corrupt view policy is preserved, retain basic
// canonical editing but do not create an unpersistable assist in its place.
static int dockPlanResult(DTPPlan *p,int status){
    if(status!=DT_OK||!dockPolicyOpaque)return status;
    DTPPolicy zero={0};
    return dtp_make_plan(&p->tree,zero,zero,p);
}
static int dockAccept(const DTPPlan *p,int movingID) {
    DTRect a=dockArea();
    if(dockOpaque||!ensureDock(a))return 0;
    DTLayout before=dockGeom;
    int hadGeometry=dockGeomValid;
    if(dtp_commit_at(&dockTree,&dockPolicy,p,a,dockScale())!=DT_OK)return 0;
    dockPersist=1;publishDockOrder();dockGeomValid=0;
    dockMotionID=-1;
    dockMotionMask=0;
    if(movingID>=0&&movingID<MODE_COUNT&&uiMotion&&hadGeometry){
        for(int id=0;id<MODE_COUNT;id++)if((before.mask&p->geom.mask&(1u<<id))&&
               !dt_same_rect(before.pane[id],p->geom.pane[id])){
            dockMotionFrom[id]=rectFromDT(before.pane[id]);
            dockMotionTo[id]=rectFromDT(p->geom.pane[id]);
            dockMotionMask|=1u<<id;
        }
        if(dockMotionMask){dockMotionAt=GetTickCount64();dockMotionID=movingID;}
    }
    changed();
    if(panel)InvalidateRect(panel,NULL,FALSE);
    return 1;
}
static void flipMeter(int id) {
    DTRect a=dockArea();
    if(dockOpaque||!ensureDock(a))return;
    DTPPlan p;
    if(dockPlanResult(&p,dtp_preview_toggle(&dockTree,dockPolicy,id,a,dockScale(),&p))==DT_OK)dockAccept(&p,-1);
}
static void equalize(void) {
    DTRect a=dockArea();
    if(dockOpaque||!ensureDock(a))return;
    DTPPlan p;
    if(dockPlanResult(&p,dtp_preview_equalize(&dockTree,dockPolicy,a,dockScale(),&p))==DT_OK)dockAccept(&p,-1);
}
static void setDockShape(int shape) {
    if(dockOpaque)return;
    DTRect a=dockArea();
    if(!ensureDock(a))return;
    layout.shape=shape;legacyEqualize();
    dropLegacyDock();
    if(ensureDock(a)){dockPersist=1;changed();}
}
static void dockReplacePrimary(int id) {
    DTRect a=dockArea();
    if(dockOpaque||!ensureDock(a)||id==(int)mode)return;
    DTPPlan p;
    if(dockTree.active&(1u<<id)){
        if(dockPlanResult(&p,dtp_preview_drop(&dockTree,dockPolicy,(DTDrop){mode,id,DT_ZONE_CENTER,-1,0},a,dockScale(),&p))==DT_OK)dockAccept(&p,id);
    } else {
        unsigned mask=(dockTree.active&~(1u<<mode))|(1u<<id);
        DTVState next;
        // A shortcut replaces the primary at its current home. If the new ID
        // is known but hidden, exchange homes; otherwise rename the leaf.
        next=dockTree;
        int old=dt_find(&next.canonical,mode), other=dt_find(&next.canonical,id);
        if(old<0)return;
        next.canonical.node[old].meter=(uint8_t)id;
        if(other>=0)next.canonical.node[other].meter=(uint8_t)mode;
        next.active=(uint8_t)mask;
        DTVPlan raw;DTPPolicy policy=dockPolicy;unsigned replaced=(1u<<mode)|(1u<<id),known;
        if(!dtv_validate(&next,0,&known))return;
        policy.assist&=(uint8_t)(next.active&~replaced);
        policy.manual&=(uint8_t)(known&~replaced);
        if(dtv_make_plan(&dockTree,&next,a,dockScale(),&raw)==DT_OK&&
           dockPlanResult(&p,dtp_make_plan(&raw,dockPolicy,policy,&p))==DT_OK)dockAccept(&p,id);
    }
}
static inline void swapPanes(int a,int b) {
    DTRect area=dockArea();
    if(!ensureDock(area)||a<0||b<0||a>=meterCount||b>=meterCount)return;
    DTPPlan p;
    int id=meterList[a];
    if(dockPlanResult(&p,dtp_preview_drop(&dockTree,dockPolicy,(DTDrop){id,meterList[b],DT_ZONE_CENTER,-1,0},area,dockScale(),&p))==DT_OK)
        dockAccept(&p,id);
}
static void previewDock(POINT q) {
    dragPlanValid=0;dragRejected=1;
    DTRect area=dockArea();
    if(!currentGesture(area)||dragID<0)return;
    DTVProjection p;DTLayout g;DTDrop d;
    if(dtp_layout(&dragBase,dragBasePolicy,dragArea,dragScale,&p,&g)!=DT_OK)return;
    int status=dt_pick_drop(&g,dragID,q.x,q.y,&d);
    if(status==DT_NOOP){dragRejected=0;return;}
    if(status==DT_OK&&dockPlanResult(&dragPlan,dtp_preview_drop(&dragBase,dragBasePolicy,d,dragArea,dragScale,&dragPlan))==DT_OK){
        dragPlanValid=1;dragRejected=0;dragZone=d.zone;dragIntent=d;
    }
}
static RECT nativePlotRect(int idx,int width) {
    DTRect p=dockGeom.plot[meterList[idx]];
    int padX=min(px(meterCount>1?5:6),max(0,(dt_w(p)-px(8))/2));
    if(meterList[idx]==LEVELS&&dt_w(p)>=px(120))padX=min(padX,px(2));
    int padY=min(px(meterCount>1?4:6),max(0,(dt_h(p)-px(8))/2));
    RECT q={p.l+padX,p.t+padY,p.r-padX,p.b-padY};
    if(meterList[idx]==LEVELS&&!locked&&q.top<px(39)){
        int l=max(q.left,px(width<px(320)?160:220));
        int r=min(q.right,width-px(96));
        int minPair=q.bottom-q.top<px(55)?px(8):px(24);
        if(r-l>=minPair&&q.bottom-q.top<px(148)){
            q.left=l;q.right=r;
        } else if(l>q.left||r<q.right){
            q.top+=min(px(39)-q.top,max(0,q.bottom-q.top-px(12)));
        }
    }
    return q;
}
static int paneAt(POINT p) {
    for (int i = 0; i < meterCount; i++)
        if (PtInRect(&panes[i], p)) return i;
    return -1;
}
static int splitToolbarFor(int w) {
    // The shown tree, not the last selected preset, decides the toolbar gap.
    return w<px(320)&&meterCount>=5&&panes[0].right-panes[0].left<w&&
           panes[0].bottom>0&&panes[0].bottom<=px(40);
}
static int compactCaptionLane(RECT *lane) {
    // A stack of tiny panes cannot share a tall full-width caption with
    // all of its controls and dividers. Use part of the existing clear gap
    // between the two toolbar groups. Each other x position remains a body
    // or divider target, even where this lane spans the first two panes.
    if(dockChromeCompact){*lane=dockGrip;return !IsRectEmpty(lane);}
    if (locked || meterCount < 6 || panes[0].bottom >= px(24)) return 0;
    int w = dockGeom.area.r;
    int split=splitToolbarFor(w);
    int left=px(split?127:w<px(320)?157:217), right=w-px(split?115:93);
    int gap = right - left;
    if (gap < px(12)) return 0;
    int width = min(px(40), max(px(8), gap / 3));
    if (w < px(320)) left = right - width;
    *lane = (RECT){left, px(5), left + width, px(5) + px(12)};
    return 1;
}
static int dividerAt(POINT p) {
    RECT lane;
    if (compactCaptionLane(&lane) && PtInRect(&lane, p)) return -1;
    int node=dt_divider_at(&dockGeom,p.x,p.y);
    for(int i=0;i<dividerCount;i++)if(dockGeom.divider[i].node==node)return i;
    return -1;
}
// A dense custom tree can put an entire pane or seam under the hover strip.
// Test the real routed hit rectangles once per geometry, never per audio tick.
// In that case keep graphs accessible and reveal the full strip deliberately.
static int dockResizeEdge(void) {
    return dockChromeCompact?max(1,px(2)):px(5);
}
static int chromeClear(int x,int y,int compact) {
    POINT p={x,y};
    int w=dockGeom.area.r,h=dockGeom.area.b,e=dockResizeEdge();
    if(x<e||y<e||x>=w-e||y>=h-e)return 0;
    if(compact?PtInRect(&dockReveal,p):toolbarAction(x,y,w)>=0)return 0;
    return !captionAt(p,h);
}
static int dockRoutes(int compact) {
    for(int i=0;i<meterCount;i++){
        RECT a=panes[i];int hit=0;
        // Typical panes exit at the very first unobstructed point.
        for(int y=a.bottom-1;y>=a.top&&!hit;y--)
            for(int x=a.left;x<a.right&&!hit;x++){
                POINT p={x,y};
                hit=chromeClear(x,y,compact)&&paneAt(p)==i&&dividerAt(p)<0;
            }
        if(!hit)return 0;
    }
    for(int i=0;i<dividerCount;i++){
        RECT a=dividers[i].strip;int hit=0;
        for(int y=a.bottom-1;y>=a.top&&!hit;y--)
            for(int x=a.left;x<a.right&&!hit;x++){
                POINT p={x,y};hit=chromeClear(x,y,compact)&&dividerAt(p)==i;
            }
        if(!hit)return 0;
    }
    return 1;
}
static RECT chromeCandidate(RECT a,int width,int height,int xi,int yi) {
    int e=dockResizeEdge()+px(2);
    RECT r={a.left+e,a.top+e,a.right-e,a.bottom-e};
    width=min(width,r.right-r.left);height=min(height,r.bottom-r.top);
    int x=r.left+(r.right-r.left-width)*xi/2,y=r.top+(r.bottom-r.top-height)*yi/2;
    return (RECT){x,y,x+width,y+height};
}
static void chooseDockChrome(void) {
    dockChromeLocked=locked;dockChromeCompact=0;SetRectEmpty(&dockReveal);SetRectEmpty(&dockGrip);
    if(locked||dockRoutes(0))return;
    dockChromeCompact=1;
    // Search in the largest cells first. A control and caption are allowed
    // only if every body and divider remains reachable without the full bar.
    int ids[MAX_PANES];
    for(int i=0;i<meterCount;i++)ids[i]=i;
    for(int i=0;i<meterCount;i++)for(int k=i+1;k<meterCount;k++){
        RECT a=panes[ids[i]],b=panes[ids[k]];
        if((int64_t)(a.right-a.left)*(a.bottom-a.top)<
           (int64_t)(b.right-b.left)*(b.bottom-b.top)){int v=ids[i];ids[i]=ids[k];ids[k]=v;}
    }
    for(int i=0;i<meterCount;i++)for(int y=0;y<3;y++)for(int x=0;x<3;x++){
        RECT r=chromeCandidate(panes[ids[i]],px(56),px(20),x,y);
        if(r.right-r.left<px(20)||r.bottom-r.top<px(12))continue;
        dockReveal=r;
        if(!dockRoutes(1)){SetRectEmpty(&dockReveal);continue;}
        for(int q=0;q<meterCount;q++)for(int gy=0;gy<3;gy++)for(int gx=0;gx<3;gx++){
            RECT g=chromeCandidate(panes[ids[q]],px(20),px(12),gx,gy),intersection;
            if(g.right-g.left<px(10)||g.bottom-g.top<px(8)||IntersectRect(&intersection,&r,&g))continue;
            dockGrip=g;
            if(dockRoutes(1))return;
            SetRectEmpty(&dockGrip);
        }
        // Tab and the click entrance still work if only a separate grip is
        // impossible at this temporary size; all route checks remain valid.
        return;
    }
    // Pixel-fit windows may have no safe place for a click target. Keep the
    // keyboard route and all remaining graph targets instead of covering them.
    SetRectEmpty(&dockReveal);SetRectEmpty(&dockGrip);
}
static void moveDivider(POINT p) {
    DTRect a=dockArea();
    if(dragSplit<0||dragSplit>=dividerCount||dockOpaque||(pressed==3&&!dragGesture))return;
    if(dragGesture&&!currentGesture(a))return;
    int node=dragGesture?dragNode:dockGeom.divider[dragSplit].node;
    int axis=dragGesture?dragAxis:dividers[dragSplit].axis;
    DTPPlan plan;
    int status=dockPlanResult(&plan,dtp_preview_resize(&dockTree,dockPolicy,node,axis?p.y:p.x,a,dockScale(),&plan));
    if(dragGesture){
        dragPlanValid=status==DT_OK;dragRejected=status!=DT_OK&&status!=DT_NOOP;
        if(dragPlanValid)dragPlan=plan;
        dockGeomValid=0;repaint=1;
    } else if(status==DT_OK)dockAccept(&plan,-1);
}
static void fitMonitor(void) {
    if (locked) return;
    if (IsZoomed(window)) ShowWindow(window, SW_RESTORE);
    releaseDock();
    MONITORINFO mi = {sizeof mi};
    RECT r;
    GetWindowRect(window, &r);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) return;
    RECT a = mi.rcWork;
    int h = min(a.bottom - a.top, r.bottom - r.top);
    SetWindowPos(window, NULL, a.left, max(a.top, min(r.top, a.bottom - h)), a.right - a.left, h,
                 SWP_NOZORDER | SWP_NOACTIVATE);
}
