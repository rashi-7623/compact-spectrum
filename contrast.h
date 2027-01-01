/* E2: original pure C11 reference math, no Windows calls/profile IO.
 * Explicit straight RGBA and premultiplied BGRA avoid alpha/byte-order ambiguity.
 * Compositing follows encoded sRGB byte arithmetic to match the GDI path;
 * only evaluation converts displayed RGB to linear luminance. */
#ifndef E2_CONTRAST_H
#define E2_CONTRAST_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <math.h>

typedef struct { uint8_t r,g,b; } E2Rgb;
typedef struct { uint8_t r,g,b,a; } E2Straight;
typedef struct { uint8_t b,g,r,a; } E2Premul;
typedef struct { unsigned darkness,opacity; } E2Background;
enum { E2_MAX_SAMPLES=9, E2_RECORD_SIZE=8, E2_HALO_MIN_ALPHA=128 };
typedef enum { E2_MISSING, E2_KNOWN, E2_OPAQUE } E2Record;
static inline E2Background e2_defaults(void) { return (E2Background){50,100}; }
static inline bool e2_valid(E2Background x) { return x.darkness<=100 && x.opacity<=100; }
static inline E2Background e2_decode(const uint8_t *p,size_t n,E2Record *status) {
    if(status) *status=(!p && n==0)?E2_MISSING:E2_OPAQUE;
    if(!p || n!=E2_RECORD_SIZE || p[0]!='B'||p[1]!='G'||p[2]!='D'||p[3]!='1'||
       p[4]>100||p[5]>100||p[6]||p[7]) return e2_defaults();
    if(status) *status=E2_KNOWN;
    return (E2Background){p[4],p[5]};
}
/* An unknown/future/corrupt record must remain untouched; caller must preserve
 * original bytes and may only pass MISSING/KNOWN after authorized edit/reset. */
static inline bool e2_encode(E2Background x,E2Record status,uint8_t *out,size_t n) {
    if(!out||n!=E2_RECORD_SIZE||!e2_valid(x)||
       (status!=E2_MISSING&&status!=E2_KNOWN)) return false;
    out[0]='B';out[1]='G';out[2]='D';out[3]='1';
    out[4]=(uint8_t)x.darkness;out[5]=(uint8_t)x.opacity;out[6]=out[7]=0;return true;
}
static inline unsigned e2_div_round(unsigned n,unsigned d) { return (n+d/2)/d; }
static inline uint8_t e2_mul255(unsigned x,unsigned y) { return (uint8_t)e2_div_round(x*y,255); }
static inline uint8_t e2_min8(unsigned a,unsigned b) { return (uint8_t)(a<b?a:b); }
static inline E2Premul e2_premultiply(E2Straight s) {
    return (E2Premul){e2_mul255(s.b,s.a),e2_mul255(s.g,s.a),e2_mul255(s.r,s.a),s.a};
}
static inline bool e2_premul_valid(E2Premul s) {
    return s.b<=s.a && s.g<=s.a && s.r<=s.a;
}
static inline E2Premul e2_opaque(E2Rgb s) { return (E2Premul){s.b,s.g,s.r,255}; }
static inline bool e2_display_rgb(E2Premul p,E2Rgb *out) {
    if(!out || p.a!=255) return false;  /* no inference of unknown backdrop */
    *out=(E2Rgb){p.r,p.g,p.b}; return true;
}
/* Scale premultiplied RGB by darkness AND opacity; alpha by opacity ONLY.
 * Encoded RGB darkness D=50 means half RGB bytes, not half linear light.
 * Feed already-scaled pixels to AC_SRC_ALPHA with SourceConstantAlpha=255.
 * Failure leaves output unchanged; do not apply these factors twice. */
