// Local background media only. No audio stream is selected by the video reader.
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propidl.h>
typedef struct {
    UINT version;
    void *callback;
    BOOL thread, codecs;
} Startup;
typedef struct {
    UINT id, length;
    WORD type;
    void *value;
} Property;
extern int GdiplusStartup(ULONG_PTR *, Startup *, void *);
extern void GdiplusShutdown(ULONG_PTR);
extern int GdipLoadImageFromFile(const WCHAR *, void **);
extern int GdipDisposeImage(void *);
extern int GdipGetImageWidth(void *, UINT *);
extern int GdipGetImageHeight(void *, UINT *);
extern int GdipImageGetFrameCount(void *, const GUID *, UINT *);
extern int GdipImageSelectActiveFrame(void *, const GUID *, UINT);
extern int GdipGetPropertyItemSize(void *, UINT, UINT *);
extern int GdipGetPropertyItem(void *, UINT, UINT, Property *);
extern int GdipCreateFromHDC(HDC, void **);
extern int GdipDrawImageRectI(void *, void *, int, int, int, int);
extern int GdipSetInterpolationMode(void *, int);
extern int GdipSetPixelOffsetMode(void *, int);
extern int GdipDeleteGraphics(void *);
static const GUID timeDimension = {
    0x6aedbd6d, 0x3fb5, 0x418a, {0x83, 0xa6, 0x7f, 0x45, 0x22, 0x9d, 0xc8, 0x72}};
static const GUID enableProcessing = {
    0xfb394f3d, 0xccf1, 0x42ee, {0xbb, 0xb3, 0xf9, 0xb8, 0x45, 0xd5, 0x68, 0x1d}};
