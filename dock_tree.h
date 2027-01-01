#ifndef CS01FLOW_DOCK_TREE_DRAFT_H
#define CS01FLOW_DOCK_TREE_DRAFT_H
/* Pure C11, no Windows, store, audio, malloc or display dependencies.
 * Logical layout is a guillotine tree; physical pixels use half-open rectangles.
 * The copied candidate is not the committed tree. See README.md for host contract.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>

enum { DT_METERS=8, DT_NODES=15, DT_RATIO=1000000, DT_WIRE_BYTES=128, DT_INF=100000000 };
enum DTKind { DT_EMPTY, DT_LEAF, DT_X, DT_Y };
enum DTStatus { DT_OK, DT_BAD, DT_LAST, DT_ABSENT, DT_NOOP, DT_NO_SPACE, DT_STALE };
enum DTFit { DT_NORMAL, DT_COMPACT, DT_PIXEL, DT_REFLOW };
enum DTZone { DT_ZONE_CENTER, DT_ZONE_LEFT, DT_ZONE_RIGHT, DT_ZONE_TOP, DT_ZONE_BOTTOM,
              DT_ROOT_LEFT, DT_ROOT_RIGHT, DT_ROOT_TOP, DT_ROOT_BOTTOM, DT_SEAM };
enum DTLegacyShape { DT_TILES, DT_ROW, DT_COLUMN };
typedef struct { int l,t,r,b; } DTRect;
typedef struct { uint8_t kind, meter, a, b; uint32_t ratio; } DTNode;
typedef struct { uint8_t root,count; DTNode node[DT_NODES]; } DTTree;
typedef struct { int w,h,maxw; } DTLimit;
typedef struct { int minw,minh,maxw,count; } DTNeed;
typedef struct {
    int node,axis,at,lo,hi,origin,span,depth;
    DTRect hit;
} DTDivider;
typedef struct {
    DTRect area, pane[DT_METERS], plot[DT_METERS], node[DT_NODES];
    DTDivider divider[DT_METERS-1];
    uint8_t order[DT_METERS], mask, count, divcount, fit;
    int scale1000;
} DTLayout;
typedef struct { int source,target,zone,divider; uint32_t ratio; } DTDrop;
typedef struct { DTTree base,next; DTLayout geom; } DTPlan;

/* Existing IDs, never reorder: Spectrum, Waveform, Spectrogram, Stereo scope,
 * RMS & Peak, Oscilloscope, VU meter, Long trace.
 * Normal candidates in logical px; all need movement/labels checked by native QA.
 * Zero maxw = flexible. Compact floors are physical, independent of DPI. */
static const DTLimit dt_normal_limit[DT_METERS] = {
    {128,48,0},{96,24,0},{128,48,0},{64,48,280},
    {24,36,128},{96,32,0},{96,40,320},{128,32,0}
};
static const DTLimit dt_compact_limit[DT_METERS] = {
    {12,8,0},{12,8,0},{12,8,0},{8,8,0},
    {8,8,0},{12,8,0},{10,8,0},{12,8,0}
};

static inline int dt_min(int a,int b){return a<b?a:b;}
static inline int dt_max(int a,int b){return a>b?a:b;}
static inline int dt_clamp(int a,int l,int h){return dt_max(l,dt_min(h,a));}
static inline int dt_w(DTRect r){return r.r-r.l;}
static inline int dt_h(DTRect r){return r.b-r.t;}
static inline int dt_valid_rect(DTRect r){
    int64_t w=(int64_t)r.r-r.l,h=(int64_t)r.b-r.t;
    return w>0&&h>0&&w<=100000&&h<=100000;
}
static inline int dt_inside(DTRect r,int x,int y){
    return x>=r.l&&x<r.r&&y>=r.t&&y<r.b;
}
static inline int dt_contains(DTRect a,DTRect b){
    return dt_valid_rect(b)&&a.l<=b.l&&a.t<=b.t&&a.r>=b.r&&a.b>=b.b;
}
static inline int dt_same_rect(DTRect a,DTRect b){
    return a.l==b.l&&a.t==b.t&&a.r==b.r&&a.b==b.b;
}
static inline int dt_overlap(DTRect a,DTRect b){
    return a.l<b.r&&b.l<a.r&&a.t<b.b&&b.t<a.b;
}
static inline int dt_px(int p,int scale1000){
    return dt_max(1,(p*scale1000+500)/1000);
}
static inline int dt_popcount(unsigned mask){
    int n=0; for(;mask;mask>>=1)n+=(int)(mask&1u); return n;
}
static inline DTNode dt_leaf(int id){
    DTNode n={DT_LEAF,(uint8_t)id,0,0,0}; return n;
}
static inline DTNode dt_branch(int kind,int a,int b,uint32_t ratio){
    DTNode n={(uint8_t)kind,255,(uint8_t)a,(uint8_t)b,ratio}; return n;
}
static inline uint32_t dt_ratio(int len,int total){
    return (uint32_t)dt_clamp((int)(((int64_t)len*DT_RATIO+total/2)/total),1,DT_RATIO-1);
}
static inline int dt_scaled_ratio(uint32_t ratio,int len){
    return (int)(((int64_t)ratio*len+DT_RATIO/2)/DT_RATIO);
}

