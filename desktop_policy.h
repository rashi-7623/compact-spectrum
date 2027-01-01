/* E1 draft: pure C11, no OS calls. Conservative raised-desktop capability check.
 * Every field is supplied by a read-only Win32 adapter; unknown is false.
 * This code is not an attachment implementation or real UI proof. */
#ifndef E1_DESKTOP_POLICY_H
#define E1_DESKTOP_POLICY_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef uint64_t E1Id;
typedef struct { int32_t l,t,r,b; } E1Rect;
enum E1Class { E1_UNKNOWN, E1_PROGMAN, E1_DEFVIEW, E1_LISTVIEW, E1_WORKERW, E1_RENDER };
enum E1Style {
    E1_CHILD=1u<<0, E1_POPUP=1u<<1, E1_LAYERED=1u<<2,
    E1_TRANSPARENT=1u<<3, E1_NOACTIVATE=1u<<4,
    E1_TOPMOST=1u<<5, E1_APPWINDOW=1u<<6, E1_NOREDIRECTION=1u<<7
};
typedef struct {
    E1Id id, parent, identity; /* identity is adapter observation/creation stamp, not HWND alone */
    uint32_t pid, tid, session, dpi, style, z;
    enum E1Class kind;
    E1Rect bounds;
    bool visible, uncloaked, pmv2, same_desktop;
} E1Node;
typedef struct {
    E1Node root, icons, list, worker, child;
    E1Rect root_client_screen, monitor, work, target;
    E1Id shell_generation, child_ticket;
    uint32_t process_id, session, monitor_count, monitor_dpi, direct_count;
    bool complete, stable, explorer_identity, current_desktop, dpi_match;
    bool no_competitor, recovery_ready, no_child_input, main_unmodified;
} E1Snapshot;
typedef enum {
    E1_OK, E1_BAD_SNAPSHOT, E1_RECOVERY_MISSING, E1_WRONG_SESSION,
    E1_WRONG_SHELL, E1_DPI_MISMATCH, E1_MONITOR_UNPROVEN, E1_BAD_BOUNDS,
    E1_BAD_ROLE, E1_BAD_Z, E1_COMPETING_HOST, E1_HOST_CHANGED,
    E1_BAD_CHILD, E1_BAD_CHILD_STYLE, E1_BAD_VISIBILITY, E1_BAD_INPUT,
    E1_TIMEOUT, E1_ADAPTER_ERROR, E1_USER_UNLOCK, E1_SHELL_CHANGED,
    E1_RESTORE_UNPROVEN
} E1Reason;
static inline bool e1_rect(E1Rect r) { return r.r>r.l && r.b>r.t; }
static inline bool e1_eq_rect(E1Rect a,E1Rect b) {
    return a.l==b.l && a.t==b.t && a.r==b.r && a.b==b.b;
}
static inline bool e1_contains(E1Rect a,E1Rect b) {
    return e1_rect(a)&&e1_rect(b)&&a.l<=b.l&&a.t<=b.t&&a.r>=b.r&&a.b>=b.b;
}
static inline bool e1_has(E1Node n,uint32_t bits) { return (n.style&bits)==bits; }
static inline bool e1_identity(E1Node n) { return n.id && n.identity && n.pid && n.tid; }
static inline bool e1_same(E1Node a,E1Node b) {
    return a.id==b.id && a.identity==b.identity && a.parent==b.parent &&
        a.pid==b.pid && a.tid==b.tid && a.session==b.session && a.kind==b.kind;
}
static inline bool e1_node_session(E1Node n,uint32_t session) {
    return e1_identity(n)&&n.session==session&&n.same_desktop;
}
static inline bool e1_shell_node(E1Node n,const E1Snapshot *s) {
    return e1_node_session(n,s->session)&&n.pid==s->root.pid;
}
static inline bool e1_dpi(E1Node n,const E1Snapshot *s) {
    return n.pmv2 && n.dpi!=0 && n.dpi==s->monitor_dpi;
}
static inline bool e1_showable(E1Node n) { return n.visible && n.uncloaked; }