static ULONG_PTR gdip;
static int mfReady;
typedef struct {
    void *image;
    Property *delays;
    UINT count, index, w, h;
    IMFSourceReader *reader;
    struct VideoWorker *worker;
    BYTE *pixels;
    LONG stride;
    RECT aperture; // Display rectangle inside the (possibly padded) decoded buffer.
    ULONGLONG next;
    LONGLONG timestamp;
    HDC cache;
    HBITMAP bitmap;
    int cw, ch, light;
} Media;
// One frame of lookahead. The UI and decoder exchange ownership of the back
// buffer through auto-reset events, never while either side is drawing into it.
typedef struct VideoWorker {
    Media frame;
    HANDLE thread, request, ready;
    volatile LONG stop;
    int started, ok;
} VideoWorker;
static Media media;
static int mediaShown(void) { return !opt.clear && (media.image || media.pixels); }
static void clearCache(Media *m) {
    if (m->cache) DeleteDC(m->cache);
    if (m->bitmap) DeleteObject(m->bitmap);
    m->cache = NULL;
    m->bitmap = NULL;
}
static void disposeMedia(Media *m) {
    VideoWorker *v = m->worker;
    if (v) {
        if (v->thread) {
            InterlockedExchange(&v->stop, 1);
            SetEvent(v->request);
            WaitForSingleObject(v->thread, INFINITE);
            CloseHandle(v->thread);
        }
        if (v->request) CloseHandle(v->request);
        if (v->ready) CloseHandle(v->ready);
        free(v->frame.pixels);
        free(v);
    }
    clearCache(m);
    if (m->image) GdipDisposeImage(m->image);
    if (m->reader) IMFSourceReader_Release(m->reader);
    free(m->delays);
    free(m->pixels);
    *m = (Media){0};
}
// The decoder may pad RGB32 rows or height. Keep its full buffer and stride,
// but display the valid integer aperture rather than undecoded padding.
static RECT videoAperture(IMFMediaType *type, UINT width, UINT height) {
    UINT32 panScan = 0;
    IMFMediaType_GetUINT32(type, &MF_MT_PAN_SCAN_ENABLED, &panScan);
    const GUID *keys[] = {&MF_MT_PAN_SCAN_APERTURE, &MF_MT_MINIMUM_DISPLAY_APERTURE, &MF_MT_GEOMETRIC_APERTURE};
    for (int i = panScan ? 0 : 1; i < 3; i++) {
        MFVideoArea a;
        UINT32 bytes = 0;
        if (FAILED(IMFMediaType_GetBlob(type, keys[i], (UINT8 *)&a, sizeof a, &bytes)) || bytes != sizeof a ||
            a.OffsetX.fract || a.OffsetY.fract || a.OffsetX.value < 0 || a.OffsetY.value < 0 ||
            a.Area.cx <= 0 || a.Area.cy <= 0 || (UINT)a.OffsetX.value >= width || (UINT)a.OffsetY.value >= height ||
            (UINT)a.Area.cx > width - a.OffsetX.value || (UINT)a.Area.cy > height - a.OffsetY.value)
            continue;
        return (RECT){a.OffsetX.value, a.OffsetY.value, a.OffsetX.value + a.Area.cx, a.OffsetY.value + a.Area.cy};
    }
    return (RECT){0, 0, width, height};
}
// Some decoders report an updated media type on the first sample. Only
// accept updates that still fit both buffers and the RGB32 drawing path.
static int videoFormatFits(Media *m) {
    IMFMediaType *type = NULL;
    if (FAILED(
            IMFSourceReader_GetCurrentMediaType(m->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &type)))
        return 0;
    GUID subtype;
    UINT64 size;
    int ok = SUCCEEDED(IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &size)) &&

             SUCCEEDED(IMFMediaType_GetGUID(type, &MF_MT_SUBTYPE, &subtype)) &&
             IsEqualGUID(&subtype, &MFVideoFormat_RGB32);
    // A decoder can replace the nominal size with padded dimensions on
    // the very first sample. Once the worker exists the buffers are fixed.
    if (ok && size != (((UINT64)m->w << 32) | m->h)) {
        UINT w = size >> 32, h = (UINT)size;
        if (m->next || !w || !h || w > 8192 || h > 8192)
            ok = 0;
        else {
            BYTE *buffer = realloc(m->pixels, w * h * 4);
            if (!buffer)
                ok = 0;
            else {
                m->pixels = buffer;
                m->w = w;
                m->h = h;
            }
        }
    }
    if (ok) {
        if (FAILED(IMFMediaType_GetUINT32(type, &MF_MT_DEFAULT_STRIDE, (UINT32 *)&m->stride)))
            m->stride = -(LONG)m->w * 4;
        m->aperture = videoAperture(type, m->w, m->h);
    }
    IMFMediaType_Release(type);
    return ok;
}
static int readVideo(Media *m) {
    for (int i = 0; i < 10; i++) {
        DWORD flags = 0;
        LONGLONG ts = 0;
        IMFSample *sample = NULL;
        HRESULT hr = IMFSourceReader_ReadSample(m->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, NULL,
                                                &flags, &ts, &sample);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR) ||
            ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !videoFormatFits(m))) {
            if (sample) IMFSample_Release(sample);
            break;
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (sample) IMFSample_Release(sample);
            PROPVARIANT pos = {0};
            pos.vt = VT_I8;
            if (FAILED(IMFSourceReader_SetCurrentPosition(m->reader, &GUID_NULL, &pos))) break;
            m->timestamp = 0;
            continue;
        }
        if (!sample) continue;
        IMFMediaBuffer *buffer = NULL;
        hr = IMFSample_ConvertToContiguousBuffer(sample, &buffer);
        LONGLONG duration = 0;
        IMFSample_GetSampleDuration(sample, &duration);
        IMFSample_Release(sample);
        if (FAILED(hr)) break;
        BYTE *bytes = NULL;
        DWORD length = 0;
        IMF2DBuffer *plane = NULL;
        LONG stride = 0;
        int ok = 0;
        if (SUCCEEDED(IMFMediaBuffer_QueryInterface(buffer, &IID_IMF2DBuffer, (void **)&plane))) {
            if (SUCCEEDED(IMF2DBuffer_Lock2D(plane, &bytes, &stride))) {
                if (llabs((long long)stride) >= m->w * 4) {
                    for (UINT y = 0; y < m->h; y++)
                        memcpy(m->pixels + y * m->w * 4, bytes + (LONG_PTR)y * stride, m->w * 4);
                    ok = 1;
                }
                IMF2DBuffer_Unlock2D(plane);
            }
            IMF2DBuffer_Release(plane);
        }
        if (!ok) {
            hr = IMFMediaBuffer_Lock(buffer, &bytes, NULL, &length);
            if (SUCCEEDED(hr)) {
                UINT pitch = length % m->h == 0 ? length / m->h : abs(m->stride);
                // Hardware decoders may return padded video surfaces even for linear buffers.
                for (UINT align = 2; align <= 256; align *= 2) {
                    UINT paddedW = (m->w + align - 1) & ~(align - 1),
                         paddedH = (m->h + align - 1) & ~(align - 1);
                    if (paddedW * paddedH * 4 == length) {
                        pitch = paddedW * 4;
                        break;
                    }
                }
                if (pitch >= m->w * 4 && (UINT64)pitch * m->h <= length) {
                    for (UINT y = 0; y < m->h; y++)
                        memcpy(m->pixels + y * m->w * 4,
                               bytes + (m->stride < 0 ? m->h - y - 1 : y) * pitch, m->w * 4);
                    ok = 1;
                }
                IMFMediaBuffer_Unlock(buffer);
            }
        }
        IMFMediaBuffer_Release(buffer);
        if (!ok) break;
        if (duration <= 0) duration = ts > m->timestamp ? ts - m->timestamp : 333333;
        m->timestamp = ts;
        ULONGLONG now = GetTickCount64();
        if (!m->next || now > m->next + 250) m->next = now;
        m->next += max(8, min(1000, duration / 10000));
        return 1;
    }
    return 0;
}
static DWORD WINAPI decodeVideo(void *arg) {
    VideoWorker *v = arg;
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) {
        SetEvent(v->ready);
        return 1;
    }
    while (WaitForSingleObject(v->request, INFINITE) == WAIT_OBJECT_0) {
        if (InterlockedCompareExchange(&v->stop, 0, 0)) break;
        v->ok = readVideo(&v->frame);
        if (v->ok && v->frame.next < GetTickCount64() && !InterlockedCompareExchange(&v->stop, 0, 0))
            v->ok = readVideo(&v->frame);
        SetEvent(v->ready);
        if (!v->ok) break;
    }
    CoUninitialize();
    return 0;
}
static int startVideoWorker(Media *m) {
    VideoWorker *v = m->worker = calloc(1, sizeof *v);
    if (!v) return 0;
    // The reader belongs to m until the worker is joined. Only the worker
    // touches it after the initial frame has validated the selected file.
    v->frame = (Media){.reader = m->reader,
                       .w = m->w,
                       .h = m->h,
                       .stride = m->stride,
                       .aperture = m->aperture,
                       .timestamp = m->timestamp,
                       .next = m->next};
    v->frame.pixels = malloc(m->w * m->h * 4);
    v->request = CreateEventW(NULL, FALSE, FALSE, NULL);
    v->ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!v->frame.pixels || !v->request || !v->ready) return 0;
    v->thread = CreateThread(NULL, 0, decodeVideo, v, 0, NULL);
    return v->thread != NULL;
}
#define MEDIA_TRY(call)                                                                                 \
    if (FAILED(call)) goto done
