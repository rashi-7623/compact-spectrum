#include "../linux/fft.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    static double s[N * 2], db[N / 2];
    analyze(s, db);
    assert(db[500] < -110);
    int bins[] = {4, 171, 3413};
    for (int j = 0; j < 3; j++) {
        int k = bins[j];
        for (int i = 0; i < N; i++) {
            s[2 * i] = .5 * sin(6.283185307179586 * i * k / N);
            s[2 * i + 1] = -s[2 * i];
        }
        analyze(s, db);
        assert(fabs(db[k] + 6.0206) < .01 && db[k + 2] < -100);
    }
    puts("OK: Linux stereo FFT calibration");
}
