// Windows shared-mode loopback. Convert the endpoint mix into interleaved stereo.
static void disconnect(void) {
    if (client) IAudioClient_Stop(client);
    if (capture) IAudioCaptureClient_Release(capture);
    if (client) IAudioClient_Release(client);
    CoTaskMemFree(endpoint);
    endpoint = NULL;
    capture = NULL;
    client = NULL;
    rate = 0;
}
#define TRY(x)                                                                                         \
    if (FAILED(x)) goto end
static void connectOutput(size_t length) {
    IMMDevice *dev = NULL;
    LPWSTR id = NULL;
    WAVEFORMATEX *fmt = NULL;
    int ok = 0;
    if (!list) TRY(CoCreateInstance(&enumerator, NULL, CLSCTX_ALL, &devices, (void **)&list));
    TRY(IMMDeviceEnumerator_GetDefaultAudioEndpoint(list, eRender, eConsole, &dev));
    TRY(IMMDevice_GetId(dev, &id));
    if (endpoint && !lstrcmpW(id, endpoint)) {
        ok = 1;
        goto end;
    }
    disconnect();
    TRY(IMMDevice_Activate(dev, &clientID, CLSCTX_ALL, NULL, (void **)&client));
    TRY(IAudioClient_GetMixFormat(client, &fmt));
    int tag = fmt->wFormatTag;
    if (tag == WAVE_FORMAT_EXTENSIBLE && fmt->cbSize >= 22)
        tag = ((WAVEFORMATEXTENSIBLE *)fmt)->SubFormat.Data1;
    channels = fmt->nChannels;
    bits = fmt->wBitsPerSample;
    fp = tag == 3;
    if (!channels || !(fp ? bits == 32 : tag == 1 && (bits == 16 || bits == 24 || bits == 32)))
        goto end;
    TRY(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000,
                                0, fmt, NULL));
    TRY(IAudioClient_GetService(client, &captureID, (void **)&capture));
    TRY(IAudioClient_Start(client));
    rate = fmt->nSamplesPerSec;
    captureEnd = 0;
    endpoint = id;
    id = NULL;
    ok = 1;
    historyReset(&audioHistory, rate);
    quietSamples = length;
    resetGraph = 1;
    memset(ring, 0, length * sizeof(double));
end:
    if (!ok) disconnect();
    if (dev) IMMDevice_Release(dev);
    CoTaskMemFree(id);
    CoTaskMemFree(fmt);
}
static double sample(const BYTE *p, int i) {
    if (fp) return ((const float *)p)[i];
    if (bits == 16) return ((const short *)p)[i] / 32768.0;
    if (bits == 32) return ((const int *)p)[i] / 2147483648.0;
    p += 3 * i;
    return (p[0] + 256 * p[1] + 65536 * (signed char)p[2]) / 8388608.0;
}
static void pollAudio(size_t length) {
    ULONGLONG now = GetTickCount64();
    if (now >= checkAt) {
        connectOutput(length);
        checkAt = now + 1200;
    }
    received = 0;
    for (int packet = 0; capture && packet < 64; packet++) {
        BYTE *data = NULL;
        UINT32 frames = 0;
        DWORD flags = 0;
        HRESULT hr = IAudioCaptureClient_GetBuffer(capture, &data, &frames, &flags, NULL, NULL);
        if (hr == AUDCLNT_S_BUFFER_EMPTY) break;
        if (FAILED(hr)) {
            disconnect();
            break;
        }
        captureEnd += frames;
        received = 1;
        lastPacket = now;
        for (UINT32 i = 0; i < frames; i++) {
            double v[2] = {0, 0};
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                for (int c = 0; c < channels; c++) {
                    double s = sample(data, i * channels + c);
                    if (!isfinite(s)) continue;
                    if (c < 2)
                        v[c] = s;
                    else if (c == 2 || c == 3) {
                        v[0] += s * 0.5;
                        v[1] += s * 0.5;
                    } else
                        v[c % 2] += s * 0.7071;
                }
                if (channels == 1) v[1] = v[0];
            }
            if (!paused) historySample(&audioHistory, v);
            if (v[0] != 0 || v[1] != 0)
                quietSamples = 0;
            else if (quietSamples < length)
                quietSamples += 2;
            for (int c = 0; c < 2; c++) {
                ring[cursor++] = v[c];
            }
            if (cursor == length) cursor = 0;
        }
        IAudioCaptureClient_ReleaseBuffer(capture, frames);
    }
    if ((now - lastPacket > 90 || !capture) && quietSamples < length) {
        memset(ring, 0, length * sizeof(double));
        quietSamples = length;
    }
    if (received || paused)
        audioHistory.silenceClock = now;
    else if (now - lastPacket > 90)
        historySilence(&audioHistory, now);
    silent = quietSamples >= length;
}
static void copyRing(double *target, size_t length) {
    memcpy(target, ring + cursor, (length - cursor) * sizeof(double));
    memcpy(target + length - cursor, ring, cursor * sizeof(double));
}
// Snapshot the sample buffer and its end position together. Both the normal
// and modal readers use this, so a frozen trace retains its sampling phase.
static void snapshotTrace(const double *ordered, size_t length) {
    if (ordered)
        memcpy(trace, ordered, length * sizeof(double));
    else
        copyRing(trace, length);
    traceEnd = captureEnd;
}
