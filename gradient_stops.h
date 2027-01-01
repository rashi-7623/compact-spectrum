#ifndef CS_GRADIENT_STOPS_H
#define CS_GRADIENT_STOPS_H
/* Compact Spectrum optional gradient helper. Pure C11, no OS/audio/profile I/O.
   All colors are COLORREF order (red in low byte); positions are canonical
   integer per-mille. Reverse is a lookup/interaction mapping, never a mutation
   of loop order. For exact legacy HSV, pass the existing visual.h vivid(). */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

enum { CSG_MAX=16, CSG_SCALE=1000, CSG_LUT=512, CSG_METERS=8, CSG_GLOBAL=8, CSG_TARGETS=9 };
enum { CSG_RGB_POS=1, CSG_HSV_POS=2, CSG_LEGACY_HSV=3, CSG_RGB_UNIFORM=4 };
enum { CSG_CHANGED_STOPS=1, CSG_CHANGED_REVERSE=2 };
typedef unsigned (*CsgVivid)(double, unsigned, unsigned, unsigned, int);
typedef struct { uint16_t pos; uint32_t color; } CsgStop;
typedef struct { uint8_t kind, count; CsgStop stop[CSG_MAX]; } CsgGradient;
typedef struct {
    CsgGradient original, value;
    uint8_t old_reverse, reverse, active;
} CsgDraft;

static inline uint16_t csg_uniform_pos(unsigned i, unsigned n) {
    if(n<2||n>CSG_MAX||i>=n) return 0;
    return (uint16_t)((i*CSG_SCALE+(n-1)/2)/(n-1));
}
static inline int csg_color_valid(uint32_t c) { return c <= UINT32_C(0xffffff); }
static inline int csg_valid(const CsgGradient *g) {
    if(!g || g->count<2 || g->count>CSG_MAX || g->kind<CSG_RGB_POS || g->kind>CSG_RGB_UNIFORM)
        return 0;
    if(g->kind==CSG_LEGACY_HSV && g->count!=2 && g->count!=3) return 0;
    if(g->stop[0].pos!=0 || g->stop[g->count-1].pos!=CSG_SCALE) return 0;
    for(unsigned i=0;i<g->count;i++) {
        if(!csg_color_valid(g->stop[i].color) || g->stop[i].pos>CSG_SCALE ||
           (i && g->stop[i-1].pos>=g->stop[i].pos)) return 0;
        if((g->kind==CSG_LEGACY_HSV || g->kind==CSG_RGB_UNIFORM) &&
           g->stop[i].pos!=csg_uniform_pos(i,g->count)) return 0;
    }
    return 1;
}
static inline int csg_equal(const CsgGradient *a,const CsgGradient *b) {
    if(!csg_valid(a)||!csg_valid(b)||a->kind!=b->kind||a->count!=b->count) return 0;
    for(unsigned i=0;i<a->count;i++)
        if(a->stop[i].pos!=b->stop[i].pos||a->stop[i].color!=b->stop[i].color) return 0;
    return 1;
}
static inline int csg_init_uniform(CsgGradient *out,int kind,const uint32_t *colors,unsigned n) {
    if(!out||!colors||n<2||n>CSG_MAX || (kind!=CSG_RGB_UNIFORM && kind!=CSG_LEGACY_HSV)) return 0;
    CsgGradient g={0}; g.kind=(uint8_t)kind; g.count=(uint8_t)n;
    for(unsigned i=0;i<n;i++) {
        g.stop[i].pos=csg_uniform_pos(i,n);
        g.stop[i].color=colors[i];
    }
    if(!csg_valid(&g)) return 0;
    *out=g; return 1;
}
/* Use old visual.h vivid() for the two endpoints or the old explicit/derived
   three stops. Legacy local Paint has no useMid bit: ALWAYS import count=3.
   Old optional Shared/global useMid==0 imports count=2, not three guessed stops. */
