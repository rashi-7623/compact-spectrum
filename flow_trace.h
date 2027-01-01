// Optional bounded diagnostics. No audio samples, file paths from capture or
// per-frame I/O. Set COMPACT_FLOW_TRACE to a new local CSV pathname to opt in.
// Only the window thread records events; fill a circular buffer until close.
enum { FLOW_LIMIT = 32768 };
typedef struct {
    LONGLONG time;
    ULONGLONG captured, shown, a, b, device, packetTime;
    const char *kind;
} FlowRecord;
static FlowRecord *flowRecords;
static HANDLE flowFile;
static ULONGLONG flowCount;
static void flowOpen(void) {
    DWORD capacity = GetEnvironmentVariableW(L"COMPACT_FLOW_TRACE", NULL, 0);
    if (!capacity || capacity > 32768) return;
    WCHAR *path = calloc(capacity, sizeof *path);
    if (!path) return;
    DWORD n = GetEnvironmentVariableW(L"COMPACT_FLOW_TRACE", path, capacity);
    if (!n || n >= capacity) {
        free(path);
        return;
    }
    flowRecords = calloc(FLOW_LIMIT, sizeof *flowRecords);
    if (!flowRecords) {
        free(path);
        return;
    }
    HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    free(path);
    if (file == INVALID_HANDLE_VALUE) {
        free(flowRecords);
        flowRecords = NULL;
        return;
    }
    flowFile = file;
    flowCount = 0;
}
static void flowEvent(const char *kind, ULONGLONG a, ULONGLONG b,
                      ULONGLONG device, ULONGLONG packetTime) {
    if (!flowRecords) return;
    LARGE_INTEGER time;
    QueryPerformanceCounter(&time);
    flowRecords[flowCount++ % FLOW_LIMIT] =
        (FlowRecord){time.QuadPart, captureEnd, traceEnd, a, b, device, packetTime, kind};
}
static void flowClose(void) {
    if (!flowRecords) return;
    char row[256];
    DWORD written;
    int len = snprintf(row, sizeof row, "qpc_frequency,%lld,overwritten,%llu\n"
                       "qpc,kind,capture_end,trace_end,a,b,device_position,packet_qpc_100ns\n",
                       frequency.QuadPart, flowCount > FLOW_LIMIT ? flowCount - FLOW_LIMIT : 0);
    WriteFile(flowFile, row, len, &written, NULL);
    for (ULONGLONG i = flowCount > FLOW_LIMIT ? flowCount - FLOW_LIMIT : 0; i < flowCount; i++) {
        FlowRecord *r = &flowRecords[i % FLOW_LIMIT];
        len = snprintf(row, sizeof row, "%lld,%s,%llu,%llu,%llu,%llu,%llu,%llu\n",
                       r->time, r->kind, r->captured, r->shown, r->a, r->b, r->device, r->packetTime);
        if (!WriteFile(flowFile, row, len, &written, NULL) || written != (DWORD)len) break;
    }
    CloseHandle(flowFile);
    free(flowRecords);
    flowRecords = NULL;
    flowFile = NULL;
}
#define FLOW(kind, a, b) do { if (flowRecords) flowEvent(kind, a, b, 0, 0); } while (0)
