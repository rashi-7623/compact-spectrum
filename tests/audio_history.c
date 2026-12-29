#include "../audio_history.h"
#include <assert.h>
#include <stdio.h>
static AudioHistory data;
int main(void) {
    unsigned rates[] = {44100, 48000, 96000};
    for (int j = 0; j < 3; j++) {
        unsigned rate = rates[j];
        historyReset(&data, rate);
        for (unsigned i = 0; i < rate; i++) {
            double s = 0.5 * sin(6.283185307179586 * 1000 * i / rate);
            historySample(&data, (double[]){s, -s});
        }
        assert(data.head == 200 && data.phase == 0);
        Levels a = historyLevels(&data);
        assert(fabs(a.rms[0] - sqrt(.125)) < 1e-8);
        assert(fabs(a.correlation + 1) < 1e-8);
        assert(fabs(a.peak[1] - .5) < .001);
        for (int t = 16; t <= 288; t += 16)
            historySilence(&data, t);
        historySilence(&data, 300);
        assert(data.head == 260);
        assert(historyLevels(&data).rms[0] == 0);
        historySilence(&data, 6000);
        assert(historyLevels(&data).peak[1] == 0);
    }
    puts("OK: 44.1/48/96 kHz, RMS, peak, phase, silence timing");
}
