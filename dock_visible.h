#ifndef CS01FLOW_DOCK_VISIBLE_DRAFT_H
#define CS01FLOW_DOCK_VISIBLE_DRAFT_H
/* C1R: application state, projection, transactional edits. Keep dock_tree.h
 * as the pure visible-tree geometry and structural-edit engine. No IO/heap. */
#include "dock_tree.h"

typedef struct {
    DTTree canonical;  /* all known IDs, including inactive leaves */
    uint8_t active;   /* nonzero mask, subset of canonical leaf mask */
} DTVState;
typedef struct {
    DTTree visible;
    uint8_t to_canonical[DT_NODES]; /* projected split/leaf -> original index */
} DTVProjection;
typedef struct {
    DTVState base,next;
    DTVProjection projection;
    DTLayout geom;
} DTVPlan;

static inline int dtv_validate(const DTVState *s,unsigned expected_active,unsigned *known){
    unsigned mask;
    if(!s||!dt_validate(&s->canonical,0,&mask)||!s->active||
       (s->active&~mask)||expected_active>255||
       (expected_active&&s->active!=expected_active))return 0;
    if(known)*known=mask;
    return 1;
}
static inline int dtv_equal(const DTVState *a,const DTVState *b){
    return dtv_validate(a,0,NULL)&&dtv_validate(b,0,NULL)&&a->active==b->active&&
           dt_equal(&a->canonical,&b->canonical);
}
static inline int dtv_from_tree(const DTTree *t,DTVState *out){
    unsigned mask;
    if(!out||!dt_validate(t,0,&mask))return DT_BAD;
    DTVState q={0};q.canonical=*t;q.active=(uint8_t)mask;*out=q;return DT_OK;
}
static inline unsigned dtv_submask(const DTTree *t,int n,unsigned active,unsigned sub[DT_NODES]){
    DTNode p=t->node[n];
    if(p.kind==DT_LEAF)return sub[n]=active&(1u<<p.meter);
    unsigned a=dtv_submask(t,p.a,active,sub),b=dtv_submask(t,p.b,active,sub);
    return sub[n]=a|b;
}
static inline int dtv_project_node(const DTTree *t,int n,const unsigned sub[DT_NODES],
                                  DTVProjection *out){
    if(!sub[n])return -1;
    DTNode p=t->node[n];
    if(p.kind!=DT_LEAF){
        /* Hidden branches collapse in the projection, not canonical. */
        if(!sub[p.a])return dtv_project_node(t,p.b,sub,out);
        if(!sub[p.b])return dtv_project_node(t,p.a,sub,out);
    }
    int i=out->visible.count++;
    out->to_canonical[i]=(uint8_t)n;
    out->visible.node[i]=p;
    if(p.kind!=DT_LEAF){
        int a=dtv_project_node(t,p.a,sub,out);
        int b=dtv_project_node(t,p.b,sub,out);
        out->visible.node[i].a=(uint8_t)a;
        out->visible.node[i].b=(uint8_t)b;
    }
    return i;
}
static inline int dtv_project(const DTVState *s,DTVProjection *out){
    unsigned sub[DT_NODES]={0};
    if(!out||!dtv_validate(s,0,NULL))return DT_BAD;
    DTVProjection q={0};memset(q.to_canonical,255,sizeof q.to_canonical);
    dtv_submask(&s->canonical,s->canonical.root,s->active,sub);
    int r=dtv_project_node(&s->canonical,s->canonical.root,sub,&q);
    if(r<0)return DT_BAD;
    q.visible.root=(uint8_t)r;
    if(!dt_validate(&q.visible,s->active,NULL))return DT_BAD;
    *out=q;return DT_OK;
}
static inline int dtv_layout(const DTVState *s,DTRect area,int scale,
                             DTVProjection *projection,DTLayout *geom){
    if(!projection||!geom)return DT_BAD;
    DTVProjection p;DTLayout g;
    int rc=dtv_project(s,&p);if(rc!=DT_OK)return rc;
    rc=dt_layout(&p.visible,area,scale,&g);if(rc!=DT_OK)return rc;
    *projection=p;*geom=g;return DT_OK;
}

/* All selection changes here. First activation of an unplaced meter creates
 * a deterministic right/root home; later on/off retains canonical exactly.
 * Whole-mask selection is atomic, including last-visible replacement. */