static inline uint32_t csg_mix(uint32_t a,uint32_t b,double f) {
    uint32_t out=0;
    for(int s=0;s<24;s+=8)
        out|=(uint32_t)round(((a>>s)&255)*(1-f)+((b>>s)&255)*f)<<s;
    return out;
}
/* g and interpolation callback validated by caller. t is finite, [0,1]. */
static inline uint32_t csg_sample_unchecked(const CsgGradient *g,double t,CsgVivid vivid_fn) {
    if(g->kind==CSG_LEGACY_HSV)
        return vivid_fn(t,g->stop[0].color,g->stop[1].color,g->stop[g->count-1].color,g->count==3);
    if(g->kind==CSG_RGB_UNIFORM) {
        /* Exact old stock sampleStop/Ember calculation; do NOT round 1/6 to .167. */
        double p=t*(g->count-1);
        unsigned j=(unsigned)p;
        if(j>=g->count-1u) j=g->count-2u;
        return csg_mix(g->stop[j].color,g->stop[j+1].color,p-j);
    }
    double pos=t*CSG_SCALE;
    unsigned j=0;
    while(j+1u<g->count-1u && pos>g->stop[j+1].pos) ++j;
    double f=(pos-g->stop[j].pos)/(g->stop[j+1].pos-g->stop[j].pos);
    if(g->kind==CSG_RGB_POS) return csg_mix(g->stop[j].color,g->stop[j+1].color,f);
    return vivid_fn(f,g->stop[j].color,0,g->stop[j+1].color,0);
}
static inline int csg_needs_hsv(const CsgGradient *g) {
    return g->kind==CSG_LEGACY_HSV||g->kind==CSG_HSV_POS;
}
static inline int csg_sample(const CsgGradient *g,double t,int reverse,CsgVivid fn,uint32_t *out) {
    if(!out||!csg_valid(g)||!isfinite(t)||t<0||t>1||(unsigned)reverse>1 ||
       (csg_needs_hsv(g)&&!fn)) return 0;
    *out=csg_sample_unchecked(g,reverse?1-t:t,fn); return 1;
}
/* This is the production canonical LUT shape: bake once when stops/kind change.
   Do not reverse both the bake and the lookup. Existing rampIndex rounds to
   nearest before reversing integer index (not round(1-t) after flipping). */
static inline int csg_bake(const CsgGradient *g,CsgVivid fn,uint32_t out[CSG_LUT]) {
    if(!out||!csg_valid(g)||(csg_needs_hsv(g)&&!fn)) return 0;
    for(unsigned i=0;i<CSG_LUT;i++) out[i]=csg_sample_unchecked(g,i/(double)(CSG_LUT-1),fn);
    return 1;
}
static inline int csg_lut_index(double t,int reverse,unsigned *index) {
    if(!index||!isfinite(t)||(unsigned)reverse>1) return 0;
    if(t<0) t=0; else if(t>1) t=1;
    unsigned i=(unsigned)(t*(CSG_LUT-1)+.5);
    *index=reverse?(CSG_LUT-1)-i:i; return 1;
}
static inline int csg_percent(double percent,int *position) {
    if(!position||!isfinite(percent)||percent<0||percent>100) return 0;
    *position=(int)round(percent*10); return 1;
}
static inline int csg_canonical_position(int display,int reverse,int *canonical) {
    if(!canonical||display<0||display>CSG_SCALE||(unsigned)reverse>1) return 0;
    *canonical=reverse?CSG_SCALE-display:display; return 1;
}
static inline int csg_index(const CsgGradient *g,int screen_index,int reverse,unsigned *canonical) {
    if(!canonical||!csg_valid(g)||screen_index<0||screen_index>=g->count||(unsigned)reverse>1) return 0;
    *canonical=(unsigned)(reverse?g->count-1-screen_index:screen_index); return 1;
}
static inline int csg_draft_begin(CsgDraft *d,const CsgGradient *g,int reverse) {
    if(!d||!csg_valid(g)||(unsigned)reverse>1) return 0;
    CsgDraft tmp={0}; tmp.original=tmp.value=*g;
    tmp.old_reverse=tmp.reverse=(uint8_t)reverse; tmp.active=1; *d=tmp; return 1;
}
static inline int csg_draft_valid(const CsgDraft *d) {
    return d&&d->active==1&&d->old_reverse<=1&&d->reverse<=1&&csg_valid(&d->original)&&csg_valid(&d->value);
}
static inline int csg_delta(const CsgDraft *d) {
    if(!csg_draft_valid(d)) return -1;
    return (!csg_equal(&d->original,&d->value)?CSG_CHANGED_STOPS:0) |
           (d->old_reverse!=d->reverse?CSG_CHANGED_REVERSE:0);
}
static inline int csg_flip(CsgDraft *d) {
    if(!csg_draft_valid(d)) return 0;
    d->reverse^=1; return 1;
}
static inline void csg_positioned(CsgGradient *g) {
    if(g->kind==CSG_RGB_UNIFORM) g->kind=CSG_RGB_POS;
    if(g->kind==CSG_LEGACY_HSV) g->kind=CSG_HSV_POS;
}
/* Returning to the original special geometry restores its exact old interpolation.
   Thus add/remove or move/move back can genuinely be a no-op. */