/* Exact reachability and unique leaf mask; reject cycles, aliases, orphan nodes,
 * invalid indices, header, ratio, duplicate IDs. expected_mask==0 means infer. */
static inline int dt_check_node(const DTTree *t,int i,unsigned *seen,unsigned *mask){
    if(i<0||i>=t->count||(*seen&(1u<<i)))return 0;
    *seen|=1u<<i;
    DTNode n=t->node[i];
    if(n.kind==DT_LEAF){
        if(n.meter>=DT_METERS||n.a||n.b||n.ratio||(*mask&(1u<<n.meter)))return 0;
        *mask|=1u<<n.meter;return 1;
    }
    if((n.kind!=DT_X&&n.kind!=DT_Y)||n.meter!=255||n.a==n.b||
       !n.ratio||n.ratio>=DT_RATIO)return 0;
    return dt_check_node(t,n.a,seen,mask)&&dt_check_node(t,n.b,seen,mask);
}
static inline int dt_validate(const DTTree *t,unsigned expected_mask,unsigned *mask_out){
    unsigned seen=0,mask=0;
    if(!t||t->count<1||t->count>DT_NODES||(t->count&1)==0||
       t->root>=t->count||expected_mask>255||
       !dt_check_node(t,t->root,&seen,&mask)||
       seen!=((1u<<t->count)-1u)||t->count!=2*dt_popcount(mask)-1||
       (expected_mask&&expected_mask!=mask))return 0;
    if(mask_out)*mask_out=mask;
    return 1;
}
static inline int dt_one(int meter,DTTree *out){
    if(!out||meter<0||meter>=DT_METERS)return DT_BAD;
    DTTree q={0};q.count=1;q.node[0]=dt_leaf(meter);*out=q;return DT_OK;
}
static inline int dt_find(const DTTree *t,int meter){
    for(int i=0;i<t->count;i++)if(t->node[i].kind==DT_LEAF&&t->node[i].meter==meter)return i;
    return -1;
}
static inline int dt_equal(const DTTree *a,const DTTree *b){
    if(!dt_validate(a,0,NULL)||!dt_validate(b,0,NULL)||a->count!=b->count||a->root!=b->root)return 0;
    for(int i=0;i<a->count;i++){
        DTNode x=a->node[i],y=b->node[i];
        if(x.kind!=y.kind||x.meter!=y.meter||x.a!=y.a||x.b!=y.b||x.ratio!=y.ratio)return 0;
    }
    return 1;
}
static inline void dt_order_walk(const DTTree *t,int n,uint8_t order[DT_METERS],uint8_t *count){
    DTNode p=t->node[n];
    if(p.kind==DT_LEAF){order[(*count)++]=p.meter;return;}
    dt_order_walk(t,p.a,order,count);dt_order_walk(t,p.b,order,count);
}
static inline int dt_order(const DTTree *t,uint8_t order[DT_METERS]){
    uint8_t n=0;
    if(!order||!dt_validate(t,0,NULL))return 0;
    dt_order_walk(t,t->root,order,&n);return n;
}

/* A versioned fixed 128-byte little-endian optional record; not raw struct bytes.
 * Magic DTR1, count/root/reserved, 15 x 8-byte node. Unused bytes must be zero.
 * Decode uses local copy and writes only on success, so caller keeps legacy fallback. */
static inline int dt_encode(const DTTree *t,uint8_t out[DT_WIRE_BYTES]){
    if(!out||!dt_validate(t,0,NULL))return DT_BAD;
    memset(out,0,DT_WIRE_BYTES);memcpy(out,"DTR1",4);out[4]=t->count;out[5]=t->root;
    for(int i=0;i<t->count;i++){
        DTNode n=t->node[i];uint8_t *p=out+8+8*i;
        p[0]=n.kind;p[1]=n.meter;p[2]=n.a;p[3]=n.b;
        for(int k=0;k<4;k++)p[4+k]=(uint8_t)(n.ratio>>(k*8));
    }
    return DT_OK;
}
static inline int dt_decode(const uint8_t *data,size_t n,unsigned expected_mask,DTTree *out){
    if(!data||!out||n!=DT_WIRE_BYTES||memcmp(data,"DTR1",4)||data[6]||data[7]||
       data[4]<1||data[4]>DT_NODES)return DT_BAD;
    DTTree q={0};q.count=data[4];q.root=data[5];
    for(int i=0;i<DT_NODES;i++){
        const uint8_t *p=data+8+8*i;
        if(i>=q.count){for(int j=0;j<8;j++)if(p[j])return DT_BAD;continue;}
        q.node[i]=(DTNode){p[0],p[1],p[2],p[3],
          (uint32_t)p[4]|((uint32_t)p[5]<<8)|((uint32_t)p[6]<<16)|((uint32_t)p[7]<<24)};
    }
    if(!dt_validate(&q,expected_mask,NULL))return DT_BAD;
    *out=q;return DT_OK;
}

