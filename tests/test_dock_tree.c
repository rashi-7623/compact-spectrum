#include "../dock_tree.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static unsigned checks=0,geometries=0,legacy_cases=0,edits=0,wire_roundtrips=0;
static unsigned fitcounts[4];
#define CK(x) do {checks++;if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)

static DTRect rect(int w,int h){return (DTRect){0,0,w,h};}
static void same(const DTTree *a,const DTTree *b){
    uint8_t x[DT_WIRE_BYTES],y[DT_WIRE_BYTES];
    CK(dt_encode(a,x)==DT_OK);CK(dt_encode(b,y)==DT_OK);CK(!memcmp(x,y,sizeof x));
}
static void geometry(const DTTree *t,DTRect a,int scale,int require_compact){
    unsigned mask=0;DTLayout g;
    CK(dt_validate(t,0,&mask));CK(dt_layout(t,a,scale,&g)==DT_OK);
    geometries++;fitcounts[g.fit]++;
    CK(g.mask==mask);CK(g.count==dt_popcount(mask));CK(g.divcount==(g.fit==DT_REFLOW?0:g.count-1));
    if(require_compact)CK(g.fit<=DT_COMPACT);
    int64_t sum=0;
    for(int i=0;i<DT_METERS;i++)if(mask&(1u<<i)){
        DTRect p=g.pane[i],v=g.plot[i];
        CK(dt_contains(a,p));CK(dt_contains(p,v));
        CK(dt_w(v)<=dt_maxw(i,scale));
        if(i==3)CK(dt_w(v)<=2*dt_h(p));
        if(g.fit==DT_NORMAL){CK(dt_w(p)>=dt_px(dt_normal_limit[i].w,scale));CK(dt_h(p)>=dt_px(dt_normal_limit[i].h,scale));}
        if(g.fit==DT_COMPACT){CK(dt_w(p)>=dt_compact_limit[i].w);CK(dt_h(p)>=dt_compact_limit[i].h);}
        for(int j=0;j<i;j++)if(mask&(1u<<j))CK(!dt_overlap(p,g.pane[j]));
        sum+=(int64_t)dt_w(p)*dt_h(p);
        int midx=p.l+dt_w(p)/2,midy=p.t+dt_h(p)/2;
        CK(dt_pane_at(&g,midx,midy)==i);
        if(require_compact){
            /* Every pane has a body point outside all divider hit strips
             * (Win32's top chrome/caption hit lanes are a separate test). */
            int ok=0;
            for(int y=p.t;y<p.b&&!ok;y++)for(int x=p.l;x<p.r&&!ok;x++)
                if(dt_pane_at(&g,x,y)==i&&dt_divider_at(&g,x,y)<0)ok=1;
            if(!ok)fprintf(stderr,"body fail id=%d area=%dx%d scale=%d pane=%d,%d,%d,%d fit=%d divs=%d\n",i,dt_w(a),dt_h(a),scale,p.l,p.t,p.r,p.b,g.fit,g.divcount); CK(ok);
        }
    }
    CK(sum==(int64_t)dt_w(a)*dt_h(a));
    CK(dt_pane_at(&g,a.r,a.t)==-1);CK(dt_pane_at(&g,a.l,a.b)==-1);
    for(int i=0;i<g.divcount;i++){
        DTDivider d=g.divider[i];CK(d.node<t->count);CK(t->node[d.node].kind==(d.axis?DT_Y:DT_X));
        CK(d.lo<=d.at&&d.at<=d.hi);CK(d.axis?d.hit.t<=d.at:d.hit.l<=d.at);
        if(require_compact&&dt_valid_rect(d.hit)){
            int reachable=0;
            for(int y=d.hit.t;y<d.hit.b&&!reachable;y++)for(int x=d.hit.l;x<d.hit.r&&!reachable;x++)
                if(dt_divider_at(&g,x,y)==d.node)reachable=1;
            CK(reachable);
        }
    }
}
static void wire(const DTTree *t){
    unsigned mask;DTTree q;uint8_t data[DT_WIRE_BYTES];
    CK(dt_validate(t,0,&mask));CK(dt_encode(t,data)==DT_OK);
    CK(dt_decode(data,sizeof data,mask,&q)==DT_OK);same(t,&q);wire_roundtrips++;
}
static int boundary(int pos,int axis,int size,int idx,int cnt,int low,int scale){
    int gap=dt_min(dt_px(axis?36:40,scale),size/(cnt+1));
    int hi=size-(cnt-idx)*gap;
    int value=pos?(pos*size+500)/1000:size*idx/cnt;
    return dt_max(low+gap,dt_min(hi,value));
}
/* Independent fixture transcription of frozen 3dead03 layout.h arrange().
 * Not linked to product or settings; positions are saved per-mille or zero. */
