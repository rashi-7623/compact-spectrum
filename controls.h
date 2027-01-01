// Meter controls and bounds, shared by rendering and input.
enum { METERS, LAYOUT, DISPLAY, COLORS, PLACEMENT, PRESETS, TAB_COUNT, TUNE = TAB_COUNT };
enum {
    VALUE,
    TOGGLE,
    CHOICES,
    SWATCHES,
    MEDIA,
    SIZES,
    PLACE,
    EQUALIZE,
    SLOTS,
    LOGIN,
    SCENE,
    GRADIENT,
    MONITOR,
    ANCHOR,
    STREAM,
    PAINT,
    DEPTH,
    ADVANCED
};
typedef struct {
    const char *title;
    int *value, min, max, logarithmic;
    const char *suffix;
    int kind, n;
    const char *names[7];
} Row;
static int tune;
#define SL(name, var, lo, hi, u) {name, &var, lo, hi, 0, u}
#define HZ(name, var, lo, hi) {name, &var, lo, hi, 1, " Hz"}
#define PICK(name, var, count, ...)                                                                          \
    {                                                                                                        \
        name, &var, 0, count - 1, 0, 0, CHOICES, count, { __VA_ARGS__ }                                      \
    }
#define SWITCH(name, var) {name, &var, 0, 1, 0, 0, TOGGLE}
#define ACTION(name, type) {name, 0, 0, 0, 0, 0, type}
static Row meterRows[][15] = {
    {SWITCH("Grid (all views)", opt.grid), PICK("Shape", style.spectrum, 3, "Filled", "Line", "Bars"),
     PICK("Color by", style.map, 2, "Level", "Frequency"), SL("Rise time", options.smooth, 0, 300, " ms"),
     SL("Decay", opt.release, 10, 160, " dB/s"), SL("Threshold", opt.gate, -120, 0, " dBFS"),
     SWITCH("Peak markers", hold), SL("Spacing", opt.spacing, 3, 24, " px"),
     HZ("Low frequency", opt.low, 20, 19999), HZ("High frequency", opt.high, 21, 20000),
     SL("Minimum level", opt.floor, -120, 0, " dBFS"), SL("Maximum level", opt.ceil, -96, 12, " dBFS"),
     SWITCH("Peak readout", opt.info)},
    {PICK("Channels", style.waveChannels, 4, "L / R", "Left", "Right", "Split"),
     SL("History", style.waveMs, 250, 5000, " ms"),
     {"Fixed gain", &style.waveGain, 10, 3200, 1, "%"},
     PICK("Color by", dynamics.waveInk, 4, "Peak Hz", "Level", "Time", "Tone"),
     PICK("Amplitude", display.waveLinear, 2, "dB", "Linear"),
     SL("dB floor", display.waveFloor, -120, -12, " dBFS")},
    {PICK("Color map", style.heatMap, 2, "Ember", "Palette"),
     PICK("Scale", style.heatScale, 3, "Log", "Linear", "Mel"),
     SL("Column time", style.heatSpeed, 5, 50, " ms"), SL("Gain", style.heatGain, -24, 36, " dB"),
     HZ("Low frequency", style.heatLow, 20, 19999), HZ("High frequency", style.heatHigh, 21, 20000)},
    {PICK("Projection", style.stereoView, 4, "Wide", "Linear", "XY", "Fan"),
     {"Fixed gain", &style.stereoZoom, 10, 3200, 1, "%"},
     SL("Point size", style.stereoPoint, 1, 5, " px")},
    {SL("Sensitivity", work.sensitivity, 100, 600, "%"),
     SL("RMS window", style.rmsTime, 10, 2000, " ms"), SL("Peak window", dynamics.peakMs, 5, 500, " ms"),
     SL("Rise time", dynamics.riseMs, 0, 500, " ms"), SL("Decay", dynamics.decayDb, 5, 240, " dB/s"),
     SWITCH("Dynamic color", dynamics.reactiveBars), SL("Minimum level", style.rmsFloor, -120, -12, " dBFS"),
     SWITCH("Peak markers", style.rmsPeaks), PICK("Style", style.rmsStyle, 2, "Segments", "Solid")},
    {PICK("Channels", style.scopeChannel, 5, "Both", "L", "R", "Mix", "L / R"),
     SL("Time span", style.scopeMs, 1, 40, " ms"),
     PICK("Trigger", style.scopeTrigger, 2, "Free run", "Rising edge"),
     {"Fixed gain", &style.scopeGain, 10, 3200, 1, "%"}},
    {SL("0 VU reference", style.vuReference, -30, -6, " dBFS"), SL("Averaging", style.vuTime, 50, 1500, " ms"),
     SL("Scale below zero", style.vuScale, 10, 40, " dB")},
    {SL("Time span", work.traceMs, 10, 180, " ms"),
     PICK("Channels", work.traceChannel, 4, "Both", "Left", "Right", "Mix"),
     SL("Gain", work.traceGain, 10, 500, "%"), SWITCH("Fill", work.traceFill)}};
