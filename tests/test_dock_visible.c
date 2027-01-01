/* C1R runs the exact previous C1 test source, then additional state tests. */
#define main c1_main
#include "test_dock_tree.c"
#undef main
#include "../dock_visible.h"

static unsigned rounds=0, projections=0, state_wire=0, state_edits=0, dock_ok=0,dock_reject=0;
static unsigned dock_zone[10]={0};
static void state_same(const DTVState *a,const DTVState *b){
    uint8_t x[DT_WIRE_BYTES],y[DT_WIRE_BYTES];
    CK(dtv_equal(a,b));CK(dtv_encode(a,x)==DT_OK);CK(dtv_encode(b,y)==DT_OK);
    CK(!memcmp(x,y,sizeof x));
}
static void state_geom_same(const DTLayout *a,const DTLayout *b){
    CK(dt_same_rect(a->area,b->area)&&a->scale1000==b->scale1000&&
       a->mask==b->mask&&a->count==b->count&&a->fit==b->fit&&a->divcount==b->divcount);
    for(int i=0;i<a->count;i++){
        CK(a->order[i]==b->order[i]);int id=a->order[i];
        CK(dt_same_rect(a->pane[id],b->pane[id]));CK(dt_same_rect(a->plot[id],b->plot[id]));
    }
    for(int i=0;i<a->divcount;i++){
        DTDivider x=a->divider[i],y=b->divider[i];
        CK(x.node==y.node&&x.axis==y.axis&&x.at==y.at&&x.lo==y.lo&&x.hi==y.hi&&
           x.origin==y.origin&&x.span==y.span&&x.depth==y.depth&&dt_same_rect(x.hit,y.hit));
    }
}
static DTLayout layout_state(const DTVState *s,DTRect r,int scale,int strict){
    DTVProjection p;DTLayout g;
    CK(dtv_layout(s,r,scale,&p,&g)==DT_OK);projections++;
    CK(dt_validate(&p.visible,s->active,NULL));CK(g.mask==s->active);
    for(int i=0;i<p.visible.count;i++){
        int c=p.to_canonical[i];CK(c<s->canonical.count);
        DTNode x=p.visible.node[i],y=s->canonical.node[c];
        CK(x.kind==y.kind&&x.meter==y.meter&&x.ratio==y.ratio);
    }
    for(int i=p.visible.count;i<DT_NODES;i++)CK(p.to_canonical[i]==255);
    geometry(&p.visible,r,scale,strict);
    return g;
}
static void state_roundtrip(const DTVState *s){
    uint8_t wire[DT_WIRE_BYTES];DTVState q;
    CK(dtv_encode(s,wire)==DT_OK);CK(!memcmp(wire,"DTR2",4)&&wire[6]==s->active&&!wire[7]);
    CK(dtv_decode(wire,sizeof wire,s->active,&q)==DT_OK);state_same(s,&q);state_wire++;
}
static void state_commit(DTVState *s,const DTVPlan *p,DTRect r,int scale){
    DTVState before=*s;CK(dtv_commit_at(s,p,r,scale)==DT_OK);state_edits++;
    CK(dtv_validate(s,0,NULL));CK(dtv_equal(s,&p->next));
    DTLayout g=layout_state(s,r,scale,1);state_geom_same(&g,&p->geom);
    if(!dtv_equal(s,&before))CK(dtv_commit_at(s,p,r,scale)==DT_STALE);
}
static DTTree pair_tree(int a,int b,int width,int left){
    DTTree t;DTRect rr[8]={{0}};
    rr[a]=(DTRect){0,0,left,300};rr[b]=(DTRect){left,0,width,300};
    CK(dt_from_legacy_rects(rr,(1u<<a)|(1u<<b),rect(width,300),DT_ROW,b==4,&t)==DT_OK);
    return t;
}
static void i2_fixture(void){
    DTRect a=rect(1746,300);int scale=1000;
    /* A visible flexible pair can really have divider x430. Use the measured
     * coordinate without pretending the old RMS pane exceeds the new cap. */
    DTTree t=pair_tree(0,2,1746,430);DTVState s,initial;
    DTVPlan plan;CK(dtv_from_tree(&t,&s)==DT_OK);initial=s;
    DTLayout before=layout_state(&s,a,scale,1);
    CK(before.divider[0].at==430);
    CK(dtv_preview_toggle(&s,1,a,scale,&plan)==DT_OK);
    state_same(&s,&initial);state_commit(&s,&plan,a,scale);
    DTTree known=s.canonical;
    CK(dtv_preview_toggle(&s,1,a,scale,&plan)==DT_OK);
    state_commit(&s,&plan,a,scale);same(&known,&s.canonical);
    DTLayout after=layout_state(&s,a,scale,1);state_geom_same(&before,&after);
    CK(after.divider[0].at==430);
    /* First-added member stays latent in DTR2 and restores its own placement. */
    state_roundtrip(&s);
    CK(dtv_preview_toggle(&s,1,a,scale,&plan)==DT_OK);state_commit(&s,&plan,a,scale);
    same(&known,&s.canonical);
    DTLayout with_three=layout_state(&s,a,scale,1);
    CK(dtv_preview_toggle(&s,0,a,scale,&plan)==DT_OK);state_commit(&s,&plan,a,scale);
    CK(dtv_preview_toggle(&s,0,a,scale,&plan)==DT_OK);state_commit(&s,&plan,a,scale);
    DTLayout again=layout_state(&s,a,scale,1);state_geom_same(&with_three,&again);
    printf("I2 flexible divider: %d -> +meter -> -meter -> %d px; re-show original leaf exact\n",
           before.divider[0].at,after.divider[0].at);
    /* Real RMS + Spectrum migration: raw x430 preserved. Effective cap
     * changes layout intentionally; known hide/show does not change that
     * new effective geometry or the original stored split proportion. */
    t=pair_tree(4,0,1746,430);CK(dtv_from_tree(&t,&s)==DT_OK);initial=s;
    DTRect raw[8];CK(dt_raw_rects(&s.canonical,a,raw)==DT_OK&&raw[4].r==430);
    before=layout_state(&s,a,scale,1);CK(dt_w(before.pane[4])==128);
    CK(dtv_preview_toggle(&s,1,a,scale,&plan)==DT_OK);state_commit(&s,&plan,a,scale);
    CK(dtv_preview_toggle(&s,1,a,scale,&plan)==DT_OK);state_commit(&s,&plan,a,scale);
    after=layout_state(&s,a,scale,1);state_geom_same(&before,&after);
    DTVProjection p;CK(dtv_project(&s,&p)==DT_OK);
    CK(dt_raw_rects(&p.visible,a,raw)==DT_OK&&raw[4].r==430);
    DTVState pair=s;CK(dtv_preview_drop(&s,(DTDrop){4,0,DT_ZONE_CENTER,-1,0},a,scale,&plan)==DT_OK);
    state_same(&s,&pair);int preview_rms=dt_w(plan.geom.pane[4]);
    CK(preview_rms==128&&plan.geom.pane[4].r==1746);
    state_commit(&s,&plan,a,scale);
    CK(dtv_preview_drop(&s,(DTDrop){4,0,DT_ZONE_CENTER,-1,0},a,scale,&plan)==DT_OK);
    state_commit(&s,&plan,a,scale);state_same(&s,&pair);
    again=layout_state(&s,a,scale,1);state_geom_same(&before,&again);
    printf("I2 RMS fixture: stored raw x430; capped RMS left %d -> +meter/-meter %d -> swap right %d -> back %d\n",
      dt_w(before.pane[4]),dt_w(after.pane[4]),preview_rms,dt_w(again.pane[4]));
    /* Confirm the previous visible-only toggle loses a pre-existing home. */
    DTTree old=pair_tree(0,2,1746,430),q=old;DTPlan oldplan;
    CK(dt_preview_toggle(&q,0,a,scale,&oldplan)==DT_OK);CK(dt_commit(&q,&oldplan)==DT_OK);
    CK(dt_preview_toggle(&q,0,a,scale,&oldplan)==DT_OK);CK(dt_commit(&q,&oldplan)==DT_OK);
    CK(!dt_equal(&q,&old));
}
static DTVState full_state(int variant){
    DTTree t,q;
    CK(dt_one(variant,&t)==DT_OK);
    for(int k=1;k<8;k++){
        int id=(k+variant)%8, prev=(id+7)%8;
        int zone=variant==0?DT_ROOT_RIGHT:variant==1?((k&1)?DT_ROOT_BOTTOM:DT_ROOT_RIGHT):
                 ((k&1)?DT_ZONE_BOTTOM:DT_ZONE_LEFT);
        CK(dt_dock(&t,(DTDrop){id,prev,zone,-1,180000u+(unsigned)k*65000u},&q)==DT_OK);
        t=q;
    }
    DTVState s;CK(dtv_from_tree(&t,&s)==DT_OK);CK(s.active==255);return s;
}
static void all_masks(void){
    const int dim[][2]={{265,104},{600,104},{600,115},{600,127},{600,128},{800,104},{960,560},{1920,1080}};
    for(int v=0;v<3;v++){
        DTVState saved=full_state(v);
        /* Every nonempty mask, every named viewport and DPI. No state write
         * as a side effect of layout/size fitting. Return to all eight exactly. */
        for(int m=1;m<=255;m++){
            DTVState s=saved;
            if(m!=255)CK(dtv_select(&saved,(unsigned)m,&s)==DT_OK);
            CK(s.active==m);same(&s.canonical,&saved.canonical);
            for(unsigned z=0;z<sizeof dim/sizeof dim[0];z++)for(int scale=1000;scale<=2000;scale+=500){
                DTRect r=rect(dim[z][0],dim[z][1]);DTVState hold=s;
                layout_state(&s,r,scale,1);state_same(&s,&hold);
                DTVState returned=s;
                if(m!=255)CK(dtv_select(&s,255,&returned)==DT_OK);
                state_same(&returned,&saved);
                /* Exact geometry reconstruction independently of current viewport. */
                DTVProjection p1,p2;DTLayout g1,g2;
                CK(dtv_layout(&returned,r,scale,&p1,&g1)==DT_OK);
                CK(dtv_layout(&saved,r,scale,&p2,&g2)==DT_OK);
                state_geom_same(&g1,&g2);rounds++;
            }
            state_roundtrip(&s);
        }
    }
    DTVState s=full_state(0),hold=s;
    DTLayout large=layout_state(&s,rect(1920,1080),1000,1);
    layout_state(&s,rect(265,104),2000,1);layout_state(&s,rect(1,8),2000,0);
    state_same(&s,&hold);
    DTVProjection p;DTLayout g;
    CK(dtv_layout(&s,rect(1,7),2000,&p,&g)==DT_NO_SPACE);state_same(&s,&hold);
    DTLayout restored=layout_state(&s,rect(1920,1080),1000,1);state_geom_same(&large,&restored);
    CK(dtv_select(&s,0,&hold)==DT_LAST);state_same(&s,&hold);
}
static void toggle_every_mask(void){
    DTRect r=rect(600,104);DTVPlan p;
    unsigned loops=0;
    for(int v=0;v<3;v++){
        DTVState full=full_state(v);
        for(unsigned mask=1;mask<=255;mask++){
            DTVState s=full;
            if(mask!=255)CK(dtv_select(&full,mask,&s)==DT_OK);
            DTVState orig=s;DTVProjection proj;DTLayout before,after;
            CK(dtv_layout(&s,r,2000,&proj,&before)==DT_OK);
            for(int id=0;id<8;id++){
                if((mask^(1u<<id))==0)continue;
                CK(dtv_preview_toggle(&s,id,r,2000,&p)==DT_OK);
                CK(dtv_commit_at(&s,&p,r,2000)==DT_OK);
                same(&orig.canonical,&s.canonical);
                CK(dtv_preview_toggle(&s,id,r,2000,&p)==DT_OK);
                CK(dtv_commit_at(&s,&p,r,2000)==DT_OK);
                state_same(&s,&orig);
                CK(dtv_layout(&s,r,2000,&proj,&after)==DT_OK);state_geom_same(&before,&after);
                loops++;
            }
        }
    }
    printf("all-mask explicit toggle + reverse: %u exact same-set returns at 600x104 / 200%% numeric DPI\n",loops);
}
static void mapped_seam(void){
    DTRect r=rect(1600,900);
    DTTree t=pair_tree(0,2,1746,430),q;
    CK(dt_dock(&t,(DTDrop){1,-1,DT_ROOT_BOTTOM,-1,350000},&q)==DT_OK);
    CK(dt_dock(&q,(DTDrop){5,-1,DT_ROOT_LEFT,-1,180000},&t)==DT_OK);
    DTVState s;CK(dtv_from_tree(&t,&s)==DT_OK);
    CK(dtv_select(&s,7,&s)==DT_OK); /* 5 hidden, 0/1/2 visible */
    DTVProjection p;DTLayout g;
    CK(dtv_layout(&s,r,1000,&p,&g)==DT_OK);
    int seam=seam_with_leaves(&p.visible,0,2);
    CK(seam>=0&&seam!=p.to_canonical[seam]);
    uint32_t hidden_root=s.canonical.node[s.canonical.root].ratio;
    DTVPlan plan;CK(dtv_preview_drop(&s,(DTDrop){1,-1,DT_SEAM,seam,0},r,1000,&plan)==DT_OK);
    state_commit(&s,&plan,r,1000);
    CK(s.canonical.node[s.canonical.root].ratio==hidden_root&&dt_find(&s.canonical,5)>=0);
    CK(s.active==7);CK(s.canonical.node[s.canonical.node[s.canonical.root].a].meter==5);
    CK(dtv_preview_toggle(&s,5,r,1000,&plan)==DT_OK);
    state_commit(&s,&plan,r,1000);
}

