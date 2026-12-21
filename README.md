# TripleCopy

轻量 Windows 托盘小工具：连续快速按 3 次 `Ctrl+C`，自动把剪贴板里的文本整理成干净的英文半角格式。

## 功能

- 托盘常驻，无主窗口；右键托盘图标打开菜单，双击图标打开设置。
- 连续按 3 次 `Ctrl+C`（相邻两次间隔不超过设定值，默认 230 ms）触发整理；第 3 次复制照常完成，随后处理剪贴板。
- 整理规则：
  1. 葡萄牙语、西班牙语及其他拉丁变音字母转成对应的英文字母：`á→a`、`é→e`、`í→i`、`ó→o`、`ú→u`、`ã→a`、`õ→o`、`ç→c`、`ñ→n`、`ü→u`、`ß→ss`、`æ→ae`、`œ→oe` 等，大小写对应保留；`¡→!`、`¿→?`、`º→o`、`ª→a`；组合变音符号（如 `a` + U+0301）会去掉变音符。
  2. 全角字符和标点转成半角：`Ａ→A`、`１→1`、`！→!`、`？→?`、`，→,`、`。→.`、`；→;`、`：→:`、`（）→()`、`【】→[]`、`《》→<>`、`「」→""`、`『』→''`、全角空格→空格、弯引号→直引号、破折号→`-`、省略号→`...` 等。
  3. 连续空格只保留一个（可关闭）；首尾空格可一并去除（可开启，默认关闭）。
  4. 支持自定义字符替换映射：在设置窗口或配置文件里添加「原字符=替换文本」，自定义替换优先于上述内置规则，替换文本留空表示删除该字符。
- 如果整理结果和原文本完全一样，不会回写剪贴板；剪贴板里没有文字（例如只复制了图片）时不处理。
- 按下其他非修饰键会打断连按计数；`Ctrl+Alt+C`（含 AltGr）不计入触发。
- 单实例运行：再次启动 exe 会直接打开已运行实例的设置窗口。
- 支持开机自动启动：开启后登录 Windows 时自动运行到托盘，写入当前用户启动项，无需管理员权限。

## 使用

1. 运行 `TripleCopy.exe`，托盘出现蓝色剪贴板图标。
2. 在任意程序里连续按 3 次 `Ctrl+C`。
3. 右键托盘图标：
   - **启用文本整理**：勾选切换启用/暂停，切换后立即保存到配置。
   - **开机自动启动**：勾选切换是否随 Windows 登录自动启动，无需管理员权限。
   - **设置...**：开关功能、设置连按间隔（150–3000 毫秒）、合并连续空格、去除首尾空格、编辑自定义替换映射，可恢复默认。
   - **重新加载配置**：从磁盘重新读取 `TripleCopy.ini`，不写盘。
   - **打开程序目录**：在资源管理器中打开 exe 所在文件夹。
   - **退出**：移除托盘图标并退出。

## 开机自动启动

在设置窗口勾选「开机自动启动（当前用户，无需管理员权限）」，或在托盘菜单点击「开机自动启动」，即可在下次登录 Windows 时自动运行（直接启动到托盘，不弹出窗口）。

- 实现方式：在当前用户注册表启动项 `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run` 中写入名为 `TripleCopy` 的字符串值，内容为带引号的当前 exe 完整路径（例如 `"D:\Tools\TripleCopy.exe"`）。只影响当前用户，不需要管理员权限，也不会改动系统级启动项。
- 取消勾选或再次点击菜单项即删除该注册表值，立即生效。
- 该状态不保存在 `TripleCopy.ini` 中，以注册表为准；程序启动时和打开设置窗口时会读取实际状态。
- 只有启动项指向当前 exe 时才算已开启。如果移动了 exe 的位置，旧启动项会失效并显示为未开启，重新勾选一次即可更新为当前路径。

## 配置文件

配置文件固定为 **exe 同目录下的 `TripleCopy.ini`**，格式为：