/* This first implementation accepts only exactly two known direct shell children
 * (or those two plus our one render child). Reject older/more complex topologies. */
static inline E1Reason e1_host(const E1Snapshot *s,bool attached) {
    if(!s || !s->complete || !s->stable || !s->shell_generation) return E1_BAD_SNAPSHOT;
    if(!s->recovery_ready || !s->main_unmodified) return E1_RECOVERY_MISSING;
    if(!s->current_desktop || !s->session || !s->process_id ||
       !e1_node_session(s->root,s->session)) return E1_WRONG_SESSION;
    if(!s->explorer_identity || s->root.pid==s->process_id ||
       s->root.kind!=E1_PROGMAN || s->root.parent ||
       !e1_has(s->root,E1_NOREDIRECTION) || (s->root.style&E1_CHILD)) return E1_WRONG_SHELL;
    if(s->monitor_count!=1) return E1_MONITOR_UNPROVEN;
    if(!s->dpi_match || !e1_dpi(s->root,s) || !e1_dpi(s->icons,s) ||
       !e1_dpi(s->list,s) || !e1_dpi(s->worker,s)) return E1_DPI_MISMATCH;
    if(!s->no_competitor) return E1_COMPETING_HOST;
    if(!e1_shell_node(s->icons,s) || !e1_shell_node(s->list,s) || !e1_shell_node(s->worker,s) ||
       s->icons.kind!=E1_DEFVIEW || s->list.kind!=E1_LISTVIEW || s->worker.kind!=E1_WORKERW ||
       s->icons.parent!=s->root.id || s->worker.parent!=s->root.id ||
       s->list.parent!=s->icons.id || !e1_has(s->icons,E1_CHILD|E1_LAYERED) ||
       !e1_has(s->list,E1_CHILD) || !e1_has(s->worker,E1_CHILD) ||
       ((s->icons.style|s->list.style|s->worker.style)&(E1_POPUP|E1_TOPMOST|E1_APPWINDOW)) ||
       s->root.id==s->icons.id || s->root.id==s->worker.id ||
       s->root.id==s->list.id || s->icons.id==s->worker.id ||
       s->icons.id==s->list.id || s->worker.id==s->list.id) return E1_BAD_ROLE;
    if(!e1_showable(s->root)||!e1_showable(s->icons)||!e1_showable(s->worker)||
       !e1_showable(s->list)) return E1_BAD_VISIBILITY;
    if(!e1_contains(s->monitor,s->work) || !e1_contains(s->work,s->target) ||
       !e1_contains(s->root.bounds,s->root_client_screen) ||
       !e1_contains(s->root_client_screen,s->work) ||
       !e1_contains(s->icons.bounds,s->work) ||
       !e1_contains(s->list.bounds,s->work) ||
       !e1_contains(s->worker.bounds,s->work)) return E1_BAD_BOUNDS;
    if(s->direct_count!=(attached?3u:2u) || s->icons.z!=0 ||
       s->worker.z!=(attached?2u:1u) || (attached && s->child.z!=1u)) return E1_BAD_Z;
    if(!attached && (s->child.id || s->child_ticket)) return E1_BAD_CHILD;
    return E1_OK;
}
static inline bool e1_same_host(const E1Snapshot *base,const E1Snapshot *now) {
    return base && now && base->shell_generation==now->shell_generation &&
        e1_same(base->root,now->root) && e1_same(base->icons,now->icons) &&
        e1_same(base->list,now->list) && e1_same(base->worker,now->worker) &&
        base->process_id==now->process_id && base->session==now->session &&
        base->monitor_dpi==now->monitor_dpi &&
        base->root.style==now->root.style && base->icons.style==now->icons.style &&
        base->list.style==now->list.style && base->worker.style==now->worker.style &&
        e1_eq_rect(base->root_client_screen,now->root_client_screen) &&
        e1_eq_rect(base->monitor,now->monitor) && e1_eq_rect(base->work,now->work) &&
        e1_eq_rect(base->target,now->target) &&
        e1_eq_rect(base->root.bounds,now->root.bounds) &&
        e1_eq_rect(base->icons.bounds,now->icons.bounds) &&
        e1_eq_rect(base->list.bounds,now->list.bounds) &&
        e1_eq_rect(base->worker.bounds,now->worker.bounds);
}
static inline E1Reason e1_child(const E1Snapshot *base,const E1Snapshot *s,
                               E1Id ticket,bool visible) {
    E1Reason why=e1_host(s,true);
    if(why!=E1_OK) return why;
    if(!e1_same_host(base,s)) return E1_HOST_CHANGED;
    E1Node c=s->child;
    if(!ticket || s->child_ticket!=ticket || !e1_node_session(c,s->session) ||
       c.pid!=s->process_id || c.kind!=E1_RENDER || c.parent!=s->root.id ||
       c.id==s->root.id || c.id==s->icons.id || c.id==s->list.id || c.id==s->worker.id)
        return E1_BAD_CHILD;
    if(!e1_dpi(c,s)) return E1_DPI_MISMATCH;
    if(!e1_has(c,E1_CHILD|E1_LAYERED|E1_TRANSPARENT|E1_NOACTIVATE) ||
       (c.style&(E1_POPUP|E1_TOPMOST|E1_APPWINDOW|E1_NOREDIRECTION)))
        return E1_BAD_CHILD_STYLE;
    if(!e1_eq_rect(c.bounds,s->target)) return E1_BAD_BOUNDS;
    if(c.visible!=visible || !c.uncloaked) return E1_BAD_VISIBILITY;
    if(!s->no_child_input) return E1_BAD_INPUT;
    return E1_OK;
}