static Row displayRows[] = {PICK("Scale", display.live, 2, "Fixed", "Live"),
                            {"Min. live gain", &display.minimum, 10, 3199, 1, "%"},
                            {"Max. live gain", &display.maximum, 11, 3200, 1, "%"},
                            SL("Averaging", dynamics.averageMs, 100, 3000, " ms"),
                            SL("Response", display.responseMs, 120, 2000, " ms"),
                            {0}};
static Row basics[] = {PICK("Layout", layout.shape, 3, "Grid", "Row", "Column"),
                       ACTION("Pane sizes", EQUALIZE),
                       SWITCH("Grid (all views)", opt.grid),
                       SWITCH("Axis labels on hover", opt.labels),
                       {0}};
static Row colorRows[] = {
    PICK("Theme", opt.light, 2, "Dark", "Light"),
    PICK("Palette", opt.palette, 7, "Level", "Ice", "Fire", "Ember", "RGB", "Mono", "Custom"),
    ACTION("Current palette", GRADIENT),
    SL("Color trim", display.colorTrim, -24, 24, " dB"),
    ACTION("Background", MEDIA),
#ifdef COMPACT_NATIVE_BACKGROUND
    SL("Darkness", backgroundDarkness, 0, 100, "%"),
    SL("Media opacity", backgroundOpacity, 0, 100, "%"),
#endif
    PICK("UI motion", animationMode, 3, "System", "On", "Off"),
    {0}};
static Row windowRows[] = {ACTION("Placement", PLACE),
                           ACTION("Monitor", MONITOR),
                           ACTION("Snap to", ANCHOR),
                           ACTION("Strip size", DEPTH),
                           ACTION("Window size", SIZES),
                           SL("Width", opt.width, 416, 7680, " px"),
                           SL("Height", opt.height, 104, 4320, " px"),
                           SL("Opacity", opt.opacity, 20, 100, "%"),
                           SWITCH("Transparent plot", opt.clear),
                           SL("UI scale", opt.zoom, 80, 140, "%"),
                           {0}};
static Row desktopRows[] = {ACTION("Placement", PLACE),
                            SL("Desktop opacity", style.desktopOpacity, 10, 100, "%"),
#if !defined(COMPACT_NATIVE_BACKGROUND) || !defined(COMPACT_DESKTOP_FIXTURE)
                            SWITCH("Protect icons", style.iconSafe),
#endif
                            SL("Screen inset", style.desktopMargin, 0, 100, " px"),
                            {0}};
static Row presetRows[] = {ACTION("Quick setup", SCENE),
                           ACTION("My presets", SLOTS),
                           ACTION("Stream", STREAM),
                           ACTION("Start at sign-in", LOGIN),
                           {0}};
static Row *rowsFor(int section, int desktop) {
    switch (section) {
    case LAYOUT:
        return basics;
    case DISPLAY:
        return displayRows;
    case TUNE:
        return meterRows[tune];
    case COLORS:
        return colorRows;
    case PLACEMENT:
        return desktop ? desktopRows : windowRows;
    default:
        return presetRows;
    }
}
#undef PICK
#undef SWITCH
#undef ACTION
#undef SL
#undef HZ
