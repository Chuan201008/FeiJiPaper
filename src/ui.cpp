// ui.cpp - 主界面：原生 BUTTON / COMBOBOX / EDIT + SysListView32，无皮肤、无动画、无定时刷新
#include "ui.h"
#include "settings.h"
#include <commctrl.h>
#include <cstdio>

#define IDC_PICK     201
#define IDC_TOGGLE   202
#define IDC_AUTO     203
#define IDC_EXIT     204
#define IDC_LIST     205
#define IDC_CLEAR    206
#define IDC_PICKMPKG 207
#define IDC_WMODE    208
#define IDC_WSTATE   209
#define IDM_SET      210
#define IDM_DEL      211
#define IDC_CITY     212
#define IDC_IP       213
#define IDC_TSDEF    214
#define IDC_T1       215
#define IDC_T2       216
#define IDC_T3       217
#define IDC_T4       218

static Ui* g_ui = nullptr;

static bool ParseHhMm(const wchar_t* s, int& minutes) {
    int h = -1, m = -1;
    if (!s) return false;
    if (swscanf_s(s, L"%d:%d", &h, &m) < 1) return false;
    if (h < 0 || h > 23) return false;
    if (m < 0 || m > 59) m = 0;
    minutes = h * 60 + m;
    return true;
}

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

    m_hwnd = CreateWindowExW(0, L"FJPUiWnd", L"低耗印画 v1.3",
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 860, 560,
                             nullptr, nullptr, inst, this);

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
    if (w < 640) w = 640;
    if (h < 420) h = 420;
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
    m_syncing = true;

    bool paused = m_cb.isPaused ? m_cb.isPaused() : false;
    bool autoOn = m_cb.isAutostart ? m_cb.isAutostart() : false;
    SetWindowTextW(m_btnToggle, paused ? L"继续播放" : L"暂停播放");
    SendMessageW(m_chkAuto, BM_SETCHECK, autoOn ? BST_CHECKED : BST_UNCHECKED, 0);

    bool active = m_cb.mpkgActive && m_cb.mpkgActive();
    bool hasW = m_cb.mpkgHasWeather && m_cb.mpkgHasWeather();

    SendMessageW(m_cbWMode, CB_RESETCONTENT, 0, 0);
    const wchar_t* modes[3] = {L"天气：不干预", L"天气：手动指定", L"天气：随系统同步"};
    for (int i = 0; i < 3; i++) SendMessageW(m_cbWMode, CB_ADDSTRING, 0, (LPARAM)modes[i]);
    int mode = m_cb.mpkgWeatherMode ? m_cb.mpkgWeatherMode() : 0;
    if (mode < 0 || mode > 2) mode = 0;
    SendMessageW(m_cbWMode, CB_SETCURSEL, (WPARAM)mode, 0);

    SendMessageW(m_cbWState, CB_RESETCONTENT, 0, 0);
    int count = m_cb.weatherOptionCount ? m_cb.weatherOptionCount() : 0;
    std::wstring curVal = m_cb.mpkgWeatherValue ? m_cb.mpkgWeatherValue() : L"";
    int curSel = -1;
    for (int i = 0; i < count; i++) {
        std::wstring v, l;
        if (!m_cb.weatherOption || !m_cb.weatherOption(i, &v, &l)) continue;
        int idx = (int)SendMessageW(m_cbWState, CB_ADDSTRING, 0, (LPARAM)l.c_str());
        SendMessageW(m_cbWState, CB_SETITEMDATA, (WPARAM)idx, (LPARAM)i);
        if (!curVal.empty() && _wcsicmp(v.c_str(), curVal.c_str()) == 0) curSel = idx;
    }
    if (curSel >= 0) SendMessageW(m_cbWState, CB_SETCURSEL, (WPARAM)curSel, 0);

    std::wstring c = m_cb.city ? m_cb.city() : L"";
    SetWindowTextW(m_editCity, c.c_str());
    bool ip = m_cb.ipAuto ? m_cb.ipAuto() : false;
    SendMessageW(m_chkIp, BM_SETCHECK, ip ? BST_CHECKED : BST_UNCHECKED, 0);

    bool useDef = true;
    int t[4] = {330, 450, 1050, 1140};
    if (m_cb.timeInfo) m_cb.timeInfo(&useDef, &t[0], &t[1], &t[2], &t[3]);
    SendMessageW(m_chkTsDef, BM_SETCHECK, useDef ? BST_CHECKED : BST_UNCHECKED, 0);
    for (int i = 0; i < 4; i++) {
        wchar_t b[16];
        swprintf(b, 16, L"%02d:%02d", t[i] / 60, t[i] % 60);
        SetWindowTextW(m_editT[i], b);
    }

    EnableWindow(m_cbWMode, active && hasW);
    EnableWindow(m_cbWState, active && hasW && mode == 1);
    EnableWindow(m_chkIp, active && hasW && mode == 2);
    EnableWindow(m_editCity, active && hasW && mode == 2 && !ip);
    EnableWindow(m_chkTsDef, active);
    for (int i = 0; i < 4; i++) EnableWindow(m_editT[i], active && !useDef);

    m_syncing = false;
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
        it.pszText = (LPWSTR)L"还没有用过的壁纸：点「选择视频设为壁纸」或「导入 mpkg 壁纸」开始";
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
            if (h.kind == 1) status = status.empty() ? L"mpkg" : (status + L" · mpkg");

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
    const int pad = 14, bh = 30, gap = 8;
    const int row2 = pad + bh + 10;
    const int row3 = row2 + 30 + 8;

    int x = pad;
    MoveWindow(m_btnPick, x, pad, 150, bh, TRUE); x += 150 + gap;
    MoveWindow(m_btnMpkg, x, pad, 116, bh, TRUE); x += 116 + gap;
    MoveWindow(m_btnToggle, x, pad, 100, bh, TRUE); x += 100 + gap;
    MoveWindow(m_chkAuto, x, pad + 5, 170, bh, TRUE);
    MoveWindow(m_btnExit, cw - pad - 80, pad, 80, bh, TRUE);

    x = pad;
    MoveWindow(m_lblWeather, x, row2 + 5, 40, 20, TRUE); x += 40;
    MoveWindow(m_cbWMode, x, row2, 118, 200, TRUE); x += 118 + gap;
    MoveWindow(m_cbWState, x, row2, 120, 200, TRUE); x += 120 + gap + 6;
    MoveWindow(m_lblCity, x, row2 + 5, 40, 20, TRUE); x += 40;
    MoveWindow(m_editCity, x, row2, 120, 24, TRUE); x += 120 + gap;
    MoveWindow(m_chkIp, x, row2 + 4, 118, 22, TRUE);

    x = pad;
    MoveWindow(m_lblTime, x, row3 + 5, 40, 20, TRUE); x += 40;
    for (int i = 0; i < 4; i++) {
        MoveWindow(m_lblT[i], x, row3 + 5, 20, 20, TRUE); x += 20;
        MoveWindow(m_editT[i], x, row3, 56, 24, TRUE); x += 56 + gap;
    }
    MoveWindow(m_chkTsDef, x, row3 + 4, 128, 22, TRUE);

    int listTop = row3 + 24 + 12;
    int clearH = 30;
    int listH = ch - listTop - pad - clearH - 10;
    if (listH < 60) listH = 60;
    MoveWindow(m_list, pad, listTop, cw - pad * 2, listH, TRUE);
    MoveWindow(m_btnClear, pad, ch - pad - clearH, 104, clearH, TRUE);
}

