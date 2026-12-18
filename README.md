# 低耗印画 · FeiJiPaper

把本地视频、以及 Wallpaper Engine 的 `.mpkg` 场景包变成 Windows 桌面壁纸的轻量小程序。

单个 exe **540 KB**、单进程、纯 Win32 + 系统自带的 Media Foundation / Direct3D 11 解码渲染，不用 Electron、不用 WebView、无广告、无自动更新；关掉设置界面后壁纸继续播，被其他窗口挡住时自动暂停。除了手动开启 mpkg 天气「随系统同步」时会访问 Open-Meteo / ip-api，其余时间不联网。

![主界面](screenshots/01-主界面.webp)

![桌面播放效果](screenshots/02-桌面播放.webp)

mpkg 场景壁纸（同一份 `3693137898.mpkg`，黄昏时段 / 夜晚时段自动切换）：

![mpkg 场景壁纸 · 黄昏](screenshots/04-mpkg-黄昏.webp)

![mpkg 场景壁纸 · 夜晚](screenshots/05-mpkg-夜晚.webp)

## 直接下载（不用自己编译）

到 [Releases](https://github.com/Chuan201008/FeiJiPaper/releases/latest) 下载：

| 文件 | 说明 |
| --- | --- |
| `FeiJiPaper_v1.3_portable.zip` | 绿色版，272 KB，解压就是 exe + 使用说明 + 三个右键菜单脚本（推荐） |
| `FeiJiPaper.exe` | 只要程序本体，552,960 字节（540 KB） |

解压后双击 `FeiJiPaper.exe`，选个视频（或点「导入 mpkg 壁纸」选一个 `.mpkg`）点「设为壁纸」就完事。exe 没有代码签名，首次运行如果弹出「已保护你的电脑」，点「更多信息 → 仍要运行」。想核对是否被改过，见 Release 页里的 MD5 / SHA256。

## 为什么又造一个轮子

市面上的动态壁纸软件普遍要会员、体积几百 MB、还常驻一堆后台进程，在老机器上卡到没法用。这个项目的目标就一句话：**在老 Win10 核显机上，安安静静地放个视频壁纸，不占资源。**

实测（v1.2 视频播放，Windows 10 22H2 x64、1366×768、无独显）：

| 指标 | 数值 |
| --- | --- |
| 程序体积 | 540 KB（单文件，免安装） |
| 进程数 | 1 |
| 内存 | 47 ~ 55 MB |
| CPU（1080p30 视频播放中） | 190 ~ 300 ms / 3 s ≈ 6~10% 单核 |
| CPU（暂停 / 被窗口遮挡） | 0 ms |
| 启动到壁纸出现 | 约 0.5 s |

## 功能

### 视频壁纸（v1.2 起就有）

- **嵌进桌面壁纸层**：挂到 Explorer 的 `WorkerW` 上，`Win+D`、显示桌面、图标点击都正常，不是"盖在最上面的全屏窗口"
- **右键直接设壁纸**：在资源管理器里右键 mp4/mkv/avi/mov/wmv/flv/webm/m4v/mpg 就能设（需先跑一次 `scripts/注册右键菜单.bat`）
- **自动暂停**：最大化窗口、全屏游戏、指定播放器出现时自动暂停，窗口恢复正常后从原位置继续；暂停时 CPU 0
- **开机自动恢复**：写 HKCU 启动项，免管理员；开机后静默恢复上次的壁纸，不弹窗
- **托盘常驻**：左键暂停/继续，右键换壁纸、打开界面、开关自启、退出
- **历史列表**：记录用过的视频 / mpkg，双击切换；源文件被删除会标「文件不存在」且不崩溃
- **单实例**：重复双击 exe 不会开第二个进程，只会唤出已有界面（0.4 秒内退出）
- **Explorer 重启自愈**：任务栏重启后自动重新挂载，壁纸不丢
- **铺满 / 完整两种比例**：默认铺满裁剪、全屏无黑边；也可切「完整显示」按原比例留黑边，绝不拉伸变形
- **绿色版**：配置与历史存在 `%APPDATA%\低耗印画\`（旧版 `FeiJiPaper` 目录首次启动自动迁移），卸载删目录即可

### mpkg 场景壁纸（v1.3 新增）

主界面多了「**导入 mpkg 壁纸**」按钮，选一个 `.mpkg` 包即可设为壁纸。首次导入会解包到 `%APPDATA%\低耗印画\mpkg_cache\<hash>\`，之后启动直接读缓存，不重复解包。

目前支持三类 mpkg：

- **场景合成型（scene）**：解析 `project.json` / `scene.json` 的对象树、层级、贴图、透明度与混合；支持 DXT1/DXT3/DXT5/BC7 以及 `format=5` 的 **ETC2_RGBA8 软件解码**；支持 projectlayer 的 `color_grading` 后期调色
- **随时间的时段变化**：按引擎小时显示晨 / 昼 / 暮 / 夜不同图层（3 秒平滑过渡）；默认用 mpkg 自带时段，也可在界面里手改四个时刻
- **天气切换**：带天气属性的包（如 `天气变化.mpkg`）支持 晴 / 雨 / 暴雨 / 雪 / 雾；可按包默认、手动指定，或「随系统同步」（Open-Meteo 每 30 分钟拉一次，失败沿用上次）
- **视频纹理型**：`.tex` 里内嵌 H.264 视频的包（如《山海经学院武装力量突击中》四段时段视频），按小时选片并交叉淡入淡出，最大化/全屏时同样自动暂停解码
- **type=video 的 mpkg**：解出内嵌 mp4 交回原有视频播放器；片源宽 > 1920 或高 > 1080 或帧率 > 30fps 时，首次导入会用系统 Media Foundation 自动转一份 1080p30 的播放副本（如 4K60 的 `2.mpkg`），解决老电脑解码跟不上导致的偶发花屏

mpkg 场景渲染改为 **D3D11 离屏渲染 + GDI 贴到壁纸窗口**，绕开 DXGI 交换链在 WorkerW 里被系统判定"遮挡"导致的黑屏；暂停规则、托盘、历史、开机恢复、比例切换与视频壁纸共用同一套。

> mpkg 是 Wallpaper Engine 的工程/打包格式，本项目是独立实现的兼容渲染器，不是所有包都能显示。支持范围和已知限制见 `docs/使用说明.md`。

## 环境要求

- Windows 10 x64（Windows 10 22H2 build 19045 实测通过；需要 D3D11）
- 视频建议 H.264 编码；HEVC / AV1 / 10bit HDR 取决于系统是否装了对应解码器
- mpkg 场景需要系统 D3D11；天气「随系统同步」需要能访问 Open-Meteo / ip-api
- 不需要 .NET、不需要运行库、不需要管理员权限

## 编译

本项目的 exe 是在 Linux 上用 **mingw-w64 交叉编译** 出来的，没用 MSVC（为了一个 540 KB 的程序装几个 GB 的 Visual Studio 不划算）。

```bash
# 1. 工具链（Ubuntu / Debian，一次性）
sudo apt-get install -y g++-mingw-w64-x86-64 binutils-mingw-w64-x86-64 mingw-w64-tools python3-pil

# 2. 编译（仓库自包含，wininc 头文件已附）
bash build.sh            # 增量编译；改了头文件用 FULL=1 bash build.sh 全量重编
# 产物：build/FeiJiPaper.exe
```

`build.sh` 会自动做这几件事，都不需要手工干预：

1. 用 `gen_icon.py` 把 `src/icon_src.png`（白底设计稿）处理成透明底的多尺寸 `src/icon.ico`
2. 用 `mfplay.def` 现场生成 mingw 缺失的导入库 `libmfplay.a`（`dlltool`，只需一次）
3. `windres` 编资源 + `g++` 编译 `src/*.cpp` 与 `src/mpkg/*.cpp` 共 20 个 cpp 并静态链接

仓库里的 `wininc/` 是替换版 Media Foundation 头文件：mingw-w64 自带的 `mfapi.h` / `mfidl.h` 太旧，`IMFSourceResolver` 只有前向声明、缺一批 `MF_TOPONODE_*` GUID，直接编会报错，所以编译时用 `-Iwininc` 让它优先。

## 目录结构

```
src/            8 个 cpp：main / player / wallpaper / monitor / settings / shellreg / history / ui
src/mpkg/       mpkg 支持（12 个 cpp）：
                  archive    PKGM 容器解析（PKGM0014~0019）
                  lz4        LZ4 block 解压（自实现）
                  tex        .tex 解析（DXT1/3/5、BC7、ETC2_RGBA8、内嵌视频载荷定位）
                  etc2       ETC2/EAC 软件解码（Texture2DDecoder MIT 移植）
                  json       极简 JSON DOM（保留键顺序）
                  scene      project.json / scene.json 对象树、时段、调色
                  cache      解包缓存与文件落盘
                  render     D3D11 合成器 + 后期调色 + GDI 呈现
                  host       mpkg 宿主（打开/暂停/天气/时段刷新）
                  vscene     视频纹理型 mpkg（多段视频切换）
                  weather    Open-Meteo / ip-api 天气同步
                  transcode  过重视频自动转 1080p30 播放副本
wininc/         替换版 Media Foundation 头文件（编译必需）
build.sh        交叉编译脚本
gen_icon.py     图标生成（白底 → 透明底，8 个尺寸）
mfplay.def      mfplay.dll 导出表，用于生成导入库
scripts/        Windows 下用的 bat：注册/卸载右键菜单、一键卸载
docs/           使用说明、编译说明、测试记录
screenshots/    截图
```

## 配置项

配置文件：`%APPDATA%\低耗印画\config.ini`（UTF-16 带 BOM，正常不用手改）

| 键 | 默认 | 说明 |
| --- | --- | --- |
| `lastvideo` | 空 | 上次播放的视频 / mpkg 完整路径 |
| `scale` | `fill` | `fit` 完整显示（留黑边）/ `fill` 铺满裁剪（默认） |
| `threshold` | 70 | 窗口遮挡面积超过屏幕的百分之几就暂停 |
| `pollms` | 500 | 检测窗口状态的间隔（毫秒），调大可再省一点 CPU |
| `players` | 空 | 额外要触发暂停的进程名，分号分隔，如 `potplayer.exe;vlc.exe` |
| `paused` | 0 | 上次退出时是否处于暂停 |
| `debug` | 0 | 1 = 写 `debug.log` |
| `[mpkg] weather_mode` | 0 | 0 不干预（用包默认）/ 1 手动指定 / 2 随系统同步 |
| `[mpkg] weather_value` | 空 | 手动指定的天气值（包里的属性值，如 `0`~`4`） |
| `[mpkg] city` | 空 | 「随系统同步」使用的城市名 |
| `[mpkg] ip_auto` | 0 | 1 = 按 IP 自动定位城市 |
| `[mpkg] ts_override` | 0 | 1 = 不用包自带时段，用下面四个时刻 |
| `[mpkg] ts_morning/ts_daytime/ts_sunset/ts_night` | 330/450/1050/1140 | 晨/昼/暮/夜分界（当天 0 点起的分钟数） |
| `[ui] x/y/w/h` | — | 主界面位置与大小（自动记忆） |

## 版本记录

- **v1.3（2026-12-18）**：新增 Wallpaper Engine `.mpkg` 场景壁纸：场景合成渲染（DXT/BC7/ETC2 贴图、时段图层、color_grading 调色、天气切换）、视频纹理型 mpkg、type=video mpkg 过重片源自动转 1080p30、D3D11 离屏 + GDI 呈现修复桌面层黑屏、配置目录统一到 `%APPDATA%\低耗印画\`（旧目录自动迁移）
- **v1.2（2026-12-12）**：桌面层嵌入、自动暂停、托盘、历史列表、开机恢复、单实例、Explorer 重启自愈；绿色版打包与右键菜单脚本

## 已知限制

- 只铺主显示器，多屏不支持
- 浏览器里的小窗网页视频不会单独触发暂停（只有最大化 / 全屏才算）
- Win11 的右键菜单要先进「显示更多选项」才能看到（Win10 上正常）
- HEVC / AV1 / 10bit HDR 未做专门测试，缺解码器时会提示并回退静态壁纸
- mpkg 兼容渲染器不执行 SceneScript（JS）、不播放 2D 骨骼 `.mdl` 动画、不渲染文本/时钟层、不实现 bloom / godrays 等效果链与音频层、不做鼠标视差，画面会比 Wallpaper Engine 素一些；`TEXB0004` 视频纹理暂不支持；不支持的包会明确弹窗提示并保持原壁纸，不会花屏
- 没有做多语言，界面只有中文

## 说明

代码用 C++17 写成，全部是 Win32 原生 API 调用，没有第三方库（链接的都是系统自带 DLL：`mfplat.dll` / `mfplay.dll` / `mfreadwrite.dll` / `d3d11.dll` / `dxgi.dll` / `dwmapi.dll` / `winhttp.dll` 等）。`etc2.cpp` 移植自 MIT 协议的 Texture2DDecoder。

仓库尚未添加开源许可证文件。