/* Sparse edit pool, never emitted as a saved record. Collapse without renumbering
 * active target indices, then compact to preorder when the candidate completes. */
typedef struct { DTNode node[DT_NODES];int root; } DTSparse;
static inline void dt_sparse(const DTTree *t,DTSparse *s){
    memset(s,0,sizeof(*s));memcpy(s->node,t->node,t->count*sizeof(DTNode));s->root=t->root;
}
static inline int dt_sp_find(const DTSparse *s,int id){
    for(int i=0;i<DT_NODES;i++)if(s->node[i].kind==DT_LEAF&&s->node[i].meter==id)return i;
    return -1;
}
static inline int dt_sp_alloc(DTSparse *s,DTNode v){
    for(int i=0;i<DT_NODES;i++)if(!s->node[i].kind){s->node[i]=v;return i;}return -1;
}
static inline int dt_prune(DTSparse *s,int i,int id){
    DTNode n=s->node[i];
    if(n.kind==DT_LEAF){
        if(n.meter==id){s->node[i]=(DTNode){0};return -1;}return i;
    }
    int a=dt_prune(s,n.a,id),b=dt_prune(s,n.b,id);
    if(a<0||b<0){s->node[i]=(DTNode){0};return a<0?b:a;}
    s->node[i].a=(uint8_t)a;s->node[i].b=(uint8_t)b;return i;
}
static inline void dt_replace(DTSparse *s,int old,int next){
    if(s->root==old){s->root=next;return;}
    for(int i=0;i<DT_NODES;i++)if(i!=next&&(s->node[i].kind==DT_X||s->node[i].kind==DT_Y)){
        if(s->node[i].a==old){s->node[i].a=(uint8_t)next;return;}
        if(s->node[i].b==old){s->node[i].b=(uint8_t)next;return;}
    }
}
static inline int dt_pack_walk(const DTSparse *s,int i,DTTree *q){
    int z=q->count++;DTNode n=s->node[i];q->node[z]=n;
    if(n.kind!=DT_LEAF){
        int a=dt_pack_walk(s,n.a,q),b=dt_pack_walk(s,n.b,q);
        q->node[z].a=(uint8_t)a;q->node[z].b=(uint8_t)b;
    }return z;
}
static inline int dt_pack(const DTSparse *s,unsigned expected_mask,DTTree *out){
    if(s->root<0)return DT_LAST;
    DTTree q={0};q.root=(uint8_t)dt_pack_walk(s,s->root,&q);
    if(!dt_validate(&q,expected_mask,NULL))return DT_BAD;
    *out=q;return DT_OK;
}
static inline int dt_remove(const DTTree *t,int meter,DTTree *out){
    unsigned mask;
    if(!out||meter<0||meter>=DT_METERS||!dt_validate(t,0,&mask))return DT_BAD;
    if(!(mask&(1u<<meter)))return DT_ABSENT;
    if(dt_popcount(mask)==1)return DT_LAST;
    DTSparse s;dt_sparse(t,&s);s.root=dt_prune(&s,s.root,meter);
    return dt_pack(&s,mask&~(1u<<meter),out);
}

/* Core structural edit. ratio is the new leaf's fraction (0 => half;
 * seam default 1/3). Add a hidden meter by source ID (absent is allowed only
 * for edge/root, not swap). For seam, stable divider node must survive prune. */
