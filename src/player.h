// player.h - MFPlay 播放引擎（Media Foundation 高层 API，系统自带）
// 自动处理解码器选择/硬解回退；Pause() 真正停止解码与渲染
#pragma once
#include "common.h"
#include <mfplay.h>

class Player : public IMFPMediaPlayerCallback {
public:
    // 打开视频（异步就绪）。失败时旧壁纸不受影响。
    HRESULT Open(const wchar_t* path, HWND videoParent, HWND notify);
    void Close();
    void Pause();
    void Resume();
    void UpdateVideo();   // 视频窗口改变尺寸后让 EVR 重算画面位置
    bool IsOpen()  const { return m_open; }
    bool IsReady() const { return m_ready; }
    HWND VideoHwnd() const { return m_video; }
    SIZE DisplaySize() const { return m_size; }  // 含像素宽高比修正

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override  { return (ULONG)InterlockedIncrement(&m_ref); }
    STDMETHODIMP_(ULONG) Release() override { return (ULONG)InterlockedDecrement(&m_ref); }
    void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER* hdr) override;

private:
    HWND m_video = nullptr;
    HWND m_notify = nullptr;
    IMFPMediaPlayer* m_mp = nullptr;
    volatile LONG m_ref = 1;
    volatile LONG m_closing = 0;
    bool m_open = false;
    bool m_paused = false;
    bool m_ready = false;
    SIZE m_size = {0, 0};
};