/* Controller: commands are an effect plan, never actual calls. The adapter must
 * execute STOP/HIDE before RESTORE; a recovery ACK proves removal and controls.
 * Request ticket monotonically increments and is never reused. */
typedef enum {
    E1_WINDOW, E1_PROBING, E1_CREATING, E1_VERIFY_HIDDEN, E1_SHOW_PENDING,
    E1_BEHIND, E1_PAUSED_CHECK, E1_RECOVERING, E1_BLOCKED
} E1Phase;
enum E1Action {
    E1_NONE=0, E1_QUERY_HOST=1u<<0, E1_CREATE_HIDDEN=1u<<1,
    E1_QUERY_HIDDEN=1u<<2, E1_SHOW_OWN=1u<<3, E1_STOP_PRESENT=1u<<4,
    E1_HIDE_OWN=1u<<5, E1_DESTROY_OWN=1u<<6, E1_RESTORE_WINDOW=1u<<7,
    E1_RELEASE_HOTKEY=1u<<8, E1_CLEAR_REQUEST=1u<<9,
    E1_REPORT_ACTIVE=1u<<10, E1_REPORT_ERROR=1u<<11,
    E1_CANCEL_PENDING=1u<<12, E1_DISCARD_STALE_OWN=1u<<13
};
typedef enum {
    E1_ENTER, E1_HOST_RESULT, E1_CREATED, E1_HIDDEN_RESULT, E1_SHOWN_RESULT,
    E1_WATCH_RESULT, E1_REVALIDATE, E1_SHELL_RESET, E1_UNLOCK,
    E1_FAIL, E1_TIMER, E1_RESTORED
} E1EventKind;
typedef struct {
    E1EventKind kind;
    E1Id ticket;
    uint64_t now_ms;
    const E1Snapshot *snapshot;
    bool ok;              /* adapter success, not hidden/show proof by itself */
    bool child_absent;    /* recovery ACK: pending jobs canceled/drained, own child gone */
    bool window_restored; /* main/control/tray healthy, no activation or lost placement */
} E1Event;
typedef struct {
    E1Phase phase;
    E1Reason reason;
    E1Id ticket;
    uint64_t deadline;
    E1Snapshot anchor;
    E1Node render_identity;
} E1State;
typedef struct { uint32_t actions; E1Reason reason; E1Id ticket; } E1Result;
enum { E1_PROBE_MS=1500, E1_CREATE_MS=1500, E1_VERIFY_MS=1500,
       E1_WATCH_MS=1000, E1_RESTORE_MS=2000 };