static inline int dtv_select(const DTVState *s,unsigned wanted,DTVState *out){
    unsigned known;
    if(!out||wanted>255||!dtv_validate(s,0,&known))return DT_BAD;
    if(!wanted)return DT_LAST;
    if(wanted==s->active)return DT_NOOP;
    DTVState q=*s;
    for(int id=0;id<DT_METERS;id++)if((wanted&~known)&(1u<<id)){
        uint32_t fraction=id==4?150000u:id==3?250000u:DT_RATIO/(uint32_t)dt_max(2,dt_popcount(wanted));
        DTTree next;
        int rc=dt_dock(&q.canonical,(DTDrop){id,-1,DT_ROOT_RIGHT,-1,fraction},&next);
        if(rc!=DT_OK)return rc;
        q.canonical=next;known|=1u<<id;
    }
    q.active=(uint8_t)wanted;
    if(!dtv_validate(&q,wanted,NULL))return DT_BAD;
    *out=q;return DT_OK;
}
/* C2R first-home selection. Keep the old topology and every old ratio;
 * only wrap a canonical subtree in one additional split. A seam candidate
 * wraps its adjoining child rather than rewriting the old seam ratio,
 * so hiding the new leaf reconstructs the original projection exactly.
 * Candidate search is event-only (not layout/tick), capacity <= 15 nodes. */
typedef struct {
    uint64_t missing,preferred,motion;
    int fit;
} DTVPlacementScore;
static inline int dtv_insert_home(const DTTree *t,int target,int id,int axis,int before,
                                  uint32_t fraction,DTTree *out){
    unsigned known;
    if(!t||!out||target<0||target>=t->count||id<0||id>=DT_METERS||
       !dt_validate(t,0,&known)||(known&(1u<<id))||
       (axis!=DT_X&&axis!=DT_Y)||!fraction||fraction>=DT_RATIO)return DT_BAD;
    DTSparse sp;dt_sparse(t,&sp);
    int leaf=dt_sp_alloc(&sp,dt_leaf(id));if(leaf<0)return DT_BAD;
    int branch=dt_sp_alloc(&sp,dt_branch(axis,before?leaf:target,before?target:leaf,
                                         before?fraction:DT_RATIO-fraction));
    if(branch<0)return DT_BAD;
    dt_replace(&sp,target,branch);
    return dt_pack(&sp,known|(1u<<id),out);
}

/* Logical preferred *plot*, not hard min or permanent extra restriction.
 * Wide/history displays prefer a useful horizontal run; level meters and
 * phase visualization retain their compact shape. These are UX starting
 * points; they don't alter dt_normal_limit or explicit resize behavior. */
static const DTLimit dtv_preferred[DT_METERS]={
    {384,120,0},{384,96,0},{384,160,0},{192,96,0},
    {80,128,0},{320,120,0},{192,96,0},{384,96,0}
};
static inline int dtv_target_size(int id,int axis,DTRect a,int scale,unsigned active){
    int pref=axis?dt_px(dtv_preferred[id].h,scale):dt_px(dtv_preferred[id].w,scale);
    int avail=axis?dt_h(a):dt_w(a);
    /* For uncapped graphs, on a large canvas aim for a meaningful share
     * as well as the preferred floor. Wave/trace can live in a shorter row. */
    if(!dt_normal_limit[id].maxw&&!axis){
        int flex=0;
        for(int i=0;i<DT_METERS;i++)if((active&(1u<<i))&&!dt_normal_limit[i].maxw)flex++;
        pref=dt_max(pref,avail/dt_max(2,flex));
    }
    if(!axis&&dt_normal_limit[id].maxw)pref=dt_min(pref,dt_maxw(id,scale));
    return dt_min(pref,avail);
}
static inline uint64_t dtv_deficit(int have,int want){
    if(have>=want||want<=0)return 0;
    return ((uint64_t)(want-have)*10000u+(unsigned)want/2)/(unsigned)want;
}
static inline uint64_t dtv_shift(int before,int after,int span){
    int64_t diff=(int64_t)before-after;if(diff<0)diff=-diff;
    return (uint64_t)diff*10000u/(unsigned)dt_max(1,span);
}
/* Lexicographic: no avoidable normal plot deficit -> best fit -> useful
 * size for new leaf and other panes -> minimum movement of old panes.
 * Immutable old canonical ratios are a hard invariant, not a soft score.
 * Physical pixels are normalized by scale/extent for cross-axis weights. */