static void map_resize(void){
    DTRect a=rect(1600,900);DTTree t=pair_tree(0,2,1746,430),next;
    CK(dt_dock(&t,(DTDrop){1,2,DT_ZONE_BOTTOM,-1,350000},&next)==DT_OK);
    DTVState s,orig;CK(dtv_from_tree(&next,&s)==DT_OK);
    CK(dtv_select(&s,6,&orig)==DT_OK);s=orig;
    DTVProjection p;DTLayout g;
    CK(dtv_layout(&s,a,1000,&p,&g)==DT_OK);
    CK(p.visible.count==3&&g.divcount==1);
    int i=g.divider[0].node,c=p.to_canonical[i];
    CK(i==0&&c!=0&&s.canonical.node[c].kind==DT_Y);
    DTVPlan edit;int at=g.divider[0].at+40;
    CK(dtv_preview_resize(&s,i,at,a,1000,&edit)==DT_OK);
    state_same(&s,&orig);CK(dt_divider(&edit.geom,i)->at==at);
    for(int k=0;k<s.canonical.count;k++)
        CK((s.canonical.node[k].ratio==edit.next.canonical.node[k].ratio)==(k!=c));
    CK(dtv_commit_at(&s,&edit,rect(1601,900),1000)==DT_STALE);state_same(&s,&orig);
    CK(dtv_commit_at(&s,&edit,a,1500)==DT_STALE);state_same(&s,&orig);
    state_commit(&s,&edit,a,1000);
    DTVState q;
    CK(dtv_select(&s,7,&q)==DT_OK);
    CK(q.canonical.node[0].ratio==orig.canonical.node[0].ratio);
    layout_state(&q,a,1000,1);
    /* Equalize only represented split; no hidden ancestor write. */
    CK(dtv_preview_equalize(&s,a,1000,&edit)==DT_OK);
    CK(edit.next.canonical.node[0].ratio==s.canonical.node[0].ratio);
    CK(edit.next.canonical.node[c].ratio==500000u);
    state_commit(&s,&edit,a,1000);
}
static void width_caps(void){
    DTRect r=rect(1200,104);int scale=1000;
    DTTree t=pair_tree(3,0,1200,600);DTVState s;CK(dtv_from_tree(&t,&s)==DT_OK);
    DTLayout g=layout_state(&s,r,scale,1);
    CK(dt_w(g.pane[3])==208&&dt_w(g.plot[3])==208&&dt_w(g.pane[0])==992);
    /* Both capped and no flexible sibling: total tiling is preserved, plot
     * never expands beyond cap, blank cell space is intentional. */
    t=pair_tree(3,4,1200,600);CK(dtv_from_tree(&t,&s)==DT_OK);
    g=layout_state(&s,r,scale,1);CK(dt_w(g.plot[3])<=208&&dt_w(g.plot[4])<=128);
    CK(dt_w(g.pane[3])+dt_w(g.pane[4])==1200);
    /* All-capped vertical subtree gets height-aware cap when next to flexible.
     * Spectrum receives the surplus, not oversized scope cell. */
    t=pair_tree(3,0,1200,600);DTTree q;
    CK(dt_dock(&t,(DTDrop){4,3,DT_ZONE_BOTTOM,-1,500000},&q)==DT_OK);
    CK(dtv_from_tree(&q,&s)==DT_OK);g=layout_state(&s,r,scale,1);
    CK(dt_w(g.pane[3])<=128&&dt_w(g.pane[4])<=128&&dt_w(g.pane[0])>=1072);
}
static void wire_and_failures(void){
    DTVState s=full_state(1),hidden,hold;
    CK(dtv_select(&s,5,&hidden)==DT_OK);hold=hidden;
    uint8_t data[DT_WIRE_BYTES],bad[DT_WIRE_BYTES];
    CK(dtv_encode(&hidden,data)==DT_OK);
    for(int k=0;k<5;k++){
        memcpy(bad,data,sizeof bad);
        if(k==0)bad[6]=0; if(k==1)bad[7]=1; if(k==2)bad[0]='X';
        if(k==3)bad[8+2]=0; if(k==4)bad[4]=16;
        CK(dtv_decode(bad,sizeof bad,0,&hold)==DT_BAD);state_same(&hold,&hidden);
    }
    CK(dtv_decode(data,sizeof data,255,&hold)==DT_BAD);state_same(&hold,&hidden);
    CK(dtv_decode(data,sizeof data-1,5,&hold)==DT_BAD);state_same(&hold,&hidden);
    DTTree pair=pair_tree(0,2,1200,430);
    CK(dt_encode(&pair,data)==DT_OK);CK(dtv_decode(data,sizeof data,5,&hold)==DT_OK);
    CK(hold.active==5);same(&hold.canonical,&pair);
    CK(dtv_encode(&hold,data)==DT_OK);
    memcpy(bad,data,sizeof bad);bad[6]=1u<<7;
    DTVState unchanged=hold;CK(dtv_decode(bad,sizeof bad,0,&hold)==DT_BAD);state_same(&hold,&unchanged);
    /* Stale after visibility change, even when original canonical unchanged. */
    DTVPlan p;DTRect r=rect(1200,720);
    CK(dtv_preview_toggle(&s,1,r,1000,&p)==DT_OK);
    CK(dtv_select(&s,3,&hold)==DT_OK);
    unchanged=hold;CK(dtv_commit_at(&hold,&p,r,1000)==DT_STALE);state_same(&hold,&unchanged);
    CK(dtv_preview_select(&s,0,r,1000,&p)==DT_LAST);
    CK(dtv_preview_select(&s,255,r,1000,&p)==DT_NOOP);
    CK(dtv_preview_drop(&hidden,(DTDrop){1,0,DT_ZONE_CENTER,-1,0},r,1000,&p)==DT_BAD);
    /* Last-visible replacement is a single valid selection, not last-off. */
    CK(dtv_select(&s,1,&hold)==DT_OK);
    CK(dtv_select(&hold,2,&hold)==DT_OK&&hold.active==2);same(&hold.canonical,&s.canonical);
}
static void mixed_ops(void){
    DTVState s=full_state(2);DTRect a=rect(1600,900);
    for(int k=0;k<2000;k++){
        DTVState before=s;DTVProjection p;DTLayout g;
        CK(dtv_layout(&s,a,1000,&p,&g)==DT_OK);
        DTVPlan edit;int rc=DT_NOOP;int action=rng()%5,zone=-1;
        if(action==0)rc=dtv_preview_select(&s,1u+rng()%255u,a,1000,&edit);
        else if(action==1){
            if(g.divcount){
                DTDivider d=g.divider[(rng()>>12)%g.divcount];
                rc=dtv_preview_resize(&s,d.node,d.lo+(int)(rng()%(unsigned)(d.hi-d.lo+1)),a,1000,&edit);
            }
        }else if(action==2)rc=dtv_preview_equalize(&s,a,1000,&edit);
        else if(g.count>=2){
            int fi=(rng()>>12)%g.count,ti=(rng()>>16)%g.count; if(fi==ti)ti=(ti+1)%g.count; int from=g.order[fi],to=g.order[ti];
            zone=(int)((rng()>>16)%10);
            int seam=g.divcount?g.divider[(rng()>>16)%g.divcount].node:-1;
            rc=dtv_preview_drop(&s,(DTDrop){from,to,zone,seam,0},a,1000,&edit);
        }
        state_same(&s,&before);
        if(rc==DT_OK){
            state_commit(&s,&edit,a,1000);
            if(zone>=0){dock_ok++;dock_zone[zone]++;}
            if(action==0)same(&s.canonical,&before.canonical);
        }else if(zone>=0)dock_reject++;
        if(k%7==0)state_roundtrip(&s);
        if(k%11==0){
            DTLayout orig=layout_state(&s,a,1000,1);
            layout_state(&s,rect(265,104),2000,1);
            DTLayout restored=layout_state(&s,a,1000,1);state_geom_same(&orig,&restored);
        }
    }
    CK(dock_ok>70);
    for(int i=0;i<10;i++)CK(dock_zone[i]>0);
}
int main(void){
    int prev=c1_main();if(prev)return prev;
    unsigned start=checks;
    i2_fixture();all_masks();toggle_every_mask();mapped_seam();map_resize();width_caps();wire_and_failures();mixed_ops();
    printf("PASS C1R %u additional assertions, %u exact return rounds, %u projected geometry passes, %u DTR2 roundtrips, %u commits\n",
           checks-start,rounds,projections,state_wire,state_edits);
    printf("mixed docking accepted %u rejected %u; accepted by zone center/left/right/top/bottom/rootL/R/T/B/seam:",dock_ok,dock_reject);
    for(int i=0;i<10;i++)printf(" %u",dock_zone[i]);printf("\n");
    return 0;
}
