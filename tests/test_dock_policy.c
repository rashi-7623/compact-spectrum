#define main first_home_main
#include "test_dock_placement.c"
#undef main
#include "../dock_policy.h"
static DTLayout assisted(const DTVState *s,DTPPolicy p,DTRect a,int scale){
    DTVProjection proj;DTLayout g;
    CK(dtp_layout(s,p,a,scale,&proj,&g)==DT_OK);
    CK(dt_validate(&proj.visible,s->active,NULL));verify_geom(&g);
    return g;
}
static void policy_commit(DTVState *s,DTPPolicy *policy,const DTPPlan *plan,DTRect area,int scale){
    DTVState copy=*s;DTPPolicy p=*policy;
    CK(dtp_commit_at(&copy,&p,plan,rect(dt_w(area)+1,dt_h(area)),scale)==DT_STALE);
    CK(dtv_equal(&copy,s)&&dtp_same(p,*policy));
    CK(dtp_commit_at(s,policy,plan,area,scale)==DT_OK);
    DTLayout g=assisted(s,*policy,area,scale);same_geometry(&g,&plan->geom);
}
static void reboot(const DTVState *s,DTPPolicy p,DTVState *out,DTPPolicy *policy){
    uint8_t tree[DT_WIRE_BYTES],wire[DTP_WIRE_BYTES];
    CK(dtv_encode(s,tree)==DT_OK&&dtp_encode(s,p,wire)==DT_OK);
    CK(dtv_decode(tree,sizeof tree,s->active,out)==DT_OK);
    CK(dtp_decode(out,wire,sizeof wire,policy)==DT_OK);
    CK(dtv_equal(s,out)&&dtp_same(*policy,p));
}
static void known_fixture(void){
    const DTRect a=rect(1747,795);const int scale=800;
    DTVState pair=make_pair(4,0,1747,795,100);
    DTTree tree;CK(dtv_insert_home(&pair.canonical,dt_find(&pair.canonical,4),1,DT_X,1,750000,&tree)==DT_OK);
    DTVState s={tree,17};DTPPolicy policy={0,0};DTPPlan p;
    /* Visible RMS resized while Waveform is hidden: no manual mark on Wave. */
    DTLayout initial=assisted(&s,policy,a,scale);CK(dt_w(initial.pane[4])==100);
    CK(dtp_preview_resize(&s,policy,initial.divider[0].node,75,a,scale,&p)==DT_OK);
    policy_commit(&s,&policy,&p,a,scale);CK(!(policy.manual&(1u<<1)));
    DTLayout before=assisted(&s,policy,a,scale);CK(dt_w(before.pane[4])==75);
    DTTree original=s.canonical;
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);
    CK(dt_equal(&s.canonical,&p.tree.next.canonical));
    CK(p.nextPolicy.assist==(1u<<1)&&p.nextPolicy.manual==0);
    CK(dt_w(p.geom.plot[1])>=418&&dt_w(p.geom.plot[4])==75&&dt_w(p.geom.plot[0])>=418);
    CK(p.geom.fit==DT_NORMAL);
    policy_commit(&s,&policy,&p,a,scale);
    DTLayout enabled=assisted(&s,policy,a,scale);
    printf("known home: Wave %dx%d, RMS %dx%d, Spectrum %dx%d px; DTR2 ratios unchanged\n",
      dt_w(enabled.plot[1]),dt_h(enabled.plot[1]),dt_w(enabled.plot[4]),dt_h(enabled.plot[4]),dt_w(enabled.plot[0]),dt_h(enabled.plot[0]));
    DTVState hold=s;DTPPolicy held=policy;
    assisted(&s,policy,rect(265,104),2000);
    CK(dtv_equal(&s,&hold)&&dtp_same(policy,held));
    DTLayout expanded=assisted(&s,policy,a,scale);same_geometry(&enabled,&expanded);
    DTVState re;DTPPolicy rp;reboot(&s,policy,&re,&rp);
    DTLayout reloaded=assisted(&re,rp,a,scale);same_geometry(&enabled,&reloaded);
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    CK(policy.assist==0&&dt_equal(&original,&s.canonical));
    DTLayout off=assisted(&s,policy,a,scale);same_geometry(&before,&off);
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    DTLayout on=assisted(&s,policy,a,scale);same_geometry(&enabled,&on);
    /* Explicit inner divider of assisted branch: preserve its displayed
     * visible parent area, clear assist, protect the genuinely narrowed leaf. */
    DTVState nested=s;DTPPolicy np=policy;int inner=-1;
    for(int i=0;i<on.divcount;i++)if(on.divider[i].depth>0&&on.divider[i].axis==0)inner=on.divider[i].node;
    CK(inner>=0);
    CK(dtp_preview_resize(&nested,np,inner,399,a,scale,&p)==DT_OK);
    policy_commit(&nested,&np,&p,a,scale);
    DTLayout innerView=assisted(&nested,np,a,scale);
    CK(dt_w(innerView.plot[1])==399&&dt_w(innerView.plot[4])==94);
    CK((np.manual&(1u<<1))&&!(np.assist&(1u<<1)));
    reboot(&nested,np,&re,&rp);reloaded=assisted(&re,rp,a,scale);same_geometry(&innerView,&reloaded);
    /* Explicit resize outer divider to min: actual allowed normal 96px
     * subtree => Wave77 + RMS19. Explicit narrowing clears assist/protects. */
    CK(dtp_preview_resize(&s,policy,on.divider[0].node,96,a,scale,&p)==DT_OK);
    policy_commit(&s,&policy,&p,a,scale);
    CK(!(policy.assist&(1u<<1))&&(policy.manual&(1u<<1)));
    DTLayout manual=assisted(&s,policy,a,scale);CK(dt_w(manual.plot[1])==77);
    reboot(&s,policy,&re,&rp);reloaded=assisted(&re,rp,a,scale);same_geometry(&manual,&reloaded);
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    CK(policy.manual&(1u<<1));
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    DTLayout manualOn=assisted(&s,policy,a,scale);same_geometry(&manual,&manualOn);
}
static void manual_counterexample(void){
    const DTRect a=rect(1747,795);const int scale=800;DTPPlan p;
    DTVState s=make_pair(1,0,1747,795,600);DTPPolicy policy={0,0};
    DTLayout old=assisted(&s,policy,a,scale);
    CK(dtp_preview_resize(&s,policy,old.divider[0].node,77,a,scale,&p)==DT_OK);
    policy_commit(&s,&policy,&p,a,scale);
    DTLayout narrow=assisted(&s,policy,a,scale);CK(dt_w(narrow.plot[1])==77);
    CK(policy.manual==(1u<<1)&&policy.assist==0);
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    DTVState hidden=s;DTPPolicy saved=policy;
    CK(dtp_preview_toggle(&s,policy,1,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    DTLayout reselected=assisted(&s,policy,a,scale);same_geometry(&narrow,&reselected);
    /* Counterfactual auto-only cannot distinguish exact same DTR2 bytes:
     * clear manual mask and re-enable the same stored home. */
    DTPPolicy autoOnly=saved;autoOnly.manual=0;
    CK(dtp_preview_toggle(&hidden,autoOnly,1,a,scale,&p)==DT_OK);
    CK(p.nextPolicy.assist&(1u<<1)&&dt_w(p.geom.plot[1])>=436);
    printf("explicit Wave narrow: 77 -> OFF/ON protected %d px vs auto-only %d px\n",
       dt_w(reselected.plot[1]),dt_w(p.geom.plot[1]));
    DTVState re;DTPPolicy rp;reboot(&s,policy,&re,&rp);
    DTLayout again=assisted(&re,rp,a,scale);same_geometry(&narrow,&again);
    /* Another new meter ON/OFF does not erase manual flag or final geometry. */
    CK(dtp_preview_toggle(&s,policy,4,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    CK(policy.manual&(1u<<1));
    CK(dtp_preview_toggle(&s,policy,4,a,scale,&p)==DT_OK);policy_commit(&s,&policy,&p,a,scale);
    again=assisted(&s,policy,a,scale);same_geometry(&narrow,&again);
    /* Home relocation / equalize are explicit new size intentions. */
    DTVState moved=s;DTPPolicy movedPolicy=policy;
    CK(dtp_preview_drop(&moved,movedPolicy,(DTDrop){1,0,DT_ZONE_CENTER,-1,0},a,scale,&p)==DT_OK);
    policy_commit(&moved,&movedPolicy,&p,a,scale);CK(!(movedPolicy.manual&(1u<<1)));
    moved=s;movedPolicy=policy;
    CK(dtp_preview_equalize(&moved,movedPolicy,a,scale,&p)==DT_OK);
    policy_commit(&moved,&movedPolicy,&p,a,scale);CK(!(movedPolicy.manual&(1u<<1)));
    /* Legacy without DTP1 keeps current active layout unchanged. */
    DTLayout noPolicy=assisted(&s,(DTPPolicy){0,0},a,scale),raw=geom(&s,a,scale);
    same_geometry(&noPolicy,&raw);
    /* Widen explicit leaf beyond target, clear protection. */
    CK(dtp_preview_resize(&s,policy,again.divider[0].node,600,a,scale,&p)==DT_OK);
    policy_commit(&s,&policy,&p,a,scale);CK(!(policy.manual&(1u<<1)));
}
static void wire_invalid(void){
    DTVState s=make_pair(1,0,1747,795,77),q;
    DTPPolicy p={0,1u<<1},hold=p;uint8_t w[DTP_WIRE_BYTES],bad[DTP_WIRE_BYTES];
    CK(dtp_encode(&s,p,w)==DT_OK);
    CK(dtp_decode(&s,w,sizeof w,&hold)==DT_OK&&dtp_same(p,hold));
    for(int k=0;k<5;k++){
        memcpy(bad,w,sizeof bad);
        if(k==0)bad[3]='2';if(k==1)bad[6]=1;if(k==2)bad[5]=255;
        if(k==3)bad[10]^=1;if(k==4)bad[139]^=1;
        CK(dtp_decode(&s,bad,sizeof bad,&hold)==DT_BAD);CK(dtp_same(p,hold));
    }
    CK(dtp_decode(&s,w,sizeof w-1,&hold)==DT_BAD);CK(dtp_same(p,hold));
    CK(dtv_select(&s,1,&q)==DT_OK);
    CK(dtp_decode(&q,w,sizeof w,&hold)==DT_BAD);CK(dtp_same(p,hold));
    DTPPolicy wrong={1u<<4,0};CK(dtp_encode(&s,wrong,w)==DT_BAD);
    wrong=(DTPPolicy){1u<<1,1u<<1};CK(dtp_encode(&s,wrong,w)==DT_BAD);
    wrong=(DTPPolicy){0,1u<<7};CK(dtp_encode(&s,wrong,w)==DT_BAD);
    /* Distinct optional records for 12 synthetic slots. Actual store atomicity
     * belongs to native integration; verify paired binding consistency only. */
    DTVState slots[12];DTPPolicy policies[12];
    for(int k=0;k<12;k++){
        slots[k]=make_pair(1,0,1747,795,77+13*k);
        policies[k]=(DTPPolicy){(uint8_t)(k%2?1u<<1:0),(uint8_t)(k%2?0:1u<<1)};
        DTVState copy;DTPPolicy policy;reboot(&slots[k],policies[k],&copy,&policy);
        CK(dtv_equal(&slots[k],&copy)&&dtp_same(policies[k],policy));
        if(k){CK(dtp_encode(&slots[k],policies[k],w)==DT_OK);
            CK(dtp_decode(&slots[k-1],w,sizeof w,&hold)==DT_BAD);}
    }
}
static void stress_policy(void){
    const int dims[][2]={{265,104},{600,104},{800,104},{1747,795},{960,560},{600,128}};
    unsigned count=0;
    for(int k=0;k<40;k++){
        DTTree tree;CK(dt_one(k%8,&tree)==DT_OK);DTVState full;CK(dtv_from_tree(&tree,&full)==DT_OK);
        for(int j=1;j<8;j++){
            int id=(k+j)%8;DTTree t;
            CK(dtv_insert_home(&full.canonical,(int)(rng()%full.canonical.count),id,
                (rng()&1)?DT_X:DT_Y,(rng()>>12)&1,100000u+rng()%800001u,&t)==DT_OK);
            full.canonical=t;full.active|=1u<<id;
        }
        full.active=(uint8_t)((rng()&255)|1u);
        for(unsigned z=0;z<sizeof dims/sizeof dims[0];z++)for(int scale=800;scale<=2000;scale+=400){
            DTVState s=full;DTPPolicy p={0,0};DTRect a=rect(dims[z][0],dims[z][1]);
            DTLayout prior=assisted(&s,p,a,scale);
            int id=-1;for(int i=0;i<8;i++)if(!(s.active&(1u<<i))&&(dtp_flex_mask()&(1u<<i))){id=i;break;}
            if(id<0)continue;
            DTPPlan plan;CK(dtp_preview_toggle(&s,p,id,a,scale,&plan)==DT_OK);policy_commit(&s,&p,&plan,a,scale);
            CK(dt_equal(&s.canonical,&full.canonical));
            DTLayout current=assisted(&s,p,a,scale),raw=geom(&s,a,scale);
            CK(current.fit<=raw.fit);
            DTVState re;DTPPolicy rp;reboot(&s,p,&re,&rp);
            DTLayout loaded=assisted(&re,rp,a,scale);same_geometry(&current,&loaded);
            CK(dtp_preview_toggle(&s,p,id,a,scale,&plan)==DT_OK);policy_commit(&s,&p,&plan,a,scale);
            DTLayout after=assisted(&s,p,a,scale);same_geometry(&after,&prior);CK(!p.assist);
            count++;
        }
    }
    printf("policy 40-seed size/DPI conditional known-reveal cases: %u\n",count);
}
static void actual_edge_bands(void){
    DTRect a=rect(1747,795);int scale=800;
    int rootX=dt_root_band(dt_w(a),scale),rootY=dt_root_band(dt_h(a),scale);
    CK(rootY==22);CK(dt_edge(a,870,6,rootX,rootY)==DT_ZONE_TOP);
    CK(dt_edge(a,870,20,rootX,rootY)==DT_ZONE_TOP);
    CK(dt_edge(a,870,30,rootX,rootY)==DT_ZONE_CENTER);
    DTRect rms={0,0,75,795};int local=dt_pane_band(dt_w(rms),scale);
    CK(dt_w(rms)-2*local>=dt_w(rms)/2);
    CK(dt_edge(rms,37,300,local,dt_pane_band(dt_h(rms),scale))==DT_ZONE_CENTER);
    DTRect tiny=rect(265,104);CK(dt_root_band(dt_h(tiny),2000)==10);
    puts("actual drag-only edge bands: root y6/y20 top, y30 not top; narrow center retained (coordinate-only)");
}
int main(void){
    known_fixture();manual_counterexample();wire_invalid();stress_policy();actual_edge_bands();
    printf("PASS DTP1 %llu checks\n",(unsigned long long)checks);return 0;
}
