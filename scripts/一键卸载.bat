@echo off
chcp 65001 >nul
echo === 低耗印画 · 一键卸载 ===
echo.
taskkill /im FeiJiPaper.exe /f >nul 2>nul
taskkill /im VideoWallpaper.exe /f >nul 2>nul
if exist "%~dp0FeiJiPaper.exe" "%~dp0FeiJiPaper.exe" --unregister-menu >nul 2>nul
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v FeiJiPaper /f >nul 2>nul
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v VideoWallpaper /f >nul 2>nul
echo [完成] 已退出程序、移除右键菜单、取消开机自动恢复。
echo.
echo 接下来手动做两件事即可彻底清干净（都不影响系统）：
echo   1) 删除本程序所在的文件夹
echo   2) 删除配置与缓存目录：%%APPDATA%%\低耗印画（旧版是 %%APPDATA%%\FeiJiPaper、%%APPDATA%%\VideoWallpaper）
echo.
pause