static inline void csg_restore_kind(CsgDraft *d) {
    CsgGradient *g=&d->value; const CsgGradient *o=&d->original;
    if(g->count!=o->count ||
       !((g->kind==CSG_RGB_POS&&o->kind==CSG_RGB_UNIFORM)||
         (g->kind==CSG_HSV_POS&&o->kind==CSG_LEGACY_HSV))) return;
    for(unsigned i=0;i<g->count;i++) if(g->stop[i].pos!=o->stop[i].pos) return;
    g->kind=o->kind;
}
static inline int csg_color(CsgDraft *d,unsigned canonical,uint32_t color) {
    if(!csg_draft_valid(d)||canonical>=d->value.count||!csg_color_valid(color)) return 0;
    d->value.stop[canonical].color=color; return 1;
}
/* Strict numeric/arrow edit: reject duplicates, endpoints/crossing, bad input.
   An unchanged valid interior position is a no-op (no interpolation migration). */
static inline int csg_move(CsgDraft *d,unsigned canonical,int display) {
    int p;
    if(!csg_draft_valid(d)||!csg_canonical_position(display,d->reverse,&p)||
       !canonical||canonical>=d->value.count-1u) return 0;
    if(p<=d->value.stop[canonical-1].pos||p>=d->value.stop[canonical+1].pos) return 0;
    if(p==d->value.stop[canonical].pos) return 1;
    csg_positioned(&d->value); d->value.stop[canonical].pos=(uint16_t)p; csg_restore_kind(d); return 1;
}
/* Pointer drag clamps to *interior* neighbor gap, so the selected stop never
   swaps identity or creates a duplicate. Invalid display coordinates rejected. */
static inline int csg_drag(CsgDraft *d,unsigned canonical,int display) {
    int p;
    if(!csg_draft_valid(d)||!csg_canonical_position(display,d->reverse,&p)||
       !canonical||canonical>=d->value.count-1u) return 0;
    int low=d->value.stop[canonical-1].pos+1, high=d->value.stop[canonical+1].pos-1;
    if(p<low) p=low; else if(p>high) p=high;
    return csg_move(d,canonical,d->reverse?CSG_SCALE-p:p);
}
static inline int csg_insert(CsgDraft *d,int display,uint32_t color,unsigned *selected) {
    int p;
    if(!csg_draft_valid(d)||d->value.count==CSG_MAX||!csg_color_valid(color)||
       !csg_canonical_position(display,d->reverse,&p)||!p||p==CSG_SCALE) return 0;
    unsigned j=1;
    while(j<d->value.count&&d->value.stop[j].pos<p) j++;
    if(j==d->value.count||d->value.stop[j].pos==p) return 0;
    CsgGradient *g=&d->value;
    memmove(g->stop+j+1,g->stop+j,(g->count-j)*sizeof g->stop[0]);
    g->stop[j]=(CsgStop){(uint16_t)p,color};
    ++g->count; csg_positioned(g); csg_restore_kind(d); if(selected) *selected=j; return 1;
}
static inline int csg_add_sampled(CsgDraft *d,int display,CsgVivid fn,unsigned *selected) {
    int p; uint32_t c;
    if(!csg_draft_valid(d)||!csg_canonical_position(display,d->reverse,&p)||
       !csg_sample(&d->value,p/(double)CSG_SCALE,0,fn,&c)) return 0;
    return csg_insert(d,display,c,selected);
}
static inline int csg_remove(CsgDraft *d,unsigned canonical) {
    if(!csg_draft_valid(d)||d->value.count<=2||!canonical||canonical>=d->value.count-1u) return 0;
    CsgGradient *g=&d->value;
    memmove(g->stop+canonical,g->stop+canonical+1,(g->count-1u-canonical)*sizeof g->stop[0]);
    memset(&g->stop[--g->count],0,sizeof g->stop[0]); csg_positioned(g); csg_restore_kind(d); return 1;
}
static inline void csg_cancel(CsgDraft *d) { if(d) memset(d,0,sizeof *d); }
/* Commit only on explicit Apply and if the original target still matches.
   Returns -1 on invalid/stale, 0 no-op, bitmask otherwise. Never writes profile.
   Caller keeps meter/global target identity and old persisted palette key too:
   a replaced target with same gradient but different palette ID is stale. */
