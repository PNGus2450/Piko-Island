@echo off
setlocal enabledelayedexpansion

cd /d "%~dp0"
if not exist build mkdir build

where cl >nul 2>nul
if %errorlevel% neq 0 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq delims=" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
            if exist "%%i\VC\Auxiliary\Build\vcvars64.bat" (
                echo Initializing Visual Studio C++ x64 environment...
                call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
            )
        )
    )
)

where cl >nul 2>nul
if %errorlevel%==0 (
    echo Building Piko Island v6.0 with MSVC cl.exe...
    set RES_OBJ=
    where rc >nul 2>nul
    if %errorlevel%==0 (
        if exist resources\piko.rc (
            rc /nologo /fo build\piko.res resources\piko.rc
            if %errorlevel%==0 set RES_OBJ=build\piko.res
        )
    )
    cl /nologo /std:c++17 /O2 /EHsc /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc ^
        src\main.cpp ^
        src\core\config.cpp ^
        src\core\file_share.cpp ^
        src\core\i18n.cpp ^
        src\core\ipc.cpp ^
        src\core\spotlight.cpp ^
        src\core\app.cpp ^
        src\core\ui_draw.cpp ^
        src\core\ui_draw_tabs.cpp ^
        src\platform\windows\win_platform.cpp ^
        !RES_OBJ! ^
        /Fe:build\piko-island.exe ^
        /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup ^
        d2d1.lib d3d11.lib dxgi.lib dwrite.lib windowscodecs.lib winhttp.lib ws2_32.lib winmm.lib shell32.lib user32.lib gdi32.lib advapi32.lib ole32.lib bcrypt.lib crypt32.lib comdlg32.lib
    if %errorlevel% neq 0 goto :fail

    cl /nologo /std:c++17 /O2 /EHsc /utf-8 /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc ^
        tests\test_core.cpp ^
        src\core\config.cpp ^
        src\core\file_share.cpp ^
        src\core\i18n.cpp ^
        src\core\ipc.cpp ^
        src\core\spotlight.cpp ^
        src\core\app.cpp ^
        src\core\ui_draw.cpp ^
        src\core\ui_draw_tabs.cpp ^
        /Fe:build\piko_tests.exe ^
        /link ws2_32.lib bcrypt.lib crypt32.lib
    if %errorlevel% neq 0 goto :fail

    build\piko_tests.exe
    if %errorlevel% neq 0 goto :fail

    call :try_inno build\piko-island.exe
    echo.
    echo Build complete: build\piko-island.exe
    if not defined GITHUB_ACTIONS pause
    exit /b 0
)

where cmake >nul 2>nul
if %errorlevel%==0 (
    echo Building Piko Island v6.0 with CMake...
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    if %errorlevel% neq 0 goto :fail
    cmake --build build --config Release
    if %errorlevel% neq 0 goto :fail
    ctest --test-dir build -C Release --output-on-failure
    if %errorlevel% neq 0 goto :fail
    if exist build\Release\piko-island.exe (
        call :try_inno build\Release\piko-island.exe
    ) else if exist build\piko-island.exe (
        call :try_inno build\piko-island.exe
    )
    if not defined GITHUB_ACTIONS pause
    exit /b 0
)

echo Error: Install Visual Studio Build Tools (Desktop development with C++) or CMake.
:fail
if not defined GITHUB_ACTIONS pause
exit /b 1

:try_inno
set "EXE_ARG=%~1"
set "ISCC_BIN="
where iscc >nul 2>nul
if %errorlevel%==0 set "ISCC_BIN=iscc"
if not defined ISCC_BIN (
    if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC_BIN=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
)
if not defined ISCC_BIN (
    if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "ISCC_BIN=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
)
if defined ISCC_BIN (
    echo Packaging Windows installer via Inno Setup...
    "!ISCC_BIN!" /DExePath=..\%EXE_ARG% installer\piko_island.iss
) else (
    echo Info: Inno Setup 6 not found. Portable EXE is ready at %EXE_ARG%
)
exit /b 0
