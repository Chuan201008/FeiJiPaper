@echo off
chcp 65001 >nul
"%~dp0FeiJiPaper.exe" --register-menu
if %errorlevel%==0 (echo [OK] 右键菜单已注册：右键视频文件可见“设为桌面壁纸”。) else (echo [失败] 注册未成功，请重试。)
pause