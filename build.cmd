@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0"
if errorlevel 1 exit /b 1

rem Honor an existing MSVC developer environment. Otherwise discover VS Build Tools.
where cl.exe >nul 2>&1
if errorlevel 1 goto configure
if defined VSCMD_ARG_TGT_ARCH if /I not "%VSCMD_ARG_TGT_ARCH%"=="x64" goto configure
goto build

:configure
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" goto find_visual_studio
set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" goto find_visual_studio
for /f "delims=" %%I in ('where vswhere.exe 2^>nul') do set "VSWHERE=%%I"
if exist "%VSWHERE%" goto find_visual_studio
echo MSVC was not found. Install Visual Studio Build Tools with Desktop development with C++ and a Windows SDK.
echo Then run this script from an x64 Native Tools command prompt.
goto failed

:find_visual_studio
set "UU_VS_INSTALL="
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "UU_VS_INSTALL=%%I"
if not defined UU_VS_INSTALL goto missing_tools
if not exist "%UU_VS_INSTALL%\VC\Auxiliary\Build\vcvars64.bat" goto missing_tools
call "%UU_VS_INSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto missing_tools
where cl.exe >nul 2>&1
if errorlevel 1 goto missing_tools

:build
if not exist build mkdir build
if not exist build goto failed
rem Catch a wrongly configured x86 prompt before compiling the renderer.
>build\architecture_check.cpp echo #ifndef _M_X64
>>build\architecture_check.cpp echo #error This renderer requires the MSVC x64 target.
>>build\architecture_check.cpp echo #endif
cl /nologo /W4 /WX /c build\architecture_check.cpp /Fo:build\architecture_check.obj
if errorlevel 1 goto build_failed

cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc /LD unified_render.cpp /Fe:build\UnifiedUnlocksRender.dll /Fo:build\unified_render.obj /link advapi32.lib /DYNAMICBASE /NXCOMPAT /INCREMENTAL:NO /IMPLIB:build\UnifiedUnlocksRender.lib
if errorlevel 1 goto build_failed
cl /nologo /std:c++17 /W4 /WX /O2 /MT /EHsc test_host.cpp /Fo:build\test_host.obj /Fe:build\test_host.exe /link /DYNAMICBASE /NXCOMPAT /INCREMENTAL:NO
if errorlevel 1 goto build_failed
build\test_host.exe "%~dp0build\UnifiedUnlocksRender.dll"
if errorlevel 1 goto test_failed
echo Build and renderer self-tests passed. Output: build\UnifiedUnlocksRender.dll
popd
exit /b 0

:missing_tools
echo Visual Studio C++ x64 tools could not be initialized.
echo Install Desktop development with C++ and the Windows 10 or 11 SDK, then retry.
goto failed

:build_failed
echo Build failed. Check the compiler output above.
echo Use MSVC x64 with the C++ toolset and Windows SDK headers and libraries installed.
goto failed

:test_failed
echo Renderer self-tests failed. Check the test output above.

:failed
popd
exit /b 1
