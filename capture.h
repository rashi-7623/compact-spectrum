// Windows shared-mode loopback. Convert the endpoint mix into interleaved stereo.
static void resetLongHistory(void) {
    if (longRing) memset(longRing, 0, LONG_TRACE_CAPACITY * 2 * sizeof(double));
    longCursor = 0;
    longQuiet = LONG_TRACE_CAPACITY;
    longDirty = 1;
}
static void disconnect(void) {
    if (rate || capture) {
        resetLongHistory();
        suspendBass(&audioHistory);
    }
    if (client) IAudioClient_Stop(client);
    if (capture) IAudioCaptureClient_Release(capture);
    if (client) IAudioClient_Release(client);
    CoTaskMemFree(endpoint);
    endpoint = NULL;
    capture = NULL;
    client = NULL;
    if (rate && panel) InvalidateRect(panel, NULL, FALSE);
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
    resetBass();
    quietSamples = length;
    resetGraph = 1;
    memset(ring, 0, length * sizeof(double));
    resetLongHistory();
    if (panel) InvalidateRect(panel, NULL, FALSE);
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
    int span = traceSpan(LONG_TRACE_CAPACITY, rate ? rate : longTraceRate, 180);
    for (int packet = 0; capture && packet < 64; packet++) {
        BYTE *data = NULL;
        UINT32 frames = 0;
        DWORD flags = 0;
        UINT64 position = 0, packetTime = 0;
        HRESULT hr = IAudioCaptureClient_GetBuffer(capture, &data, &frames, &flags,
                                                   flowRecords ? &position : NULL,
                                                   flowRecords ? &packetTime : NULL);
        if (hr == AUDCLNT_S_BUFFER_EMPTY) break;
        if (FAILED(hr)) {
            disconnect();
            break;
        }
        captureEnd += frames;
        if (flowRecords) flowEvent("packet", frames, flags, position, packetTime);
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
            // Separate history; never change the FFT ring or its quiet gate.
            if (longRing) {
                longRing[2 * longCursor] = v[0];
                longRing[2 * longCursor + 1] = v[1];
                if (++longCursor == LONG_TRACE_CAPACITY) longCursor = 0;
                if (v[0] || v[1]) {
                    longQuiet = 0;
                    longDirty = 1;
                } else if (longQuiet < span) {
                    longQuiet++;
                    longDirty = 1;
                }
            }
        }
        IAudioCaptureClient_ReleaseBuffer(capture, frames);
    }
    if ((now - lastPacket > 90 || !capture) && quietSamples < length) {
        memset(ring, 0, length * sizeof(double));
        quietSamples = length;
    }
    if (longRing && (now - lastPacket > 90 || !capture) && longQuiet < span) resetLongHistory();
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
// Publish up to the full selectable 180 ms, so changing Time span while
// frozen can still read the same historical interval. Unfilled history is zero.
static int snapshotLongTrace(void) {
    if (!longRing || !longTrace || !longDirty) return 0;
    int hz = rate ? rate : (longTraceRate ? longTraceRate : (displayRate ? displayRate : 48000));
    int frames = traceSpan(LONG_TRACE_CAPACITY, hz, 180);
    int first = (longCursor + LONG_TRACE_CAPACITY - frames) % LONG_TRACE_CAPACITY;
    int contiguous = min(frames, LONG_TRACE_CAPACITY - first);
    memcpy(longTrace, longRing + first * 2, contiguous * 2 * sizeof(double));
    memcpy(longTrace + contiguous * 2, longRing, (frames - contiguous) * 2 * sizeof(double));
    longTraceFrames = frames;
    longTraceRate = hz;
    longDirty = 0;
    return 1;
}