static inline int dt_dock(const DTTree *t,DTDrop d,DTTree *out){
    unsigned mask;
    if(!out||d.source<0||d.source>=DT_METERS||d.zone<DT_ZONE_CENTER||d.zone>DT_SEAM||
       d.ratio>=DT_RATIO||!dt_validate(t,0,&mask))return DT_BAD;
    int src=dt_find(t,d.source),target=dt_find(t,d.target);
    if(d.zone==DT_ZONE_CENTER){
        if(src<0||target<0)return DT_ABSENT;
        if(src==target)return DT_NOOP;
        DTTree q=*t;q.node[src].meter=(uint8_t)d.target;q.node[target].meter=(uint8_t)d.source;
        *out=q;return DT_OK;
    }
    if(src>=0&&dt_popcount(mask)==1)return DT_LAST;
    if(d.zone>=DT_ZONE_LEFT&&d.zone<=DT_ZONE_BOTTOM&&(target<0||target==src))return DT_BAD;
    if(d.zone==DT_SEAM){
        if(d.divider<0||d.divider>=t->count||
           (t->node[d.divider].kind!=DT_X&&t->node[d.divider].kind!=DT_Y))return DT_BAD;
    }
    DTSparse s;dt_sparse(t,&s);
    if(src>=0)s.root=dt_prune(&s,s.root,d.source);
    if(s.root<0)return DT_LAST;
    unsigned nextmask=mask|(1u<<d.source);
    if(d.zone==DT_SEAM){
        int k=d.divider;
        if(s.node[k].kind!=DT_X&&s.node[k].kind!=DT_Y)return DT_BAD;
        int axis=s.node[k].kind,left=s.node[k].a,right=s.node[k].b;
        uint32_t p=d.ratio?d.ratio:DT_RATIO/3;
        /* Keep left/right relative ratios in the remaining span. Insert new
         * leaf after left and before right. Candidate only, no source mutation. */
        int outer=(int)(((uint64_t)s.node[k].ratio*(DT_RATIO-p)+DT_RATIO/2)/DT_RATIO);
        outer=dt_clamp(outer,1,DT_RATIO-2);
        uint32_t inner=(uint32_t)dt_clamp((int)(((uint64_t)p*DT_RATIO+(DT_RATIO-outer)/2)/
                                              (DT_RATIO-outer)),1,DT_RATIO-1);
        int leaf=dt_sp_alloc(&s,dt_leaf(d.source));if(leaf<0)return DT_BAD;
        int branch=dt_sp_alloc(&s,dt_branch(axis,leaf,right,inner));if(branch<0)return DT_BAD;
        s.node[k]=dt_branch(axis,left,branch,(uint32_t)outer);
    }else{
        int zone=d.zone;
        if(zone>=DT_ROOT_LEFT&&zone<=DT_ROOT_BOTTOM){target=s.root;zone-=4;}
        else target=dt_sp_find(&s,d.target);
        if(target<0)return DT_ABSENT;
        int axis=(zone==DT_ZONE_LEFT||zone==DT_ZONE_RIGHT)?DT_X:DT_Y;
        int before=zone==DT_ZONE_LEFT||zone==DT_ZONE_TOP;
        uint32_t p=d.ratio?d.ratio:DT_RATIO/2;
        int leaf=dt_sp_alloc(&s,dt_leaf(d.source));if(leaf<0)return DT_BAD;
        int branch=dt_sp_alloc(&s,dt_branch(axis,before?leaf:target,before?target:leaf,
                                         before?p:DT_RATIO-p));if(branch<0)return DT_BAD;
        dt_replace(&s,target,branch);
    }
    return dt_pack(&s,nextmask,out);
}

/* Reconstruct the exact guillotine topology from the old arrange() rectangles.
 * Caller provides the frozen old per-ID boxes and shape. Preserve trailing
 * full-height LEVELS rail preferentially. No dependency on binary legacy sizes. */


static inline int dt_partition_mask(const DTRect rects[DT_METERS],unsigned mask,int axis,int cut,
                                    unsigned *first,unsigned *second){
    unsigned a=0,b=0;
    for(int k=0;k<DT_METERS;k++)if(mask&(1u<<k)){
        DTRect r=rects[k];
        int lo=axis==DT_X?r.l:r.t,hi=axis==DT_X?r.r:r.b;
        if(hi<=cut)a|=1u<<k;else if(lo>=cut)b|=1u<<k;else return 0;
    }
    if(!a||!b)return 0;*first=a;*second=b;return 1;
}
static inline int dt_import_node(DTTree *q,const DTRect rects[DT_METERS],unsigned mask,
                                 DTRect area,int prefer,int rail){
    int start=q->count;
    if(dt_popcount(mask)==1){
        for(int id=0;id<DT_METERS;id++)if(mask&(1u<<id)){
            if(!dt_same_rect(area,rects[id]))return -1;
            q->node[q->count++]=dt_leaf(id);return start;
        }
        return -1;
    }
    for(int pass=0;pass<3;pass++){
        int axis=pass==0?DT_X:pass==1?prefer:(prefer==DT_X?DT_Y:DT_X);
        if(pass==0&&!rail)continue;
        int candidates[DT_METERS],nc=0;
        if(pass==0)candidates[nc++]=rects[4].l;
        else{
            for(int id=0;id<DT_METERS;id++)if(mask&(1u<<id)){
                int v=axis==DT_X?rects[id].r:rects[id].b;
                int lo=axis==DT_X?area.l:area.t,hi=axis==DT_X?area.r:area.b;
                if(v<=lo||v>=hi)continue;
                int j=0;while(j<nc&&candidates[j]<v)j++;
                if(j<nc&&candidates[j]==v)continue;
                for(int k=nc;k>j;k--)candidates[k]=candidates[k-1];
                candidates[j]=v;nc++;
            }
        }
        for(int i=0;i<nc;i++){
            unsigned a=0,b=0;int cut=candidates[i];
            if(!dt_partition_mask(rects,mask,axis,cut,&a,&b))continue;
            if(pass==0&&b!=(1u<<4))continue;
            DTRect first=area,second=area;
            if(axis==DT_X){first.r=cut;second.l=cut;}else{first.b=cut;second.t=cut;}
            if(!dt_valid_rect(first)||!dt_valid_rect(second))continue;
            q->count=(uint8_t)(start+1);
            int x=dt_import_node(q,rects,a,first,prefer,0);
            int y=x<0?-1:dt_import_node(q,rects,b,second,prefer,0);
            if(x>=0&&y>=0){
                q->node[start]=dt_branch(axis,x,y,dt_ratio(axis==DT_X?dt_w(first):dt_h(first),
                                                            axis==DT_X?dt_w(area):dt_h(area)));
                return start;
            }
            q->count=(uint8_t)start;
        }
    }
    return -1;
}
static inline int dt_from_legacy_rects(const DTRect rects[DT_METERS],unsigned mask,DTRect area,
                                        int shape,int trailing_levels,DTTree *out){
    if(!rects||!out||!mask||mask>255||shape<DT_TILES||shape>DT_COLUMN||!dt_valid_rect(area))return DT_BAD;
    int64_t sum=0;
    for(int i=0;i<DT_METERS;i++)if(mask&(1u<<i)){
        if(!dt_contains(area,rects[i]))return DT_BAD;
        sum+=(int64_t)dt_w(rects[i])*dt_h(rects[i]);
        for(int j=0;j<i;j++)if((mask&(1u<<j))&&dt_overlap(rects[i],rects[j]))return DT_BAD;
    }
    if(sum!=(int64_t)dt_w(area)*dt_h(area))return DT_BAD;
    int rail=trailing_levels&&(mask&(1u<<4))&&dt_popcount(mask)>1&&
        rects[4].t==area.t&&rects[4].b==area.b&&rects[4].r==area.r;
    DTTree q={0};
    int root=dt_import_node(&q,rects,mask,area,shape==DT_ROW?DT_X:DT_Y,rail);
    if(root<0||!dt_validate(&q,mask,NULL))return DT_BAD;
    q.root=(uint8_t)root; /* import root always zero */
    *out=q;return DT_OK;
}
/* Test-only reference: exact normalized ratios without product constraints.
 * It discloses migration fidelity separately from intentional cap/min fit. */
