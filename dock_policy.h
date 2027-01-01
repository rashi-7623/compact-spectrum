#ifndef CS01FLOW_DOCK_POLICY_H
#define CS01FLOW_DOCK_POLICY_H
/* C2R optional, view-only adaptive width policy. DTR2 remains unchanged.
 * The two masks are separate from canonical; viewport constraints never
 * change canonical. No persistence IO or native window dependency here. */
#include "dock_visible.h"
enum { DTP_WIRE_BYTES=140 };
typedef struct { uint8_t assist,manual; } DTPPolicy;
typedef struct {
    DTVPlan tree;
    DTPPolicy basePolicy,nextPolicy;
    DTLayout geom; /* effective view; tree.geom is unassisted commit proof */
} DTPPlan;
static inline unsigned dtp_flex_mask(void){
    unsigned m=0;
    for(int id=0;id<DT_METERS;id++)if(!dt_normal_limit[id].maxw)m|=1u<<id;
    return m;
}
static inline int dtp_valid(const DTVState *s,DTPPolicy p){
    unsigned known;
    return dtv_validate(s,0,&known)&&!(p.assist&~(s->active&dtp_flex_mask()))&&
           !(p.manual&~(known&dtp_flex_mask()))&&!(p.assist&p.manual);
}
static inline int dtp_same(DTPPolicy a,DTPPolicy b){return a.assist==b.assist&&a.manual==b.manual;}
/* Exact DTR2 byte binding, not a second canonical authority. Layout is
 * decoded only from DTR2. DTP1 copies those 128 bytes for exact comparison,
 * plus CRC32 over header and binding for accidental corruption detection. */
static inline uint32_t dtp_crc(const uint8_t *p,size_t n){
    uint32_t crc=0xffffffffu;
    for(size_t i=0;i<n;i++){
        crc^=p[i];for(int k=0;k<8;k++)crc=(crc>>1)^((0u-(crc&1u))&0xedb88320u);
    }
    return ~crc;
}
static inline int dtp_encode(const DTVState *s,DTPPolicy p,uint8_t out[DTP_WIRE_BYTES]){
    if(!out||!dtp_valid(s,p))return DT_BAD;
    uint8_t q[DTP_WIRE_BYTES]={0};memcpy(q,"DTP1",4);q[4]=p.assist;q[5]=p.manual;
    if(dtv_encode(s,q+8)!=DT_OK)return DT_BAD;
    uint32_t crc=dtp_crc(q,136);
    for(int i=0;i<4;i++)q[136+i]=(uint8_t)(crc>>(8*i));
    memcpy(out,q,sizeof q);return DT_OK;
}
static inline int dtp_decode(const DTVState *s,const uint8_t *bytes,size_t n,DTPPolicy *out){
    if(!out||!bytes||n!=DTP_WIRE_BYTES||memcmp(bytes,"DTP1",4)||bytes[6]||bytes[7])return DT_BAD;
    uint8_t wire[DT_WIRE_BYTES];
    if(dtv_encode(s,wire)!=DT_OK||memcmp(wire,bytes+8,sizeof wire))return DT_BAD;
    uint32_t crc=(uint32_t)bytes[136]|((uint32_t)bytes[137]<<8)|
                 ((uint32_t)bytes[138]<<16)|((uint32_t)bytes[139]<<24);
    DTPPolicy p={bytes[4],bytes[5]};
    if(crc!=dtp_crc(bytes,136)||!dtp_valid(s,p))return DT_BAD;
    *out=p;return DT_OK;
}
/* Row-specific soft target = half the equal share of space left by actual
 * capped cells along the new/revealed graph's middle row. Where possible,
 * retain capped neighbors' previous width measured with that graph hidden.
 * DT_NORMAL remains the only hard requirement; a manual protected flex
 * never receives a soft width floor. */
