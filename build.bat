@echo off
REM DevHelper.dll 编译脚本
REM 使用MSYS2 MinGW64编译

echo ========================================
echo DevHelper.dll 编译脚本
echo ========================================
echo.

REM 检查MSYS2是否安装
if not exist "C:\msys64\mingw64\bin\gcc.exe" (
    echo [错误] 未找到MSYS2 MinGW64编译器
    echo.
    echo 请先在MSYS2中安装MinGW64工具链：
    echo 1. 打开 MSYS2 MinGW64 终端
    echo 2. 运行: pacman -S mingw-w64-x86_64-gcc
    echo 3. 等待安装完成
    echo.
    pause
    exit /b 1
)

echo [1/3] 清理旧文件...
if exist "bin\DevHelper.dll" del /q "bin\DevHelper.dll"
if exist "bin\DevHelper.o" del /q "bin\DevHelper.o"

echo [2/3] 编译源代码...
C:\msys64\mingw64\bin\gcc.exe -shared -o bin\DevHelper.dll src\DevHelper.c -Wl,--out-implib,bin\libDevHelper.a -mwindows -lkernel32 -luser32 -lshell32 -fexec-charset=cp936

if errorlevel 1 (
    echo.
    echo [错误] 编译失败！
    pause
    exit /b 1
)

echo [3/3] 检查输出文件...
if exist "bin\DevHelper.dll" (
    echo.
    echo ========================================
    echo 编译成功！
    echo ========================================
    echo.
    echo 输出文件: bin\DevHelper.dll
    echo.
    echo 安装方法：
    echo 将 DevHelper.dll 复制到 PL/SQL Developer 的 PlugIns 目录
    echo.
    dir "bin\DevHelper.dll"
) else (
    echo.
    echo [错误] 未找到生成的DLL文件
)

echo.
pause
