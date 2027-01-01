/* Pure C11 test; never calls Win32, launches a window, or touches an app profile. */
#include "../desktop_policy.h"
#include <stdio.h>
#include <stdlib.h>
static unsigned checks;
#define CHECK(expr) do { ++checks; if(!(expr)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#expr); exit(1); } } while(0)

static E1Node node(E1Id id,E1Id parent,enum E1Class c,uint32_t pid,uint32_t style,uint32_t z,E1Rect bounds) {
    E1Node n={0}; n.id=id; n.parent=parent; n.identity=id+1000;
    n.kind=c; n.pid=pid; n.tid=pid+20; n.session=1; n.dpi=96; n.style=style; n.z=z;
    n.bounds=bounds; n.visible=true; n.uncloaked=true; n.pmv2=true; n.same_desktop=true; return n;
}
static E1Snapshot host(void) {
    E1Snapshot s={0};
    s.monitor=(E1Rect){0,0,1920,1080};
    s.work=(E1Rect){0,0,1920,1032};
    s.target=s.work;
    s.root_client_screen=s.monitor;
    s.root=node(1,0,E1_PROGMAN,7908,E1_NOREDIRECTION,0,s.monitor);
    s.icons=node(2,1,E1_DEFVIEW,7908,E1_CHILD|E1_LAYERED,0,s.monitor);
    s.list=node(3,2,E1_LISTVIEW,7908,E1_CHILD,0,s.monitor);
    s.worker=node(4,1,E1_WORKERW,7908,E1_CHILD,1,s.monitor);
    s.shell_generation=1; s.process_id=5000; s.session=1; s.monitor_count=1; s.monitor_dpi=96; s.direct_count=2;
    s.complete=s.stable=s.explorer_identity=s.current_desktop=s.dpi_match=s.no_competitor=
    s.recovery_ready=s.no_child_input=s.main_unmodified=true;
    return s;
}
static E1Snapshot child(E1Snapshot s,E1Id ticket,bool visible) {
    s.child=node(5,1,E1_RENDER,s.process_id,E1_CHILD|E1_LAYERED|E1_TRANSPARENT|E1_NOACTIVATE,1,s.target);
    s.child.visible=visible; s.direct_count=3; s.worker.z=2; s.child_ticket=ticket; return s;
}
static E1Snapshot translated(E1Snapshot h,int32_t x,int32_t y) {
    E1Rect *rs[]={&h.monitor,&h.work,&h.target,&h.root_client_screen,&h.root.bounds,
        &h.icons.bounds,&h.list.bounds,&h.worker.bounds};
    for(unsigned i=0;i<sizeof(rs)/sizeof(rs[0]);i++){rs[i]->l+=x;rs[i]->r+=x;rs[i]->t+=y;rs[i]->b+=y;}
    return h;
}
static E1Result emit(E1State *s,E1EventKind k,uint64_t t,const E1Snapshot *p,bool ok) {
    E1Event e={0}; e.kind=k; e.ticket=s->ticket; e.now_ms=t; e.snapshot=p; e.ok=ok;
    return e1_step(s,e);
}
static E1Result ack(E1State *s,uint64_t t,bool gone,bool restored) {
    E1Event e={0}; e.kind=E1_RESTORED; e.ticket=s->ticket; e.now_ms=t;
    e.ok=true; e.child_absent=gone; e.window_restored=restored;
    return e1_step(s,e);
}
static void recovery(E1State *s,E1Result r,E1Reason reason) {
    uint32_t mask=E1_STOP_PRESENT|E1_CANCEL_PENDING|E1_HIDE_OWN|E1_DESTROY_OWN|
        E1_RESTORE_WINDOW|E1_RELEASE_HOTKEY|E1_CLEAR_REQUEST;
    CHECK(s->phase==E1_RECOVERING); CHECK(s->reason==reason); CHECK((r.actions&mask)==mask);
    CHECK(!(r.actions&(E1_SHOW_OWN|E1_REPORT_ACTIVE|E1_CREATE_HIDDEN)));
    CHECK((r.actions&E1_REPORT_ERROR)!=(reason==E1_USER_UNLOCK?E1_REPORT_ERROR:0u));
}
static void topology(void) {
    E1Snapshot h=host(),x;
    CHECK(e1_host(&h,false)==E1_OK); CHECK(e1_host(NULL,false)==E1_BAD_SNAPSHOT);
#define BAD(change,code) do { x=h; change; CHECK(e1_host(&x,false)==code); } while(0)
    BAD(x.complete=false,E1_BAD_SNAPSHOT); BAD(x.stable=false,E1_BAD_SNAPSHOT);
    BAD(x.shell_generation=0,E1_BAD_SNAPSHOT); BAD(x.recovery_ready=false,E1_RECOVERY_MISSING);
    BAD(x.main_unmodified=false,E1_RECOVERY_MISSING); BAD(x.current_desktop=false,E1_WRONG_SESSION);
    BAD(x.root.session=2,E1_WRONG_SESSION); BAD(x.root.same_desktop=false,E1_WRONG_SESSION);
    BAD(x.explorer_identity=false,E1_WRONG_SHELL); BAD(x.root.pid=x.process_id,E1_WRONG_SHELL);
    BAD(x.root.kind=E1_WORKERW,E1_WRONG_SHELL); BAD(x.root.style=0,E1_WRONG_SHELL);
    BAD(x.root.parent=90,E1_WRONG_SHELL); BAD(x.monitor_count=2,E1_MONITOR_UNPROVEN);
    BAD(x.monitor_count=0,E1_MONITOR_UNPROVEN); BAD(x.dpi_match=false,E1_DPI_MISMATCH);
    BAD(x.icons.pmv2=false,E1_DPI_MISMATCH); BAD(x.worker.dpi=144,E1_DPI_MISMATCH);
    BAD(x.list.dpi=0,E1_DPI_MISMATCH); BAD(x.no_competitor=false,E1_COMPETING_HOST);
    BAD(x.worker.pid=5,E1_BAD_ROLE); BAD(x.worker.parent=0,E1_BAD_ROLE);
    BAD(x.icons.parent=4,E1_BAD_ROLE); BAD(x.icons.style=E1_CHILD,E1_BAD_ROLE);
    BAD(x.list.parent=1,E1_BAD_ROLE); BAD(x.list.id=x.worker.id,E1_BAD_ROLE);
    BAD(x.worker.style|=E1_POPUP,E1_BAD_ROLE); BAD(x.icons.style|=E1_TOPMOST,E1_BAD_ROLE);
    BAD(x.worker.kind=E1_UNKNOWN,E1_BAD_ROLE); BAD(x.worker.identity=0,E1_BAD_ROLE);
    BAD(x.root.visible=false,E1_BAD_VISIBILITY); BAD(x.worker.visible=false,E1_BAD_VISIBILITY);
    BAD(x.icons.uncloaked=false,E1_BAD_VISIBILITY); BAD(x.list.visible=false,E1_BAD_VISIBILITY);
    BAD(x.target=((E1Rect){0,0,1920,1080}),E1_BAD_BOUNDS);
    BAD(x.worker.bounds.r=136,E1_BAD_BOUNDS); BAD(x.worker.bounds.b=39,E1_BAD_BOUNDS);
    BAD(x.target.r=0,E1_BAD_BOUNDS); BAD(x.work.r=1930,E1_BAD_BOUNDS);
    BAD(x.target.l=-1,E1_BAD_BOUNDS); BAD(x.root_client_screen.r=1200,E1_BAD_BOUNDS);
    BAD(x.direct_count=3,E1_BAD_Z); BAD(x.icons.z=1,E1_BAD_Z); BAD(x.worker.z=0,E1_BAD_Z);
    BAD(x.child.id=55,E1_BAD_CHILD); BAD(x.child_ticket=1,E1_BAD_CHILD);
#undef BAD
    x=translated(h,-1920,-500); CHECK(e1_host(&x,false)==E1_OK);
    x.target.l+=10; x.target.r-=10; x.target.t+=15; x.target.b-=15; CHECK(e1_host(&x,false)==E1_OK);
    E1Snapshot c=child(h,1,false);
    CHECK(e1_child(&h,&c,1,false)==E1_OK);
    CHECK(e1_child(&h,&c,1,true)==E1_BAD_VISIBILITY);
    CHECK(e1_child(&h,&c,0,false)==E1_BAD_CHILD);
#define BADCH(change,code) do { x=c; change; CHECK(e1_child(&h,&x,1,false)==code); } while(0)
    BADCH(x.child_ticket=2,E1_BAD_CHILD);
    BADCH(x.child.pid=7908,E1_BAD_CHILD);
    BADCH(x.child.parent=4,E1_BAD_CHILD);
    BADCH(x.child.session=2,E1_BAD_CHILD);
    BADCH(x.child.kind=E1_PROGMAN,E1_BAD_CHILD);
    BADCH(x.child.id=x.icons.id,E1_BAD_CHILD);
    BADCH(x.child.pmv2=false,E1_DPI_MISMATCH);
    BADCH(x.child.style&=~E1_LAYERED,E1_BAD_CHILD_STYLE);
    BADCH(x.child.style|=E1_POPUP,E1_BAD_CHILD_STYLE);
    BADCH(x.child.style|=E1_TOPMOST,E1_BAD_CHILD_STYLE);
    BADCH(x.child.style|=E1_APPWINDOW,E1_BAD_CHILD_STYLE);
    BADCH(x.child.style|=E1_NOREDIRECTION,E1_BAD_CHILD_STYLE);
    BADCH(x.child.style&=~E1_TRANSPARENT,E1_BAD_CHILD_STYLE);
    BADCH(x.child.style&=~E1_NOACTIVATE,E1_BAD_CHILD_STYLE);
    BADCH(x.child.bounds.b++,E1_BAD_BOUNDS);
    BADCH(x.child.z=2,E1_BAD_Z);
    BADCH(x.child.visible=true,E1_BAD_VISIBILITY);
    BADCH(x.child.uncloaked=false,E1_BAD_VISIBILITY);
    BADCH(x.no_child_input=false,E1_BAD_INPUT);
    BADCH(x.shell_generation++,E1_HOST_CHANGED);
    BADCH(x.root.identity++,E1_HOST_CHANGED);
    BADCH(x.worker.identity++,E1_HOST_CHANGED);
    BADCH(x.root.tid++,E1_HOST_CHANGED);
    BADCH(x.worker.style|=E1_LAYERED,E1_HOST_CHANGED);
    BADCH(x.target.r--,E1_HOST_CHANGED);
    BADCH(x.work.b--,E1_BAD_BOUNDS);
#undef BADCH
    c.child.visible=true; CHECK(e1_child(&h,&c,1,true)==E1_OK);
    /* 100/150/200% synthetic matches, never allowed mixed-DPI. */
    const unsigned ds[]={96,144,192};
    for(unsigned i=0;i<3;i++) {
        x=h; x.monitor_dpi=x.root.dpi=x.icons.dpi=x.list.dpi=x.worker.dpi=ds[i];
        CHECK(e1_host(&x,false)==E1_OK);
        E1Snapshot y=child(x,7,false); y.child.dpi=ds[i];
        CHECK(e1_child(&x,&y,7,false)==E1_OK);
        y.child.dpi=ds[(i+1)%3]; CHECK(e1_child(&x,&y,7,false)==E1_DPI_MISMATCH);
    }
}
static E1State enter_to(E1Phase phase,uint64_t now) {
    E1Snapshot h=host(); E1State s=e1_init();
    if(phase==E1_WINDOW) return s;
    CHECK(emit(&s,E1_ENTER,now,NULL,true).actions==E1_QUERY_HOST); CHECK(s.phase==E1_PROBING);
    if(phase==E1_PROBING) return s;
    CHECK(emit(&s,E1_HOST_RESULT,now+1,&h,true).actions==E1_CREATE_HIDDEN); CHECK(s.phase==E1_CREATING);
    if(phase==E1_CREATING) return s;
    CHECK(emit(&s,E1_CREATED,now+2,NULL,true).actions==E1_QUERY_HIDDEN); CHECK(s.phase==E1_VERIFY_HIDDEN);
    if(phase==E1_VERIFY_HIDDEN) return s;
    E1Snapshot c=child(h,s.ticket,false);
    CHECK(emit(&s,E1_HIDDEN_RESULT,now+3,&c,true).actions==E1_SHOW_OWN); CHECK(s.phase==E1_SHOW_PENDING);
    if(phase==E1_SHOW_PENDING) return s;
    c.child.visible=true;
    CHECK(emit(&s,E1_SHOWN_RESULT,now+4,&c,true).actions==E1_REPORT_ACTIVE); CHECK(s.phase==E1_BEHIND);
    if(phase==E1_BEHIND) return s;
    CHECK(emit(&s,E1_REVALIDATE,now+5,NULL,true).actions==(E1_STOP_PRESENT|E1_HIDE_OWN|E1_QUERY_HIDDEN));
    CHECK(s.phase==E1_PAUSED_CHECK); return s;
}
static void normal_and_revalidation(void) {
    E1State s=enter_to(E1_BEHIND,100);
    E1Snapshot h=host(),c=child(h,s.ticket,true);
    CHECK(emit(&s,E1_WATCH_RESULT,500,&c,true).actions==E1_NONE);
    CHECK(s.deadline==1500); CHECK(s.phase==E1_BEHIND);
    CHECK(emit(&s,E1_REVALIDATE,600,NULL,true).actions==(E1_STOP_PRESENT|E1_HIDE_OWN|E1_QUERY_HIDDEN));
    c.child.visible=false;
    CHECK(emit(&s,E1_HIDDEN_RESULT,650,&c,true).actions==E1_SHOW_OWN);
    CHECK(s.phase==E1_SHOW_PENDING);
    c.child.visible=true;
    CHECK(emit(&s,E1_SHOWN_RESULT,700,&c,true).actions==E1_REPORT_ACTIVE);
    CHECK(s.phase==E1_BEHIND);
    recovery(&s,emit(&s,E1_UNLOCK,750,NULL,true),E1_USER_UNLOCK);
    CHECK(ack(&s,800,true,true).actions==E1_NONE); CHECK(s.phase==E1_WINDOW);
    CHECK(emit(&s,E1_ENTER,900,NULL,true).actions==E1_QUERY_HOST); CHECK(s.ticket==2);
    uint64_t d=s.deadline;
    E1Event stale={E1_CREATED,1,901,NULL,true,false,false};
    CHECK(e1_step(&s,stale).actions==E1_DISCARD_STALE_OWN);
    CHECK(s.phase==E1_PROBING && s.deadline==d);
    stale.kind=E1_HIDDEN_RESULT; CHECK(e1_step(&s,stale).actions==E1_NONE);
    CHECK(s.phase==E1_PROBING && s.deadline==d);
}
static void fault_paths(void) {
    E1State s; E1Snapshot h=host(),snp;
    const E1Phase phases[]={E1_PROBING,E1_CREATING,E1_VERIFY_HIDDEN,E1_SHOW_PENDING,E1_BEHIND,E1_PAUSED_CHECK};
    for(unsigned i=0;i<sizeof(phases)/sizeof(phases[0]);i++) {
        s=enter_to(phases[i],0);
        recovery(&s,emit(&s,E1_TIMER,s.deadline,NULL,true),E1_TIMEOUT);
        CHECK(ack(&s,s.deadline-1,true,true).actions==E1_NONE); CHECK(s.phase==E1_WINDOW);
        s=enter_to(phases[i],0);
        recovery(&s,emit(&s,E1_SHELL_RESET,20,NULL,true),E1_SHELL_CHANGED);
        CHECK(ack(&s,21,true,true).actions==E1_NONE); CHECK(s.phase==E1_WINDOW);
        s=enter_to(phases[i],0);
        recovery(&s,emit(&s,E1_FAIL,20,NULL,false),E1_ADAPTER_ERROR);
        CHECK(ack(&s,21,true,true).actions==E1_NONE); CHECK(s.phase==E1_WINDOW);
        s=enter_to(phases[i],0);
        recovery(&s,emit(&s,E1_UNLOCK,20,NULL,true),E1_USER_UNLOCK);
        CHECK(ack(&s,21,true,true).actions==E1_NONE); CHECK(s.phase==E1_WINDOW);
    }
    s=enter_to(E1_PROBING,0); h.no_competitor=false;
    recovery(&s,emit(&s,E1_HOST_RESULT,2,&h,true),E1_COMPETING_HOST);
    CHECK(ack(&s,3,true,true).actions==E1_NONE);
    s=enter_to(E1_VERIFY_HIDDEN,0); snp=child(host(),s.ticket,false); snp.child.visible=true;
    recovery(&s,emit(&s,E1_HIDDEN_RESULT,5,&snp,true),E1_BAD_VISIBILITY);
    CHECK(ack(&s,6,true,true).actions==E1_NONE);
    s=enter_to(E1_SHOW_PENDING,0); snp=child(host(),s.ticket,true); snp.child.identity++;
    recovery(&s,emit(&s,E1_SHOWN_RESULT,5,&snp,true),E1_BAD_CHILD);
    CHECK(ack(&s,6,true,true).actions==E1_NONE);
    s=enter_to(E1_BEHIND,0); snp=child(host(),s.ticket,true); snp.worker.z=1;
    recovery(&s,emit(&s,E1_WATCH_RESULT,5,&snp,true),E1_BAD_Z);
    CHECK(ack(&s,6,true,true).actions==E1_NONE);
    s=enter_to(E1_PAUSED_CHECK,0); snp=child(host(),s.ticket,false); snp.worker.visible=false;
    recovery(&s,emit(&s,E1_HIDDEN_RESULT,6,&snp,true),E1_BAD_VISIBILITY);
    CHECK(ack(&s,7,true,true).actions==E1_NONE);
    s=enter_to(E1_PAUSED_CHECK,0); snp=child(host(),s.ticket,false); snp.shell_generation++;
    recovery(&s,emit(&s,E1_HIDDEN_RESULT,6,&snp,true),E1_HOST_CHANGED);
    CHECK(ack(&s,7,true,true).actions==E1_NONE);
    s=enter_to(E1_PAUSED_CHECK,0); snp=child(host(),s.ticket,false); snp.child.identity++;
    recovery(&s,emit(&s,E1_HIDDEN_RESULT,6,&snp,true),E1_BAD_CHILD);
    CHECK(ack(&s,7,true,true).actions==E1_NONE);
    /* Deadline is not refreshed by partial or stale replies. */
    s=enter_to(E1_PROBING,0); uint64_t d=s.deadline;
    CHECK(emit(&s,E1_SHOWN_RESULT,4,NULL,true).actions==E1_NONE); CHECK(s.deadline==d);
    recovery(&s,emit(&s,E1_TIMER,d,NULL,true),E1_TIMEOUT);
    CHECK(emit(&s,E1_CREATED,d+1,NULL,true).actions==E1_DISCARD_STALE_OWN);
    CHECK(ack(&s,d+2,false,true).actions&E1_REPORT_ERROR);
    CHECK(s.phase==E1_BLOCKED && s.reason==E1_RESTORE_UNPROVEN);
    CHECK(emit(&s,E1_ENTER,d+3,NULL,true).actions==E1_NONE);
    s=enter_to(E1_BEHIND,0); recovery(&s,emit(&s,E1_UNLOCK,5,NULL,true),E1_USER_UNLOCK);
    CHECK(ack(&s,s.deadline,true,true).actions&E1_REPORT_ERROR);
    CHECK(s.phase==E1_BLOCKED);
    s=enter_to(E1_BEHIND,0); recovery(&s,emit(&s,E1_UNLOCK,5,NULL,true),E1_USER_UNLOCK);
    CHECK(ack(&s,6,true,false).actions&E1_REPORT_ERROR); CHECK(s.phase==E1_BLOCKED);
    s=e1_init(); s.ticket=UINT64_MAX;
    CHECK(emit(&s,E1_ENTER,0,NULL,true).actions==E1_REPORT_ERROR); CHECK(s.phase==E1_BLOCKED);
}
int main(void) {
    topology(); normal_and_revalidation(); fault_paths();
    printf("E1 pure topology/state checks: %u PASS\n",checks); return 0;
}