static void legacy_rects(const int *ids,int n,int shape,int scale,int custom,DTRect a,DTRect r[DT_METERS]){
    int w=dt_w(a),h=dt_h(a),count=n,across=shape==DT_ROW,down=shape==DT_COLUMN;
    if(count>1&&ids[count-1]==4&&!down){
        int gap=dt_min(dt_px(38,scale),w/(count+1));
        int edge=custom?(w*733+500)/1000:w-dt_px(46,scale);
        edge=dt_clamp(edge,(count-1)*gap,w-gap);
        r[4]=(DTRect){a.l+edge,a.t,a.l+w,a.t+h};count--;w=edge;
    }
    int rows=across?1:down?count:(count+1)/2;
    int i=0,y=0;
    for(int row=0;row<rows;row++){
        int cols=across?count:down?1:dt_min(2,count-i);
        int ratio=custom?dt_clamp(1000*(row+1)/rows+((row&1)?-37:41),1,999):0;
        int bot=row==rows-1?h:boundary(ratio,1,h,row+1,rows,y,scale);
        int x=0;
        for(int col=0;col<cols;col++){
            ratio=custom?dt_clamp(1000*(col+1)/cols+((col&1)?-33:27),1,999):0;
            int right=col==cols-1?w:boundary(ratio,0,w,col+1,cols,x,scale);
            r[ids[i++]]=(DTRect){a.l+x,a.t+y,a.l+right,a.t+bot};x=right;
        }y=bot;
    }
}
static const int ids8[]={0,1,2,3,5,6,7,4};
static const int sizes[][2]={{265,104},{600,104},{600,115},{600,127},{600,128},{800,104},{960,560},{1920,1080}};
static void legacy_tests(void){
    for(int n=1;n<=8;n++)for(int s=0;s<3;s++)for(int scale=1000;scale<=2000;scale+=500)
        for(int custom=0;custom<2;custom++)for(unsigned z=0;z<sizeof sizes/sizeof sizes[0];z++){
            DTRect a={-20,7,sizes[z][0]-20,sizes[z][1]+7},old[DT_METERS]={{0}},raw[DT_METERS];
            unsigned m=0;for(int i=0;i<n;i++)m|=1u<<ids8[i];
            legacy_rects(ids8,n,s,scale,custom,a,old);
            DTTree t;CK(dt_from_legacy_rects(old,m,a,s,ids8[n-1]==4,&t)==DT_OK);
            CK(dt_raw_rects(&t,a,raw)==DT_OK);
            for(int i=0;i<n;i++)CK(dt_same_rect(old[ids8[i]],raw[ids8[i]]));
            legacy_cases++;geometry(&t,a,scale,1);wire(&t);
        }
    /* Reject overlapping, missing and wrong-mask old boxes without replacing. */
    DTTree t,old;CK(dt_one(0,&t)==DT_OK);old=t;
    DTRect r[8]={{0,0,80,100},{40,0,100,100}};
    CK(dt_from_legacy_rects(r,3,rect(100,100),DT_ROW,0,&t)==DT_BAD);same(&t,&old);
    r[0].r=30;
    CK(dt_from_legacy_rects(r,3,rect(100,100),DT_ROW,0,&t)==DT_BAD);same(&t,&old);
}
static DTTree five(void){
    int id[]={0,3,5,1,2};DTRect a=rect(1200,720),old[DT_METERS]={{0}};
    unsigned mask=0;for(int i=0;i<5;i++)mask|=1u<<id[i];
    legacy_rects(id,5,DT_TILES,1000,0,a,old);
    DTTree t;CK(dt_from_legacy_rects(old,mask,a,DT_TILES,0,&t)==DT_OK);return t;
}
static int seam_with_leaves(const DTTree *t,int a,int b){
    int x=dt_find(t,a),y=dt_find(t,b);
    for(int i=0;i<t->count;i++)if(t->node[i].kind==DT_X&&t->node[i].a==x&&t->node[i].b==y)return i;
    return -1;
}
static void edit_tests(void){
    DTRect a=rect(1200,720);
    DTTree orig=five(),now=orig;DTPlan p;
    CK(dt_preview_drop(&now,(DTDrop){2,0,DT_ZONE_RIGHT,-1,0},a,1000,&p)==DT_OK);
    same(&now,&orig); /* preview / cancel */
    DTRect spectrum=p.geom.pane[0],heat=p.geom.pane[2],stereo=p.geom.pane[3];
    CK(spectrum.r==heat.l&&spectrum.t==heat.t&&spectrum.b==heat.b&&heat.r==stereo.l);
    CK(dt_commit(&now,&p)==DT_OK);edits++;geometry(&now,a,1000,1);wire(&now);
    CK(dt_commit(&now,&p)==DT_STALE);
    /* True between insertion keeps source after left, before right. */
    int seam=seam_with_leaves(&orig,0,3);CK(seam>=0);
    CK(dt_preview_drop(&orig,(DTDrop){2,-1,DT_SEAM,seam,0},a,1000,&p)==DT_OK);
    CK(p.geom.pane[0].r==p.geom.pane[2].l&&p.geom.pane[2].r==p.geom.pane[3].l);
    CK(p.geom.pane[0].t==p.geom.pane[2].t&&p.geom.pane[0].b==p.geom.pane[2].b);
    /* Source on one side of disappearing seam: reject, no global mutation. */
    DTTree unmodified=orig,out=orig;
    CK(dt_dock(&orig,(DTDrop){0,-1,DT_SEAM,seam,0},&out)==DT_BAD);same(&out,&orig);same(&orig,&unmodified);
    for(int zone=DT_ZONE_LEFT;zone<=DT_ROOT_BOTTOM;zone++){
        DTTree t=orig;
        CK(dt_preview_drop(&t,(DTDrop){2,0,zone,-1,400000},a,1000,&p)==DT_OK);
        same(&t,&orig);CK(dt_commit(&t,&p)==DT_OK);edits++;
        DTRect r=p.geom.pane[2],v=p.geom.pane[0];
        if(zone==DT_ZONE_LEFT)CK(r.r==v.l&&r.t==v.t);
        if(zone==DT_ZONE_RIGHT)CK(v.r==r.l&&r.t==v.t);
        if(zone==DT_ZONE_TOP)CK(r.b==v.t&&r.l==v.l);
        if(zone==DT_ZONE_BOTTOM)CK(v.b==r.t&&r.l==v.l);
        if(zone==DT_ROOT_LEFT)CK(r.l==a.l&&r.t==a.t&&r.b==a.b);
        if(zone==DT_ROOT_RIGHT)CK(r.r==a.r&&r.t==a.t&&r.b==a.b);
        if(zone==DT_ROOT_TOP)CK(r.t==a.t&&r.l==a.l&&r.r==a.r);
        if(zone==DT_ROOT_BOTTOM)CK(r.b==a.b&&r.l==a.l&&r.r==a.r);
        geometry(&t,a,1000,1);wire(&t);
    }
    CK(dt_preview_drop(&orig,(DTDrop){0,2,DT_ZONE_CENTER,-1,0},a,1000,&p)==DT_OK);
    CK(dt_find(&p.next,2)==dt_find(&orig,0)&&dt_find(&p.next,0)==dt_find(&orig,2));
    CK(dt_dock(&orig,(DTDrop){0,0,DT_ZONE_CENTER,-1,0},&out)==DT_NOOP);same(&out,&orig);
    /* All 8 toggled and cap follows meter ID, not old slot. */
    DTTree t;CK(dt_one(0,&t)==DT_OK);
    for(int i=1;i<8;i++){
        CK(dt_preview_drop(&t,(DTDrop){i,-1,DT_ROOT_RIGHT,-1,200000},rect(3000,1200),1000,&p)==DT_OK);
        CK(dt_commit(&t,&p)==DT_OK);edits++;
    }
    wire(&t);
    for(unsigned z=0;z<sizeof sizes/sizeof sizes[0];z++)for(int scale=1000;scale<=2000;scale+=500)
        geometry(&t,rect(sizes[z][0],sizes[z][1]),scale,1);
    /* In pathological 1x8 topology the same tree refits temporarily; 1x7 fails. */
    DTLayout g;CK(dt_layout(&t,rect(1,8),2000,&g)==DT_OK);CK(g.fit==DT_REFLOW);geometry(&t,rect(1,8),2000,0);
    CK(dt_layout(&t,rect(1,7),2000,&g)==DT_NO_SPACE);
    CK(dt_preview_drop(&t,(DTDrop){4,0,DT_ZONE_LEFT,-1,0},rect(1,8),2000,&p)==DT_NO_SPACE);
    for(int i=7;i>0;i--){CK(dt_preview_remove(&t,i,a,1000,&p)==DT_OK);CK(dt_commit(&t,&p)==DT_OK);edits++;}
    CK(dt_remove(&t,0,&out)==DT_LAST);
    /* Refuse a nonessential drop when normal layout would become compact. */
    CK(dt_preview_drop(&t,(DTDrop){1,0,DT_ZONE_RIGHT,-1,0},rect(128,48),1000,&p)==DT_NO_SPACE);
    CK(dt_dock(&t,(DTDrop){4,0,DT_ZONE_RIGHT,-1,0},&out)==DT_OK);
    CK(dt_layout(&out,rect(1000,300),1000,&g)==DT_OK);
    CK(dt_w(g.pane[4])<=128&&dt_w(g.pane[0])>=872);
    /* Divider resize clamps to same geometry as preview; unrelated nodes unaffected. */
    t=orig;CK(dt_layout(&t,a,1000,&g)==DT_OK);
    int split=-1,at=0;
    for(int i=0;i<g.divcount;i++)if(g.divider[i].hi>g.divider[i].at){
        split=g.divider[i].node;at=g.divider[i].hi;break;
    }
    CK(split>=0);CK(dt_preview_resize(&t,split,at+20,a,1000,&p)==DT_OK);
    CK(dt_divider(&p.geom,split)->at==at);
    for(int i=0;i<t.count;i++)if(i!=split)CK(t.node[i].ratio==p.next.node[i].ratio);
    same(&t,&orig);CK(dt_commit(&t,&p)==DT_OK);wire(&t);
    CK(dt_equalized(&t,&out)==DT_OK);geometry(&out,a,1000,1);
    /* Pointer action pick: root, divider, center and invalid outside. */
    CK(dt_layout(&orig,a,1000,&g)==DT_OK);DTDrop d;
    CK(dt_pick_drop(&g,2,0,300,&d)==DT_OK&&d.zone==DT_ROOT_LEFT);
    const DTDivider *dv=dt_divider(&g,seam);CK(dv!=NULL);
    CK(dt_pick_drop(&g,2,dv->at,dv->hit.t+dt_h(dv->hit)/2,&d)==DT_OK&&d.zone==DT_SEAM);
    DTRect s=g.pane[0];CK(dt_pick_drop(&g,2,(s.l+s.r)/2,(s.t+s.b)/2,&d)==DT_OK&&d.zone==DT_ZONE_CENTER&&d.target==0);
    CK(dt_pick_drop(&g,2,-1,-1,&d)==DT_BAD);
}
static void malformed(void){
    DTTree a=five(),out=a,b;uint8_t data[DT_WIRE_BYTES],bad[DT_WIRE_BYTES];unsigned mask;
    CK(dt_validate(&a,0,&mask));CK(dt_encode(&a,data)==DT_OK);
    for(int i=0;i<6;i++){
        memcpy(bad,data,sizeof bad);
        if(i==0)bad[0]='X';if(i==1)bad[4]=16;if(i==2)bad[5]=255;
        if(i==3)bad[6]=1;if(i==4)bad[8+2]=0; /* root child self-loop */
        if(i==5)bad[DT_WIRE_BYTES-1]=1; /* unused record bytes */
        CK(dt_decode(bad,sizeof bad,mask,&out)==DT_BAD);same(&a,&out);
    }
    CK(dt_decode(data,sizeof data-1,mask,&out)==DT_BAD);same(&a,&out);
    CK(dt_decode(data,sizeof data,255,&out)==DT_BAD);same(&a,&out);
    b=a;b.node[0].ratio=0;CK(!dt_validate(&b,0,NULL));
    b=a;b.node[0].a=255;CK(!dt_validate(&b,0,NULL));
    b=a;b.node[0].b=b.node[0].a;CK(!dt_validate(&b,0,NULL));
    b=a;b.node[dt_find(&b,2)].meter=0;CK(!dt_validate(&b,0,NULL));
}
static uint32_t rnd=0xC501F10u;
static uint32_t rng(void){rnd=rnd*1664525u+1013904223u;return rnd;}
static void fuzz(void){
    DTTree t=five();DTRect a=rect(1600,900);
    for(int k=0;k<2400;k++){
        unsigned m;CK(dt_validate(&t,0,&m));
        uint8_t ids[8];int n=dt_order(&t,ids);int id=(int)(rng()%8);
        DTTree q=t;int rc;
        switch((rng()>>8)%5){
        case 0:rc=dt_remove(&t,id,&q);break;
        case 1:case 2:rc=dt_dock(&t,(DTDrop){id,ids[(rng()>>16)%(unsigned)n],DT_ZONE_LEFT+(int)((rng()>>12)%8),-1,150000u+(rng()%700001)},&q);break;
        case 3:rc=dt_dock(&t,(DTDrop){id,-1,DT_SEAM,(int)((rng()>>16)%t.count),0},&q);break;
        default:rc=dt_dock(&t,(DTDrop){id,ids[(rng()>>16)%(unsigned)n],DT_ZONE_CENTER,-1,0},&q);break;
        }
        if(rc==DT_OK){
            CK(dt_validate(&q,0,NULL));t=q;edits++;
        }else same(&t,&q);
        geometry(&t,rect(sizes[k%8][0],sizes[k%8][1]),1000+(k%3)*500,1);
        if(k%7==0)wire(&t);
        if(k%11==0){
            DTLayout g;CK(dt_layout(&t,a,1000,&g)==DT_OK);
            if(g.divcount){
                DTDivider d=g.divider[(rng()>>16)%g.divcount];DTPlan p;
                int at=d.lo+(int)(rng()%(unsigned)(d.hi-d.lo+1));
                int z=dt_preview_resize(&t,d.node,at,a,1000,&p);
                if(z==DT_OK){CK(dt_commit(&t,&p)==DT_OK);edits++;}
                else CK(z==DT_NOOP);
            }
        }
    }
}
static void tiny_toggle_and_stale(void){
    DTTree t;DTPlan p;DTLayout g;CK(dt_one(0,&t)==DT_OK);
    DTRect a=rect(265,104);
    for(int i=1;i<8;i++){
        unsigned m;CK(dt_validate(&t,0,&m));CK(dt_preview_toggle(&t,i,a,2000,&p)==DT_OK);
        DTTree unchanged=t;
        CK(dt_commit_at(&t,&p,rect(266,104),2000)==DT_STALE);same(&unchanged,&t);
        CK(dt_commit_at(&t,&p,a,1000)==DT_STALE);same(&unchanged,&t);
        CK(dt_commit_at(&t,&p,a,2000)==DT_OK);edits++;
        CK(dt_validate(&t,m|(1u<<i),NULL));geometry(&t,a,2000,1);
    }
    CK(dt_layout(&t,rect(8,8),2000,&g)==DT_OK);CK(g.fit==DT_PIXEL);
    geometry(&t,rect(8,8),2000,0);
    for(int i=7;i>0;i--){
        CK(dt_preview_toggle(&t,i,a,2000,&p)==DT_OK);
        CK(dt_commit_at(&t,&p,a,2000)==DT_OK);edits++;
    }
    CK(dt_preview_toggle(&t,0,a,2000,&p)==DT_LAST);
}
static void microbench(void){
    DTTree t;DTPlan p;DTLayout g;DTRect a=rect(960,560);
    CK(dt_one(0,&t)==DT_OK);
    for(int i=1;i<8;i++){CK(dt_preview_toggle(&t,i,a,1000,&p)==DT_OK);CK(dt_commit_at(&t,&p,a,1000)==DT_OK);}
    volatile unsigned checksum=0; const int n=50000;
    struct timespec start,end;timespec_get(&start,TIME_UTC);
    for(int i=0;i<n;i++){
        a.r=960+(i&1);
        if(dt_layout(&t,a,1000,&g)!=DT_OK)exit(2);
        checksum+=(unsigned)(g.pane[7].r+g.plot[4].l+g.divcount);
    }
    timespec_get(&end,TIME_UTC);
    double elapsed=(end.tv_sec-start.tv_sec)+1e-9*(end.tv_nsec-start.tv_nsec);
    printf("geometry microbench %d passes, elapsed %.6f s (%.3f us/pass), checksum %u\n",
           n,elapsed,elapsed*1e6/n,checksum);
}

int main(void){
    clock_t start=clock();legacy_tests();edit_tests();malformed();fuzz();tiny_toggle_and_stale();microbench();
    printf("PASS pure C11 dock geometry: %u checks, %u legacy exact conversions, %u layout passes, %u committed/structural edits, %u wire roundtrips\n",checks,legacy_cases,geometries,edits,wire_roundtrips);
    printf("fit normal=%u compact=%u pixel=%u reflow=%u; harness clock seconds=%.3f\n",
           fitcounts[0],fitcounts[1],fitcounts[2],fitcounts[3],(double)(clock()-start)/CLOCKS_PER_SEC);
    printf("No Win32 UI, audio, repository, profile file or Blood-store calls.\n");
    return 0;
}