static inline DTVPlacementScore dtv_score_placement(const DTLayout *old,const DTLayout *g,int id){
    DTVPlacementScore score={0};score.fit=g->fit;
    unsigned active=g->mask;
    for(int k=0;k<DT_METERS;k++)if(active&(1u<<k)){
        DTRect v=g->plot[k];int scale=g->scale1000;
        int w=dt_w(v),h=dt_h(v);
        score.missing+=dtv_deficit(w,dt_px(dt_normal_limit[k].w,scale))+
                       dtv_deficit(h,dt_px(dt_normal_limit[k].h,scale));
        int pw=k==id?dtv_target_size(k,0,g->area,scale,active):dt_px(dtv_preferred[k].w,scale);
        int ph=k==id?dtv_target_size(k,1,g->area,scale,active):dt_px(dtv_preferred[k].h,scale);
        score.preferred+=(k==id?2u:1u)*(dtv_deficit(w,pw)+dtv_deficit(h,ph));
        if(old&&(old->mask&(1u<<k))){
            DTRect a=old->pane[k],b=g->pane[k];
            uint64_t weight=dt_normal_limit[k].maxw?2u:1u;
            score.motion+=weight*(dtv_shift(a.l,b.l,dt_w(g->area))+dtv_shift(a.r,b.r,dt_w(g->area))+
                                  dtv_shift(a.t,b.t,dt_h(g->area))+dtv_shift(a.b,b.b,dt_h(g->area)));
        }
    }
    return score;
}
static inline int dtv_score_better(DTVPlacementScore a,DTVPlacementScore b){
    if(a.missing!=b.missing)return a.missing<b.missing;
    if(a.fit!=b.fit)return a.fit<b.fit;
    if(a.preferred!=b.preferred)return a.preferred<b.preferred;
    return a.motion<b.motion;
}
static inline int dtv_fraction_add(uint32_t options[10],int n,uint32_t f){
    if(!f||f>=DT_RATIO)return n;
    for(int i=0;i<n;i++)if(options[i]==f)return n;
    options[n++]=f;return n;
}
static inline uint32_t dtv_size_fraction(int want,int span){
    if(span<2)return DT_RATIO/2;
    return dt_ratio(dt_clamp(want,1,span-1),span);
}
static inline int dtv_choose_home(const DTVState *s,int id,DTRect area,int scale,DTVState *out){
    unsigned known;
    /* An atomic replacement can have zero pre-insertion active leaves.
     * Canonical remains valid; zero is allowed only locally here. */
    if(!s||!out||id<0||id>=DT_METERS||!dt_validate(&s->canonical,0,&known)||
       (s->active&~known)||(known&(1u<<id))||!dt_valid_rect(area)||scale<100||scale>8000)return DT_BAD;
    DTVProjection old;DTLayout previous;
    int targets[DT_NODES+1],targetCount=0;
    DTRect targetBounds[DT_NODES+1];
    targets[targetCount]=s->canonical.root;targetBounds[targetCount++]=area;
    const DTLayout *prior=NULL;
    if(s->active){
        int rc=dtv_layout(s,area,scale,&old,&previous);
        if(rc!=DT_OK)return rc;
        prior=&previous;
        /* Every projected node: root edges, visible leaf edges, branch edges
         * and both sides of visible seams. Reflow has no node rectangles,
         * but all same topology candidates are still evaluated on actual area. */
        for(int i=0;i<old.visible.count;i++){
            int c=old.to_canonical[i];
            if(c==s->canonical.root)continue;
            targets[targetCount]=c;
            targetBounds[targetCount++]=previous.fit==DT_REFLOW?area:previous.node[i];
        }
    }
    DTVState best={0};DTVPlacementScore bestScore={0};int got=0;
    unsigned active=s->active|(1u<<id);
    for(int j=0;j<targetCount;j++)for(int dir=0;dir<4;dir++){
        /* Stable final tie break: canonical root, projection preorder,
         * right/bottom/left/top, then deterministic ratio enumeration. */
        int axis=(dir&1)?DT_Y:DT_X,before=dir>=2;
        int span=axis==DT_X?dt_w(targetBounds[j]):dt_h(targetBounds[j]);
        uint32_t f[10];int n=0;
        n=dtv_fraction_add(f,n,dtv_size_fraction(dtv_target_size(id,axis==DT_Y,area,scale,active),span));
        n=dtv_fraction_add(f,n,dtv_size_fraction(dt_px(axis==DT_Y?dtv_preferred[id].h:dtv_preferred[id].w,scale),span));
        n=dtv_fraction_add(f,n,DT_RATIO/2);
        n=dtv_fraction_add(f,n,DT_RATIO/3);
        n=dtv_fraction_add(f,n,DT_RATIO/4);
        n=dtv_fraction_add(f,n,DT_RATIO/5);
        n=dtv_fraction_add(f,n,2*DT_RATIO/3);
        n=dtv_fraction_add(f,n,dtv_size_fraction(dt_px(axis==DT_Y?dt_normal_limit[id].h:dt_normal_limit[id].w,scale),span));
        for(int k=0;k<n;k++){
            DTVState q=*s;
            int rc=dtv_insert_home(&s->canonical,targets[j],id,axis,before,f[k],&q.canonical);
            if(rc!=DT_OK)continue;
            q.active=(uint8_t)active;
            DTVProjection p;DTLayout g;
            rc=dtv_layout(&q,area,scale,&p,&g);if(rc!=DT_OK)continue;
            DTVPlacementScore score=dtv_score_placement(prior,&g,id);
            if(!got||dtv_score_better(score,bestScore)){best=q;bestScore=score;got=1;}
        }
    }
    if(!got)return DT_NO_SPACE;
    *out=best;return DT_OK;
}
static inline int dtv_select_at(const DTVState *s,unsigned wanted,DTRect area,int scale,DTVState *out){
    unsigned known;
    if(!out||wanted>255||!dtv_validate(s,0,&known)||!dt_valid_rect(area)||scale<100||scale>8000)return DT_BAD;
    if(!wanted)return DT_LAST;
    if(wanted==s->active)return DT_NOOP;
    if(!(wanted&~known))return dtv_select(s,wanted,out);
    DTVState q=*s;
    q.active=(uint8_t)(wanted&known);
    for(int id=0;id<DT_METERS;id++)if((wanted&~known)&(1u<<id)){
        DTVState next;
        int rc=dtv_choose_home(&q,id,area,scale,&next);
        if(rc!=DT_OK)return rc;
        q=next;known|=1u<<id;
    }
    if(!dtv_validate(&q,wanted,NULL))return DT_BAD;
    *out=q;return DT_OK;
}

