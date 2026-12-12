// ui.cpp - 主界面：原生 BUTTON + SysListView32，无皮肤、无动画、无定时刷新
#include "ui.h"
#include "settings.h"
#include <commctrl.h>

#define IDC_PICK    201
#define IDC_TOGGLE  202
#define IDC_AUTO    203
#define IDC_EXIT    204
#define IDC_LIST    205
#define IDC_CLEAR   206
#define IDM_SET     210
#define IDM_DEL     211

static Ui* g_ui = nullptr;

bool Ui::Init(HINSTANCE inst, const UiCallbacks& cb, History* hist) {
    m_inst = inst;
    m_cb = cb;
    m_hist = hist;
    g_ui = this;

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&icc);

    NONCLIENTMETRICSW ncm = {sizeof(ncm)};
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
        m_font = CreateFontIndirectW(&ncm.lfMessageFont);
    if (!m_font) m_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    WNDCLASSEXW wc = {sizeof(wc)};
    wc.lpfnWndProc = Ui::Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"FJPUiWnd";
    RegisterClassExW(&wc);

    m_hwnd = CreateWindowExW(0, L"FJPUiWnd", L"低耗印画",
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 780, 500,
                             nullptr, nullptr, inst, this);

    // 显式给窗口挂大/小图标：任务栏按钮优先读 WM_GETICON，不设则可能显示系统默认图标
    if (m_hwnd) {
        HICON hiBig = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
        HICON hiSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                       GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        if (hiBig) SendMessageW(m_hwnd, WM_SETICON, ICON_BIG, (LPARAM)hiBig);
        if (hiSm)  SendMessageW(m_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hiSm);
    }
    return m_hwnd != nullptr;
}

void Ui::Show(int x, int y, int w, int h) {
    if (!m_hwnd) return;
    if (w < 560) w = 560;
    if (h < 380) h = 380;
    if (x < 0 || y < 0) {
        RECT wa = {};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        x = wa.left + ((wa.right - wa.left) - w) / 2;
        y = wa.top + ((wa.bottom - wa.top) - h) / 2;
    }
    Refresh();
    SetWindowPos(m_hwnd, HWND_TOP, x, y, w, h, SWP_SHOWWINDOW);
    ShowWindow(m_hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(m_hwnd);
}

void Ui::Hide() {
    if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE);
}

bool Ui::IsVisible() const {
    return m_hwnd && IsWindowVisible(m_hwnd);
}

void Ui::Shutdown() {
    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    g_ui = nullptr;
}

void Ui::Refresh() {
    if (!m_hwnd) return;
    SyncState();
    FillList();
}

void Ui::SyncState() {
    if (!m_hwnd) return;
    bool paused = m_cb.isPaused ? m_cb.isPaused() : false;
    bool autoOn = m_cb.isAutostart ? m_cb.isAutostart() : false;
    SetWindowTextW(m_btnToggle, paused ? L"继续播放" : L"暂停播放");
    SendMessageW(m_chkAuto, BM_SETCHECK, autoOn ? BST_CHECKED : BST_UNCHECKED, 0);
}