static inline int csg_commit(CsgDraft *d,CsgGradient *dest,int *reverse) {
    int changed=csg_delta(d);
    if(changed<0||!dest||dest==&d->value||dest==&d->original||!reverse||*reverse!=d->old_reverse||
       !csg_equal(dest,&d->original)) return -1;
    if(changed&CSG_CHANGED_STOPS) *dest=d->value;
    if(changed&CSG_CHANGED_REVERSE) *reverse=d->reverse;
    csg_cancel(d); return changed;
}

/* Optional wire record: separate from legacy binary Settings/Visual/Paint/
   Workspace. One independent entry for each 8 meter IDs, plus global Custom.
   Each binding contains the exact old record fields, not a probabilistic hash.
   Legacy colors use entire stored uint32 (even unused high byte); gradient
   authored colors are strictly 24-bit. Local key uses palette=Paint.palette,
   reverse=Paint.reverse,use_mid=0, colors=Paint.stops[3]; global key uses
   palette=opt.palette (0..6),reverse=0,use_mid=style.useMid, colors=
   opt.start/style.mid/opt.end. Bind again only in same staged save after
   intentional legacy projection update. All 9 entries remain per profile/slot. */
typedef struct {
    uint8_t palette, reverse, use_mid;
    uint32_t color[3];
} CsgLegacyKey;
typedef struct {
    uint8_t used, follow_default, has_stops, global_reverse;
    CsgLegacyKey legacy;
    CsgGradient gradient;
} CsgEntry;
typedef struct { CsgEntry entry[CSG_TARGETS]; } CsgBank;
enum { CSG_ENTRY_BYTES=120, CSG_WIRE_BYTES=8+CSG_TARGETS*CSG_ENTRY_BYTES+4 };
static inline int csg_key_equal(const CsgLegacyKey *a,const CsgLegacyKey *b) {
    return a&&b&&a->palette==b->palette&&a->reverse==b->reverse&&a->use_mid==b->use_mid&&
           a->color[0]==b->color[0]&&a->color[1]==b->color[1]&&a->color[2]==b->color[2];
}
static inline int csg_entry_valid(const CsgEntry *e,unsigned target) {
    if(!e||target>=CSG_TARGETS||e->used>1) return 0;
    if(!e->used) return 1;
    if(e->follow_default>1||e->has_stops>1||e->global_reverse>1) return 0;
    if(target==CSG_GLOBAL) {
        if(e->legacy.palette>6||e->legacy.reverse||e->legacy.use_mid>1||e->follow_default||
           (!e->has_stops&&e->global_reverse)) return 0;
    } else if(e->legacy.palette>9||e->legacy.reverse>1||e->legacy.use_mid||e->global_reverse) return 0;
    return !e->has_stops||csg_valid(&e->gradient);
}
static inline int csg_bank_valid(const CsgBank *b) {
    if(!b) return 0;
    for(unsigned i=0;i<CSG_TARGETS;i++) if(!csg_entry_valid(&b->entry[i],i)) return 0;
    return 1;
}
static inline void csg_put16(uint8_t *p,uint16_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8);
}
static inline uint16_t csg_get16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0]|(uint16_t)p[1]<<8);
}
static inline void csg_put32(uint8_t *p,uint32_t v) {
    for(unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(8*i));
}
static inline uint32_t csg_get32(const uint8_t *p) {
    uint32_t v=0; for(unsigned i=0;i<4;i++) v|=(uint32_t)p[i]<<(8*i); return v;
}
static inline uint32_t csg_crc32(const uint8_t *p,size_t n) {
    uint32_t c=UINT32_C(0xffffffff);
    while(n--) {
        c^=*p++;
        for(unsigned j=0;j<8;j++) c=(c>>1)^(UINT32_C(0xedb88320)&(0u-(c&1u)));
    }
    return c^UINT32_C(0xffffffff);
}
static inline int csg_zero(const uint8_t *p,size_t n) {
    for(size_t i=0;i<n;i++) if(p[i]) return 0;
    return 1;
}
/* CSG1 little-endian wire, exact size & version; CRC catches accidental
   corruption, NOT a signature/security authorization. Zero padding required.
   No ABI struct casts, arbitrary allocations, pointers, or raw padding. */
