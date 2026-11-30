@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul && (py -3 rrs_editor.pyw %* & goto :eof)
where python >nul 2>nul && (python rrs_editor.pyw %* & goto :eof)
echo Python 3 was not found on this PC.
echo.
echo Use rrs_editor.html instead: double-click it, it runs in your browser
echo and needs nothing installed.
echo.
echo Or install Python from python.org (tick "Add python.exe to PATH"),
echo then double-click this file again.
pause
