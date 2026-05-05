#!/bin/bash
# DevHelper.dll 编译脚本 (MSYS2环境)
# 在MSYS2 MinGW64终端中运行此脚本

echo "========================================"
echo "DevHelper.dll 编译脚本"
echo "========================================"
echo

# 检查GCC
if ! command -v gcc &> /dev/null; then
    echo "[错误] 未找到GCC编译器"
    echo "请先安装: pacman -S mingw-w64-x86_64-gcc"
    exit 1
fi

echo "[1/3] 清理旧文件..."
rm -f bin/DevHelper.dll bin/DevHelper.o bin/libDevHelper.a

echo "[2/3] 编译源代码..."
gcc -shared -o bin/DevHelper.dll src/DevHelper.c \
    -Wl,--out-implib,bin/libDevHelper.a \
    -mwindows -lkernel32 -luser32 -lshell32 \
    -Wall -O2 -fexec-charset=cp936

if [ $? -ne 0 ]; then
    echo
    echo "[错误] 编译失败！"
    exit 1
fi

echo "[3/3] 检查输出文件..."
if [ -f "bin/DevHelper.dll" ]; then
    echo
    echo "========================================"
    echo "编译成功！"
    echo "========================================"
    echo
    echo "输出文件: bin/DevHelper.dll"
    echo
    echo "安装方法："
    echo "将 DevHelper.dll 复制到 PL/SQL Developer 的 PlugIns 目录"
    echo
    ls -la bin/DevHelper.dll
else
    echo
    echo "[错误] 未找到生成的DLL文件"
fi