void Ui::FillList() {
    if (!m_hwnd || !m_hist || m_filling) return;
    m_filling = true;
    SendMessageW(m_list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(m_list, LVM_DELETEALLITEMS, 0, 0);

    const auto& items = m_hist->Items();
    std::wstring cur = m_cb.currentVideo ? m_cb.currentVideo() : L"";

    if (items.empty()) {
        LVITEMW it = {};
        it.mask = LVIF_TEXT | LVIF_PARAM;
        it.iItem = 0;
        it.lParam = (LPARAM)-1;
        it.pszText = (LPWSTR)L"还没有用过的壁纸，点上方「选择视频设为壁纸」开始";
        int idx = (int)SendMessageW(m_list, LVM_INSERTITEMW, 0, (LPARAM)&it);
        SendMessageW(m_list, LVM_SETITEMTEXTW, idx, (LPARAM)&it);
    } else {
        for (size_t i = 0; i < items.size(); i++) {
            const HistItem& h = items[i];
            std::wstring name = h.path;
            size_t s = name.find_last_of(L"\\/");
            if (s != std::wstring::npos) name = name.substr(s + 1);

            std::wstring status;
            if (!cur.empty() && _wcsicmp(cur.c_str(), h.path.c_str()) == 0) status = L"正在使用";
            else if (!FileExists(h.path)) status = L"文件不存在";

            LVITEMW it = {};
            it.mask = LVIF_TEXT | LVIF_PARAM;
            it.iItem = (int)i;
            it.lParam = (LPARAM)i;
            it.pszText = (LPWSTR)name.c_str();
            int idx = (int)SendMessageW(m_list, LVM_INSERTITEMW, 0, (LPARAM)&it);
            SendMessageW(m_list, LVM_SETITEMTEXTW, idx, (LPARAM)&it);

            LVITEMW sub = {};
            sub.mask = LVIF_TEXT;
            sub.iItem = idx;
            sub.iSubItem = 1;
            sub.pszText = (LPWSTR)h.path.c_str();
            SendMessageW(m_list, LVM_SETITEMW, 0, (LPARAM)&sub);
            sub.iSubItem = 2;
            sub.pszText = (LPWSTR)h.time.c_str();
            SendMessageW(m_list, LVM_SETITEMW, 0, (LPARAM)&sub);
            sub.iSubItem = 3;
            sub.pszText = (LPWSTR)status.c_str();
            SendMessageW(m_list, LVM_SETITEMW, 0, (LPARAM)&sub);
        }
    }
    SendMessageW(m_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(m_list, nullptr, TRUE);
    m_filling = false;
}

void Ui::LayoutChildren(int cw, int ch) {
    const int pad = 14, bh = 32, gap = 8;
    MoveWindow(m_btnPick, pad, pad, 168, bh, TRUE);
    MoveWindow(m_btnToggle, pad + 168 + gap, pad, 108, bh, TRUE);
    MoveWindow(m_chkAuto, pad + 168 + gap + 108 + gap, pad + 6, 190, bh, TRUE);
    MoveWindow(m_btnExit, cw - pad - 84, pad, 84, bh, TRUE);

    int listTop = pad + bh + 12;
    int clearH = 30;
    int listH = ch - listTop - pad - clearH - 10;
    if (listH < 60) listH = 60;
    MoveWindow(m_list, pad, listTop, cw - pad * 2, listH, TRUE);
    MoveWindow(m_btnClear, pad, ch - pad - clearH, 104, clearH, TRUE);
}

LRESULT Ui::Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
    }
    Ui* self = (Ui*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (self) return self->Handle(h, msg, wp, lp);
    return DefWindowProcW(h, msg, wp, lp);
}

LRESULT Ui::Handle(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE inst = m_inst;
        m_btnPick = CreateWindowW(L"BUTTON", L"选择视频设为壁纸",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                  0, 0, 10, 10, h, (HMENU)IDC_PICK, inst, nullptr);
        m_btnToggle = CreateWindowW(L"BUTTON", L"暂停播放",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                    0, 0, 10, 10, h, (HMENU)IDC_TOGGLE, inst, nullptr);
        m_chkAuto = CreateWindowW(L"BUTTON", L"开机自动恢复上次壁纸",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                  0, 0, 10, 10, h, (HMENU)IDC_AUTO, inst, nullptr);
        m_btnExit = CreateWindowW(L"BUTTON", L"退出",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                  0, 0, 10, 10, h, (HMENU)IDC_EXIT, inst, nullptr);
        m_btnClear = CreateWindowW(L"BUTTON", L"清空历史",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                   0, 0, 10, 10, h, (HMENU)IDC_CLEAR, inst, nullptr);

        m_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                                 LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                                 0, 0, 10, 10, h, (HMENU)IDC_LIST, inst, nullptr);
        SendMessageW(m_list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                     LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP);

        struct Col { const wchar_t* t; int w; };
        const Col cols[] = {{L"视频文件", 200}, {L"完整路径", 320}, {L"上次使用", 130}, {L"状态", 90}};
        for (int i = 0; i < 4; i++) {
            LVCOLUMNW c = {};
            c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            c.pszText = (LPWSTR)cols[i].t;
            c.cx = cols[i].w;
            c.iSubItem = i;
            SendMessageW(m_list, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
        }

        HWND kids[] = {m_btnPick, m_btnToggle, m_chkAuto, m_btnExit, m_btnClear, m_list};
        for (HWND k : kids) SendMessageW(k, WM_SETFONT, (WPARAM)m_font, TRUE);

        RECT rc = {};
        GetClientRect(h, &rc);
        LayoutChildren(rc.right, rc.bottom);
        return 0;
    }
    case WM_SIZE:
        if (m_list) LayoutChildren(LOWORD(lp), HIWORD(lp));
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = 600;
        mm->ptMinTrackSize.y = 400;
        return 0;
    }
    case WM_EXITSIZEMOVE: {
        RECT rc = {};
        GetWindowRect(h, &rc);
        if (m_cb.saveRect) m_cb.saveRect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        return 0;
    }
    case WM_CLOSE:
        // 关闭按钮只隐藏：不销毁窗口、不退出程序，壁纸继续按规则播放
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_PICK:   if (m_cb.pickVideo) m_cb.pickVideo(); break;
        case IDC_TOGGLE: if (m_cb.togglePause) m_cb.togglePause(); break;
        case IDC_AUTO:
            if (HIWORD(wp) == BN_CLICKED && m_cb.setAutostart) {
                bool on = SendMessageW(m_chkAuto, BM_GETCHECK, 0, 0) == BST_CHECKED;
                m_cb.setAutostart(on);
            }
            break;
        case IDC_CLEAR:
            if (m_cb.clearHistory) m_cb.clearHistory();
            break;
        case IDC_EXIT:
            if (m_cb.exitApp) m_cb.exitApp();
            break;
        case IDM_SET: {
            int sel = (int)SendMessageW(m_list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
            if (sel >= 0 && m_cb.openHistory) {
                LVITEMW it = {};
                it.mask = LVIF_PARAM;
                it.iItem = sel;
                if (SendMessageW(m_list, LVM_GETITEMW, 0, (LPARAM)&it) && it.lParam >= 0)
                    m_cb.openHistory((size_t)it.lParam);
            }
            break;
        }
        case IDM_DEL: {
            int sel = (int)SendMessageW(m_list, LVM_GETNEXTITEM, (WPARAM)-1, LVNI_SELECTED);
            if (sel >= 0 && m_cb.deleteHistory) {
                LVITEMW it = {};
                it.mask = LVIF_PARAM;
                it.iItem = sel;
                if (SendMessageW(m_list, LVM_GETITEMW, 0, (LPARAM)&it) && it.lParam >= 0)
                    m_cb.deleteHistory((size_t)it.lParam);
            }
            break;
        }
        }
        return 0;
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (nh && nh->idFrom == IDC_LIST) {
            if (nh->code == NM_DBLCLK) {
                NMITEMACTIVATE* ia = (NMITEMACTIVATE*)lp;
                if (ia->iItem >= 0) {
                    LVITEMW it = {};
                    it.mask = LVIF_PARAM;
                    it.iItem = ia->iItem;
                    if (SendMessageW(m_list, LVM_GETITEMW, 0, (LPARAM)&it) && it.lParam >= 0 &&
                        m_cb.openHistory)
                        m_cb.openHistory((size_t)it.lParam);
                }
            } else if (nh->code == NM_RCLICK) {
                NMITEMACTIVATE* ia = (NMITEMACTIVATE*)lp;
                if (ia->iItem < 0) return 0;
                LVITEMW it = {};
                it.mask = LVIF_PARAM;
                it.iItem = ia->iItem;
                if (!SendMessageW(m_list, LVM_GETITEMW, 0, (LPARAM)&it) || it.lParam < 0) return 0;
                LVITEMW sel = {};
                sel.mask = LVIF_STATE;
                sel.state = LVIS_SELECTED;
                sel.stateMask = LVIS_SELECTED;
                SendMessageW(m_list, LVM_SETITEMSTATE, (WPARAM)ia->iItem, (LPARAM)&sel);
                POINT pt;
                GetCursorPos(&pt);
                HMENU m = CreatePopupMenu();
                AppendMenuW(m, MF_STRING, IDM_SET, L"设为壁纸");
                AppendMenuW(m, MF_STRING, IDM_DEL, L"删除此记录");
                int cmd = (int)TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD,
                                              pt.x, pt.y, 0, h, nullptr);
                DestroyMenu(m);
                if (cmd) PostMessageW(h, WM_COMMAND, MAKEWPARAM(cmd, 0), 0);
            } else if (nh->code == LVN_GETINFOTIPW) {
                NMLVGETINFOTIPW* gt = (NMLVGETINFOTIPW*)lp;
                if (!m_hist) return 0;
                LVITEMW it = {};
                it.mask = LVIF_PARAM;
                it.iItem = gt->iItem;
                if (SendMessageW(m_list, LVM_GETITEMW, 0, (LPARAM)&it) && it.lParam >= 0) {
                    size_t idx = (size_t)it.lParam;
                    if (idx < m_hist->Items().size())
                        lstrcpynW(gt->pszText, m_hist->Items()[idx].path.c_str(), gt->cchTextMax);
                }
            }
        }
        return 0;
    }
    case WM_DESTROY:
        if (m_font) { DeleteObject(m_font); m_font = nullptr; }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
