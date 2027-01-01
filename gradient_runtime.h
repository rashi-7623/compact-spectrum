#pragma once
// Resolve one committed color bank and an isolated, non-persistent editor draft.
#include "gradient_stops.h"
_Static_assert(MODE_COUNT == CSG_METERS && MODE_COUNT == CSG_GLOBAL, "Gradient target IDs");
static CsgBank gradientBank;
static CsgDraft gradientDraft;
static int gradientTarget = -1, gradientDelta, gradientFixedEmber;
static unsigned gradientSerial = 1;
static inline CsgLegacyKey gradientKey(const Settings *s, const Visual *v, const Workspace *w, int target) {
    if (target == CSG_GLOBAL)
        return (CsgLegacyKey){s->palette, 0, v->useMid, {s->start, v->mid, s->end}};
    const Paint *p = &w->paint[target];
    return (CsgLegacyKey){p->palette, p->reverse, 0, {p->stops[0], p->stops[1], p->stops[2]}};
}
static inline CsgLegacyKey gradientLiveKey(int target) { return gradientKey(&opt, &style, &work, target); }
static inline void gradientSnapshot(CsgBank *out, const Settings *s, const Visual *v, const Workspace *w,
                             unsigned valid) {
    *out = gradientBank;
    CsgLegacyKey keys[CSG_TARGETS];
    for (int i = 0; i < CSG_TARGETS; i++) keys[i] = gradientKey(s, v, w, i);
    csg_drop_stale(out, keys, valid);
}
static inline void gradientAdopt(CsgBank *in, unsigned valid) {
    CsgLegacyKey keys[CSG_TARGETS];
    for (int i = 0; i < CSG_TARGETS; i++) keys[i] = gradientLiveKey(i);
    csg_drop_stale(in, keys, valid);
    gradientBank = *in;
    gradientSerial++;
}
static inline const CsgEntry * gradientStored(int target) {
    const CsgEntry *e = &gradientBank.entry[target];
    CsgLegacyKey key = gradientLiveKey(target);
    return e->used && csg_key_equal(&e->legacy, &key) && csg_entry_valid(e, target) ? e : NULL;
}
static inline int gradientAny(const CsgBank *b) {
    for (int i = 0; i < CSG_TARGETS; i++) if (b->entry[i].used) return 1;
    return 0;
}
static inline void gradientBind(int target, int follow) {
    CsgEntry *e = &gradientBank.entry[target];
    if (!e->used) memset(e, 0, sizeof *e);
    e->used = 1;
    e->follow_default = target != CSG_GLOBAL && follow;
    e->legacy = gradientLiveKey(target);
    gradientSerial++;
}
static inline void gradientClear(int target) {
    memset(&gradientBank.entry[target], 0, sizeof gradientBank.entry[target]);
    gradientSerial++;
}
static inline void gradientClearAll(void) { memset(&gradientBank, 0, sizeof gradientBank); gradientSerial++; }
static inline void gradientSelect(int meter, int id, int reset) {
    Paint prior = work.paint[meter];
    const CsgEntry *stored = gradientStored(meter);
    if (!stored && gradientBank.entry[meter].used) gradientClear(meter);
    work.paint[meter] = selectPaint(meter, prior, id, reset);
    if (prior.palette != work.paint[meter].palette || reset) gradientBind(meter, 1);
}
static inline int gradientGlobalReverse(void) {
    const CsgEntry *e = gradientStored(CSG_GLOBAL);
    return opt.palette == CUSTOM - 1 && e && e->has_stops ? e->global_reverse : 0;
}
static inline int gradientPreviewApplies(int meter, Paint p) {
    return gradientDraft.active && gradientDelta > 0 &&
           (gradientTarget == meter || (gradientTarget == CSG_GLOBAL && p.palette == SHARED));
}
static inline void gradientPreviewChanged(void) {
    gradientDelta = csg_delta(&gradientDraft);
    gradientSerial++;
}
static inline void gradientPreviewClose(void) {
    csg_cancel(&gradientDraft);
    gradientTarget = -1; gradientDelta = gradientFixedEmber = 0;
    gradientSerial++;
}
static inline int gradientPaletteFor(int meter, Paint p) {
    if (gradientPreviewApplies(meter, p)) {
        if (gradientTarget == CSG_GLOBAL || (gradientDelta & CSG_CHANGED_STOPS)) return CUSTOM;
        if (gradientFixedEmber) return EMBER;
    }
    return effectivePalette(p);
}
// Canonical optional stops plus displayed direction. Shared Custom uses XOR.
static inline const CsgGradient * gradientResolve(int meter, Paint p, int preview, int *reverse) {
    *reverse = p.reverse;
    if (preview && gradientPreviewApplies(meter, p)) {
        *reverse = gradientDraft.reverse;
        if (gradientTarget == CSG_GLOBAL && meter != CSG_GLOBAL) *reverse ^= p.reverse;
        return &gradientDraft.value;
    }
    if (effectivePalette(p) != CUSTOM) return NULL;
    int target = p.palette == SHARED ? CSG_GLOBAL : meter;
    const CsgEntry *e = gradientStored(target);
    if (!e || !e->has_stops) return NULL;
    if (target == CSG_GLOBAL) *reverse ^= e->global_reverse;
    return &e->gradient;
}
static inline uint32_t gradientSwatch(int meter, Paint p, double t) {
    int reverse, id = effectivePalette(p);
    const CsgGradient *g = gradientResolve(meter, p, 0, &reverse);
    int i = (int)(unit(t) * 511 + .5);
    if (reverse) i = 511 - i;
    return g ? csg_sample_unchecked(g, i / 511., vivid) : sampleStop(id, i / 511., &p);
}
static inline void gradientImportGlobal(CsgGradient *g, int *reverse) {
    const CsgEntry *e = gradientStored(CSG_GLOBAL);
    if (e && e->has_stops) {
        *g = e->gradient;
        *reverse = e->global_reverse;
        return;
    }
    uint32_t colors[3] = {opt.start & 0xffffff, style.mid & 0xffffff, opt.end & 0xffffff};
    if (!style.useMid) colors[1] = colors[2];
    csg_init_uniform(g, CSG_LEGACY_HSV, colors, style.useMid ? 3 : 2);
    *reverse = 0;
}
static inline void gradientImport(int meter, int fixedEmber, CsgGradient *g, int *reverse) {
    if (meter == CSG_GLOBAL) { gradientImportGlobal(g, reverse); return; }
    Paint p = work.paint[meter];
    int id = fixedEmber ? EMBER : effectivePalette(p);
    if (id == CUSTOM && p.palette == SHARED) {
        gradientImportGlobal(g, reverse);
        *reverse ^= p.reverse;
        return;
    }
    *reverse = fixedEmber ? 0 : p.reverse;
    if (id == CUSTOM) {
        const CsgEntry *e = gradientStored(meter);
        if (e && e->has_stops) { *g = e->gradient; return; }
        uint32_t colors[3] = {p.stops[0]&0xffffff, p.stops[1]&0xffffff, p.stops[2]&0xffffff};
        csg_init_uniform(g, CSG_LEGACY_HSV, colors, 3);
    } else {
        uint32_t colors[7]; unsigned n = id == MONO ? 2 : 7;
        for (unsigned i = 0; i < n; i++) colors[i] = sampleStop(id, i/(double)(n-1), &p)&0xffffff;
        csg_init_uniform(g, CSG_RGB_UNIFORM, colors, n);
    }
}
static inline void gradientStoreStops(int target, const CsgGradient *g, int globalReverse) {
    gradientBind(target, 0);
    CsgEntry *e = &gradientBank.entry[target];
    e->has_stops = 1; e->gradient = *g;
    e->global_reverse = target == CSG_GLOBAL ? globalReverse : 0;
}