```ini
[General]
Enabled=1
IntervalMs=230
CollapseSpaces=1
TrimSpaces=0

[Replace]
€=EUR
→=->
×=
```

| 键 | 默认值 | 说明 |
|---|---|---|
| `Enabled` | `1` | 是否启用三连 `Ctrl+C` 整理；`1/0`、`true/false`、`yes/no`、`on/off` 均可 |
| `IntervalMs` | `230` | 相邻两次 `Ctrl+C` 的最大间隔（毫秒），有效范围 150–3000，越界或非法值按默认处理 |
| `CollapseSpaces` | `1` | 是否把连续空格合并为一个 |
| `TrimSpaces` | `0` | 是否去除整理后文本的首尾空格 |

`[Replace]` 段（可选）用于自定义字符替换，每行一条 `原字符=替换文本`：

- 左侧只能是一个字符（UTF-8），右侧可以是任意文本，留空表示把该字符删除。
- 要替换 `=` 本身，写成 `==替换文本`（例如 `==EQ` 把 `=` 换成 `EQ`）；`[Replace]` 段内的 `;`、`#`、`[` 等字符可以直接作为原字符写在行首。
- 自定义替换优先于内置规则：例如写了 `á=AA`，`Olá` 会整理成 `OlAA`，而不是 `Ola`；替换结果里的连续空格仍会按 `CollapseSpaces` 合并。
- 文件里没有 `[Replace]` 段或该段为空时，只使用内置规则。
- 在设置窗口的多行文本框里按同样格式编辑，格式不正确时会提示并阻止保存。

写盘策略：

- 启动时只读取配置，**不会创建或改写配置文件**；没有配置文件时直接使用默认值。
- 只有在设置窗口点「确定」且内容确实发生变化，或在托盘菜单切换启用状态时，才会写入一次。
- 写入时先写 `TripleCopy.ini.tmp` 并刷新，再原子替换 `TripleCopy.ini`；内容未变化时直接跳过写盘。
- 配置缺失、为空或部分键非法时，对应项回退到默认值，其余有效项照常生效。
- 开机自启动状态不写入本文件，保存在当前用户注册表中（见上一节）。
- 手工添加的注释、未知键在首次重写时会被丢弃（配置文件会被规范化为上表内容）；`[Replace]` 的顺序会保留。
- 如果 exe 所在目录不可写（例如放在 `Program Files` 下且没有权限），设置仍会在本次运行中生效，同时弹窗提示写入失败；如需持久化配置，请把 exe 放到可写目录。

## 构建

在 Linux 上使用 MinGW-w64 交叉编译（Windows 10/11 x64，无额外运行库依赖）：

```bash
bash build/build-mingw.sh
```

或手动执行：

```bash
x86_64-w64-mingw32-windres -c 65001 -I src -I res src/app.rc -O coff -o build/res.o
x86_64-w64-mingw32-g++ -Os -s -std=c++17 -Wall -Wextra -mwindows -municode \
  -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
  -static -static-libgcc -static-libstdc++ -Wl,--gc-sections \
  -Isrc src/main.cpp src/text_transform.cpp build/res.o \
  -o build/TripleCopy.exe -luser32 -lshell32 -lgdi32 -ladvapi32
```

文本转换逻辑的单元测试（可在 Linux 本机直接编译运行）：

```bash
g++ -std=c++17 -O2 -Wall -Wextra tests/test_transform.cpp src/text_transform.cpp -o test_transform
./test_transform
```

## 目录结构

```
src/main.cpp            托盘、键盘钩子、剪贴板、配置与设置窗口
src/text_transform.cpp  文本整理规则（纯 C++，无平台依赖）
src/text_transform.h
src/app.rc              图标、设置对话框、版本信息、清单资源
src/resource.h
res/app.ico             应用图标（16–256 多尺寸）
res/app.manifest        Common Controls v6 与 DPI 感知
build/build-mingw.sh    MinGW-w64 构建脚本
tests/                  文本规则单元测试与 Wine 端到端测试辅助程序
```

## 许可证

GPL-3.0，见 `LICENSE`。
