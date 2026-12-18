// cache.h - mpkg 解包缓存（%APPDATA%\低耗印画\mpkg_cache）
#pragma once
#include <string>
#include <vector>

// 计算缓存目录（不创建）；mpkgPath 为原始 mpkg 路径
std::wstring MpkgCacheRoot();
// 取得（必要时创建并解包）缓存目录；失败返回空串
std::wstring EnsureMpkgCache(const std::wstring& mpkgPath, std::string* err, bool* fromCache);
// 清理：最多保留 maxDirs 个缓存目录，超出按最后访问时间删除最旧
void PruneMpkgCache(int maxDirs);
// 递归删除目录
void RemoveDirTree(const std::wstring& dir);
