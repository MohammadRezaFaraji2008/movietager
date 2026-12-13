// IThumbnailProvider: decodes a frame (~10% in) with Media Foundation, crops to square, and draws a
// coloured status badge in the top-right corner with GDI+. Never throws; failure -> E_FAIL.
#include "Common.h"
#include <wrl.h>
#include <wrl/module.h>
#include <shlwapi.h>
#include <propsys.h>
#include <thumbcache.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <gdiplus.h>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <memory>
#include <vector>

using namespace Microsoft::WRL;
using namespace Gdiplus;

namespace {

const CLSID kSelfClsid = {0x5B0D7F52, 0x3C1A, 0x4E8B, {0x9A, 0x64, 0x2F, 0x1E, 0x8C, 0x7D, 0x4A, 0x10}};

struct GdiplusSession {
    ULONG_PTR tok = 0; bool ok = false;
    GdiplusSession() { GdiplusStartupInput in; ok = GdiplusStartup(&tok, &in, nullptr) == Ok; }
    ~GdiplusSession() { if (ok) GdiplusShutdown(tok); }
};

struct MfSession {
    bool ok = false;
    MfSession() { ok = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)); }
    ~MfSession() { if (ok) MFShutdown(); }
};

struct Frame {
    UINT w = 0, h = 0;
    std::vector<uint32_t> px;   // top-down BGRA, alpha forced to 255
};

// ---------------------------------------------------------------- Media Foundation decode
HRESULT DecodeFrame(IStream* stream, Frame& out)
{
    ComPtr<IMFByteStream> bs;
    HRESULT hr = MFCreateMFByteStreamOnStream(stream, &bs);
    if (FAILED(hr)) return hr;

    ComPtr<IMFAttributes> attr;
    hr = MFCreateAttributes(&attr, 1);
    if (FAILED(hr)) return hr;
    attr->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);

    ComPtr<IMFSourceReader> rd;
    hr = MFCreateSourceReaderFromByteStream(bs.Get(), attr.Get(), &rd);
    if (FAILED(hr)) return hr;

    const DWORD kVideo = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    rd->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    hr = rd->SetStreamSelection(kVideo, TRUE);
    if (FAILED(hr)) return hr;

    ComPtr<IMFMediaType> want;
    MFCreateMediaType(&want);
    want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    want->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    hr = rd->SetCurrentMediaType(kVideo, nullptr, want.Get());
    if (FAILED(hr)) return hr;

    UINT32 w = 0, h = 0;
    LONG stride = 0;
    auto queryFormat = [&]() -> HRESULT {
        ComPtr<IMFMediaType> cur;
        HRESULT r = rd->GetCurrentMediaType(kVideo, &cur);
        if (FAILED(r)) return r;
        r = MFGetAttributeSize(cur.Get(), MF_MT_FRAME_SIZE, &w, &h);
        if (FAILED(r) || !w || !h || w > 16384 || h > 16384) return E_FAIL;
        UINT32 s32 = 0;
        if (SUCCEEDED(cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &s32))) stride = (LONG)s32;
        else if (FAILED(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, w, &stride))) stride = -(LONG)(w * 4);
        return S_OK;
    };
    hr = queryFormat();
    if (FAILED(hr)) return hr;

    // Seek to ~10% of the duration (ignore failure: we then simply use the first frame).
    PROPVARIANT pv; PropVariantInit(&pv);
    LONGLONG dur = 0;
    if (SUCCEEDED(rd->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &pv)) && pv.vt == VT_UI8)
        dur = (LONGLONG)pv.uhVal.QuadPart;
    PropVariantClear(&pv);
    if (dur > 0) {
        PROPVARIANT pos; PropVariantInit(&pos);
        pos.vt = VT_I8; pos.hVal.QuadPart = dur / 10;
        rd->SetCurrentPosition(GUID_NULL, pos);
        PropVariantClear(&pos);
    }

    for (int i = 0; i < 60; ++i) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        hr = rd->ReadSample(kVideo, 0, nullptr, &flags, nullptr, &sample);
        if (FAILED(hr)) return hr;
        if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) break;
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) { if (FAILED(queryFormat())) return E_FAIL; }
        if (!sample) continue;

        ComPtr<IMFMediaBuffer> buf;
        if (FAILED(sample->ConvertToContiguousBuffer(&buf))) continue;
        BYTE* data = nullptr; DWORD maxLen = 0, curLen = 0;
        if (FAILED(buf->Lock(&data, &maxLen, &curLen))) continue;

        const size_t absStride = (size_t)(stride < 0 ? -stride : stride);
        HRESULT result = E_FAIL;
        if (absStride >= (size_t)w * 4 && curLen >= absStride * h) {
            out.w = w; out.h = h;
            out.px.assign((size_t)w * h, 0);
            for (UINT y = 0; y < h; ++y) {
                const BYTE* row = stride >= 0 ? data + (size_t)y * absStride
                                              : data + (size_t)(h - 1 - y) * absStride;   // bottom-up buffer
                memcpy(&out.px[(size_t)y * w], row, (size_t)w * 4);
            }
            for (auto& p : out.px) p |= 0xFF000000u;
            result = S_OK;
        }
        buf->Unlock();
        if (SUCCEEDED(result)) return S_OK;
    }
    return E_FAIL;
}

