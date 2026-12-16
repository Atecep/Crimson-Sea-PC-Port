@echo off
rem Build the static Windows x86-64 executable from a local retail disc or extracted XBE.
setlocal EnableExtensions EnableDelayedExpansion
cd /d "%~dp0"

set "BUILD=build\native"
set "DEPS=build\deps"
set "JOBS=%CMAKE_BUILD_PARALLEL_LEVEL%"
if not defined JOBS set "JOBS=4"
if not exist "%BUILD%" mkdir "%BUILD%"
if not exist config mkdir config

if not defined VCToolsInstallDir (
    set "VS_PATH="
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq delims=" %%I in (`call "!VSWHERE!" -latest -products * -version "[17.0,18.0)" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
            set "VS_PATH=%%I"
        )
    )
    if not defined VS_PATH (
        for %%R in ("%ProgramFiles%\Microsoft Visual Studio\2022" "%ProgramFiles(x86)%\Microsoft Visual Studio\2022") do (
            for %%E in (Enterprise Professional Community BuildTools) do (
                if not defined VS_PATH if exist "%%~R\%%E\VC\Auxiliary\Build\vcvars64.bat" (
                    set "VS_PATH=%%~R\%%E"
                )
            )
        )
    )
    if not defined VS_PATH (
        echo Visual Studio 2022 x64 build tools are required.>&2
        exit /b 1
    )
    call "!VS_PATH!\VC\Auxiliary\Build\vcvars64.bat" >nul
    if errorlevel 1 exit /b 1
)

if exist "%ProgramFiles%\LLVM\bin\clang++.exe" (
    set "PATH=%ProgramFiles%\LLVM\bin;%PATH%"
)
for %%T in (clang clang++ lld-link cmake ninja git) do (
    where %%T >nul 2>nul
    if errorlevel 1 (
        echo Missing required tool: %%T>&2
        exit /b 1
    )
)
for /f "usebackq delims=" %%I in (`where clang`) do (
    if not defined CLANG_EXE set "CLANG_EXE=%%I"
)
for /f "usebackq delims=" %%I in (`where clang++`) do (
    if not defined CLANGXX_EXE set "CLANGXX_EXE=%%I"
)

set "PYTHON_EXE="
for %%P in (python python3) do (
    if not defined PYTHON_EXE (
        %%P -c "import sys; raise SystemExit(0 if sys.version_info >= (3, 11) else 1)" >nul 2>nul
        if not errorlevel 1 (
            for /f "usebackq delims=" %%I in (`%%P -c "import sys; print(sys.executable)"`) do set "PYTHON_EXE=%%I"
        )
    )
)
if not defined PYTHON_EXE (
    py -3 -c "import sys; raise SystemExit(0 if sys.version_info >= (3, 11) else 1)" >nul 2>nul
    if not errorlevel 1 (
        for /f "usebackq delims=" %%I in (`py -3 -c "import sys; print(sys.executable)"`) do set "PYTHON_EXE=%%I"
    )
)
if not defined PYTHON_EXE (
    for /d %%D in ("%LOCALAPPDATA%\Programs\Python\Python3*" "%ProgramFiles%\Python3*") do (
        if not defined PYTHON_EXE if exist "%%D\python.exe" (
            "%%D\python.exe" -c "import sys; raise SystemExit(0 if sys.version_info >= (3, 11) else 1)" >nul 2>nul
            if not errorlevel 1 set "PYTHON_EXE=%%D\python.exe"
        )
    )
)
if not defined PYTHON_EXE (
    echo Python 3.11 or newer is required.>&2
    exit /b 1
)

set "NEED_FETCH="
for %%D in (zydis-src tomlplusplus-src imgui-src sdl3-src vulkan-headers vulkan-loader) do (
    if not exist "%DEPS%\%%D" set "NEED_FETCH=1"
)
if defined NEED_FETCH (
    if not exist "%DEPS%" mkdir "%DEPS%"
    for %%D in (zydis-src tomlplusplus-src imgui-src sdl3-src vulkan-headers vulkan-loader) do (
        if exist "%DEPS%\%%D" rmdir /s /q "%DEPS%\%%D"
    )
    "%PYTHON_EXE%" tools\ci\fetch_sources.py "%DEPS%" --windows
    if errorlevel 1 exit /b 1
)

if not exist "%DEPS%\vulkan-1.lib" (
    lld-link /lib /machine:x64 "/def:%DEPS%\vulkan-loader\loader\vulkan-1.def" "/out:%DEPS%\vulkan-1.lib"
    if errorlevel 1 exit /b 1
)

if not defined XBE_DXC_ROOT set "XBE_DXC_ROOT=%CD%\%DEPS%\dxc"
if not exist "%XBE_DXC_ROOT%\inc\dxcapi.h" if not exist "%XBE_DXC_ROOT%\include\dxc\dxcapi.h" (
    powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference = 'Stop'; $zip = '%DEPS%\dxc.zip'; Invoke-WebRequest 'https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/dxc_2026_09_29.zip' -OutFile $zip; if ((Get-FileHash -Algorithm SHA256 $zip).Hash -ne 'AD31B1FC8443175D204F77A611FDB3EF2EC42759BDC2F1167368DE24A4A7E7F1') { throw 'DXC SHA-256 mismatch.' }; Expand-Archive -LiteralPath $zip -DestinationPath '%DEPS%\dxc' -Force; Remove-Item -LiteralPath $zip"
    if errorlevel 1 exit /b 1
)

