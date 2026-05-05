# DevHelper - PL/SQL Developer助手插件

## 版本信息
- 版本：1.0
- 支持：PL/SQL Developer 16.0+
- 开发语言：C (GCC编译)

## 功能特性

### 1. 字符串引号处理
快速对选中的文本添加或去掉引号：

**添加引号：**
- 输入：`1 2 3 4 5` 或 `1,2,3,4,5`
- 输出：`'1','2','3','4','5'`

**去掉引号：**
- 输入：`'1','2','3','4','5'`
- 输出：`1,2,3,4,5`

**切换引号：**
- 自动检测当前状态，智能切换

### 2. SQL执行历史记录
自动记录成功执行的SQL语句，保存到插件目录下的 `SQL Historys.html` 文件。

## 编译方法

### 前置条件
1. 安装 MSYS2：https://www.msys2.org/
2. 在MSYS2 MinGW64终端中安装GCC：
   ```bash
   pacman -S mingw-w64-x86_64-gcc
   ```

### 方法一：使用Windows批处理
1. 双击运行 `build.bat`
2. 等待编译完成
3. 在 `bin` 目录下找到 `DevHelper.dll`

### 方法二：使用MSYS2脚本
1. 打开 MSYS2 MinGW64 终端
2. 进入项目目录
3. 运行：
   ```bash
   chmod +x build_msys2.sh
   ./build_msys2.sh
   ```

### 方法三：手动编译
在MSYS2 MinGW64终端中运行：
```bash
gcc -shared -o bin/DevHelper.dll src/DevHelper.c -Wl,--out-implib,bin/libDevHelper.a -mwindows -lkernel32 -luser32
```

## 安装方法

1. 编译生成 `DevHelper.dll`
2. 将 `DevHelper.dll` 复制到 PL/SQL Developer 安装目录的 `PlugIns` 文件夹
3. 重启 PL/SQL Developer
4. 在菜单栏中可以看到新的插件菜单

## 使用方法

### 引号功能
1. 在SQL编辑器中选中文本
2. 通过菜单执行：
   - **菜单**：Tools → DevHelper → Add Single Quotes / Remove Quotes / Toggle Quotes

### SQL历史记录
- 自动记录，无需手动操作
- 执行SQL后自动写入 `SQL Historys.html`
- 使用浏览器打开HTML文件查看历史记录

## 项目结构

```
E:\plsqldevdll\
├── src/
│   ├── DevHelper.c            # C源代码
│   └── DevHelper.def          # DLL导出定义
├── bin/
│   └── DevHelper.dll          # 编译后的插件
├── archive/                   # 历史版本归档
│   ├── delphi/                # 旧版Delphi源码
│   └── c-backup/              # 旧版C源码备份
├── build.bat                  # Windows编译脚本
├── build_msys2.sh             # MSYS2编译脚本
└── README.md                  # 本文件
```

## 文件说明

| 文件 | 职责 |
|------|------|
| DevHelper.c | 插件主程序，包含所有功能实现 |
| DevHelper.def | DLL导出符号定义 |
| DevHelper.dll | 编译后的DLL文件，用于PL/SQL Developer |

## 注意事项

1. 确保 PL/SQL Developer 版本为 16.0 或更高
2. 插件目录需要有写入权限（用于生成HTML文件）
3. 首次使用时会自动创建 `SQL Historys.html` 文件

## 更新日志

### v1.0 (2026)
- 初始版本
- 实现字符串引号处理功能
- 实现SQL执行历史记录功能