// ---------------------------------------------------------------- Delegate to the original handler
std::wstring ReadFallbackClsid(const std::wstring& ext)
{
    auto read = [](const wchar_t* name) -> std::wstring {
        wchar_t buf[64] = {};
        DWORD cb = sizeof(buf);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\MovieTagger\\Fallback", name, RRF_RT_REG_SZ, nullptr, buf, &cb) == ERROR_SUCCESS)
            return buf;
        return {};
    };
    std::wstring r = ext.empty() ? std::wstring() : read(ext.c_str());
    return r.empty() ? read(L"_default") : r;
}

// Explorer does not chain handlers: once ours is registered the original one is never called.
// So for "unseen" files (or if our decode fails) we call the original handler ourselves, with the same stream.
HRESULT DelegateThumb(IStream* stream, const std::wstring& ext, UINT cx, HBITMAP* out, WTS_ALPHATYPE* alpha)
{
    std::wstring s = ReadFallbackClsid(ext);
    if (s.empty()) return E_FAIL;
    CLSID clsid;
    if (FAILED(CLSIDFromString(s.c_str(), &clsid)) || IsEqualCLSID(clsid, kSelfClsid)) return E_FAIL;

    LARGE_INTEGER zero{};
    stream->Seek(zero, STREAM_SEEK_SET, nullptr);

    ComPtr<IUnknown> unk;
    if (FAILED(CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&unk)))) return E_FAIL;
    ComPtr<IInitializeWithStream> iw;
    if (FAILED(unk.As(&iw))) return E_FAIL;
    if (FAILED(iw->Initialize(stream, STGM_READ))) return E_FAIL;
    ComPtr<IThumbnailProvider> tp;
    if (FAILED(unk.As(&tp))) return E_FAIL;
    return tp->GetThumbnail(cx, out, alpha);
}

// ---------------------------------------------------------------- Badge drawing
void DrawBadge(Graphics& g, UINT side, mt::Status st)
{
    const float scale = side / 256.0f;                       // 32px badge / 8px padding at 256px
    const float d     = std::max(14.0f, std::round(32.0f * scale));
    const float pad   = std::max(3.0f, std::round(8.0f * scale));
    const float x = side - pad - d, y = pad;

    Color fill = st == mt::Status::Seen     ? Color(255, 46, 184, 92)
               : st == mt::Status::Watching ? Color(255, 245, 197, 24)
                                            : Color(255, 128, 132, 140);

    SolidBrush shadow(Color(80, 0, 0, 0));
    g.FillEllipse(&shadow, x, y + d * 0.06f, d, d);
    SolidBrush body(fill);
    g.FillEllipse(&body, x, y, d, d);
    Pen ring(Color(255, 255, 255, 255), std::max(1.0f, d / 16.0f));
    ring.SetAlignment(PenAlignmentInset);
    g.DrawEllipse(&ring, x, y, d, d);

    Pen glyph(Color(255, 255, 255, 255), d * 0.11f);
    glyph.SetStartCap(LineCapRound); glyph.SetEndCap(LineCapRound); glyph.SetLineJoin(LineJoinRound);
    SolidBrush white(Color(255, 255, 255, 255));

    switch (st) {
    case mt::Status::Seen: {                                  // check mark
        PointF p[3] = {{x + .27f * d, y + .52f * d}, {x + .44f * d, y + .68f * d}, {x + .74f * d, y + .34f * d}};
        g.DrawLines(&glyph, p, 3);
        break; }
    case mt::Status::Watching:                                // pause
        g.FillRectangle(&white, x + .32f * d, y + .30f * d, .13f * d, .40f * d);
        g.FillRectangle(&white, x + .55f * d, y + .30f * d, .13f * d, .40f * d);
        break;
    case mt::Status::Dropped:                                 // dash
        g.DrawLine(&glyph, x + .28f * d, y + .5f * d, x + .72f * d, y + .5f * d);
        break;
    default: break;
    }
}