static inline int dtp_row_target(const DTVState *s,const DTLayout *g,int id,int caps[DT_METERS]){
    int y=g->pane[id].t+dt_h(g->pane[id])/2,flex=0,occupied=0;
    DTLayout other;DTVProjection p;int haveOther=0;
    DTVState hidden=*s;hidden.active&=(uint8_t)~(1u<<id);
    if(hidden.active&&dtv_layout(&hidden,g->area,g->scale1000,&p,&other)==DT_OK)haveOther=1;
    for(int k=0;k<DT_METERS;k++)if(g->mask&(1u<<k)){
        DTRect r=g->pane[k];if(y<r.t||y>=r.b)continue;
        if(!dt_normal_limit[k].maxw){flex++;continue;}
        int width=dt_w(g->plot[k]);
        if(haveOther&&(other.mask&(1u<<k))){
            int cap=dt_maxw(k,g->scale1000);if(k==3)cap=dt_min(cap,2*dt_h(r));
            width=dt_max(width,dt_min(cap,dt_w(other.plot[k])));
        }
        occupied+=width;
        if(caps)caps[k]=dt_max(caps[k],width);
    }
    int share=dt_max(0,dt_w(g->area)-occupied)/dt_max(1,2*flex);
    return dt_max(dt_px(dt_normal_limit[id].w,g->scale1000),share);
}
static inline DTNeed dtp_need(const DTTree *t,int n,int scale,const int floor[DT_METERS],
                              int strength,DTNeed needs[DT_NODES]){
    DTNode s=t->node[n];DTNeed z;
    if(s.kind==DT_LEAF){
        int base=dt_px(dt_normal_limit[s.meter].w,scale);
        int extra=dt_max(0,floor[s.meter]-base);
        z=(DTNeed){base+(int)((int64_t)extra*strength/1000),
                   dt_px(dt_normal_limit[s.meter].h,scale),dt_maxw(s.meter,scale),1};
    }else{
        DTNeed a=dtp_need(t,s.a,scale,floor,strength,needs);
        DTNeed b=dtp_need(t,s.b,scale,floor,strength,needs);
        z=(DTNeed){s.kind==DT_X?a.minw+b.minw:dt_max(a.minw,b.minw),
                   s.kind==DT_Y?a.minh+b.minh:dt_max(a.minh,b.minh),
                   s.kind==DT_X?dt_min(DT_INF,a.maxw+b.maxw):dt_max(a.maxw,b.maxw),
                   a.count+b.count};
    }
    needs[n]=z;return z;
}
static inline int dtp_layout(const DTVState *s,DTPPolicy policy,DTRect area,int scale,
                             DTVProjection *projection,DTLayout *geom){
    if(!projection||!geom||!dtp_valid(s,policy))return DT_BAD;
    DTVProjection p;DTLayout g;int rc=dtv_layout(s,area,scale,&p,&g);if(rc!=DT_OK)return rc;
    if(!policy.assist||g.fit!=DT_NORMAL){*projection=p;*geom=g;return DT_OK;}
    int floor[DT_METERS]={0};int applied=0;
    for(int id=0;id<DT_METERS;id++)if(policy.assist&(1u<<id)){
        int caps[DT_METERS]={0};int target=dtp_row_target(s,&g,id,caps);
        if(dt_w(g.plot[id])>=target)continue;
        applied=1;
        int y=g.pane[id].t+dt_h(g.pane[id])/2;
        for(int k=0;k<DT_METERS;k++)if(g.mask&(1u<<k)){
            DTRect r=g.pane[k];if(y<r.t||y>=r.b)continue;
            if(dt_normal_limit[k].maxw)floor[k]=dt_max(floor[k],caps[k]);
            else if(!(policy.manual&(1u<<k)))floor[k]=dt_max(floor[k],target);
        }
    }
    if(!applied){*projection=p;*geom=g;return DT_OK;}
    DTNeed need[DT_NODES];int lo=0,hi=1000;
    /* Soft floor can never cause a normal->compact regression. Attempt
     * full strength, if not feasible choose greatest feasible strength. */
    while(lo<hi){
        int mid=(lo+hi+1)/2;
        DTNeed root=dtp_need(&p.visible,p.visible.root,scale,floor,mid,need);
        if(root.minw<=dt_w(area)&&root.minh<=dt_h(area))lo=mid;else hi=mid-1;
    }
    if(lo){
        dtp_need(&p.visible,p.visible.root,scale,floor,lo,need);
        DTLayout v={0};v.area=area;v.scale1000=scale;v.fit=DT_NORMAL;
        if(dt_lay_walk(&p.visible,p.visible.root,area,need,&v,0)&&v.mask==s->active){
            dt_trim_dividers(&v);g=v;
        }
    }
    *projection=p;*geom=g;return DT_OK;
}
static inline int dtp_make_plan(const DTVPlan *t,DTPPolicy before,DTPPolicy after,DTPPlan *out){
    if(!t||!out||!dtp_valid(&t->base,before)||!dtp_valid(&t->next,after))return DT_BAD;
    DTPPlan p={0};p.tree=*t;p.basePolicy=before;p.nextPolicy=after;DTVProjection ignored;
    int rc=dtp_layout(&t->next,after,t->geom.area,t->geom.scale1000,&ignored,&p.geom);
    if(rc!=DT_OK)return rc;*out=p;return DT_OK;
}
static inline int dtp_preview_select(const DTVState *s,DTPPolicy policy,unsigned wanted,
                                     DTRect area,int scale,DTPPlan *out){
    unsigned known;
    if(!out||!dtp_valid(s,policy)||!dtv_validate(s,0,&known))return DT_BAD;
    DTVPlan next;int rc=dtv_preview_select(s,wanted,area,scale,&next);if(rc!=DT_OK)return rc;
    DTPPolicy p=policy;p.assist&=next.next.active;
    /* Newly shown, previously known flex only. First-time homes already
     * use the measured candidate chooser. Manual override survives OFF. */
    unsigned reveal=next.next.active&~s->active&known&dtp_flex_mask()&~p.manual;
    for(int id=0;id<DT_METERS;id++)if(reveal&(1u<<id)){
        DTVProjection unused;DTLayout before,after;
        rc=dtp_layout(&next.next,p,area,scale,&unused,&before);if(rc!=DT_OK)return rc;
        DTPPolicy try=p;try.assist|=1u<<id;
        rc=dtp_layout(&next.next,try,area,scale,&unused,&after);if(rc!=DT_OK)return rc;
        if(dt_w(after.plot[id])>dt_w(before.plot[id]))p=try;
    }
    return dtp_make_plan(&next,policy,p,out);
}
static inline int dtp_preview_toggle(const DTVState *s,DTPPolicy policy,int id,DTRect area,int scale,DTPPlan *out){
    if(!s||id<0||id>=DT_METERS)return DT_BAD;
    return dtp_preview_select(s,policy,s->active^(1u<<id),area,scale,out);
}
/* Apply manual intent only after a deliberate explicit resize/drop path.
 * Clear assists of affected active IDs and protect only a flexible leaf
 * genuinely narrowed below its soft target. A hidden leaf does not become
 * protected because a visible ancestor was adjusted. Explicit widening
 * beyond the soft target clears its protection. */