static inline int dt_raw_walk(const DTTree *t,int i,DTRect a,DTRect out[DT_METERS]){
    DTNode n=t->node[i];
    if(n.kind==DT_LEAF){out[n.meter]=a;return 1;}
    int len=n.kind==DT_X?dt_w(a):dt_h(a);
    if(len<2)return 0;
    int s=dt_scaled_ratio(n.ratio,len);if(s<=0||s>=len)return 0;
    DTRect l=a,r=a;
    if(n.kind==DT_X){l.r=a.l+s;r.l=l.r;}else{l.b=a.t+s;r.t=l.b;}
    return dt_raw_walk(t,n.a,l,out)&&dt_raw_walk(t,n.b,r,out);
}
static inline int dt_raw_rects(const DTTree *t,DTRect area,DTRect out[DT_METERS]){
    if(!out||!dt_valid_rect(area)||!dt_validate(t,0,NULL))return DT_BAD;
    DTRect q[DT_METERS]={{0}};if(!dt_raw_walk(t,t->root,area,q))return DT_NO_SPACE;
    memcpy(out,q,sizeof q);return DT_OK;
}

/* Layout constraints: area is fully partitioned into pane hit cells (no gaps).
 * Plot rect caps prevent oversized displays even when no flexible sibling
 * exists. Normal minima are logical; compact floors are physical; pixel fit
 * is last-resort. If topology cannot fit but total area can, use unsaved reflow. */
static inline int dt_maxw(int id,int scale){
    int m=dt_normal_limit[id].maxw;
    return m?dt_px(m,scale):DT_INF;
}
static inline DTNeed dt_require(const DTTree *t,int n,int scale,int fit,DTNeed needs[DT_NODES]){
    DTNode s=t->node[n];
    DTNeed z;
    if(s.kind==DT_LEAF){
        int id=s.meter;
        z=(DTNeed){fit==DT_NORMAL?dt_px(dt_normal_limit[id].w,scale):
                         fit==DT_COMPACT?dt_compact_limit[id].w:1,
                   fit==DT_NORMAL?dt_px(dt_normal_limit[id].h,scale):
                         fit==DT_COMPACT?dt_compact_limit[id].h:1,
                   dt_maxw(id,scale),1};
    }else{
        DTNeed a=dt_require(t,s.a,scale,fit,needs),b=dt_require(t,s.b,scale,fit,needs);
        z=(DTNeed){s.kind==DT_X?a.minw+b.minw:dt_max(a.minw,b.minw),
                   s.kind==DT_Y?a.minh+b.minh:dt_max(a.minh,b.minh),
                   s.kind==DT_X?dt_min(DT_INF,a.maxw+b.maxw):dt_max(a.maxw,b.maxw),
                   a.count+b.count};
    }
    needs[n]=z;return z;
}
/* Height-aware pane width cap when a horizontal split has at least one
 * capped subtree. Scope's plot aspect limit also yields real cell space to
 * flexible siblings, instead of leaving unused width up to its static cap.
 * DT_Y child heights depend only on the local ratio and minimum heights,
 * exactly as dt_lay_walk will resolve them. Minimum cell size takes priority
 * over plot max; all-capped excess remains tiled as before. */