if not exist "assets\default.xbe" (
    if not exist "assets\Crimson Sea.iso" (
        echo Provide assets\Crimson Sea.iso or assets\default.xbe.>&2
        exit /b 1
    )
    clang++ -std=c++23 -O2 -fuse-ld=lld -Isdk/cross/runtime tools/disc.cpp sdk/cross/runtime/kernel/disc.cpp -o "%BUILD%\crimson-disc.exe"
    if errorlevel 1 exit /b 1
    "%BUILD%\crimson-disc.exe" "assets\Crimson Sea.iso" "assets\default.xbe"
    if errorlevel 1 exit /b 1
)

set "ROOT_CMAKE=%CD:\=/%"
set "DEPS_CMAKE=%DEPS:\=/%"
set "DXC_CMAKE=%XBE_DXC_ROOT:\=/%"
set "PYTHON_CMAKE=%PYTHON_EXE:\=/%"
set "CLANG_CMAKE=%CLANG_EXE:\=/%"
set "CLANGXX_CMAKE=%CLANGXX_EXE:\=/%"
set "CMAKE_ARGS=-S . -B "%BUILD%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="%CLANG_CMAKE%" -DCMAKE_CXX_COMPILER="%CLANGXX_CMAKE%" -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DPython3_EXECUTABLE="%PYTHON_CMAKE%" -DXBE_SHADER_BACKEND=dxc -DXBE_DXC_ROOT="%DXC_CMAKE%" -DVulkan_INCLUDE_DIR="%ROOT_CMAKE%/%DEPS_CMAKE%/vulkan-headers/include" -DVulkan_LIBRARY="%ROOT_CMAKE%/%DEPS_CMAKE%/vulkan-1.lib" -DFETCHCONTENT_SOURCE_DIR_ZYDIS="%ROOT_CMAKE%/%DEPS_CMAKE%/zydis-src" -DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS="%ROOT_CMAKE%/%DEPS_CMAKE%/tomlplusplus-src" -DFETCHCONTENT_SOURCE_DIR_IMGUI="%ROOT_CMAKE%/%DEPS_CMAKE%/imgui-src" -DFETCHCONTENT_SOURCE_DIR_SDL3="%ROOT_CMAKE%/%DEPS_CMAKE%/sdl3-src" -DCRIMSON_PORTABLE_ONLY=OFF"

set "NEED_METADATA="
if not exist "config\game.toml" set "NEED_METADATA=1"
if not exist "xdk\5120\signatures.toml" set "NEED_METADATA=1"
if defined NEED_METADATA (
    cmake %CMAKE_ARGS% -DCRIMSON_TOOLS_ONLY=ON
    if errorlevel 1 exit /b 1
    cmake --build "%BUILD%" --target xbe_symbols xbe_recomp --parallel %JOBS%
    if errorlevel 1 exit /b 1
    "%PYTHON_EXE%" tools\validate_xdk5120.py --tools "%BUILD%"
    if errorlevel 1 exit /b 1
    if not exist "config\game.toml" (
        copy /y "build\metadata\game.toml" "config\game.toml" >nul
        if errorlevel 1 exit /b 1
    )
)

cmake %CMAKE_ARGS% -DCRIMSON_TOOLS_ONLY=OFF
if errorlevel 1 exit /b 1
cmake --build "%BUILD%" --target CrimsonSea --parallel %JOBS%
if errorlevel 1 exit /b 1

if not exist out mkdir out
if exist "out\assets" if not exist "out\assets\" (
    del /f /q "out\assets"
    if errorlevel 1 exit /b 1
)
if not exist "out\assets\" (
    mklink /J "out\assets" "assets" >nul
    if errorlevel 1 exit /b 1
)
cmake -E copy_directory icons out/icons
if errorlevel 1 exit /b 1
copy /y "%BUILD%\CrimsonSea.exe" "out\CrimsonSea.exe.new" >nul
if errorlevel 1 exit /b 1
move /y "out\CrimsonSea.exe.new" "out\CrimsonSea.exe" >nul
if errorlevel 1 exit /b 1
copy /y "%BUILD%\dxcompiler.dll" "out\dxcompiler.dll" >nul
if errorlevel 1 exit /b 1
if exist "%BUILD%\dxil.dll" (
    copy /y "%BUILD%\dxil.dll" "out\dxil.dll" >nul
    if errorlevel 1 exit /b 1
)
if defined VCToolsRedistDir (
    set "VC_REDIST=%VCToolsRedistDir%x64\Microsoft.VC143.CRT"
    if exist "!VC_REDIST!" (
        for %%D in (msvcp140.dll vcruntime140.dll vcruntime140_1.dll) do (
            if exist "!VC_REDIST!\%%D" (
                copy /y "!VC_REDIST!\%%D" "out\%%D" >nul
                if errorlevel 1 exit /b 1
            )
        )
    )
)