HRESULT Compose(Image& src, UINT sw, UINT sh, UINT side, mt::Status st, HBITMAP* out)
{
    Bitmap dst(side, side, PixelFormat32bppARGB);
    Graphics g(&dst);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.Clear(Color(255, 0, 0, 0));

    const UINT sq = std::min(sw, sh);                        // centre-crop to square
    const INT sx = (INT)((sw - sq) / 2), sy = (INT)((sh - sq) / 2);
    ImageAttributes ia;
    ia.SetWrapMode(WrapModeTileFlipXY);
    g.DrawImage(&src, Rect(0, 0, (INT)side, (INT)side), sx, sy, (INT)sq, (INT)sq, UnitPixel, &ia);

    if (st != mt::Status::Unseen) DrawBadge(g, side, st);
    return dst.GetHBITMAP(Color(255, 0, 0, 0), out) == Ok ? S_OK : E_FAIL;
}

HRESULT Render(IStream* stream, const std::wstring& ext, UINT cx, mt::Status st, HBITMAP* out)
{
    GdiplusSession gdip;
    if (!gdip.ok) return E_FAIL;

    Frame frame;
    HBITMAP hDelegate = nullptr;
    std::unique_ptr<Bitmap> src;

    auto tryMF = [&]() -> bool {
        MfSession mf;
        if (!mf.ok || FAILED(DecodeFrame(stream, frame))) return false;
        src.reset(new Bitmap((INT)frame.w, (INT)frame.h, (INT)(frame.w * 4), PixelFormat32bppARGB, (BYTE*)frame.px.data()));
        return src->GetLastStatus() == Ok;
    };
    auto tryDelegate = [&]() -> bool {
        WTS_ALPHATYPE a = WTSAT_UNKNOWN;
        if (FAILED(DelegateThumb(stream, ext, cx, &hDelegate, &a)) || !hDelegate) return false;
        src.reset(Bitmap::FromHBITMAP(hDelegate, nullptr));
        return src && src->GetLastStatus() == Ok;
    };

    // Badged files: our own frame first (spec), original handler as a safety net.
    const bool ok = tryMF() || tryDelegate();
    HRESULT hr = E_FAIL;
    if (ok) hr = Compose(*src, src->GetWidth(), src->GetHeight(), cx, st, out);
    src.reset();
    if (hDelegate) DeleteObject(hDelegate);
    return hr;
}

}  // namespace

class __declspec(uuid("5B0D7F52-3C1A-4E8B-9A64-2F1E8C7D4A10")) ThumbProvider
    : public RuntimeClass<RuntimeClassFlags<ClassicCom>, IInitializeWithStream, IThumbnailProvider>
{
public:
    IFACEMETHODIMP Initialize(IStream* stream, DWORD) override
    {
        if (!stream) return E_INVALIDARG;
        stream_ = stream;
        STATSTG st{};
        if (SUCCEEDED(stream->Stat(&st, STATFLAG_DEFAULT))) {
            if (st.pwcsName) {
                const wchar_t* base = PathFindFileNameW(st.pwcsName);
                name_ = base ? base : L"";
                const wchar_t* e = PathFindExtensionW(st.pwcsName);
                ext_ = e ? e : L"";
                for (auto& ch : ext_) ch = (wchar_t)towlower(ch);
                CoTaskMemFree(st.pwcsName);
            }
            size_ = st.cbSize.QuadPart;
            ULARGE_INTEGER t; t.LowPart = st.mtime.dwLowDateTime; t.HighPart = st.mtime.dwHighDateTime;
            mtime_ = t.QuadPart > 116444736000000000ULL ? (long long)((t.QuadPart - 116444736000000000ULL) / 10000000ULL) : 0;
        }
        return S_OK;
    }

    IFACEMETHODIMP GetThumbnail(UINT cx, HBITMAP* phbmp, WTS_ALPHATYPE* pdwAlpha) override
    {
        if (!phbmp || !pdwAlpha) return E_POINTER;
        *phbmp = nullptr;
        *pdwAlpha = WTSAT_RGB;
        if (!stream_) return E_UNEXPECTED;
        try {
            cx = std::clamp(cx, 16u, 2048u);
            mt::Status st = mt::Status::Unseen;
            if (size_ > 0) st = mt::LookupByIdentity(name_, size_, mtime_);

            if (st == mt::Status::Unseen) {
                // No badge: hand back the system-quality thumbnail untouched.
                WTS_ALPHATYPE a = WTSAT_RGB;
                HBITMAP h = nullptr;
                if (SUCCEEDED(DelegateThumb(stream_.Get(), ext_, cx, &h, &a)) && h) { *phbmp = h; *pdwAlpha = a; return S_OK; }
            }
            return Render(stream_.Get(), ext_, cx, st, phbmp);
        } catch (...) {
            if (*phbmp) { DeleteObject(*phbmp); *phbmp = nullptr; }
            return E_FAIL;
        }
    }

private:
    ComPtr<IStream> stream_;
    std::wstring name_, ext_;
    unsigned long long size_ = 0;
    long long mtime_ = 0;
};

CoCreatableClass(ThumbProvider);
