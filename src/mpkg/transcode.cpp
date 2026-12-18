// transcode.cpp - 「流畅播放副本」：Media Foundation SourceReader + SinkWriter 转码
#include "../common.h"
#include "transcode.h"
#include "../settings.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>
#include <propidl.h>
#include <cstdio>
#include <cmath>
#include <algorithm>

namespace {

// 系统 mingw 头较旧，缺这两个属性常量（值来自新版 mfreadwrite.h）
const GUID kEnableAdvancedVideoProcessing =
    {0x0f81da2c, 0xb537, 0x4672, {0xa8, 0xb2, 0xa6, 0x81, 0xb1, 0x73, 0x07, 0xa3}};

const wchar_t* kProgClass = L"FJPTranscodeProgW";

struct ProgState {
    HWND hwnd = nullptr;
    int pct = 0;
    std::wstring status;
};

LRESULT CALLBACK ProgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return TRUE;
    }
    ProgState* st = (ProgState*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(250, 250, 252));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(dc, TRANSPARENT);
        HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HGDIOBJ old = SelectObject(dc, f);
        SetTextColor(dc, RGB(30, 30, 34));
        RECT tr = {18, 12, rc.right - 18, 40};
        DrawTextW(dc, L"低耗印画 · 首次导入优化", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SetTextColor(dc, RGB(96, 96, 104));
        RECT tr2 = {18, 40, rc.right - 18, 68};
        DrawTextW(dc, st ? st->status.c_str() : L"", -1, &tr2,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        // 进度条
        RECT bar = {18, 78, rc.right - 18, 100};
        HBRUSH bd = CreateSolidBrush(RGB(214, 216, 220));
        FillRect(dc, &bar, bd);
        DeleteObject(bd);
        RECT inner = bar;
        InflateRect(&inner, -1, -1);
        int pct = st ? st->pct : 0;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        RECT fill = inner;
        fill.right = inner.left + (LONG)((inner.right - inner.left) * pct / 100);
        HBRUSH fb = CreateSolidBrush(RGB(0, 120, 215));
        FillRect(dc, &fill, fb);
        DeleteObject(fb);
        wchar_t num[16];
        swprintf(num, 16, L"%d%%", pct);
        SetTextColor(dc, RGB(30, 30, 34));
        RECT tr3 = {inner.left + 8, inner.top, inner.right - 8, inner.bottom};
        DrawTextW(dc, num, -1, &tr3, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void PumpWindow(HWND h) {
    MSG m;
    while (PeekMessageW(&m, h, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

struct Progress {
    ProgState st;

    void Show() {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = ProgProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kProgClass;
        RegisterClassW(&wc);   // 已注册时失败，无碍
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        const int w = 480, h = 118;
        st.status = L"正在为老电脑生成流畅播放副本（仅首次需要，请稍候）";
        st.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kProgClass, L"",
                                  WS_POPUP, (sw - w) / 2, (sh - h) / 2, w, h, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), &st);
        if (st.hwnd) {
            ShowWindow(st.hwnd, SW_SHOWNOACTIVATE);
            UpdateWindow(st.hwnd);
        }
    }
    void Set(int pct, const wchar_t* status) {
        if (!st.hwnd) return;
        st.pct = pct;
        if (status) st.status = status;
        InvalidateRect(st.hwnd, nullptr, FALSE);
        UpdateWindow(st.hwnd);
        PumpWindow(st.hwnd);
    }
    void Close() {
        if (st.hwnd) {
            DestroyWindow(st.hwnd);
            st.hwnd = nullptr;
        }
    }
};

double DurationSeconds(IMFSourceReader* r) {
    PROPVARIANT v;
    PropVariantInit(&v);
    double d = 0;
    if (SUCCEEDED(r->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &v))) {
        if (v.vt == VT_UI8) d = (double)v.uhVal.QuadPart / 1e7;
        else if (v.vt == VT_I8) d = (double)v.hVal.QuadPart / 1e7;
    }
    PropVariantClear(&v);
    return d;
}

}  // namespace

std::wstring PlayCopyPath(const std::wstring& src) {
    size_t slash = src.find_last_of(L"\\/");
    size_t dot = src.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0 && (slash == std::wstring::npos || dot > slash)) {
        return src.substr(0, dot) + L".play" + src.substr(dot);
    }
    return src + L".play.mp4";
}

std::wstring EnsurePlayableVideo(const std::wstring& src) {
    std::wstring dst = PlayCopyPath(src);
    if (FileExists(dst)) return dst;

    HRESULT hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) return src;

    IMFSourceReader* reader = nullptr;
    IMFSinkWriter* writer = nullptr;
    IMFMediaType* outType = nullptr;   // reader 输出（NV12 目标尺寸）
    IMFMediaType* wOut = nullptr;      // writer 输出（H.264）
    IMFAttributes* ra = nullptr;
    IMFAttributes* sa = nullptr;
    IMFMediaType* native = nullptr;
    std::wstring tmp;
    Progress prog;
    bool ok = false;
    bool transcoded = false;

    do {
        hr = MFCreateAttributes(&ra, 2);
        if (SUCCEEDED(hr)) hr = ra->SetUINT32(kEnableAdvancedVideoProcessing, TRUE);
        if (SUCCEEDED(hr)) hr = MFCreateSourceReaderFromURL(src.c_str(), ra, &reader);
        if (FAILED(hr) || !reader) {
            DbgLog(L"transcode: 打不开源文件 hr=0x%08X", (unsigned)hr);
            break;
        }

        // 原生规格
        hr = reader->GetNativeMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &native);
        if (FAILED(hr) || !native) {
            DbgLog(L"transcode: 取不到视频规格 hr=0x%08X", (unsigned)hr);
            break;
        }
        UINT64 v = 0;
        UINT32 nw = 0, nh = 0, fn = 30, fd = 1;
        if (SUCCEEDED(native->GetUINT64(MF_MT_FRAME_SIZE, &v))) {
            nw = (UINT32)(v >> 32);
            nh = (UINT32)(v & 0xFFFFFFFFull);
        }
        if (SUCCEEDED(native->GetUINT64(MF_MT_FRAME_RATE, &v))) {
            UINT32 a = (UINT32)(v >> 32);
            UINT32 b = (UINT32)(v & 0xFFFFFFFFull);
            if (a && b) { fn = a; fd = b; }
        }
        if (!nw || !nh) {
            DbgLog(L"transcode: 视频尺寸无效，跳过");
            break;
        }
        double fps = (double)fn / (double)fd;

        // 规格可接受：直接播原片
        if (nw <= 1920 && nh <= 1080 && fps <= 30.01) {
            DbgLog(L"transcode: %ux%u@%d 规格可接受，无需转码", nw, nh, (int)(fps + 0.5));
            break;
        }

        // 目标尺寸（保持比例，偶数）与目标帧率（≤30）
        double scale = 1.0;
        if (nw > 1920) scale = std::min(scale, 1920.0 / (double)nw);
        if (nh > 1080) scale = std::min(scale, 1080.0 / (double)nh);
        UINT32 tw = (UINT32)((double)nw * scale + 0.5) & ~1u;
        UINT32 th = (UINT32)((double)nh * scale + 0.5) & ~1u;
        if (tw < 2) tw = 2;
        if (th < 2) th = 2;
        UINT32 tn = fn, td = fd;
        bool dropFrames = false;
        if (fps > 30.01) { tn = 30; td = 1; dropFrames = true; }
        UINT32 bitrate = (UINT32)((double)tw * (double)th * (double)tn / (double)td * 0.10);
        if (bitrate < 2500000) bitrate = 2500000;
        if (bitrate > 8000000) bitrate = 8000000;

        DbgLog(L"transcode: %ux%u@%d -> %ux%u@%d/%d %ukbps", nw, nh, (int)(fps + 0.5), tw, th, tn, td,
               bitrate / 1000);

        prog.Show();

        // 只要视频流
        reader->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
        reader->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);

        hr = MFCreateMediaType(&outType);
        if (SUCCEEDED(hr)) hr = outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        if (SUCCEEDED(hr)) hr = MFSetAttributeSize(outType, MF_MT_FRAME_SIZE, tw, th);
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(outType, MF_MT_FRAME_RATE, tn, td);
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(outType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (SUCCEEDED(hr)) hr = outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(hr))
            hr = reader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, outType);
        if (FAILED(hr)) {
            DbgLog(L"transcode: 设输出格式失败 hr=0x%08X", (unsigned)hr);
            break;
        }

        tmp = dst + L".tmp.mp4";
        DeleteFileW(tmp.c_str());
        hr = MFCreateAttributes(&sa, 1);
        if (SUCCEEDED(hr)) hr = sa->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
        if (SUCCEEDED(hr)) hr = MFCreateSinkWriterFromURL(tmp.c_str(), nullptr, sa, &writer);
        if (FAILED(hr) || !writer) {
            DbgLog(L"transcode: 创建编码器失败 hr=0x%08X", (unsigned)hr);
            break;
        }

        hr = MFCreateMediaType(&wOut);
        if (SUCCEEDED(hr)) hr = wOut->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = wOut->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        if (SUCCEEDED(hr)) hr = wOut->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
        if (SUCCEEDED(hr)) hr = MFSetAttributeSize(wOut, MF_MT_FRAME_SIZE, tw, th);
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(wOut, MF_MT_FRAME_RATE, tn, td);
        if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(wOut, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        if (SUCCEEDED(hr)) hr = wOut->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(hr)) hr = wOut->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
        DWORD streamIdx = 0;
        if (SUCCEEDED(hr)) hr = writer->AddStream(wOut, &streamIdx);
        if (FAILED(hr)) {
            // 有系统不接受显式 profile：去掉再试
            if (wOut) wOut->DeleteItem(MF_MT_MPEG2_PROFILE);
            hr = writer->AddStream(wOut, &streamIdx);
        }
        if (SUCCEEDED(hr)) hr = writer->SetInputMediaType(streamIdx, outType, nullptr);
        if (FAILED(hr)) {
            DbgLog(L"transcode: 配置编码器失败 hr=0x%08X", (unsigned)hr);
            break;
        }

        hr = writer->BeginWriting();
        if (FAILED(hr)) {
            DbgLog(L"transcode: BeginWriting 失败 hr=0x%08X", (unsigned)hr);
            break;
        }

        double total = DurationSeconds(reader);
        LONGLONG frameDur = (LONGLONG)((10000000.0 * (double)td) / (double)tn + 0.5);
        if (frameDur <= 0) frameDur = 333333;
        LONGLONG nextTs = -1;
        int lastPct = -1;
        HRESULT lh = S_OK;
        for (;;) {
            DWORD idx = 0, flags = 0;
            LONGLONG ts = 0;
            IMFSample* sample = nullptr;
            lh = reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &idx, &flags, &ts, &sample);
            if (FAILED(lh)) break;
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                SafeRelease(sample);
                break;
            }
            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
                SafeRelease(sample);
                continue;
            }
            if (sample) {
                LONGLONG sts = ts;
                if (FAILED(sample->GetSampleTime(&sts))) sts = ts;
                bool emit = true;
                if (dropFrames && nextTs >= 0 && sts < nextTs) emit = false;
                if (emit) {
                    nextTs = sts + frameDur;
                    LONGLONG dur = 0;
                    if (FAILED(sample->GetSampleDuration(&dur)) || dur <= 0) sample->SetSampleDuration(frameDur);
                    lh = writer->WriteSample(streamIdx, sample);
                    if (FAILED(lh)) {
                        SafeRelease(sample);
                        break;
                    }
                }
                SafeRelease(sample);
            }
            if (total > 0.3) {
                int pct = (int)((double)ts * 100.0 / (total * 1e7));
                if (pct > 99) pct = 99;
                if (pct != lastPct) {
                    lastPct = pct;
                    prog.Set(pct, nullptr);
                }
            }
        }
        if (FAILED(lh)) {
            DbgLog(L"transcode: 转码中断 hr=0x%08X", (unsigned)lh);
            break;
        }
        hr = writer->Finalize();
        if (FAILED(hr)) {
            DbgLog(L"transcode: Finalize 失败 hr=0x%08X", (unsigned)hr);
            break;
        }
        prog.Set(100, L"完成，正在切换壁纸…");
        ok = true;
        transcoded = true;
    } while (false);

    prog.Close();
    if (writer) writer->Release();
    if (reader) reader->Release();
    if (outType) outType->Release();
    if (wOut) wOut->Release();
    if (native) native->Release();
    if (ra) ra->Release();
    if (sa) sa->Release();
    MFShutdown();

    if (transcoded && ok) {
        if (!tmp.empty()) {
            if (MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                DbgLog(L"transcode: 副本已生成 %s", dst.c_str());
                return dst;
            }
            DbgLog(L"transcode: 改名失败，err=%lu", (unsigned long)GetLastError());
        }
        ok = false;
    }
    if (!tmp.empty()) DeleteFileW(tmp.c_str());
    return src;
}