static inline int csg_encode(const CsgBank *b,uint8_t *out,size_t n) {
    if(!out||n!=CSG_WIRE_BYTES||!csg_bank_valid(b)) return 0;
    uint8_t temp[CSG_WIRE_BYTES]={0};
    memcpy(temp,"CSG1",4); csg_put16(temp+4,1); csg_put16(temp+6,CSG_TARGETS);
    for(unsigned i=0;i<CSG_TARGETS;i++) {
        const CsgEntry *e=&b->entry[i]; if(!e->used) continue;
        uint8_t *p=temp+8+i*CSG_ENTRY_BYTES;
        p[0]=e->used; p[1]=e->follow_default; p[2]=e->has_stops; p[3]=e->global_reverse;
        p[4]=e->legacy.palette; p[5]=e->legacy.reverse; p[6]=e->legacy.use_mid;
        for(unsigned j=0;j<3;j++) csg_put32(p+8+4*j,e->legacy.color[j]);
        if(!e->has_stops) continue;
        p[20]=e->gradient.kind; p[21]=e->gradient.count;
        for(unsigned j=0;j<e->gradient.count;j++) {
            csg_put16(p+24+6*j,e->gradient.stop[j].pos);
            csg_put32(p+26+6*j,e->gradient.stop[j].color);
        }
    }
    csg_put32(temp+CSG_WIRE_BYTES-4,csg_crc32(temp,CSG_WIRE_BYTES-4));
    memcpy(out,temp,sizeof temp); return 1;
}
static inline int csg_decode(CsgBank *out,const uint8_t *p,size_t n) {
    if(!out||!p||n!=CSG_WIRE_BYTES||memcmp(p,"CSG1",4)||csg_get16(p+4)!=1||
       csg_get16(p+6)!=CSG_TARGETS||
       csg_get32(p+n-4)!=csg_crc32(p,n-4)) return 0;
    CsgBank b={0};
    for(unsigned i=0;i<CSG_TARGETS;i++) {
        const uint8_t *v=p+8+i*CSG_ENTRY_BYTES;
        CsgEntry *e=&b.entry[i];
        if(!v[0]) { if(!csg_zero(v,CSG_ENTRY_BYTES)) return 0; continue; }
        e->used=v[0]; e->follow_default=v[1]; e->has_stops=v[2]; e->global_reverse=v[3];
        e->legacy.palette=v[4]; e->legacy.reverse=v[5]; e->legacy.use_mid=v[6];
        if(v[7]||v[22]||v[23]) return 0;
        for(unsigned j=0;j<3;j++) e->legacy.color[j]=csg_get32(v+8+4*j);
        if(e->has_stops) {
            CsgGradient *g=&e->gradient; g->kind=v[20]; g->count=v[21];
            if(g->count<2||g->count>CSG_MAX) return 0;
            for(unsigned j=0;j<g->count;j++) {
                g->stop[j].pos=csg_get16(v+24+6*j);
                g->stop[j].color=csg_get32(v+26+6*j);
            }
            if(!csg_zero(v+24+6*g->count,6*(CSG_MAX-g->count))) return 0;
        } else if(!csg_zero(v+20,CSG_ENTRY_BYTES-20)) return 0;
        if(!csg_entry_valid(e,i)) return 0;
    }
    *out=b; return 1;
}
/* Call only after successful decoding, with keys extracted from VALID legacy
   objects. valid_targets bit i=0 means old record/key missing/invalid.
   Drop stale optional entry only; a sibling's own optional data stays intact.
   Existing local explicit direction itself lives in the old Paint. */
static inline unsigned csg_drop_stale(CsgBank *b,const CsgLegacyKey keys[CSG_TARGETS],unsigned valid_targets) {
    if(!b||!keys) return 0;
    unsigned mask=0;
    for(unsigned i=0;i<CSG_TARGETS;i++)
        if(b->entry[i].used&&(!(valid_targets&(1u<<i))||
           !csg_key_equal(&b->entry[i].legacy,&keys[i]))) {
            memset(&b->entry[i],0,sizeof b->entry[i]); mask|=1u<<i;
        }
    return mask;
}
#endif