static inline E1Result e1_out(const E1State *s,uint32_t actions) {
    E1Result r={actions,s->reason,s->ticket}; return r;
}
static inline uint64_t e1_deadline(uint64_t now,uint64_t delta) {
    return UINT64_MAX-now<delta?UINT64_MAX:now+delta;
}
static inline E1State e1_init(void) {
    E1State s; memset(&s,0,sizeof(s)); s.phase=E1_WINDOW; return s;
}
static inline E1Result e1_recover(E1State *s,E1Reason why,uint64_t now) {
    if(s->phase==E1_RECOVERING || s->phase==E1_BLOCKED) return e1_out(s,E1_NONE);
    s->phase=E1_RECOVERING; s->reason=why; s->deadline=e1_deadline(now,E1_RESTORE_MS);
    return e1_out(s,E1_STOP_PRESENT|E1_CANCEL_PENDING|E1_HIDE_OWN|E1_DESTROY_OWN|
                   E1_RESTORE_WINDOW|E1_RELEASE_HOTKEY|E1_CLEAR_REQUEST|
                   (why==E1_USER_UNLOCK?0u:E1_REPORT_ERROR));
}
static inline E1Result e1_step(E1State *s,E1Event e) {
    /* Async responses must be scoped to one ticket. Dispose only the adapter's
       proven stale *owned* creation; never destroy a bare HWND from an event. */
    if(e.kind!=E1_ENTER && e.kind!=E1_TIMER && e.kind!=E1_UNLOCK &&
       e.kind!=E1_REVALIDATE && e.kind!=E1_SHELL_RESET && e.ticket!=s->ticket)
        return e1_out(s,e.kind==E1_CREATED?E1_DISCARD_STALE_OWN:E1_NONE);
    if(s->phase==E1_BLOCKED) return e1_out(s,e.kind==E1_CREATED?E1_DISCARD_STALE_OWN:E1_NONE);
    if(s->phase==E1_WINDOW) {
        if(e.kind==E1_CREATED) return e1_out(s,E1_DISCARD_STALE_OWN);
        if(e.kind!=E1_ENTER) return e1_out(s,E1_NONE);
        if(s->ticket==UINT64_MAX) {
            s->phase=E1_BLOCKED; s->reason=E1_ADAPTER_ERROR; return e1_out(s,E1_REPORT_ERROR);
        }
        s->ticket++; s->phase=E1_PROBING; s->reason=E1_OK;
        memset(&s->anchor,0,sizeof(s->anchor)); memset(&s->render_identity,0,sizeof(s->render_identity));
        s->deadline=e1_deadline(e.now_ms,E1_PROBE_MS); return e1_out(s,E1_QUERY_HOST);
    }
    if(s->phase==E1_RECOVERING) {
        if(e.kind==E1_CREATED) return e1_out(s,E1_DISCARD_STALE_OWN);
        if(e.kind==E1_RESTORED && e.now_ms<s->deadline && e.ok &&
           e.child_absent && e.window_restored) {
            s->phase=E1_WINDOW; s->deadline=0; return e1_out(s,E1_NONE);
        }
        if(e.kind==E1_RESTORED || e.now_ms>=s->deadline) {
            s->phase=E1_BLOCKED; s->reason=E1_RESTORE_UNPROVEN;
            return e1_out(s,E1_STOP_PRESENT|E1_HIDE_OWN|E1_DESTROY_OWN|E1_REPORT_ERROR);
        }
        return e1_out(s,E1_NONE);
    }
    if(e.kind==E1_UNLOCK) return e1_recover(s,E1_USER_UNLOCK,e.now_ms);
    if(e.kind==E1_SHELL_RESET) return e1_recover(s,E1_SHELL_CHANGED,e.now_ms);
    if(e.now_ms>=s->deadline) return e1_recover(s,E1_TIMEOUT,e.now_ms);
    if(e.kind==E1_FAIL) return e1_recover(s,E1_ADAPTER_ERROR,e.now_ms);
    if(e.kind==E1_TIMER || e.kind==E1_ENTER) return e1_out(s,E1_NONE);
    /* Win+D, display/DPI notification, or suspicious visibility: pause first.
       New geometry/generation is refused by the hidden recheck, not repaired. */
    if(e.kind==E1_REVALIDATE) {
        if(s->phase!=E1_BEHIND) return e1_recover(s,E1_HOST_CHANGED,e.now_ms);
        s->phase=E1_PAUSED_CHECK; s->deadline=e1_deadline(e.now_ms,E1_VERIFY_MS);
        return e1_out(s,E1_STOP_PRESENT|E1_HIDE_OWN|E1_QUERY_HIDDEN);
    }
    E1Reason why;
    switch(s->phase) {
    case E1_PROBING:
        if(e.kind!=E1_HOST_RESULT) break;
        why=e.ok?e1_host(e.snapshot,false):E1_ADAPTER_ERROR;
        if(why!=E1_OK) return e1_recover(s,why,e.now_ms);
        s->anchor=*e.snapshot; s->phase=E1_CREATING;
        s->deadline=e1_deadline(e.now_ms,E1_CREATE_MS);
        return e1_out(s,E1_CREATE_HIDDEN);
    case E1_CREATING:
        if(e.kind!=E1_CREATED) break;
        if(!e.ok) return e1_recover(s,E1_ADAPTER_ERROR,e.now_ms);
        s->phase=E1_VERIFY_HIDDEN; s->deadline=e1_deadline(e.now_ms,E1_VERIFY_MS);
        return e1_out(s,E1_QUERY_HIDDEN); /* creation success alone never shows */
    case E1_VERIFY_HIDDEN:
    case E1_PAUSED_CHECK:
        if(e.kind!=E1_HIDDEN_RESULT) break;
        why=e.ok?e1_child(&s->anchor,e.snapshot,s->ticket,false):E1_ADAPTER_ERROR;
        if(why!=E1_OK) return e1_recover(s,why,e.now_ms);
        if(s->phase==E1_PAUSED_CHECK && !e1_same(s->render_identity,e.snapshot->child))
            return e1_recover(s,E1_BAD_CHILD,e.now_ms);
        s->render_identity=e.snapshot->child;
        s->phase=E1_SHOW_PENDING; s->deadline=e1_deadline(e.now_ms,E1_VERIFY_MS);
        return e1_out(s,E1_SHOW_OWN);
    case E1_SHOW_PENDING:
    case E1_BEHIND:
        if(e.kind!=(s->phase==E1_SHOW_PENDING?E1_SHOWN_RESULT:E1_WATCH_RESULT)) break;
        why=e.ok?e1_child(&s->anchor,e.snapshot,s->ticket,true):E1_ADAPTER_ERROR;
        if(why!=E1_OK) return e1_recover(s,why,e.now_ms);
        if(!e1_same(s->render_identity,e.snapshot->child))
            return e1_recover(s,E1_BAD_CHILD,e.now_ms);
        { bool first=s->phase==E1_SHOW_PENDING;
          s->phase=E1_BEHIND; s->reason=E1_OK;
          s->deadline=e1_deadline(e.now_ms,E1_WATCH_MS);
          return e1_out(s,first?E1_REPORT_ACTIVE:E1_NONE); }
    default: break;
    }
    /* Duplicate/out-of-order reply is not evidence, and no deadline is extended. */
    return e1_out(s,E1_NONE);
}
#endif
