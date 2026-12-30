// All callbacks run on GTK's main loop. Never fall back to a microphone.
#pragma once
#include <pulse/pulseaudio.h>
#include <pulse/glib-mainloop.h>

enum { SAMPLE_RATE = 48000 };
static pa_glib_mainloop *loop;
static pa_context *server;
static pa_stream *monitor;
static char *sink;
static double ring[N * 2], samples[N * 2], db[N / 2];
static int cursor, dirty;
static gint64 lastPacket;

static void clearAudio(void) {
    memset(ring, 0, sizeof ring);
    memset(samples, 0, sizeof samples);
    historyReset(&audioHistory, SAMPLE_RATE);
    cursor = 0;
    traceEnd = 0;
    dirty = resetGraph = 1;
    lastPacket = 0;
}

static void readAudio(pa_stream *stream, size_t bytes, void *data) {
    const void *buffer;
    if (pa_stream_peek(stream, &buffer, &bytes) < 0 || !bytes) return;
    if (!paused) {
        const float *p = buffer;
        for (size_t i = 0; i < bytes / (2 * sizeof(float)); i++) {
            double v[2] = {0};
            for (int c = 0; c < 2; c++) {
                if (p && isfinite(p[i * 2 + c])) v[c] = fmax(-8., fmin(8., p[i * 2 + c]));
                ring[cursor++] = v[c];
            }
            if (cursor == 2 * N) cursor = 0;
            historySample(&audioHistory, v);
            traceEnd++;
        }
        dirty = 1;
        lastPacket = g_get_monotonic_time();
    }
    pa_stream_drop(stream);
}

static void stopMonitor(void) {
    if (monitor) {
        pa_stream_set_read_callback(monitor, NULL, NULL);
        pa_stream_disconnect(monitor);
        pa_stream_unref(monitor);
        monitor = NULL;
    }
    g_clear_pointer(&sink, g_free);
    clearAudio();
}

static void serverInfo(pa_context *c, const pa_server_info *info, void *data) {
    if (!info || !info->default_sink_name) {
        stopMonitor();
        return;
    }
    if (sink && !strcmp(sink, info->default_sink_name)) return;
    stopMonitor();
    sink = g_strdup(info->default_sink_name);
    pa_sample_spec spec = {PA_SAMPLE_FLOAT32NE, SAMPLE_RATE, 2};
    pa_buffer_attr attr = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, 480 * 2 * sizeof(float)};
    monitor = pa_stream_new(c, "Output monitor", &spec, NULL);
    char *source = g_strconcat(sink, ".monitor", NULL);
    if (monitor) pa_stream_set_read_callback(monitor, readAudio, NULL);
    if (!monitor || pa_stream_connect_record(monitor, source, &attr, PA_STREAM_ADJUST_LATENCY | PA_STREAM_DONT_MOVE) < 0)
        stopMonitor();
    g_free(source);
}

static void findOutput(void) {
    pa_operation *op = pa_context_get_server_info(server, serverInfo, NULL);
    if (op) pa_operation_unref(op);
}
static void outputChanged(pa_context *c, pa_subscription_event_type_t event, uint32_t index, void *data) {
    if ((event & PA_SUBSCRIPTION_EVENT_FACILITY_MASK) == PA_SUBSCRIPTION_EVENT_SERVER) findOutput();
}
static void connectionChanged(pa_context *c, void *data) {
    if (pa_context_get_state(c) != PA_CONTEXT_READY) return;
    pa_context_set_subscribe_callback(c, outputChanged, NULL);
    pa_operation *op = pa_context_subscribe(c, PA_SUBSCRIPTION_MASK_SERVER, NULL, NULL);
    if (op) pa_operation_unref(op);
    findOutput();
}
static void disconnectAudio(void) {
    stopMonitor();
    if (server) {
        pa_context_set_state_callback(server, NULL, NULL);
        pa_context_disconnect(server);
        pa_context_unref(server);
        server = NULL;
    }
}
static gboolean reconnect(gpointer data) {
    if (!server || !PA_CONTEXT_IS_GOOD(pa_context_get_state(server))) {
        disconnectAudio();
        server = pa_context_new(pa_glib_mainloop_get_api(loop), "Compact Spectrum");
        if (server) {
            pa_context_set_state_callback(server, connectionChanged, NULL);
            if (pa_context_connect(server, NULL, PA_CONTEXT_NOAUTOSPAWN, NULL) < 0) disconnectAudio();
        }
    } else if (pa_context_get_state(server) == PA_CONTEXT_READY &&
               (!monitor || !PA_STREAM_IS_GOOD(pa_stream_get_state(monitor)))) {
        stopMonitor();
        findOutput();
    }
    return G_SOURCE_CONTINUE;
}
static void updateTrace(void) {
    if (!paused && lastPacket && g_get_monotonic_time() - lastPacket > 200000) clearAudio();
    if (!dirty) return;
    memcpy(samples, ring + cursor, (2 * N - cursor) * sizeof(double));
    memcpy(samples + 2 * N - cursor, ring, cursor * sizeof(double));
    if (mode == SPECTRUM || mode == SPECTROGRAM) analyze(samples, db);
    dirty = 0;
}
