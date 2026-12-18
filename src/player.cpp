// player.cpp - MFPlay 实现
#include "player.h"
#include "settings.h"
#include <mfapi.h>
#include <cstdint>

static const wchar_t* kVideoWndClass = L"FJPVideoWnd";

static void RegisterVideoClass(HINSTANCE inst) {
    static bool done = false;
    if (done) return;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = inst;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kVideoWndClass;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassW(&wc);
    done = true;
}

STDMETHODIMP Player::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IMFPMediaPlayerCallback)) {
        *ppv = static_cast<IMFPMediaPlayerCallback*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

void STDMETHODCALLTYPE Player::OnMediaPlayerEvent(MFP_EVENT_HEADER* hdr) {
    if (m_closing || !hdr) return;
    switch (hdr->eEventType) {
    case MFP_EVENT_TYPE_MEDIAITEM_SET: {
        if (FAILED(hdr->hrEvent)) {
            DbgLog(L"MFPlay: item set failed hr=0x%08X", (unsigned)hdr->hrEvent);
            if (m_notify) PostMessageW(m_notify, WM_APP_MF_ERROR, 0, (LPARAM)hdr->hrEvent);
            break;
        }
        MFP_MEDIAITEM_SET_EVENT* e = MFP_GET_MEDIAITEM_SET_EVENT(hdr);
        if (e && e->pMediaItem && m_mp) {
            SIZE nat = {}, ar = {};
            m_mp->GetNativeVideoSize(&nat, &ar);  // nat=编码尺寸 ar=显示宽高比
            if (nat.cx > 0 && nat.cy > 0) {
                m_size.cy = nat.cy;
                m_size.cx = (ar.cx > 0 && ar.cy > 0)
                    ? (LONG)((int64_t)nat.cy * ar.cx / ar.cy) : nat.cx;
            }
            DbgLog(L"MFPlay: ready nat=%ldx%ld ar=%ld:%ld display=%ldx%ld",
                   nat.cx, nat.cy, ar.cx, ar.cy, m_size.cx, m_size.cy);
        }
        m_ready = true;
        if (m_mp) {
            m_mp->SetVolume(0.0f);  // 默认静音
            if (m_paused) m_mp->Pause();
            else m_mp->Play();
        }
        if (m_notify) PostMessageW(m_notify, WM_APP_VIDEOSIZE, 0, 0);
        break;
    }
    case MFP_EVENT_TYPE_PLAYBACK_ENDED: {
        // 静音循环：先 Stop 冲刷解码器再回卷。
        // 直接 SetPosition 会保留旧的参考帧，4K 高码率片源上表现为回卷后整屏花屏数秒。
        if (m_mp && !m_closing) {
            m_mp->Stop();
            PROPVARIANT v;
            PropVariantInit(&v);
            v.vt = VT_I8;
            v.hVal.QuadPart = 0;
            m_mp->SetPosition(MFP_POSITIONTYPE_100NS, &v);
            PropVariantClear(&v);
            if (!m_paused) m_mp->Play();
        }
        break;
    }
    case MFP_EVENT_TYPE_ERROR: {
        DbgLog(L"MFPlay: error hr=0x%08X", (unsigned)hdr->hrEvent);
        if (m_notify) PostMessageW(m_notify, WM_APP_MF_ERROR, 0, (LPARAM)hdr->hrEvent);
        break;
    }
    default:
        break;
    }
}

HRESULT Player::Open(const wchar_t* path, HWND videoParent, HWND notify) {
    if (!path || !*path || !videoParent) return E_INVALIDARG;
    if (!FileExists(path)) return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);

    Close();  // 释放旧资源
    m_notify = notify;
    m_closing = 0;

    HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(videoParent, GWLP_HINSTANCE);
    RegisterVideoClass(inst);
    RECT prc = {};
    GetClientRect(videoParent, &prc);
    int pw = prc.right - prc.left, ph = prc.bottom - prc.top;
    if (pw <= 0) pw = 16;
    if (ph <= 0) ph = 16;
    m_video = CreateWindowExW(0, kVideoWndClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                              0, 0, pw, ph, videoParent, nullptr, inst, nullptr);
    if (!m_video) return E_FAIL;

    // MFPlay：系统高层播放引擎，自动选解码器、硬解可用则用、失败自动软解
    HRESULT hr = MFPCreateMediaPlayer(path, FALSE, 0, this, m_video, &m_mp);
    DbgLog(L"MFPlay: create hr=0x%08X", (unsigned)hr);
    if (FAILED(hr) || !m_mp) {
        if (m_video) { DestroyWindow(m_video); m_video = nullptr; }
        return FAILED(hr) ? hr : E_FAIL;
    }
    m_open = true;
    m_paused = false;
    m_ready = false;
    return S_OK;
}

// 视频窗口尺寸变化后必须通知 EVR 重新计算画面位置，否则会一直沿用首帧的留边布局
void Player::UpdateVideo() {
    if (m_mp && m_ready) m_mp->UpdateVideo();
}

void Player::Close() {
    InterlockedExchange(&m_closing, 1);
    if (m_mp) {
        m_mp->Shutdown();
        m_mp->Release();
        m_mp = nullptr;
    }
    if (m_video) { DestroyWindow(m_video); m_video = nullptr; }
    m_open = false;
    m_paused = false;
    m_ready = false;
    m_size = {0, 0};
}

void Player::Pause() {
    if (m_open && !m_paused) {
        m_paused = true;
        // 就绪前只记状态，就绪事件里统一执行
        if (m_ready && m_mp) {
            HRESULT hr = m_mp->Pause();
            DbgLog(L"MFPlay: Pause hr=0x%08X", (unsigned)hr);
        }
    }
}

void Player::Resume() {
    if (m_open && m_paused) {
        m_paused = false;
        if (m_ready && m_mp) {
            HRESULT hr = m_mp->Play();
            DbgLog(L"MFPlay: Resume hr=0x%08X", (unsigned)hr);
        }
    }
}