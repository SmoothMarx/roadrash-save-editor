@echo off
REM Builds a standalone RoadRashSaveEditor.exe. Run on Windows with Python 3.
setlocal
cd /d "%~dp0"
python -m pip install --upgrade pyinstaller || goto :fail
python -m pyinstaller --onefile --windowed --name RoadRashSaveEditor rrs_editor.pyw || goto :fail
echo.
echo Built: %cd%\dist\RoadRashSaveEditor.exe
pause
goto :eof
:fail
echo Build failed - see the messages above.
pause
