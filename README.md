# 低耗印画 · FeiJiPaper

把一段本地视频变成 Windows 桌面壁纸的轻量小程序。

单个 exe **296 KB**、单进程、纯 Win32 + 系统自带 Media Foundation 解码，不用 Electron、不用 WebView、不联网、无广告、无自动更新。关掉设置界面后壁纸继续播，被其他窗口挡住时自动暂停，CPU 直接归零。

![主界面](screenshots/01-主界面.webp)

![桌面播放效果](screenshots/02-桌面播放.webp)

## 直接下载（不用自己编译）

到 [Releases](https://github.com/Chuan201008/FeiJiPaper/releases/latest) 下载：

| 文件 | 说明 |
| --- | --- |
| `FeiJiPaper_v1.2_portable.zip` | 绿色版，155 KB，解压就是 exe + 使用说明 + 三个右键菜单脚本（推荐） |
| `FeiJiPaper.exe` | 只要程序本体，303,104 字节 |

解压后双击 `FeiJiPaper.exe`，选个视频点「设为壁纸」就完事。exe 没有代码签名，首次运行如果弹出「已保护你的电脑」，点「更多信息 → 仍要运行」。想核对是否被改过，见 Release 页里的 MD5 / SHA256。

## 为什么又造一个轮子

市面上的动态壁纸软件普遍要会员、体积几百 MB、还常驻一堆后台进程，在老机器上卡到没法用。这个项目的目标就一句话：**在老 Win10 核显机上，安安静静地放个视频壁纸，不占资源。**

实测（i3 级核显、无独显、1366×768、1080p30 H.264 视频）：

| 指标 | 数值 |
| --- | --- |
| 程序体积 | 296 KB（单文件，免安装） |
| 进程数 | 1 |
| 内存 | 47 ~ 55 MB |
| CPU（播放中） | 190 ~ 300 ms / 3 s ≈ 6~10% 单核 |
| CPU（暂停 / 被窗口遮挡） | 0 ms |
| 启动到壁纸出现 | 约 0.5 s |

## 功能

- **嵌进桌面壁纸层**：挂到 Explorer 的 `WorkerW` 上，`Win+D`、显示桌面、图标点击都正常，不是"盖在最上面的全屏窗口"
- **右键直接设壁纸**：在资源管理器里右键 mp4/mkv/avi/mov/wmv/flv/webm/m4v/mpg 就能设（需先跑一次 `scripts/注册右键菜单.bat`）
- **自动暂停**：最大化窗口、全屏游戏、指定播放器出现时自动暂停，窗口恢复正常后从原位置继续；暂停时 CPU 0
- **开机自动恢复**：写 HKCU 启动项，免管理员；开机后静默恢复上次的壁纸，不弹窗
- **托盘常驻**：左键暂停/继续，右键换壁纸、打开界面、开关自启、退出
- **历史列表**：记录用过的视频，双击切换；源文件被删除会标「文件不存在」且不崩溃
- **单实例**：重复双击 exe 不会开第二个进程，只会唤出已有界面（0.4 秒内退出）
- **Explorer 重启自愈**：任务栏重启后自动重新挂载，壁纸不丢
- **绿色版**：配置与历史存在 `%APPDATA%\FeiJiPaper\`，卸载删目录即可

## 环境要求

- Windows 10 x64（在 22H2 build 19045 实测通过）
- 视频建议 H.264 编码；HEVC / AV1 / 10bit HDR 取决于系统是否装了对应解码器
- 不需要 .NET、不需要运行库、不需要管理员权限

## 编译

本项目的 exe 是在 Linux 上用 **mingw-w64 交叉编译** 出来的，没用 MSVC（为了一个 300 KB 的程序装几个 GB 的 Visual Studio 不划算）。

```bash
# 1. 工具链（Ubuntu / Debian，一次性）
sudo apt-get install -y g++-mingw-w64-x86-64 binutils-mingw-w64-x86-64 mingw-w64-tools python3-pil

# 2. 编译（仓库自包含，wininc 头文件已附）
bash build.sh
# 产物：build/FeiJiPaper.exe
```

`build.sh` 会自动做三件事，都不需要手工干预：

1. 用 `gen_icon.py` 把 `src/icon_src.png`（白底设计稿）处理成透明底的多尺寸 `src/icon.ico`
2. 用 `mfplay.def` 现场生成 mingw 缺失的导入库 `libmfplay.a`（`dlltool`，只需一次）
3. `windres` 编资源 + `g++` 链接 8 个 cpp

仓库里的 `wininc/` 是替换版 Media Foundation 头文件：mingw-w64 自带的 `mfapi.h` / `mfidl.h` 太旧，`IMFSourceResolver` 只有前向声明、缺一批 `MF_TOPONODE_*` GUID，直接编会报错，所以编译时用 `-Iwininc` 让它优先。

## 目录结构

```
src/            8 个 cpp：main / player / wallpaper / monitor / settings / shellreg / history / ui
wininc/         替换版 Media Foundation 头文件（编译必需）
build.sh        交叉编译脚本
gen_icon.py     图标生成（白底 → 透明底，8 个尺寸）
mfplay.def      mfplay.dll 导出表，用于生成导入库
scripts/        Windows 下用的 bat：注册/卸载右键菜单、一键卸载
docs/           使用说明、编译说明、测试记录（8 条验收 + 实测数据）
screenshots/    截图
```

## 配置项

配置文件：`%APPDATA%\FeiJiPaper\config.ini`（UTF-16 带 BOM，正常不用手改）

| 键 | 默认 | 说明 |
| --- | --- | --- |
| `lastvideo` | 空 | 上次播放的视频完整路径 |
| `scale` | `fit` | `fit` 完整显示（留黑边）/ `fill` 铺满裁剪 |
| `threshold` | 70 | 窗口遮挡面积超过屏幕的百分之几就暂停 |
| `pollms` | 500 | 检测窗口状态的间隔（毫秒），调大可再省一点 CPU |
| `players` | 空 | 额外要触发暂停的进程名，分号分隔，如 `potplayer.exe;vlc.exe` |
| `paused` | 0 | 上次退出时是否处于暂停 |
| `debug` | 0 | 1 = 写 `debug.log` |

## 已知限制

- 只铺主显示器，多屏不支持
- 浏览器里的小窗网页视频不会单独触发暂停（只有最大化 / 全屏才算）
- Win11 的右键菜单要先进「显示更多选项」才能看到（Win10 上正常）
- HEVC / AV1 / 10bit HDR 未做专门测试，缺解码器时会提示并回退静态壁纸
- 没有做多语言，界面只有中文

## 说明

代码用 C++17 写成，约 2000 行，全部是 Win32 原生 API 调用，没有第三方依赖（除了系统自带 `mfplat.dll` / `mfplay.dll` / `dwmapi.dll`）。

仓库尚未添加开源许可证文件。
