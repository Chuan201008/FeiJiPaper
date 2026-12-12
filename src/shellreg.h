// shellreg.h - HKCU 右键菜单注册/卸载 + 开机自启（全部免管理员）
#pragma once
#include "common.h"

bool RegisterContextMenu(const std::wstring& exePath);
bool UnregisterContextMenu();
bool SetAutostart(bool on, const std::wstring& exePath);
bool IsAutostart();
void RemoveLegacyAutostart();
void EnsureContextMenuPath(const std::wstring& exePath);