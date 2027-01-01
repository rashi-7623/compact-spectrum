#pragma once
// Optional explicit wire. Unknown/corrupt data is a read-only fallback, not a
// license to overwrite it. All writes occur in the existing staged profile.
static int gradientOpaque, gradientRecordKnown;
static __declspec(noinline) int readGradientRecord(LPCWSTR file, LPCWSTR section, LPCWSTR key, CsgBank *out) {
    if (!file || !*file) return 0;
    uint8_t *wire = malloc(CSG_WIRE_BYTES);
    if (!wire) return -1;
    int ok = GetPrivateProfileStructW(section, key, wire, CSG_WIRE_BYTES, file);
    if (ok) {
        ok = csg_decode(out, wire, CSG_WIRE_BYTES);
        free(wire);
        return ok ? 1 : -1;
    }
    free(wire);
    WCHAR a[4], b[4];
    GetPrivateProfileStringW(section, key, L"~", a, ARRAYSIZE(a), file);
    GetPrivateProfileStringW(section, key, L"!", b, ARRAYSIZE(b), file);
    // Two distinct defaults distinguish absence from a malformed value that
    // happens to equal one default. Preserve even such opaque key contents.
    return a[0] == L'~' && !a[1] && b[0] == L'!' && !b[1] ? 0 : -1;
}
static __declspec(noinline) int gradientRecordStatus(LPCWSTR file, LPCWSTR section, LPCWSTR key) {
    CsgBank *scratch = calloc(1, sizeof *scratch);
    if (!scratch) return -1;
    int status = readGradientRecord(file, section, key, scratch);
    free(scratch);
    return status;
}
static __declspec(noinline) int writeGradientRecord(LPCWSTR file, LPCWSTR section, LPCWSTR key,
                                                     const CsgBank *bank) {
    // Also check the staged copy, in case another version changed it since load.
    if (gradientRecordStatus(file, section, key) < 0) return 0;
    uint8_t *wire = malloc(CSG_WIRE_BYTES);
    if (!wire) return 0;
    int ok = csg_encode(bank, wire, CSG_WIRE_BYTES) &&
             WritePrivateProfileStructW(section, key, wire, CSG_WIRE_BYTES, file);
    free(wire);
    return ok;
}