static inline int dt_width_cap_at_height(const DTTree *t,int n,int scale,int height,
                                         const DTNeed needs[DT_NODES]){
    if(needs[n].maxw>=DT_INF)return DT_INF;
    DTNode s=t->node[n];
    if(s.kind==DT_LEAF){
        int cap=dt_maxw(s.meter,scale);
        if(s.meter==3)cap=dt_min(cap,dt_max(1,2*height));
        return dt_max(needs[n].minw,cap);
    }
    int ha=height,hb=height;
    if(s.kind==DT_Y){
        int lo=needs[s.a].minh,hi=height-needs[s.b].minh;
        if(lo>hi)return needs[n].maxw; /* layout will reject infeasible height */
        ha=dt_clamp(dt_scaled_ratio(s.ratio,height),lo,hi);hb=height-ha;
    }
    int a=dt_width_cap_at_height(t,s.a,scale,ha,needs);
    int b=dt_width_cap_at_height(t,s.b,scale,hb,needs);
    return s.kind==DT_X?dt_min(DT_INF,a+b):dt_max(a,b);
}

static inline DTRect dt_plot_rect(int id,DTRect r,int scale){
    int cap=dt_maxw(id,scale);
    if(id==3)cap=dt_min(cap,dt_max(1,2*dt_h(r))); /* Stereo scope aspect */
    int width=dt_min(dt_w(r),cap),left=r.l+(dt_w(r)-width)/2;
    return (DTRect){left,r.t,left+width,r.b};
}
static inline void dt_lay_leaf(DTLayout *g,int id,DTRect rect){
    g->pane[id]=rect;g->plot[id]=dt_plot_rect(id,rect,g->scale1000);
    g->order[g->count++]=(uint8_t)id;g->mask|=(uint8_t)(1u<<id);
}
static inline int dt_lay_walk(const DTTree *t,int n,DTRect r,const DTNeed needs[DT_NODES],
                               DTLayout *g,int depth){
    DTNode v=t->node[n];g->node[n]=r;
    if(v.kind==DT_LEAF){dt_lay_leaf(g,v.meter,r);return 1;}
    int axis=v.kind==DT_X?0:1,len=axis?dt_h(r):dt_w(r);
    int origin=axis?r.t:r.l;
    DTNeed a=needs[v.a],b=needs[v.b];
    int lo=axis?a.minh:a.minw,hi=len-(axis?b.minh:b.minw);
    if(lo>hi)return 0;
    if(!axis){
        /* Favor flexible siblings. If every subtree has finite caps and
         * total available width exceeds them, keep hit cells fully tiled;
         * content is capped instead of creating dead geometric gaps. */
        int capA=dt_width_cap_at_height(t,v.a,g->scale1000,dt_h(r),needs);
        int capB=dt_width_cap_at_height(t,v.b,g->scale1000,dt_h(r),needs);
        int cl=capB<DT_INF?dt_max(lo,len-capB):lo;
        int ch=capA<DT_INF?dt_min(hi,capA):hi;
        if(cl<=ch){lo=cl;hi=ch;}
    }
    int cut=dt_clamp(dt_scaled_ratio(v.ratio,len),lo,hi);
    if(cut<1||cut>=len)return 0;
    DTRect left=r,right=r;
    if(axis){left.b=r.t+cut;right.t=left.b;}
    else{left.r=r.l+cut;right.l=left.r;}
    int at=origin+cut,radius=dt_min(dt_px(5,g->scale1000),dt_min(cut,len-cut)/3);
    DTDivider d={n,axis,at,origin+lo,origin+hi,origin,len,depth,
        axis?(DTRect){r.l,at-radius,r.r,at+radius}:(DTRect){at-radius,r.t,at+radius,r.b}};
    g->divider[g->divcount++]=d;
    return dt_lay_walk(t,v.a,left,needs,g,depth+1)&&dt_lay_walk(t,v.b,right,needs,g,depth+1);
}
static inline int dt_reflow(const DTTree *t,DTLayout *g){
    uint8_t ids[DT_METERS];int n=dt_order(t,ids);
    int w=dt_w(g->area),h=dt_h(g->area);
    if(!n||(int64_t)w*h<n)return DT_NO_SPACE;
    int cols=dt_min(w,n),rows=(n+cols-1)/cols,at=0;
    if(rows>h)return DT_NO_SPACE;
    for(int row=0;row<rows;row++){
        int cnt=dt_min(cols,n-at);
        for(int col=0;col<cnt;col++){
            DTRect p={g->area.l+w*col/cnt,g->area.t+h*row/rows,
                      g->area.l+w*(col+1)/cnt,g->area.t+h*(row+1)/rows};
            dt_lay_leaf(g,ids[at++],p);
        }
    }
    g->fit=DT_REFLOW;return DT_OK;
}
/* A subtree can have much thinner boundary-adjacent leaves than the
 * subtree itself. Limit each divider strip by the actual touching leaf
 * thickness (not only parent size), leaving an interior body in tiny rows. */
