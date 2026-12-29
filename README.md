# ClipReplace

[简体中文](#简体中文) | [English](#english)

## 简体中文

轻量 Windows 托盘小工具：连续快速按 3 次 `Ctrl+C`（或开启单次触发后按 1 次），自动替换并整理剪贴板里的文本，使其成为干净的英文半角格式。

### 功能

- 托盘常驻，无主窗口；右键托盘图标打开菜单，双击图标打开设置。
- 连续按 3 次 `Ctrl+C`（相邻两次间隔不超过设定值，默认 230 ms）触发整理；普通第三次短按复制照常完成，连击停下来后才处理剪贴板；长按第三次时改由独立计时器立即触发。等待时间取「连按间隔 + 40 ms」，且不少于 220 ms（默认间隔对应约 270 ms），保证按设定仍算连按的后续按键不会晚于等待结束。
- 三连按达到完整整理条件后再多按一两下也不会把结果冲掉：停顿前多按的 `Ctrl+C` 会并入同一次连击，只整理最后复制的内容；整理完成后 1.5 秒内若又复制回**同一段原文**，会自动把整理结果写回剪贴板（明确两连按原样复制时除外；这段时间内复制的是**别的内容**，则视为新复制，完全不处理、也不改写）。连击后立刻按其他键（例如马上 `Ctrl+V`）会提前结束等待并立即整理，避免粘贴到原文。
- **可选单次触发**：在设置窗口勾选「单次 Ctrl+C 即触发」后，单次 `Ctrl+C` 复制后自动按「单次触发整理内容」里勾选的项目整理。不勾选时仍为三连按触发（默认）。**三连按第三次短按不受单次触发选项影响，执行完整整理**（变音字母转英文、全角转半角、合并连续空格、去除每行首尾空格、应用自定义替换映射）。单次触发整理**完全静默**，不会弹出任何通知（包括没有文本、无需整理或整理失败）；三连按的通知行为保持不变。
- **两连按原样复制**：在设定的连按间隔内连续按两次 `Ctrl+C` 后停下，即可跳过本次全部整理、取消正在等待的旧整理和自动回写，不修改第二次复制的剪贴板格式或内容，也不弹通知。立即 `Ctrl+V` 同样有效；继续第三次短按仍触发完整整理；第三次长按则触发纯字母数字整理。两种触发模式均适用。
- **单次富文本整理**：仅改单次复制中支持的 HTML/RTF 文字内容，保留原格式；若包含未知或原生专用格式（例如 Excel 的 BIFF），则安全跳过本次单次整理。仅当确认 Excel 原生复制且 HTML、Unicode 文本共同证实只选中一个普通或合并单元格时，单次触发改为静默完整整理。合并格所覆盖的空白行列只作为占位，不会保留在整理后的内容中；多个独立单元格（即使含空白单元格）保持原样。两连按仍原样复制，三连按第三次短按仍按原机制完整整理成纯文本。
- **第三次长按特殊整理**：快速按两次 `Ctrl+C`，第三次按住至少 600 ms（阈值可在设置中自定义为 100–10000 ms），达到阈值立即整理（无需松手）成仅含 `A-Z`、`a-z` 和 `0-9` 的纯文本。先将全角英数和拉丁变音字母正常转为半角英文，再删除所有其他字符（包括空格、换行、标点、中文、表情）；不应用自定义替换。单次、双次、普通三连按和长按第一、二、四次不受影响。若长按后的复制仍未到达，立即 Ctrl+V 会短暂等待；仍未就绪时本次粘贴会安全暂停，待提示后再次粘贴，避免误贴旧内容。触发后抑制第三次按住产生的后续自动重复复制，避免整理结果被覆盖。三次按键必须来自同一个前台窗口。无关应用或不同剪贴板所有者窗口抢写时取消特殊整理；Windows 无法证明同一隐藏所有者窗口内部的写入来源，故来源无法核实或来源窗口切换后出现新写入时也会安全取消。
- 整理规则（「文本整理」里的每一项只作用于单次触发；三连按第三次短按始终全部执行）：
  1. 葡萄牙语、西班牙语及其他拉丁变音字母转成对应的英文字母：`á→a`、`é→e`、`í→i`、`ó→o`、`ú→u`、`ã→a`、`õ→o`、`ç→c`、`ñ→n`、`ü→u`、`ß→ss`、`æ→ae`、`œ→oe` 等，大小写对应保留；`¡→!`、`¿→?`、`º→o`、`ª→a`；组合变音符号（如 `a` + U+0301）会去掉变音符。
  2. 全角字符和标点转成半角：`Ａ→A`、`１→1`、`！→!`、`？→?`、`，→,`、`。→.`、`；→;`、`：→:`、`（）→()`、`【】→[]`、`《》→<>`、`「」→""`、`『』→''`、全角空格→空格、弯引号→直引号、破折号→`-`、省略号→`...` 等。
  3. 连续空格只保留一个（可关闭）；每行首尾空格可一并去除（可开启，默认关闭），换行符本身保留（兼容 `\r\n`、`\n`、`\r`）。
  4. 支持自定义字符替换映射：在设置窗口或配置文件里添加「原字符=替换文本」，自定义替换优先于上述内置规则，替换文本留空表示删除该字符；取消勾选「应用自定义替换映射」可临时停用映射而不删除内容。
- 如果整理结果和原文本完全一样，不会回写剪贴板；剪贴板里没有文字（例如只复制了图片）时不处理。
- 按下其他非修饰键会打断连按计数（若连击已达 3 次则改为立刻整理）；`Ctrl+Alt+C`（含 AltGr）不计入触发。
- 单实例运行：再次启动 exe 会直接打开已运行实例的设置窗口。
- 支持开机自动启动：开启后登录 Windows 时自动运行到托盘，写入当前用户启动项，无需管理员权限。
- 触发后在屏幕右下角显示小型通知（默认开启，约 2 秒后自动隐藏），自绘圆角卡片、鼠标穿透、不抢焦点。

### 使用

1. 运行 `ClipReplace.exe`，托盘出现蓝色剪贴板图标。
2. 在任意程序里连续按 3 次 `Ctrl+C`；若在设置里开启了单次触发，按 1 次即可。需要原样复制时，快速按两次 `Ctrl+C` 后停下。
3. 右键托盘图标：
   - **启用文本整理**：勾选切换启用/暂停，切换后立即保存到配置。
   - **开机自动启动**：勾选切换是否随 Windows 登录自动启动，无需管理员权限。
   - **设置...**：开关功能、单次/三连触发、设置连按间隔（150–3000 毫秒）和第三次长按阈值（100–10000 毫秒）、勾选单次触发要执行的整理项目（变音字母转英文、全角转半角、合并连续空格、去除每行首尾空格、应用自定义替换映射；三连按第三次短按执行全部项目）、编辑自定义替换映射、开关右下角通知，可恢复默认。
   - **重新加载配置**：从磁盘重新读取 `ClipReplace.ini`，不写盘。
   - **打开程序所在目录**：在资源管理器中打开 exe 所在文件夹，并选中 `ClipReplace.exe`。
   - **退出**：移除托盘图标并退出。

### 开机自动启动

在设置窗口勾选「开机自动启动（当前用户，无需管理员权限）」，或在托盘菜单点击「开机自动启动」，即可在下次登录 Windows 时自动运行（直接启动到托盘，不弹出窗口）。

- 实现方式：在当前用户注册表启动项 `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run` 中写入名为 `ClipReplace` 的字符串值，内容为带引号的当前 exe 完整路径（例如 `"D:\Tools\ClipReplace.exe"`）。只影响当前用户，不需要管理员权限，也不会改动系统级启动项。
- 取消勾选或再次点击菜单项即删除该注册表值，立即生效。
- 该状态不保存在 `ClipReplace.ini` 中，以注册表为准；程序启动时和打开设置窗口时会读取实际状态。
- 只有启动项指向当前 exe 时才算已开启。如果移动了 exe 的位置，旧启动项会失效并显示为未开启，重新勾选一次即可更新为当前路径。

### 通知

触发整理后，会在当前鼠标所在屏幕的右下角显示一个小型通知卡片，约 2 秒后自动隐藏（淡入 110 ms、停留约 1780 ms、淡出 110 ms），不拦截鼠标点击，也不会抢走焦点或打断当前操作。

- 通知由程序自行绘制（分层窗口 + GDI+），不调用系统 Toast 通知，不依赖 Windows 通知中心或额外运行库；隐藏时没有可见窗口，也没有持续绘制开销。
- 文字按语言选择系统自带字体：拉丁文字用 `Segoe UI`（Windows 界面字体），中文用 `Microsoft YaHei`（笔画比 UI 版略厚，深色卡片上更清晰），缺失时自动回退到 `Microsoft YaHei UI` / `SimSun`；拉丁字体缺失时回退到 `Tahoma` / `Arial`；字号随系统 DPI 缩放，排版按实测行高垂直居中。
- 通知内容为 `已整理剪贴板文本`、`文本无需整理`、`剪贴板中没有文本`，或整理失败的原因。单次触发整理完全静默，不弹任何通知；三连按的通知行为不变。
- 可在设置窗口取消勾选「触发后在右下角显示通知」关闭；默认开启，对应配置项为 `Notify`。

### 配置文件

配置文件固定为 **exe 同目录下的 `ClipReplace.ini`**，格式为：

```ini
[General]
Enabled=1
SinglePress=0
IntervalMs=230
ThirdHoldMs=600
Accents=1
Fullwidth=1
CollapseSpaces=1
TrimSpaces=0
CustomReplace=1
Notify=1

[Replace]
€=EUR
→=->
×=
\t=\s
```

| 键 | 默认值 | 说明 |
|---|---|---|
| `Enabled` | `1` | 是否启用 `Ctrl+C` 文本整理；`1/0`、`true/false`、`yes/no`、`on/off` 均可 |
| `SinglePress` | `0` | 是否单次 `Ctrl+C` 即触发（`1`）或保持三连按触发（`0`） |
| `IntervalMs` | `230` | 相邻两次 `Ctrl+C` 的最大间隔（毫秒），有效范围 150–3000，越界或非法值按默认处理 |
| `ThirdHoldMs` | `600` | 第三次 Ctrl+C 的长按阈值（毫秒），有效范围 100–10000，越界或非法值按默认处理 |
| `Accents` | `1` | 单次触发时是否把变音字母、连字等转成英文（三连按第三次短按始终执行） |
| `Fullwidth` | `1` | 单次触发时是否把全角字符与标点转成半角（三连按第三次短按始终执行） |
| `CollapseSpaces` | `1` | 单次触发时是否把连续空格合并为一个（三连按第三次短按始终执行） |
| `TrimSpaces` | `0` | 单次触发时是否去除每一行的首尾空格（保留换行；三连按第三次短按始终执行） |
| `CustomReplace` | `1` | 单次触发时是否应用 `[Replace]` 里的自定义替换（`0` 时保留映射但不生效；三连按第三次短按始终执行） |
| `Notify` | `1` | 是否在触发后显示右下角通知；`1/0`、`true/false`、`yes/no`、`on/off` 均可 |

`[Replace]` 段（可选）用于自定义字符替换，每行一条 `原字符=替换文本`：

- 左侧只能是一个字符（UTF-8），右侧可以是任意文本，留空表示把该字符删除。原字符不限于字母，标点、符号、制表符、空格等都可以。
- 要替换 `=` 本身，写成 `==替换文本`（例如 `==EQ` 把 `=` 换成 `EQ`）；`[Replace]` 段内的 `;`、`#`、`[` 等字符可以直接作为原字符写在行首。
- 控制字符和空白用反斜杠转义书写，写盘和设置窗口里都按转义形式显示：

  | 写法 | 含义 |
  |---|---|
  | `\t` | 制表符（Tab） |
  | `\s` | 空格 |
  | `\n` | 换行 |
  | `\r` | 回车 |
  | `\\` | 反斜杠本身 |
  | `\xHH` | 其他控制字符，`HH` 为两位十六进制 |

  例如 `\t=\s` 把制表符换成空格，`\t=` 删除制表符，`\s=_` 把空格换成下划线，`==EQ` 或 `\x3D=EQ` 把 `=` 换成 `EQ`。设置窗口里也可以直接粘贴真实的制表符（行首的制表符会被当作原字符，不会当缩进裁掉）。
- 替换文本首尾的空格同样用 `\s` 表示（例如 `a=\s` 把 `a` 换成空格），直接写在首尾的空格会被当作分隔空白裁掉。
- 自定义替换优先于内置规则：例如写了 `á=AA`，`Olá` 会整理成 `OlAA`，而不是 `Ola`；替换结果里的连续空格仍会按 `CollapseSpaces` 合并。
- 文件里没有 `[Replace]` 段或该段为空时，只使用内置规则。
- 在设置窗口的多行文本框里按同样格式编辑，格式不正确时会提示并阻止保存。

写盘策略：

- 启动时只读取配置，**不会创建或改写配置文件**；没有配置文件时直接使用默认值。
- 只有在设置窗口点「确定」且内容确实发生变化，或在托盘菜单切换启用状态时，才会写入一次。
- 写入时先写 `ClipReplace.ini.tmp` 并刷新，再原子替换 `ClipReplace.ini`；内容未变化时直接跳过写盘。
- 配置缺失、为空或部分键非法时，对应项回退到默认值，其余有效项照常生效。
- 开机自启动状态不写入本文件，保存在当前用户注册表中（见上一节）。
- 手工添加的注释、未知键在首次重写时会被丢弃（配置文件会被规范化为上表内容）；`[Replace]` 的顺序会保留。
- 如果 exe 所在目录不可写（例如放在 `Program Files` 下且没有权限），设置仍会在本次运行中生效，同时弹窗提示写入失败；如需持久化配置，请把 exe 放到可写目录。

### 从 TripleCopy 升级

- 首次启动时如果没有 `ClipReplace.ini`，会自动读取同目录的旧 `TripleCopy.ini`；改动设置后保存为 `ClipReplace.ini`，旧文件保留不动。
- 如果旧的 `TripleCopy` 开机启动项指向同目录的 `TripleCopy.exe`，会自动迁移为 `ClipReplace` 并指向当前 exe，无需重新设置。
- 确认无误后可以直接删除旧的 `TripleCopy.exe`。

### 构建

在 Linux 上使用 MinGW-w64 交叉编译（Windows 10/11 x64，无额外运行库依赖）：

```bash
bash build/build-mingw.sh
# 或使用 LLVM-MinGW / or LLVM-MinGW
bash build/build-llvm-mingw.sh
```

或手动执行：

```bash
x86_64-w64-mingw32-windres -c 65001 -I src -I res src/app.rc -O coff -o build/res.o
x86_64-w64-mingw32-g++ -Os -s -std=c++17 -Wall -Wextra -mwindows -municode \
  -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
  -static -static-libgcc -static-libstdc++ -Wl,--gc-sections \
  -Isrc src/main.cpp src/text_transform.cpp src/rich_transform.cpp build/res.o \
  -o build/ClipReplace.exe -luser32 -lshell32 -lgdi32 -ladvapi32 -lgdiplus
```

文本转换逻辑的单元测试（可在 Linux 本机直接编译运行）：

```bash
g++ -std=c++17 -O2 -Wall -Wextra tests/test_transform.cpp src/text_transform.cpp -o test_transform
./test_transform
g++ -std=c++17 -O2 -Wall -Wextra tests/test_copy_burst.cpp -o test_copy_burst
./test_copy_burst
g++ -std=c++17 -O2 -Wall -Wextra tests/test_clipboard_formats.cpp -o test_clipboard_formats
./test_clipboard_formats
g++ -std=c++17 -O2 -Wall -Wextra tests/test_rich_transform.cpp src/text_transform.cpp src/rich_transform.cpp -o test_rich_transform
./test_rich_transform
```

### 目录结构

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

### 许可证

GPL-3.0，见 `LICENSE`。

## English

A lightweight Windows tray utility: press `Ctrl+C` three times quickly (or once, with single-press mode enabled) to automatically replace and clean up the clipboard text into plain half-width ASCII.

### Features

- Lives in the system tray with no main window. Right-click the tray icon to open the menu; double-click it to open settings.
- Press `Ctrl+C` three times in a row (the gap between presses must not exceed the configured value, 230 ms by default) to trigger cleanup. For a short third press the copy completes normally and cleanup occurs after the burst ends; a held third press activates at the hold threshold instead. The settle wait is the configured interval plus 40 ms, with a 220 ms floor (about 270 ms with the default interval), so a follow-up press that still counts as part of the burst cannot arrive after the wait has already ended.
- One or two extra presses after reaching three presses no longer undo the result: presses before the burst settles join the same burst and only the last copy is cleaned. For 1.5 seconds after a cleanup, if the clipboard receives **the same original text** again, the cleaned text is written back automatically unless an explicit double-press bypass is used; if **different content** is copied in that window it is treated as a fresh copy and left completely untouched. Pressing another key right after the burst (for example `Ctrl+V`) ends the wait early and cleans immediately, so the paste does not pick up the original text.
- **Optional single-press trigger**: enable **Trigger on a single Ctrl+C** in the settings window and a single `Ctrl+C` copy is cleaned using the steps selected under **Single-press cleanup steps**. With it off (default), the triple-press trigger is used. **A short third press is not affected by the single-press selection and runs the full cleanup** (accents to ASCII, full-width to half-width, collapse consecutive spaces, trim leading/trailing spaces per line, apply custom replacements). Single-press cleanup is completely silent (no toast for success, no text, nothing to change or failure); triple-press keeps its usual notifications.
- **Double-press raw copy**: press `Ctrl+C` exactly twice within the configured interval and stop. This bypasses cleanup for that copy, cancels pending cleanup and automatic repair, and leaves clipboard content and formats untouched by ClipReplace. It is silent and works with immediate `Ctrl+V`. A short third press still performs full cleanup in either trigger mode, while holding the third press activates alphanumeric-only cleanup.
- **Single-press rich cleanup**: update text in supported HTML/RTF representations while preserving formatting. Unknown/native formats (such as Excel BIFF) are left untouched on single press. A verified single Excel cell (merged or unmerged) uses silent full cleanup on a single press. Empty row/column placeholders covered by a merge are removed from the cleaned text; multiple independent cells, including blank cells, stay untouched on single press. Double press is raw copy; a short third press still performs the original full plain-text cleanup.
- **Hold the third press for alphanumeric-only cleanup**: press `Ctrl+C` twice quickly, then hold the third chord for at least 600 ms (configurable 100–10000 ms). As soon as the hold threshold is reached (without waiting for release), the text is normalized to ASCII letters and digits, and all other characters, including spaces, line breaks, punctuation, CJK and emoji, are removed. Custom replacements are not applied. Only the third distinct press qualifies; the other gestures are unchanged. Immediate paste briefly waits for a delayed copy; if it has not arrived, that paste is suppressed and can be repeated once the copy completes. Continued C auto-repeat is suppressed after activation so it cannot overwrite the cleaned clipboard. All three presses must originate from the same foreground window. Unrelated clipboard writes or writes from a different clipboard owner window cancel special cleanup. Windows cannot identify writes internal to a shared hidden owner window; unverified ownership or new writes after the originating window loses foreground are rejected.
- Cleanup rules (the checkboxes in the settings window only apply to single-press triggering; short triple-press always runs all of them):
  1. Latin accented letters from Portuguese, Spanish and other languages are converted to their plain English counterparts: `á→a`, `é→e`, `í→i`, `ó→o`, `ú→u`, `ã→a`, `õ→o`, `ç→c`, `ñ→n`, `ü→u`, `ß→ss`, `æ→ae`, `œ→oe`, etc., preserving case; `¡→!`, `¿→?`, `º→o`, `ª→a`; combining diacritical marks (such as `a` + U+0301) are removed.
  2. Full-width characters and punctuation are converted to half-width: `Ａ→A`, `１→1`, `！→!`, `？→?`, `，→,`, `。→.`, `；→;`, `：→:`, `（）→()`, `【】→[]`, `《》→<>`, `「」→""`, `『』→''`, full-width space → space, curly quotes → straight quotes, em dash → `-`, ellipsis → `...`, etc.
  3. Consecutive spaces are collapsed into one (can be disabled); leading and trailing spaces on each line can be trimmed (opt-in, off by default), while line breaks themselves are preserved (`\r\n`, `\n` and `\r`).
  4. Custom character replacement mappings are supported: add `source=replacement` lines in the settings window or the config file. Custom replacements take precedence over the built-in rules; an empty replacement deletes the character. Uncheck **Apply custom replacement mappings** to disable them temporarily without deleting them.
- If the cleaned text is identical to the original, the clipboard is not rewritten. Non-text clipboard content (for example, an image only) is ignored.
- Pressing any other non-modifier key breaks the consecutive-press count (if the burst already reached three presses, cleanup runs immediately instead); `Ctrl+Alt+C` (including AltGr) does not count as a trigger.
- Single instance: launching the exe again opens the settings window of the running instance.
- Auto-start on login: when enabled, starts to the tray after you sign in to Windows, using the current user's startup entry and requiring no administrator rights.
- Shows a small notification in the bottom-right corner after a trigger (on by default, auto-hides after about 2 seconds), drawn in-app with rounded corners, mouse click-through and no focus stealing.

### Usage

1. Run `ClipReplace.exe`; a blue clipboard icon appears in the tray.
2. In any application, press `Ctrl+C` three times in a row; if single-press mode is enabled in the settings, once is enough. For a raw copy, press `Ctrl+C` twice quickly and stop.
3. Right-click the tray icon:
   - **Enable text cleanup**: toggle cleanup on or off; the change is saved immediately.
   - **Start with Windows**: toggle auto-start on login; no administrator rights required.
   - **Settings...**: enable or disable the tool, choose single-press or triple-press triggering, set the press interval (150–3000 ms) and third-press hold threshold (100–10000 ms), pick the steps used by single-press triggering (accents to ASCII, full-width to half-width, collapse consecutive spaces, trim leading/trailing spaces per line, apply custom replacements; short triple-press always runs all of them), edit custom replacement mappings, toggle the bottom-right notification, and restore defaults.
   - **Reload config**: re-read `ClipReplace.ini` from disk without writing.
   - **Open program folder**: open the folder containing the exe in Explorer with `ClipReplace.exe` selected.
   - **Exit**: remove the tray icon and exit.

### Auto-start on login

Check **Start with Windows (current user, no administrator rights)** in the settings window, or click **Start with Windows** in the tray menu, and ClipReplace will start automatically the next time you sign in to Windows (directly to the tray, with no window shown).

- How it works: writes a string value named `ClipReplace` under `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`, containing the full path of the current exe in quotes (for example `"D:\Tools\ClipReplace.exe"`). It affects only the current user, requires no administrator rights, and does not touch machine-wide startup entries.
- Unchecking the option or clicking the menu item again deletes the registry value immediately.
- This state is not stored in `ClipReplace.ini`; the registry is the source of truth. The actual state is read at startup and when the settings window is opened.
- The entry only counts as enabled when it points to the current exe. If you move the exe, the old entry is treated as disabled; enable it again to update it to the current path.

### Notifications

After a cleanup is triggered, a small notification card appears in the bottom-right corner of the monitor under the mouse pointer and hides automatically after about 2 seconds (110 ms fade-in, ~1780 ms hold, 110 ms fade-out). It ignores mouse clicks and never steals focus or interrupts what you are doing.

- The card is drawn by the app itself (layered window + GDI+). It does not use system toast notifications and does not depend on the Windows notification center or extra runtimes. When hidden there is no visible window and no ongoing drawing cost.
- Text uses built-in Windows fonts chosen per script: `Segoe UI` for Latin text and `Microsoft YaHei` for Chinese (slightly heavier strokes that read better on the dark card), falling back to `Microsoft YaHei UI` / `SimSun`, and `Tahoma` / `Arial` for Latin when missing. Sizes scale with system DPI and the two lines are centred using measured heights.
- Messages are `已整理剪贴板文本` (clipboard text cleaned), `文本无需整理` (nothing to change), `剪贴板中没有文本` (no text in clipboard), or the reason cleanup failed. Single-press cleanup is completely silent and shows no toast; triple-press notifications are unchanged.
- Turn it off by unchecking **Show a notification in the bottom-right corner after triggering** in the settings window. It is on by default and stored as `Notify`.

### Configuration file

The configuration file is always **`ClipReplace.ini` in the same folder as the exe**, in this format:

```ini
[General]
Enabled=1
SinglePress=0
IntervalMs=230
ThirdHoldMs=600
Accents=1
Fullwidth=1
CollapseSpaces=1
TrimSpaces=0
CustomReplace=1
Notify=1

[Replace]
€=EUR
→=->
×=
\t=\s
```

| Key | Default | Description |
|---|---|---|
| `Enabled` | `1` | Whether `Ctrl+C` cleanup is enabled; accepts `1/0`, `true/false`, `yes/no`, `on/off` |
| `SinglePress` | `0` | Trigger on a single `Ctrl+C` (`1`) or keep the triple-press trigger (`0`) |
| `IntervalMs` | `230` | Maximum gap between consecutive `Ctrl+C` presses in milliseconds; valid range 150–3000, out-of-range or invalid values fall back to the default |
| `ThirdHoldMs` | `600` | Third-press hold threshold in milliseconds (100–10000; invalid values use the default) |
| `Accents` | `1` | Whether single-press cleanup converts accented letters and ligatures to plain ASCII (short triple-press always does) |
| `Fullwidth` | `1` | Whether single-press cleanup converts full-width characters and punctuation to half-width (short triple-press always does) |
| `CollapseSpaces` | `1` | Whether single-press cleanup collapses consecutive spaces into one (short triple-press always does) |
| `TrimSpaces` | `0` | Whether single-press cleanup trims leading and trailing spaces on each line (line breaks are kept; short triple-press always does) |
| `CustomReplace` | `1` | Whether single-press cleanup applies the custom mappings in `[Replace]` (`0` keeps them but ignores them; short triple-press always applies them) |
| `Notify` | `1` | Whether to show the bottom-right notification after a trigger; accepts `1/0`, `true/false`, `yes/no`, `on/off` |

The optional `[Replace]` section defines custom character replacements, one `source=replacement` per line:

- The left side must be a single character (UTF-8); the right side can be any text. An empty replacement deletes that character. The source is not limited to letters: punctuation, symbols, tabs and spaces all work.
- To replace `=` itself, write `==replacement` (for example `==EQ` turns `=` into `EQ`). Inside `[Replace]`, characters such as `;`, `#` and `[` can be used directly at the start of a line as the source character.
- Control characters and whitespace are written with backslash escapes, both in the file and in the settings window:

  | Escape | Meaning |
  |---|---|
  | `\t` | tab |
  | `\s` | space |
  | `\n` | line feed |
  | `\r` | carriage return |
  | `\\` | literal backslash |
  | `\xHH` | any other control character (`HH` in hex) |

  For example `\t=\s` turns tabs into spaces, `\t=` deletes tabs, `\s=_` turns spaces into underscores, and `==EQ` or `\x3D=EQ` turns `=` into `EQ`. A real tab can also be pasted straight into the settings box (a leading tab is treated as the source character, not as indentation).
- Leading and trailing spaces in the replacement must be written `\s` (for example `a=\s` replaces `a` with a space); literal spaces at the edges are trimmed as separators.
- Custom replacements take precedence over the built-in rules: for example, with `á=AA`, `Olá` becomes `OlAA` rather than `Ola`. Consecutive spaces in the replacement result are still collapsed according to `CollapseSpaces`.
- If there is no `[Replace]` section or it is empty, only the built-in rules apply.
- The same format is used in the multi-line box in the settings window; invalid lines show a message and prevent saving.

Write behavior:

- At startup the config is only read; **the file is never created or modified**. Defaults are used when no config file exists.
- The file is written only when you click **OK** in the settings window and something actually changed, or when you toggle the enabled state from the tray menu.
- Writes go to `ClipReplace.ini.tmp`, are flushed, and then atomically replace `ClipReplace.ini`; nothing is written when the content is unchanged.
- If the config is missing, empty, or has invalid keys, those entries fall back to defaults while other valid entries still apply.
- The auto-start state is not stored in this file; it lives in the current user's registry (see above).
- Comments and unknown keys added by hand are dropped on the first rewrite (the file is normalized to the keys above); the order of `[Replace]` entries is preserved.
- If the exe folder is not writable (for example, `Program Files` without permission), settings still apply for the current session and a warning dialog reports the write failure. Put the exe in a writable folder to persist settings.

### Upgrading from TripleCopy

- On first start, if `ClipReplace.ini` does not exist, the old `TripleCopy.ini` in the same folder is read automatically. After you change a setting, it is saved as `ClipReplace.ini`; the old file is left untouched.
- If the old `TripleCopy` startup entry points to `TripleCopy.exe` in the same folder, it is migrated automatically to `ClipReplace` pointing at the current exe, with no need to re-enable it.
- Once everything works, the old `TripleCopy.exe` can be deleted.

### Building

Cross-compile on Linux with MinGW-w64 (Windows 10/11 x64, no extra runtime dependencies):

```bash
bash build/build-mingw.sh
# 或使用 LLVM-MinGW / or LLVM-MinGW
bash build/build-llvm-mingw.sh
```

Or run the steps manually:

```bash
x86_64-w64-mingw32-windres -c 65001 -I src -I res src/app.rc -O coff -o build/res.o
x86_64-w64-mingw32-g++ -Os -s -std=c++17 -Wall -Wextra -mwindows -municode \
  -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
  -static -static-libgcc -static-libstdc++ -Wl,--gc-sections \
  -Isrc src/main.cpp src/text_transform.cpp src/rich_transform.cpp build/res.o \
  -o build/ClipReplace.exe -luser32 -lshell32 -lgdi32 -ladvapi32 -lgdiplus
```

Unit tests for the text transformation logic (compile and run directly on Linux):

```bash
g++ -std=c++17 -O2 -Wall -Wextra tests/test_transform.cpp src/text_transform.cpp -o test_transform
./test_transform
g++ -std=c++17 -O2 -Wall -Wextra tests/test_copy_burst.cpp -o test_copy_burst
./test_copy_burst
g++ -std=c++17 -O2 -Wall -Wextra tests/test_clipboard_formats.cpp -o test_clipboard_formats
./test_clipboard_formats
g++ -std=c++17 -O2 -Wall -Wextra tests/test_rich_transform.cpp src/text_transform.cpp src/rich_transform.cpp -o test_rich_transform
./test_rich_transform
```

### Project layout

```
src/main.cpp            tray, keyboard hook, clipboard, config and settings dialog
src/text_transform.cpp  text cleanup rules (pure C++, no platform dependencies)
src/text_transform.h
src/app.rc              icon, settings dialog, version info and manifest resources
src/resource.h
res/app.ico             application icon (multiple sizes, 16–256)
res/app.manifest        Common Controls v6 and DPI awareness
build/build-mingw.sh    MinGW-w64 build script
tests/                  unit tests for text rules and Wine end-to-end test helpers
```

### License

GPL-3.0, see `LICENSE`.