void Ui::ApplyWeatherMode() {
    if (m_syncing) return;
    int sel = (int)SendMessageW(m_cbWMode, CB_GETCURSEL, 0, 0);
    if (sel < 0) return;
    if (m_cb.setWeatherMode) m_cb.setWeatherMode(sel);
    SyncState();
}

void Ui::ApplyWeatherState() {
    if (m_syncing) return;
    int sel = (int)SendMessageW(m_cbWState, CB_GETCURSEL, 0, 0);
    if (sel < 0) return;
    int optIdx = (int)SendMessageW(m_cbWState, CB_GETITEMDATA, (WPARAM)sel, 0);
    if (optIdx < 0 || !m_cb.weatherOption) return;
    std::wstring v, l;
    if (m_cb.weatherOption(optIdx, &v, &l) && m_cb.setWeatherValue) m_cb.setWeatherValue(v);
    SyncState();
}

void Ui::ApplyCity() {
    if (m_syncing) return;
    wchar_t buf[256] = {};
    GetWindowTextW(m_editCity, buf, 256);
    bool ip = SendMessageW(m_chkIp, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (m_cb.setCity) m_cb.setCity(buf, ip);
    SyncState();
}

void Ui::ApplyTimeEdits(bool useDefault) {
    if (m_syncing) return;
    int v[4] = {330, 450, 1050, 1140};
    for (int i = 0; i < 4; i++) {
        wchar_t buf[16] = {};
        GetWindowTextW(m_editT[i], buf, 16);
        if (!ParseHhMm(buf, v[i])) {
            MessageBoxW(m_hwnd, L"时段格式应为 HH:MM，例如 05:30。", L"低耗印画", MB_OK | MB_ICONINFORMATION);
            SyncState();
            return;
        }
    }
    if (m_cb.setTimeThresholds) m_cb.setTimeThresholds(useDefault, v[0], v[1], v[2], v[3]);
    SyncState();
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
        m_btnMpkg = CreateWindowW(L"BUTTON", L"导入 mpkg 壁纸",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                  0, 0, 10, 10, h, (HMENU)IDC_PICKMPKG, inst, nullptr);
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

        m_lblWeather = CreateWindowW(L"STATIC", L"天气", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                     0, 0, 10, 10, h, nullptr, inst, nullptr);
        m_cbWMode = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                  CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 10, 100, h, (HMENU)IDC_WMODE, inst, nullptr);
        m_cbWState = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                   CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 10, 100, h, (HMENU)IDC_WSTATE, inst, nullptr);
        m_lblCity = CreateWindowW(L"STATIC", L"城市", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                  0, 0, 10, 10, h, nullptr, inst, nullptr);
        m_editCity = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                     0, 0, 10, 10, h, (HMENU)IDC_CITY, inst, nullptr);
        m_chkIp = CreateWindowW(L"BUTTON", L"按 IP 自动定位",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                0, 0, 10, 10, h, (HMENU)IDC_IP, inst, nullptr);

        m_lblTime = CreateWindowW(L"STATIC", L"时段", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                  0, 0, 10, 10, h, nullptr, inst, nullptr);
        const wchar_t* tl[4] = {L"晨", L"昼", L"暮", L"夜"};
        const int ids[4] = {IDC_T1, IDC_T2, IDC_T3, IDC_T4};
        for (int i = 0; i < 4; i++) {
            m_lblT[i] = CreateWindowW(L"STATIC", tl[i], WS_CHILD | WS_VISIBLE | SS_LEFT,
                                      0, 0, 10, 10, h, nullptr, inst, nullptr);
            m_editT[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER,
                                         0, 0, 10, 10, h, (HMENU)ids[i], inst, nullptr);
        }
        m_chkTsDef = CreateWindowW(L"BUTTON", L"用 mpkg 默认时段",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                   0, 0, 10, 10, h, (HMENU)IDC_TSDEF, inst, nullptr);

        m_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                                 LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                                 0, 0, 10, 10, h, (HMENU)IDC_LIST, inst, nullptr);
        SendMessageW(m_list, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                     LVS_EX_FULLROWSELECT | LVS_EX_INFOTIP);

        struct Col { const wchar_t* t; int w; };
        const Col cols[] = {{L"壁纸文件", 220}, {L"完整路径", 340}, {L"上次使用", 130}, {L"状态", 110}};
        for (int i = 0; i < 4; i++) {
            LVCOLUMNW c = {};
            c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
            c.pszText = (LPWSTR)cols[i].t;
            c.cx = cols[i].w;
            c.iSubItem = i;
            SendMessageW(m_list, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
        }

        HWND kids[] = {m_btnPick, m_btnMpkg, m_btnToggle, m_chkAuto, m_btnExit, m_btnClear, m_list,
                       m_lblWeather, m_cbWMode, m_cbWState, m_lblCity, m_editCity, m_chkIp,
                       m_lblTime, m_lblT[0], m_lblT[1], m_lblT[2], m_lblT[3],
                       m_editT[0], m_editT[1], m_editT[2], m_editT[3], m_chkTsDef};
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
        mm->ptMinTrackSize.x = 680;
        mm->ptMinTrackSize.y = 460;
        return 0;
    }
    case WM_EXITSIZEMOVE: {
        RECT rc = {};
        GetWindowRect(h, &rc);
        if (m_cb.saveRect) m_cb.saveRect(rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top);
        return 0;
    }
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == CBN_SELCHANGE && LOWORD(wp) == IDC_WMODE) { ApplyWeatherMode(); return 0; }
        if (HIWORD(wp) == CBN_SELCHANGE && LOWORD(wp) == IDC_WSTATE) { ApplyWeatherState(); return 0; }
        if (HIWORD(wp) == EN_KILLFOCUS && LOWORD(wp) == IDC_CITY) { ApplyCity(); return 0; }
        if (HIWORD(wp) == EN_KILLFOCUS) {
            for (int i = 0; i < 4; i++) {
                if ((HWND)lp == m_editT[i]) {
                    bool useDef = SendMessageW(m_chkTsDef, BM_GETCHECK, 0, 0) != BST_CHECKED;
                    ApplyTimeEdits(useDef);
                    return 0;
                }
            }
        }
        switch (LOWORD(wp)) {
        case IDC_PICK:   if (m_cb.pickVideo) m_cb.pickVideo(); break;
        case IDC_PICKMPKG: if (m_cb.pickMpkg) m_cb.pickMpkg(); break;
        case IDC_TOGGLE: if (m_cb.togglePause) m_cb.togglePause(); break;
        case IDC_AUTO:
            if (HIWORD(wp) == BN_CLICKED && m_cb.setAutostart) {
                bool on = SendMessageW(m_chkAuto, BM_GETCHECK, 0, 0) == BST_CHECKED;
                m_cb.setAutostart(on);
            }
            break;
        case IDC_IP:
            if (HIWORD(wp) == BN_CLICKED) ApplyCity();
            break;
        case IDC_TSDEF:
            if (HIWORD(wp) == BN_CLICKED) {
                bool useDef = SendMessageW(m_chkTsDef, BM_GETCHECK, 0, 0) == BST_CHECKED;
                ApplyTimeEdits(useDef);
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