static inline int dtp_after_explicit(const DTVPlan *tree,DTPPolicy policy,
                                     const DTLayout *before,unsigned affected,DTPPlan *out){
    if(!tree||!before||!out||!dtp_valid(&tree->base,policy))return DT_BAD;
    DTPPolicy next=policy;unsigned known;
    if(!dtv_validate(&tree->next,0,&known))return DT_BAD;
    affected&=tree->next.active;
    next.assist&=(uint8_t)(tree->next.active&~affected);
    next.manual&=(uint8_t)known;
    DTLayout actual;DTVProjection ignored;
    int rc=dtp_layout(&tree->next,next,tree->geom.area,tree->geom.scale1000,&ignored,&actual);
    if(rc!=DT_OK)return rc;
    for(int id=0;id<DT_METERS;id++)if((affected&before->mask&dtp_flex_mask())&(1u<<id)){
        int after=dt_w(actual.plot[id]),prior=dt_w(before->plot[id]);
        int target=dtp_row_target(&tree->next,&actual,id,NULL);
        if(after<prior&&after<target)next.manual|=1u<<id;
        else if(after>prior&&after>=target)next.manual&=(uint8_t)~(1u<<id);
    }
    return dtp_make_plan(tree,policy,next,out);
}
static inline int dtp_commit_at(DTVState *s,DTPPolicy *policy,const DTPPlan *p,DTRect area,int scale){
    if(!s||!policy||!p||!dtp_same(*policy,p->basePolicy)||!dtp_valid(s,*policy))return DT_STALE;
    DTVState q=*s;int rc=dtv_commit_at(&q,&p->tree,area,scale);if(rc!=DT_OK)return rc;
    if(!dtp_valid(&q,p->nextPolicy))return DT_BAD;
    *s=q;*policy=p->nextPolicy;return DT_OK;
}

/* Explicit resize using displayed (possibly assisted) node and normal
 * constraints in that same parent rect. Materialize only the visible
 * ancestor path needed to preserve that parent during explicit gesture;
 * hidden ancestor ratios are not touched. Native caller can use p.geom for
 * pointer preview and retain current snapshot on Esc. */