static inline void dt_trim_dividers(DTLayout *g){
    for(int k=0;k<g->divcount;k++){
        DTDivider *d=&g->divider[k];
        int radius=d->axis?d->at-d->hit.t:d->at-d->hit.l;
        for(int i=0;i<g->count;i++){
            DTRect p=g->pane[g->order[i]];
            if(d->axis){
                if((p.t==d->at||p.b==d->at)&&p.l<d->hit.r&&d->hit.l<p.r)
                    radius=dt_min(radius,dt_h(p)/3);
            }else{
                if((p.l==d->at||p.r==d->at)&&p.t<d->hit.b&&d->hit.t<p.b)
                    radius=dt_min(radius,dt_w(p)/3);
            }
        }
        if(d->axis){d->hit.t=d->at-radius;d->hit.b=d->at+radius;}
        else {d->hit.l=d->at-radius;d->hit.r=d->at+radius;}
    }
}

static inline int dt_layout(const DTTree *t,DTRect area,int scale1000,DTLayout *out){
    unsigned mask;DTNeed need[DT_NODES];
    if(!out||scale1000<100||scale1000>8000||!dt_valid_rect(area)||!dt_validate(t,0,&mask))return DT_BAD;
    DTLayout g={0};g.area=area;g.scale1000=scale1000;
    for(int fit=DT_NORMAL;fit<=DT_PIXEL;fit++){
        DTNeed root=dt_require(t,t->root,scale1000,fit,need);
        if(root.minw>dt_w(area)||root.minh>dt_h(area))continue;
        g.fit=(uint8_t)fit;
        if(!dt_lay_walk(t,t->root,area,need,&g,0)||g.mask!=mask)return DT_BAD;
        dt_trim_dividers(&g);
        *out=g;return DT_OK;
    }
    int status=dt_reflow(t,&g);if(status!=DT_OK)return status;
    *out=g;return DT_OK;
}
static inline int dt_pane_at(const DTLayout *g,int x,int y){
    for(int i=0;i<g->count;i++){int id=g->order[i];if(dt_inside(g->pane[id],x,y))return id;}
    return -1;
}
static inline int dt_divider_at(const DTLayout *g,int x,int y){
    int best=-1,score=INT_MAX,depth=-1;
    for(int i=0;i<g->divcount;i++){
        DTDivider d=g->divider[i];
        if(!dt_inside(d.hit,x,y))continue;
        int hit=d.axis?y:x,dist=hit>d.at?hit-d.at:d.at-hit;
        if(dist<score||(dist==score&&d.depth>depth)){
            score=dist;depth=d.depth;best=d.node;
        }
    }return best;
}
static inline const DTDivider *dt_divider(const DTLayout *g,int node){
    for(int i=0;i<g->divcount;i++)if(g->divider[i].node==node)return &g->divider[i];
    return NULL;
}
/* Normalized nearest-edge intent. Tiny cells retain center; outer lane only
 * during drag. Win32 toolbar/caption hit routing stays outside this function. */
static inline int dt_edge(DTRect r,int x,int y,int ex,int ey){
    int dist[4]={x-r.l,r.r-1-x,y-r.t,r.b-1-y},limit[4]={ex,ex,ey,ey};
    int best=-1,score=INT_MAX;
    for(int i=0;i<4;i++)if(limit[i]>0&&dist[i]>=0&&dist[i]<limit[i]){
        int z=1000*dist[i]/limit[i];if(z<score){score=z;best=i;}
    }
    return best<0?DT_ZONE_CENTER:DT_ZONE_LEFT+best;
}
static inline int dt_root_band(int span,int scale){return dt_min(dt_px(28,scale),span/10);}
static inline int dt_pane_band(int span,int scale){return dt_min(dt_px(18,scale),span/4);}
static inline int dt_pick_drop(const DTLayout *g,int source,int x,int y,DTDrop *out){
    if(!out||source<0||source>=DT_METERS||!dt_inside(g->area,x,y))return DT_BAD;
    if(g->fit==DT_REFLOW)return DT_NO_SPACE;
    DTRect a=g->area;
    int root=dt_edge(a,x,y,dt_root_band(dt_w(a),g->scale1000),dt_root_band(dt_h(a),g->scale1000));
    DTDrop d={source,-1,DT_ZONE_CENTER,-1,0};
    if(root!=DT_ZONE_CENTER){d.zone=root+4;*out=d;return DT_OK;}
    int seam=dt_divider_at(g,x,y);
    if(seam>=0){d.zone=DT_SEAM;d.divider=seam;*out=d;return DT_OK;}
    int target=dt_pane_at(g,x,y);if(target<0)return DT_BAD;
    if(target==source)return DT_NOOP;
    DTRect r=g->pane[target];
    d.target=target;d.zone=dt_edge(r,x,y,dt_pane_band(dt_w(r),g->scale1000),dt_pane_band(dt_h(r),g->scale1000));
    *out=d;return DT_OK;
}
/* Prepare+preview exact candidate from immutable snapshot, refusing a drop
 * that would degrade current normal/compact fit. On any error out unchanged. */
