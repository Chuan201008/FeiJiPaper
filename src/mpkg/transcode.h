// transcode.h - 为老电脑生成「流畅播放副本」
// 过重的视频（宽>1920 或 高>1080 或 帧率>30，本机解不动会花屏）在首次播放前
// 用 Windows 自带 Media Foundation 转成 ≤1080p / ≤30fps 的 H.264 放同目录 xxx.play.mp4。
// 原文件不动；只转一次，之后直接播副本。
#pragma once
#include <string>

// 播放副本路径：xxx.mp4 -> xxx.play.mp4
std::wstring PlayCopyPath(const std::wstring& src);

// 返回实际应该播放的文件：规格过重时生成并返回副本路径；
// 规格可接受或转码失败时返回原文件（不阻断播放）。
std::wstring EnsurePlayableVideo(const std::wstring& src);