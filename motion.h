// Monotonic milliseconds supplied by the host. No idle ticks are needed.
#pragma once
typedef struct {
    double from, target, start;
    const void *key;
} Motion;
static double glide(Motion *m, const void *key, double target, double now, int enabled, int *moving) {
    if (!enabled || m->key != key) {
        *m = (Motion){target, target, now, key};
        return target;
    }
    double t = (now - m->start) / 205.;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    // Immediate feedback, then decelerate toward the selected value.
    double remaining = (1 - t) * (1 - t) * (1 - t);
    double current = m->target + (m->from - m->target) * remaining;
    if (target != m->target) *m = (Motion){current, target, now, key};
    if (target != current) *moving = 1;
    return current;
}