static inline int dtv_make_plan(const DTVState *base,const DTVState *next,
                                DTRect area,int scale,DTVPlan *out){
    if(!out||!dtv_validate(base,0,NULL)||!dtv_validate(next,0,NULL))return DT_BAD;
    DTVPlan q={0};q.base=*base;q.next=*next;
    int rc=dtv_layout(next,area,scale,&q.projection,&q.geom);
    if(rc!=DT_OK)return rc;*out=q;return DT_OK;
}
static inline int dtv_preview_select(const DTVState *s,unsigned wanted,DTRect area,
                                     int scale,DTVPlan *out){
    if(!out)return DT_BAD;
    DTVState next;int rc=dtv_select_at(s,wanted,area,scale,&next);if(rc!=DT_OK)return rc;
    return dtv_make_plan(s,&next,area,scale,out);
}
static inline int dtv_preview_toggle(const DTVState *s,int id,DTRect area,int scale,DTVPlan *out){
    if(!s||id<0||id>=DT_METERS)return DT_BAD;
    return dtv_preview_select(s,s->active^(1u<<id),area,scale,out);
}

/* Structural interaction begins on a projected tree. Only visible meters can
 * move; convert the visible seam ID to its canonical source. Recheck that
 * the actual projected candidate equals the intended visible-tree edit.
 * Hidden branch topology/ratios remain unless a deliberate dock requires
 * pruning/reparenting the moving meter's own branch. No invisible side is
 * inserted into before the user can see a valid preview. */
static inline int dtv_preview_drop(const DTVState *s,DTDrop d,DTRect area,int scale,DTVPlan *out){
    if(!out||!dtv_validate(s,0,NULL)||d.source<0||d.source>=DT_METERS||
       !(s->active&(1u<<d.source)))return DT_BAD;
    DTVProjection old;DTLayout g;
    int rc=dtv_layout(s,area,scale,&old,&g);if(rc!=DT_OK)return rc;
    if(g.fit==DT_REFLOW)return DT_NO_SPACE;
    DTTree intended;
    rc=dt_dock(&old.visible,d,&intended);if(rc!=DT_OK)return rc;
    DTDrop canonical=d;
    if(d.zone==DT_SEAM){
        if(d.divider<0||d.divider>=old.visible.count)return DT_BAD;
        canonical.divider=old.to_canonical[d.divider];
    }
    DTVState next=*s;
    rc=dt_dock(&s->canonical,canonical,&next.canonical);if(rc!=DT_OK)return rc;
    DTVPlan q;
    rc=dtv_make_plan(s,&next,area,scale,&q);if(rc!=DT_OK)return rc;
    if(q.geom.fit>g.fit)return DT_NO_SPACE;
    /* Pruning and projection should commute for defined docking intents.
     * If a hidden branch makes the intent ambiguous, reject rather than
     * silently deliver a different geometry. */
    if(!dt_equal(&q.projection.visible,&intended))return DT_BAD;
    *out=q;return DT_OK;
}

