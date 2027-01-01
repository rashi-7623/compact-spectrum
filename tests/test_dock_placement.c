#include "../dock_visible.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static uint64_t checks,placements,orders,restores,wire_count,normal_count,compact_count;
#define CK(x) do {checks++;if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static DTRect rect(int w,int h){return (DTRect){0,0,w,h};}
static DTLayout geom(const DTVState *s,DTRect area,int scale){
    DTLayout g;DTVProjection p;
    CK(dtv_layout(s,area,scale,&p,&g)==DT_OK);
    CK(g.mask==s->active&&g.count==dt_popcount(s->active));
    return g;
}
static void same_geometry(const DTLayout *a,const DTLayout *b){
    CK(a->mask==b->mask&&a->count==b->count&&a->fit==b->fit&&a->divcount==b->divcount);
    for(int i=0;i<a->count;i++){
        int id=a->order[i];CK(b->order[i]==id);
        CK(dt_same_rect(a->pane[id],b->pane[id])&&dt_same_rect(a->plot[id],b->plot[id]));
    }
    for(int i=0;i<a->divcount;i++){
        DTDivider x=a->divider[i],y=b->divider[i];
        CK(x.node==y.node&&x.axis==y.axis&&x.at==y.at&&x.lo==y.lo&&x.hi==y.hi&&dt_same_rect(x.hit,y.hit));
    }
}
static void verify_geom(const DTLayout *g){
    int64_t area=0;
    for(int i=0;i<g->count;i++){
        int id=g->order[i];DTRect p=g->pane[id],v=g->plot[id];
        CK(dt_contains(g->area,p)&&dt_contains(p,v)&&dt_w(v)<=dt_maxw(id,g->scale1000));
        if(id==3)CK(dt_w(v)<=2*dt_h(p));
        if(g->fit==DT_NORMAL){
            CK(dt_w(v)>=dt_px(dt_normal_limit[id].w,g->scale1000));
            CK(dt_h(v)>=dt_px(dt_normal_limit[id].h,g->scale1000));
        }
        for(int j=0;j<i;j++)CK(!dt_overlap(p,g->pane[g->order[j]]));
        area+=(int64_t)dt_w(p)*dt_h(p);
    }
    CK(area==(int64_t)dt_w(g->area)*dt_h(g->area));
}
static int zero_normal_possible(const DTVState *s,int id,DTRect a,int scale){
    /* Independent topology oracle: every known canonical subtree wrapping,
     * both axes, one orientation and half ratio; feasibility is independent
     * of ratio/orientation for solver normal minima. Includes candidates
     * whose hidden ancestors would be invisible, to check the finite search. */
    for(int n=0;n<s->canonical.count;n++)for(int axis=DT_X;axis<=DT_Y;axis++){
        DTVState q=*s;DTTree t;
        if(dtv_insert_home(&s->canonical,n,id,axis,0,DT_RATIO/2,&t)!=DT_OK)continue;
        q.canonical=t;q.active|=1u<<id;
        DTLayout g;DTVProjection p;
        if(dtv_layout(&q,a,scale,&p,&g)==DT_OK&&g.fit==DT_NORMAL)return 1;
    }
    return 0;
}
static DTVState add_check(DTVState old,int id,DTRect a,int scale,int exact_oracle,int wire){
    DTLayout before=geom(&old,a,scale);DTVPlan p;
    CK(dtv_preview_toggle(&old,id,a,scale,&p)==DT_OK);
    DTVState q=old;CK(dtv_commit_at(&q,&p,a,scale)==DT_OK);placements++;
    DTLayout after=geom(&q,a,scale);same_geometry(&after,&p.geom);verify_geom(&after);
    if(after.fit==DT_NORMAL)normal_count++;
    else {
        compact_count++;
        if(exact_oracle)CK(!zero_normal_possible(&old,id,a,scale));
    }
    /* New canonical home is a purely reversible wrapper: excluding it
     * recovers old topology and original ratios, even with hidden leaves. */
    DTTree removed;CK(dt_remove(&q.canonical,id,&removed)==DT_OK);
    CK(dt_equal(&removed,&old.canonical));
    DTVState baseline;
    CK(dtv_select(&old,old.active|(1u<<id),&baseline)==DT_OK);
    DTLayout raw=geom(&baseline,a,scale);
    DTVPlacementScore selected=dtv_score_placement(&before,&after,id);
    DTVPlacementScore legacy=dtv_score_placement(&before,&raw,id);
    CK(selected.missing<=legacy.missing);
    if(selected.missing==legacy.missing)CK(selected.fit<=legacy.fit);
    DTVState restored=q;DTVPlan hidden;
    CK(dtv_preview_toggle(&restored,id,a,scale,&hidden)==DT_OK);
    CK(dtv_commit_at(&restored,&hidden,a,scale)==DT_OK);
    CK(dt_equal(&restored.canonical,&q.canonical));restores++;
    DTLayout off=geom(&restored,a,scale);same_geometry(&before,&off);
    CK(dtv_preview_toggle(&restored,id,a,scale,&hidden)==DT_OK);
    CK(dtv_commit_at(&restored,&hidden,a,scale)==DT_OK);CK(dtv_equal(&q,&restored));
    DTLayout on=geom(&restored,a,scale);same_geometry(&after,&on);
    if(wire){
        uint8_t w[DT_WIRE_BYTES];DTVState back;
        CK(dtv_encode(&q,w)==DT_OK&&dtv_decode(w,sizeof w,q.active,&back)==DT_OK);
        CK(dtv_equal(&q,&back));wire_count++;
    }
    return q;
}
static DTVState make_pair(int first,int second,int width,int height,int left){
    DTRect a=rect(width,height),rr[8]={{0}};
    rr[first]=(DTRect){0,0,left,height};rr[second]=(DTRect){left,0,width,height};
    DTTree tree;DTVState st;
    CK(dt_from_legacy_rects(rr,(1u<<first)|(1u<<second),a,DT_ROW,second==4,&tree)==DT_OK);
    CK(dtv_from_tree(&tree,&st)==DT_OK);
    return st;
}
static void observed_fixture(void){
    DTRect a=rect(1747,795);int scale=800;
    DTVState pair=make_pair(4,0,1747,795,75);
    DTLayout before=geom(&pair,a,scale);CK(dt_w(before.pane[4])==75);
    DTVState old;CK(dtv_select(&pair,19,&old)==DT_OK);
    DTLayout g=geom(&old,a,scale);
    printf("unknown old root-right: Wave %d, RMS %d, Spectrum %d px\n",dt_w(g.pane[1]),dt_w(g.pane[4]),dt_w(g.pane[0]));
    DTVState added=add_check(pair,1,a,scale,1,1);
    DTLayout n=geom(&added,a,scale);
    printf("unknown new home: Wave %dx%d, RMS %dx%d, Spectrum %dx%d px\n",
       dt_w(n.plot[1]),dt_h(n.plot[1]),dt_w(n.plot[4]),dt_h(n.plot[4]),dt_w(n.plot[0]),dt_h(n.plot[0]));
    CK(dt_w(n.plot[1])>=418&&dt_w(n.plot[4])==75&&n.fit==DT_NORMAL);
    /* A representative known-home topology reproduces narrow branch
     * behavior. Fixture, not claimed as exact pre-operation saved C2UIR tree. */
    DTTree known_tree;int idx=dt_find(&pair.canonical,4);
    CK(dtv_insert_home(&pair.canonical,idx,1,DT_X,1,750000,&known_tree)==DT_OK);
    DTVState known={known_tree,17};DTLayout kb=geom(&known,a,scale);
    CK(dt_w(kb.pane[4])==75);
    DTVPlan p;CK(dtv_preview_toggle(&known,1,a,scale,&p)==DT_OK);
    CK(dt_equal(&known.canonical,&p.next.canonical));
    printf("known existing home (unassisted): Wave %d, RMS %d, Spectrum %d px, fit %d\n",
       dt_w(p.geom.pane[1]),dt_w(p.geom.pane[4]),dt_w(p.geom.pane[0]),p.geom.fit);
    CK(dt_w(p.geom.pane[1])<120);
}
static void permute(DTVState state,DTRect a,int scale){
    if(state.active==255){orders++;return;}
    for(int id=0;id<8;id++)if(!(state.active&(1u<<id))){
        DTVState q=add_check(state,id,a,scale,0,0);permute(q,a,scale);
    }
}
static unsigned rng_state=0xC201F10u;
static unsigned rng(void){rng_state=rng_state*1664525u+1013904223u;return rng_state;}
static void seeds(void){
    const int dims[][2]={{265,104},{600,104},{800,104},{1747,795},{960,560},{600,128}};
    for(int s=0;s<40;s++){
        DTTree t;DTVState q;
        int first=s%8;CK(dt_one(first,&t)==DT_OK);CK(dtv_from_tree(&t,&q)==DT_OK);
        int reserved=(first+1+s%7)%8;
        for(int k=0;k<8;k++){
            int id=(first+k)%8;if(id==first||id==reserved)continue;
            DTTree next;int target=(int)(rng()%q.canonical.count);
            CK(dtv_insert_home(&q.canonical,target,id,(rng()&1)?DT_X:DT_Y,(rng()>>12)&1,
                100000u+rng()%800001u,&next)==DT_OK);
            q.canonical=next;q.active|=1u<<id;
        }
        unsigned mask;CK(dt_validate(&q.canonical,0,&mask));
        CK(mask==(255u&~(1u<<reserved)));
        q.active=(uint8_t)((rng()&mask)|(1u<<first));
        for(unsigned z=0;z<sizeof dims/sizeof dims[0];z++)for(int scale=800;scale<=2000;scale+=400){
            DTRect a=rect(dims[z][0],dims[z][1]);
            DTVState result=add_check(q,reserved,a,scale,1,1);
            DTLayout before=geom(&result,a,scale);
            DTLayout small=geom(&result,rect(265,104),2000);verify_geom(&small);
            DTLayout after=geom(&result,a,scale);same_geometry(&before,&after);
        }
    }
}
int main(int argc,char **argv){
    (void)argv;
    observed_fixture();seeds();
    printf("fixtures/seeds PASS: %llu placements / %llu restores / %llu wire\n",
      (unsigned long long)placements,(unsigned long long)restores,(unsigned long long)wire_count);
    fflush(stdout);
    if(argc>1){
        /* Exhaust all 8! addition orders, sharing identical ordered prefixes.
         * Each step runs actual native preview/commit + off/on + restore checks. */
        for(int id=0;id<8;id++){
            DTTree t;DTVState q;CK(dt_one(id,&t)==DT_OK);CK(dtv_from_tree(&t,&q)==DT_OK);
            permute(q,rect(1747,795),800);
        }
        CK(orders==40320);
    }
    printf("PASS C2R placements %llu, full orders %llu, exact restores %llu, normal %llu non-normal %llu, checks %llu\n",
       (unsigned long long)placements,(unsigned long long)orders,(unsigned long long)restores,
       (unsigned long long)normal_count,(unsigned long long)compact_count,(unsigned long long)checks);
    return 0;
}
