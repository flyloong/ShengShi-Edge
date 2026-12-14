@echo off
setlocal
if exist "%~dp0publish-direction\GestureStudio.exe" (
    start "" "%~dp0publish-direction\GestureStudio.exe" --gesture-hid
    exit /b
)
dotnet run --project "%~dp0GestureStudio.csproj" -c Release -- --gesture-hid
