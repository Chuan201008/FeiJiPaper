@echo off
chcp 65001 >nul
"%~dp0FeiJiPaper.exe" --unregister-menu
if %errorlevel%==0 (echo [OK] 右键菜单已移除。) else (echo [失败] 移除未成功。)
echo.
echo 彻底卸载本软件：托盘图标右键“退出”，然后删除整个文件夹即可（绿色版，无其他残留）。
echo 如开过“开机自动恢复”，请先在托盘菜单取消勾选，或手动删除注册表 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 下的 FeiJiPaper 值。
pause