static inline int dt_preview_drop(const DTTree *t,DTDrop d,DTRect area,int scale,DTPlan *out){
    if(!out)return DT_BAD;
    DTLayout current;int rc=dt_layout(t,area,scale,&current);
    if(rc!=DT_OK)return rc;
    if(current.fit==DT_REFLOW)return DT_NO_SPACE;
    DTPlan p={0};p.base=*t;
    rc=dt_dock(t,d,&p.next);if(rc!=DT_OK)return rc;
    rc=dt_layout(&p.next,area,scale,&p.geom);if(rc!=DT_OK)return rc;
    if(p.geom.fit>current.fit)return DT_NO_SPACE;
    *out=p;return DT_OK;
}
static inline int dt_preview_remove(const DTTree *t,int id,DTRect area,int scale,DTPlan *out){
    if(!out)return DT_BAD;
    DTPlan p={0};int rc=dt_remove(t,id,&p.next);if(rc!=DT_OK)return rc;p.base=*t;
    rc=dt_layout(&p.next,area,scale,&p.geom);if(rc!=DT_OK)return rc;
    *out=p;return DT_OK;
}
/* Explicit visibility choice, unlike a layout drag, may enter compact fit
 * when the user asks for more meters. All existing leaves remain visible.
 * Hiding the last meter is rejected. A failed candidate never writes out. */
static inline int dt_preview_toggle(const DTTree *t,int id,DTRect area,int scale,DTPlan *out){
    unsigned mask;
    if(!out||id<0||id>=DT_METERS||!dt_validate(t,0,&mask))return DT_BAD;
    if(mask&(1u<<id))return dt_preview_remove(t,id,area,scale,out);
    DTPlan p={0};p.base=*t;
    uint32_t fraction=(id==4)?150000u:(id==3)?250000u:DT_RATIO/(uint32_t)(dt_popcount(mask)+1);
    int rc=dt_dock(t,(DTDrop){id,-1,DT_ROOT_RIGHT,-1,fraction},&p.next);
    if(rc!=DT_OK)return rc;
    rc=dt_layout(&p.next,area,scale,&p.geom);if(rc!=DT_OK)return rc;
    *out=p;return DT_OK;
}

static inline int dt_preview_resize(const DTTree *t,int split_node,int absolute,DTRect area,int scale,
                                    DTPlan *out){
    if(!out)return DT_BAD;
    DTLayout old;int rc=dt_layout(t,area,scale,&old);if(rc!=DT_OK)return rc;
    if(old.fit==DT_REFLOW)return DT_NO_SPACE;
    const DTDivider *d=dt_divider(&old,split_node);
    if(!d)return DT_ABSENT;
    int v=dt_clamp(absolute,d->lo,d->hi);
    if(v==d->at)return DT_NOOP;
    DTPlan p={0};p.base=*t;p.next=*t;p.next.node[split_node].ratio=dt_ratio(v-d->origin,d->span);
    rc=dt_layout(&p.next,area,scale,&p.geom);if(rc!=DT_OK)return rc;
    *out=p;return DT_OK;
}
/* Caller must drop from unchanged base tree and same bounds/scale that were
 * displayed. If resize/DPI/toggle/another click occurred, rebuild preview.
 * Cancel discards the plan. Persistence is a separate host transaction. */
static inline int dt_commit(DTTree *current,const DTPlan *p){
    if(!current||!p||!dt_validate(&p->base,0,NULL)||!dt_validate(&p->next,p->geom.mask,NULL))return DT_BAD;
    if(!dt_equal(current,&p->base))return DT_STALE;
    *current=p->next;return DT_OK;
}
static inline int dt_commit_at(DTTree *current,const DTPlan *p,DTRect area,int scale){
    if(!p||!dt_valid_rect(area))return DT_BAD;
    if(!dt_same_rect(area,p->geom.area)||scale!=p->geom.scale1000)return DT_STALE;
    return dt_commit(current,p);
}

/* Equalize without flattening topology; same-axis runs get proportional slots. */
static inline int dt_axis_slots(const DTTree *t,int n,int kind){
    DTNode a=t->node[n];if(a.kind==DT_LEAF)return 1;
    int x=dt_axis_slots(t,a.a,kind),y=dt_axis_slots(t,a.b,kind);
    return a.kind==kind?x+y:dt_max(x,y);
}
static inline int dt_equalized(const DTTree *t,DTTree *out){
    if(!out||!dt_validate(t,0,NULL))return DT_BAD;
    DTTree q=*t;
    for(int i=0;i<q.count;i++)if(q.node[i].kind!=DT_LEAF){
        DTNode n=q.node[i];int x=dt_axis_slots(t,n.a,n.kind),y=dt_axis_slots(t,n.b,n.kind);
        q.node[i].ratio=dt_ratio(x,x+y);
    }
    *out=q;return DT_OK;
}

#endif /* CS01FLOW_DOCK_TREE_DRAFT_H */