static int loadVideo(Media *m, const WCHAR *path) {
    IMFAttributes *attrs = NULL;
    IMFMediaType *type = NULL, *actual = NULL;
    int ok = 0;
    UINT64 size = 0;
    if (!mfReady) {
        MEDIA_TRY(MFStartup(MF_VERSION, MFSTARTUP_FULL));
        mfReady = 1;
    }
    MEDIA_TRY(MFCreateAttributes(&attrs, 1));
    MEDIA_TRY(IMFAttributes_SetUINT32(attrs, &enableProcessing, TRUE));
    MEDIA_TRY(MFCreateSourceReaderFromURL(path, attrs, &m->reader));
    MEDIA_TRY(IMFSourceReader_SetStreamSelection(m->reader, MF_SOURCE_READER_ALL_STREAMS, FALSE));
    MEDIA_TRY(IMFSourceReader_SetStreamSelection(m->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE));
    MEDIA_TRY(MFCreateMediaType(&type));
    MEDIA_TRY(IMFMediaType_SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video));
    MEDIA_TRY(IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32));
    MEDIA_TRY(
        IMFSourceReader_SetCurrentMediaType(m->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, type));
    MEDIA_TRY(
        IMFSourceReader_GetCurrentMediaType(m->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &actual));
    MEDIA_TRY(IMFMediaType_GetUINT64(actual, &MF_MT_FRAME_SIZE, &size));
    m->w = size >> 32;
    m->h = (UINT)size;
    if (!m->w || !m->h || m->w > 8192 || m->h > 8192) goto done;
    if (FAILED(IMFMediaType_GetUINT32(actual, &MF_MT_DEFAULT_STRIDE, (UINT32 *)&m->stride)))
        m->stride = -(LONG)m->w * 4;
    m->aperture = videoAperture(actual, m->w, m->h);
    m->pixels = malloc(m->w * m->h * 4);
    if (m->pixels) ok = readVideo(m) && startVideoWorker(m);