static inline int dtp_preview_resize(const DTVState *s,DTPPolicy policy,int split,int absolute,
                                     DTRect area,int scale,DTPPlan *out){
    if(!out)return DT_BAD;
    DTVProjection p;DTLayout g;int rc=dtp_layout(s,policy,area,scale,&p,&g);if(rc!=DT_OK)return rc;
    if(g.fit==DT_REFLOW)return DT_NO_SPACE;
    const DTDivider *old=dt_divider(&g,split);if(!old)return DT_ABSENT;
    DTNeed needs[DT_NODES];dt_require(&p.visible,p.visible.root,scale,g.fit,needs);
    DTLayout local={0};local.area=g.node[split];local.fit=g.fit;local.scale1000=scale;
    if(!dt_lay_walk(&p.visible,split,local.area,needs,&local,0))return DT_BAD;
    const DTDivider *lane=dt_divider(&local,split);if(!lane)return DT_BAD;
    int cut=dt_clamp(absolute,lane->lo,lane->hi);
    if(cut==old->at)return DT_NOOP;
    DTVState next=*s;
    unsigned masks[DT_NODES]={0};dtv_submask(&p.visible,p.visible.root,s->active,masks);
    unsigned affected=masks[split];
    /* Only if this edit clears an assisted leaf, preserve a visually
     * displaced visible ancestor's actual cut. Never modify hidden parents. */
    if(policy.assist&affected){
        DTVProjection unprojected;DTLayout raw;
        if(dtv_layout(s,area,scale,&unprojected,&raw)!=DT_OK)return DT_BAD;
        for(int node=split;;){
            int parent=-1;
            for(int k=0;k<p.visible.count;k++)if(p.visible.node[k].kind!=DT_LEAF&&
               (p.visible.node[k].a==node||p.visible.node[k].b==node)){parent=k;break;}
            if(parent<0)break;
            const DTDivider *q=dt_divider(&g,parent);
            const DTDivider *r=dt_divider(&raw,parent);
            if(q&&r&&(q->at!=r->at||q->origin!=r->origin||q->span!=r->span))
                next.canonical.node[p.to_canonical[parent]].ratio=dt_ratio(q->at-q->origin,q->span);
            node=parent;
        }
    }
    next.canonical.node[p.to_canonical[split]].ratio=dt_ratio(cut-old->origin,old->span);
    DTVPlan plan;rc=dtv_make_plan(s,&next,area,scale,&plan);if(rc!=DT_OK)return rc;
    return dtp_after_explicit(&plan,policy,&g,affected,out);
}
/* Drop topology uses the same projected split IDs as DTV. Clear assists
 * only on visibly changed branches, and use resulting effective preview. */
static inline int dtp_preview_drop(const DTVState *s,DTPPolicy policy,DTDrop d,
                                   DTRect area,int scale,DTPPlan *out){
    DTVProjection p;DTLayout before;
    int rc=dtp_layout(s,policy,area,scale,&p,&before);if(rc!=DT_OK)return rc;
    DTVPlan plan;rc=dtv_preview_drop(s,d,area,scale,&plan);if(rc!=DT_OK)return rc;
    DTLayout after;
    rc=dtp_layout(&plan.next,policy,area,scale,&p,&after);if(rc!=DT_OK)return rc;
    unsigned affected=1u<<d.source;
    if(d.target>=0&&d.target<DT_METERS)affected|=1u<<d.target;
    for(int id=0;id<DT_METERS;id++)if((s->active&(1u<<id))&&
       !dt_same_rect(before.pane[id],after.pane[id]))affected|=1u<<id;
    DTPPlan candidate;rc=dtp_after_explicit(&plan,policy,&before,affected,&candidate);
    if(rc!=DT_OK)return rc;
    // A deliberate home relocation resets that leaf's previous size override.
    DTPPolicy next=candidate.nextPolicy;next.manual&=(uint8_t)~(1u<<d.source);
    if(d.zone==DT_ZONE_CENTER&&d.target>=0&&d.target<DT_METERS)next.manual&=(uint8_t)~(1u<<d.target);
    return dtp_make_plan(&plan,policy,next,out);
}
/* Explicit equalize/shape reset resets visible width protection. If raw
 * tree is already equalized, a policy-only reset still receives a valid
 * candidate so it can be committed atomically. */
static inline int dtp_preview_equalize(const DTVState *s,DTPPolicy policy,DTRect area,
                                      int scale,DTPPlan *out){
    if(!out||!dtp_valid(s,policy))return DT_BAD;
    DTPPolicy next=policy;next.assist=0;next.manual&=(uint8_t)~s->active;
    DTVPlan tree;int rc=dtv_preview_equalize(s,area,scale,&tree);
    if(rc==DT_NOOP&&!dtp_same(policy,next))rc=dtv_make_plan(s,s,area,scale,&tree);
    if(rc!=DT_OK)return rc;
    return dtp_make_plan(&tree,policy,next,out);
}
#endif /* CS01FLOW_DOCK_POLICY_H */
