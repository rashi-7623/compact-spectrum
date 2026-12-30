#pragma once
#include <math.h>
#include <complex.h>

// C11 equivalent of main.blood for hosts without the Blood toolchain.
// Real = left, imaginary = right. Sum the two mirror bins so a stereo
// signal with inverted polarity on one side still has the correct level.
enum { N = 8192 };
static void analyze(const double *stereo, double *db) {
    static double window[N];
    static double complex roots[N / 2], bins[N];
    const double tau = 6.283185307179586;
    if (!window[N / 2]) {
        for (int i = 0; i < N; i++)
            window[i] = .5 - .5 * cos(tau * i / N);
        for (int i = 0; i < N / 2; i++)
            roots[i] = cexp(-I * tau * i / N);
    }
    for (int i = 0, j = 0; i < N; i++) {
        bins[j] = window[i] * (stereo[2 * i] + I * stereo[2 * i + 1]);
        int bit = N / 2;
        while (j & bit) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
    }
    for (int size = 2; size <= N; size *= 2)
        for (int base = 0; base < N; base += size)
            for (int k = 0; k < size / 2; k++) {
                double complex a = bins[base + k], b = bins[base + k + size / 2] * roots[k * (N / size)];
                bins[base + k] = a + b;
                bins[base + k + size / 2] = a - b;
            }
    db[0] = -120;
    for (int k = 1; k < N / 2; k++) {
        double complex a = bins[k], b = bins[N - k];
        db[k] = 10 * log10(creal(a * conj(a) + b * conj(b)) * (4.0 / (N * N)) + 1e-12);
    }
}