done:
    if (attrs) IMFAttributes_Release(attrs);
    if (type) IMFMediaType_Release(type);
    if (actual) IMFMediaType_Release(actual);
    return ok;
}
#include <wincodec.h>
static int loadPicture(Media *m, const WCHAR *path) {
    IWICImagingFactory *factory = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *converter = NULL;
    int ok = 0;
    MEDIA_TRY(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                               &IID_IWICImagingFactory, (void **)&factory));
    MEDIA_TRY(IWICImagingFactory_CreateDecoderFromFilename(factory, path, NULL, GENERIC_READ,
                                                           WICDecodeMetadataCacheOnDemand, &decoder));
    MEDIA_TRY(IWICBitmapDecoder_GetFrame(decoder, 0, &frame));
    MEDIA_TRY(IWICBitmapFrameDecode_GetSize(frame, &m->w, &m->h));
    if (!m->w || !m->h || m->w > 16384 || m->h > 16384 || (UINT64)m->w * m->h > 64000000) goto done;
    MEDIA_TRY(IWICImagingFactory_CreateFormatConverter(factory, &converter));
    MEDIA_TRY(IWICFormatConverter_Initialize(converter, (IWICBitmapSource *)frame,
                                             &GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL,
                                             0, WICBitmapPaletteTypeCustom));
    m->pixels = malloc(m->w * m->h * 4);
    if (!m->pixels) goto done;
    MEDIA_TRY(IWICFormatConverter_CopyPixels(converter, NULL, m->w * 4, m->w * m->h * 4, m->pixels));
    ok = 1;