static inline bool e2_media_premul(E2Premul src,E2Background cfg,E2Premul *out) {
    if(!out || !e2_valid(cfg) || !e2_premul_valid(src)) return false;
    unsigned factor=(100-cfg.darkness)*cfg.opacity;
    unsigned a=e2_div_round(src.a*cfg.opacity,100);
    *out=(E2Premul){
        e2_min8(e2_div_round(src.b*factor,10000),a),
        e2_min8(e2_div_round(src.g*factor,10000),a),
        e2_min8(e2_div_round(src.r*factor,10000),a),
        (uint8_t)a};
    return true;
}
static inline bool e2_media_straight(E2Straight src,E2Background cfg,E2Premul *out) {
    return e2_media_premul(e2_premultiply(src),cfg,out);
}
/* Source-over on canonical premultiplied BGRA, integer-rounded. */
static inline bool e2_over(E2Premul src,E2Premul dst,E2Premul *out) {
    if(!out || !e2_premul_valid(src) || !e2_premul_valid(dst)) return false;
    unsigned inv=255-src.a;
    unsigned a=src.a+e2_mul255(dst.a,inv);
    *out=(E2Premul){
        e2_min8(src.b+e2_mul255(dst.b,inv),a),
        e2_min8(src.g+e2_mul255(dst.g,inv),a),
        e2_min8(src.r+e2_mul255(dst.r,inv),a),
        (uint8_t)a};
    return true;
}
static inline E2Rgb e2_blend_opaque(E2Rgb ink,uint8_t alpha,E2Rgb bg) {
    E2Premul p={0}; /* opaque base known; no alpha discarded */
    (void)e2_over(e2_premultiply((E2Straight){ink.r,ink.g,ink.b,alpha}),e2_opaque(bg),&p);
    return (E2Rgb){p.r,p.g,p.b};
}
/* Set up once per render owner, not per pixel/frame. */
typedef struct { double linear[256]; } E2Luma;
static inline void e2_init_luma(E2Luma *t) {
    for(unsigned i=0;i<256;i++){
        double c=i/255.;
        t->linear[i]=c<=.04045?c/12.92:pow((c+.055)/1.055,2.4);
    }
}
static inline double e2_y(const E2Luma *t,E2Rgb c) {
    return .2126*t->linear[c.r]+.7152*t->linear[c.g]+.0722*t->linear[c.b];
}
static inline double e2_ratio_y(double a,double b) {
    return (fmax(a,b)+.05)/(fmin(a,b)+.05);
}
static inline double e2_ratio(const E2Luma *t,E2Rgb a,E2Rgb b) {
    return e2_ratio_y(e2_y(t,a),e2_y(t,b));
}
static inline double e2_actual_ratio(const E2Luma *t,E2Rgb ink,uint8_t alpha,E2Rgb bg) {
    return e2_ratio(t,e2_blend_opaque(ink,alpha,bg),bg);
}
static inline E2Rgb e2_black(void) {return (E2Rgb){0,0,0};}
static inline E2Rgb e2_white(void) {return (E2Rgb){255,255,255};}
/* Theme-only is the existing unmodified Mono foreground and GRAPH_BG.
 * SAMPLE_KNOWN requires opaque final background BEFORE meter strokes.
 * UNKNOWN includes external wall/window-global alpha without an authorized
 * known backing color; never pretend a color-key sentinel is the backdrop. */