/* Only the original split actually represented by a visible divider is
 * changed. Ancestors collapsed by visibility and hidden siblings' ratios
 * remain untouched. No-op at current clamped line retains stored ratio. */
static inline int dtv_preview_resize(const DTVState *s,int split,int absolute,
                                      DTRect area,int scale,DTVPlan *out){
    if(!out)return DT_BAD;
    DTVProjection old;DTLayout g;
    int rc=dtv_layout(s,area,scale,&old,&g);if(rc!=DT_OK)return rc;
    DTPlan edit;
    rc=dt_preview_resize(&old.visible,split,absolute,area,scale,&edit);
    if(rc!=DT_OK)return rc;
    int n=old.to_canonical[split];
    DTVState next=*s;
    next.canonical.node[n].ratio=edit.next.node[split].ratio;
    return dtv_make_plan(s,&next,area,scale,out);
}
/* Equalize changes the visible splits only, using the same explicit user
 * action. An invisible ancestor's ratio cannot be changed incidentally. */
static inline int dtv_preview_equalize(const DTVState *s,DTRect area,int scale,DTVPlan *out){
    if(!out)return DT_BAD;
    DTVProjection old;DTLayout g;
    int rc=dtv_layout(s,area,scale,&old,&g);if(rc!=DT_OK)return rc;
    if(g.fit==DT_REFLOW)return DT_NO_SPACE;
    DTTree edit;rc=dt_equalized(&old.visible,&edit);if(rc!=DT_OK)return rc;
    DTVState next=*s;
    for(int i=0;i<edit.count;i++)if(edit.node[i].kind!=DT_LEAF)
        next.canonical.node[old.to_canonical[i]].ratio=edit.node[i].ratio;
    if(dtv_equal(s,&next))return DT_NOOP;
    return dtv_make_plan(s,&next,area,scale,out);
}
static inline int dtv_commit_at(DTVState *current,const DTVPlan *p,DTRect area,int scale){
    if(!current||!p||!dtv_validate(&p->base,0,NULL)||
       !dtv_validate(&p->next,p->geom.mask,NULL)||p->geom.mask!=p->next.active||!dt_valid_rect(area))return DT_BAD;
    if(!dtv_equal(current,&p->base)||!dt_same_rect(area,p->geom.area)||scale!=p->geom.scale1000)
        return DT_STALE;
    DTVProjection expected;
    if(dtv_project(&p->next,&expected)!=DT_OK||
       !dt_equal(&expected.visible,&p->projection.visible)||
       memcmp(expected.to_canonical,p->projection.to_canonical,sizeof expected.to_canonical))
        return DT_BAD;
    *current=p->next;return DT_OK;
}

/* DTR2: same 128-byte capacity, magic DTR2, byte 6 active mask, byte 7 zero;
 * remaining fields are the DTR1 canonical-tree wire layout. DTR1 decoding
 * upgrades only successfully validated legacy-visible leaves. The outer host
 * key/version and snapshot publication must be coordinated for each slot.
 * expected_active is *legacy-visible*, never the canonical known mask. */
static inline int dtv_encode(const DTVState *s,uint8_t out[DT_WIRE_BYTES]){
    if(!out||!dtv_validate(s,0,NULL))return DT_BAD;
    int rc=dt_encode(&s->canonical,out);if(rc!=DT_OK)return rc;
    out[3]='2';out[6]=s->active;return DT_OK;
}
static inline int dtv_decode(const uint8_t *data,size_t size,unsigned expected_active,DTVState *out){
    if(!data||!out||size!=DT_WIRE_BYTES||expected_active>255)return DT_BAD;
    DTVState q={0};
    if(!memcmp(data,"DTR1",4)){
        DTTree old;
        if(dt_decode(data,size,expected_active,&old)!=DT_OK)return DT_BAD;
        return dtv_from_tree(&old,out);
    }
    if(memcmp(data,"DTR2",4)||!data[6]||data[7])return DT_BAD;
    uint8_t canon[DT_WIRE_BYTES];memcpy(canon,data,sizeof canon);
    q.active=canon[6];canon[3]='1';canon[6]=0;
    if(dt_decode(canon,sizeof canon,0,&q.canonical)!=DT_OK||
       !dtv_validate(&q,expected_active,NULL))return DT_BAD;
    *out=q;return DT_OK;
}

#endif /* CS01FLOW_DOCK_VISIBLE_DRAFT_H */