done:
    if (converter) IWICFormatConverter_Release(converter);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (factory) IWICImagingFactory_Release(factory);
    return ok;
}
static UINT gifDelay(Media *m) {
    if (m->delays && m->delays->length / 4 > m->index) {
        UINT ms = ((UINT *)m->delays->value)[m->index] * 10;
        if (ms >= 20) return ms;
    }
    return 100;
}
static int loadMedia(const WCHAR *path) {
    Media m = {0};
    int ok = 0;
    if (!*path) {
        disposeMedia(&media);
        memset(background, 0, sizeof background);
        return 1;
    }
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return 0;
    {
        Startup startup = {1};
        if (!gdip && GdiplusStartup(&gdip, &startup, NULL)) return 0;
        if (!GdipLoadImageFromFile(path, &m.image)) {
            GdipGetImageWidth(m.image, &m.w);
            GdipGetImageHeight(m.image, &m.h);
            GdipImageGetFrameCount(m.image, &timeDimension, &m.count);
            UINT bytes = 0;
            if (m.count > 1 && !GdipGetPropertyItemSize(m.image, 0x5100, &bytes)) {
                m.delays = malloc(bytes);
                if (m.delays && GdipGetPropertyItem(m.image, 0x5100, bytes, m.delays)) {
                    free(m.delays);
                    m.delays = NULL;
                }
            }
            m.next = GetTickCount64() + gifDelay(&m);
            ok = m.w && m.h;
        }
    }
    if (!ok) {
        disposeMedia(&m);
        ok = loadPicture(&m, path);
    }
    if (!ok) {
        disposeMedia(&m);
        ok = loadVideo(&m, path);
    }
    if (!ok) {
        disposeMedia(&m);
        return 0;
    }
    disposeMedia(&media);
    media = m;
    memset(background, 0, sizeof background);
    lstrcpynW(background, path, 2048);
    return 1;
}
static void chooseMedia(void) {
    static WCHAR file[2048];
    file[0] = 0;
    OPENFILENAMEW o = {sizeof o};
    o.hwndOwner = panel;
    o.lpstrFile = file;
    o.nMaxFile = 2048;
    o.lpstrFilter = L"All files\0*.*\0\0";
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!modalOpenFile(&o)) return;
    if (!loadMedia(file)) {
        modalMessageBox(panel,
                    L"Windows cannot open this file as an image or video. Your background is unchanged.",
                    L"Compact", MB_ICONWARNING);
        return;
    }
    opt.clear = 0;
    appearance();
    changed();
}
static void advanceMedia(void) {
    if (!mediaShown() || paused) return;
    VideoWorker *v = media.worker;
    if (v && !v->started) {
        v->started = 1;
        SetEvent(v->request);
        return;
    }
    if (GetTickCount64() < media.next) return;
    if (v) {
        if (WaitForSingleObject(v->ready, 0) != WAIT_OBJECT_0) return;
        if (!v->ok) {
            media.next = ~(ULONGLONG)0;
            return;
        }
        BYTE *old = media.pixels;
        media.pixels = v->frame.pixels;
        v->frame.pixels = old;
        media.next = v->frame.next;
        media.aperture = v->frame.aperture;
        SetEvent(v->request);
    } else if (media.count > 1) {
        media.index = (media.index + 1) % media.count;
        GdipImageSelectActiveFrame(media.image, &timeDimension, media.index);
        media.next = GetTickCount64() + gifDelay(&media);
    } else
        return;
    media.light = -1;
    repaint = 1;
}
static void paintMedia(HDC dest, int x, int y, int w, int h) {
    if (!mediaShown() || w < 1 || h < 1) return;
    Media *m = &media;
    if (!m->cache || m->cw != w || m->ch != h || m->light != opt.light) {
        if (!m->cache || m->ch != h || (m->cw && m->cw != w)) {
            clearCache(m);
            m->cache = CreateCompatibleDC(dest);
            m->bitmap = CreateCompatibleBitmap(dest, w, h);
            if (!m->cache || !m->bitmap) {
                clearCache(m);
                return;
            }
            SelectObject(m->cache, m->bitmap);
        }
        m->cw = w;
        m->ch = h;
        m->light = opt.light;
        RECT crop = m->reader ? m->aperture : (RECT){0, 0, m->w, m->h};
        if (IsRectEmpty(&crop)) crop = (RECT){0, 0, m->w, m->h};
        int sourceW = crop.right - crop.left, sourceH = crop.bottom - crop.top;
        double z = fmax(w / (double)sourceW, h / (double)sourceH);
        int a = round(z * sourceW), b = round(z * sourceH);
        PatBlt(m->cache, 0, 0, w, h, opt.light ? WHITENESS : BLACKNESS);
        if (m->image) {
            void *g = NULL;
            if (!GdipCreateFromHDC(m->cache, &g)) {
                if (m->w < 64 || m->h < 64) {
                    GdipSetInterpolationMode(g, 5);
                    GdipSetPixelOffsetMode(g, 4);
                }
                GdipDrawImageRectI(g, m->image, (w - a) / 2, (h - b) / 2, a, b);
                GdipDeleteGraphics(g);
            }
        } else {
            BITMAPINFO bi = {0};
            bi.bmiHeader =
                (BITMAPINFOHEADER){sizeof(BITMAPINFOHEADER), m->w, -sourceH, 1, 32, BI_RGB};
            // Rows were copied into a tight, top-down buffer. Offset its first
            // row directly to avoid GDI's bottom-origin source Y convention.
            const BYTE *rows = m->pixels + (size_t)crop.top * m->w * 4;
            StretchDIBits(m->cache, (w - a) / 2, (h - b) / 2, a, b, crop.left, 0, sourceW, sourceH,
                          rows, &bi,
                          DIB_RGB_COLORS, SRCCOPY);
        }
    }
    AlphaBlend(dest, x, y, w, h, m->cache, 0, 0, w, h, (BLENDFUNCTION){AC_SRC_OVER, 0, 185, 0});
}