typedef enum { E2_THEME_ONLY, E2_SAMPLE_KNOWN, E2_UNKNOWN } E2Backdrop;
typedef struct {
    bool valid, black; uint64_t epoch;
} E2Memo;
typedef struct {
    E2Rgb core,halo;
    bool known, black, draw_halo, held;
    double worst_solid, best_solid, worst_actual, worst_dual_actual;
} E2Choice;
static inline double e2_min_ratio(const E2Luma *t,E2Rgb ink,uint8_t alpha,
                                  const E2Rgb *samples,size_t n) {
    double out=21.0;
    for(size_t i=0;i<n;i++) out=fmin(out,e2_actual_ratio(t,ink,alpha,samples[i]));
    return out;
}
static inline double e2_min_dual(const E2Luma *t,E2Rgb a,E2Rgb b,uint8_t alpha,
                                 const E2Rgb *samples,size_t n) {
    double out=21.0;
    /* Both candidates against SAME sample; adjacent halo is not guaranteed
     * this numerical contrast because it may land on a different pixel. */
    for(size_t i=0;i<n;i++)
        out=fmin(out,fmax(e2_actual_ratio(t,a,alpha,samples[i]),
                          e2_actual_ratio(t,b,alpha,samples[i])));
    return out;
}
/* epoch changes for theme, geometry/source, settings, target/backdrop modes.
 * Keep epoch stable across actual media frames for useful hysteresis.
 * Caller gives representative visible-stroke alpha, not aged trail alpha.
 * Ideal maximin choice uses full opaque black/white, alpha-aware score
 * separately measures this stroke and recommends a halo when useful.
 * Prefer previous only if >=3:1 ideal and new alternative <=10% better;
 * first sample uses strict max (tie to theme direction). */
static inline E2Choice e2_choose(const E2Luma *t,E2Backdrop mode,bool light,
                                const E2Rgb *samples,size_t n,uint8_t alpha,
                                uint64_t epoch,E2Memo *memo) {
    E2Choice r={0};
    if(mode==E2_THEME_ONLY && t) {
        E2Rgb base=light?(E2Rgb){249,249,249}:(E2Rgb){10,10,10};
        r.core=light?(E2Rgb){26,32,44}:(E2Rgb){239,241,246}; /* current WHITE */
        r.halo=light?e2_white():e2_black();
        r.known=true; r.black=light;
        r.worst_solid=e2_ratio(t,r.core,base);
        r.best_solid=r.worst_solid;
        r.worst_actual=e2_actual_ratio(t,r.core,alpha,base);
        r.worst_dual_actual=r.worst_actual;
        if(memo) memo->valid=false;
        return r; /* retain current no-media appearance and trail fade */
    }
    if(mode!=E2_SAMPLE_KNOWN||!t||!samples||!n||n>E2_MAX_SAMPLES) {
        r.black=light; r.core=light?e2_black():e2_white();
        r.halo=light?e2_white():e2_black();
        r.draw_halo=alpha>=E2_HALO_MIN_ALPHA;
        /* known=false and score=0 (not a measured contrast). */
        if(memo) memo->valid=false;
        return r;
    }
    E2Rgb black=e2_black(),white=e2_white();
    double cb=e2_min_ratio(t,black,255,samples,n);
    double cw=e2_min_ratio(t,white,255,samples,n);
    bool choice=cb==cw?light:cb>cw;
    r.best_solid=fmax(cb,cw);
    if(memo && memo->valid && memo->epoch==epoch && memo->black!=choice) {
        double previous=memo->black?cb:cw;
        if(previous>=3.0 && r.best_solid<=previous*1.10) {
            choice=memo->black; r.held=true;
        }
    }
    r.known=true; r.black=choice; r.core=choice?black:white; r.halo=choice?white:black;
    r.worst_solid=choice?cb:cw;
    r.worst_actual=e2_min_ratio(t,r.core,alpha,samples,n);
    r.worst_dual_actual=e2_min_dual(t,r.core,r.halo,alpha,samples,n);
    r.draw_halo=alpha>=E2_HALO_MIN_ALPHA &&
       (r.worst_solid<3.0 || r.worst_actual<3.0);
    if(memo) *memo=(E2Memo){true,choice,epoch};
    return r;
}
/* Preserve trail/AA fade: draw halo only for the meaningful opaque-ish
 * samples, no halo at zero/mild opacity, with the same or lower coverage. */
static inline bool e2_halo_pixel(E2Choice c,uint8_t coverage) {
    return c.draw_halo && coverage>=E2_HALO_MIN_ALPHA;
}
#endif
