# Brian nRF52840 键盘板级定义

构建目标：`brian_kbd/nrf52840`。

这个 board 直接使用 SDK 的 `nordic/nrf52840_qiaa.dtsi`，没有包含
`nrf52840dk` 的板级 DTS、pinctrl 或外部 Flash 配置。
它按当前键盘固件的配置建立，没有切换现有工程的默认构建目标。

## 文件分工

| 文件 | 内容 |
| --- | --- |
| `board.yml` | 板名、厂商分类和 SoC |
| `Kconfig.brian_kbd` | 选择 nRF52840 QIAA |
| `brian_kbd_nrf52840_defconfig` | MPU、栈保护、GPIO 和现有低频晶振配置 |
| `brian_kbd_nrf52840.dts` | 芯片、内部 Flash 分区和硬件配置入口 |
| `hardware.dtsi` | GPIO、pinctrl、扫描、旋钮、灯带、USB 控制器及供电配置 |
| `keyboard_body.overlay` | 当前键盘应用的 USB HID 节点 |
| `board.cmake` | 烧录和调试 runner |

旋钮步数、采样周期和 USB 上报周期继续引用现有 `Lib/inc/kbd_define.h`，
不另建一套参数。驱动、BLE/Gazell、RGB 等功能开关继续由现有
`Keyboard_Body/prj.conf` 控制。

## 编译时显式选择新 board

在 PowerShell 中由用户执行。下面显式覆盖当前进程的 `BOARD_ROOT`，
避免编辑器传入的旧路径影响 sysbuild 子工程：

```powershell
. 'C:/Users/Brian/.zinstaller/env.ps1'
$kbdRoot = 'C:/Users/Brian/Documents/Zephyr_Project/applications/KBD_NRF52840'
$env:BOARD_ROOT = $kbdRoot
west build --sysbuild --pristine always -b brian_kbd/nrf52840 "$kbdRoot/Keyboard_Body" `
  -d "$kbdRoot/build/kbd" -- `
  "-DBOARD_ROOT=$kbdRoot" `
  -DDTC_OVERLAY_FILE='../boards/others/brian_kbd/keyboard_body.overlay'
```

`BOARD_ROOT` 指向包含 `boards` 子目录的项目根目录。
示例使用项目根目录下的 `build/kbd`，缩短 sysbuild 及加密库目标文件路径。
这是针对日志中的 `CMAKE_OBJECT_PATH_MAX` 警告；现有构建目录没有被移动或删除。
overlay 的相对路径以应用目录 `Keyboard_Body` 为基准，与构建目录位置无关。

必须显式选择这里的 `keyboard_body.overlay`。原有
`Keyboard_Body/app.overlay` 保持原样，其中仍有 `&mx25r64`、`&led3` 等
DK 节点引用，不能直接用于这个独立 board。
使用 `DTC_OVERLAY_FILE` 替换默认 overlay；不要使用 `EXTRA_DTC_OVERLAY_FILE`
把它附加在原有 overlay 后面。编辑器构建配置也需要传入相同的两个 CMake 参数。

## VS Code / Zephyr Workbench 路径设置

Zephyr Workbench 4.3.x 的 `zephyr-workbench.env.BOARD_ROOT` 是数组设置。
在 VS Code 设置 JSON 中，将原有同名项替换为：

```json
"zephyr-workbench.env.BOARD_ROOT": [
    "C:/Users/Brian/Documents/Zephyr_Project/applications/KBD_NRF52840"
]
```

路径使用正斜杠 `/`，末尾不加斜杠。不要将数组写成单个字符串，也不要在
Windows 路径末尾留下反斜杠 `\`。

2026-10-28 的构建日志中，顶层 sysbuild 已识别 `brian_kbd/nrf52840`，
但应用子工程合并 `BOARD_ROOT` 时，原配置末尾的反斜杠与列表分隔符
组合成了 `\;`。项目根目录和 SDK 的 `nrf` 目录因此被当作同一个列表元素，
出现 `BOARD_ROOT element without a 'boards' subdirectory` 和
`list_boards.py: error: unrecognized arguments: .../nrf`。
这一步尚未进入设备树或 C 代码编译，不能据此判断 board DTS 有误。

本地 Zephyr 对 `BOARD_ROOT` 会合并环境变量和 CMake 参数，因此只添加
`-DBOARD_ROOT=...` 不足以排除错误的环境值；上面的终端命令会先覆盖它。
通过编辑器重新构建时，应先修正此设置，再为键盘构建配置添加：

```text
-DBOARD_ROOT=C:/Users/Brian/Documents/Zephyr_Project/applications/KBD_NRF52840
-DDTC_OVERLAY_FILE='../boards/others/brian_kbd/keyboard_body.overlay'
```

使用 `brian_kbd/nrf52840` 目标执行 pristine 构建。
这些参数放在 CMake 参数 / `-D` flags 中，不是追加 overlay 的环境变量。
VS Code 的全局设置仍由用户调整；项目不会自动修改这些设置。

## 相对路径 overlay 与 Ninja 重复依赖

已确认用户的任务命令使用以下写法能够完整传入 overlay 路径：

```text
-- -DDTC_OVERLAY_FILE='../boards/others/brian_kbd/keyboard_body.overlay'
```

在随后的构建中，`hardware.dtsi` 先加载公共头文件，而相对路径 overlay
再次引用它，`zephyr.dts.d` 将同一 `kbd_define.h` 记录成了绝对和相对两种路径。
CMake 把两种路径写入重新配置规则后，Ninja 规范化路径时报告
`kbd_define.h is defined as an output multiple times`。

`keyboard_body.overlay` 现在在 include 外检查 `KBD_DEFINE_H`，
头文件已由 board 加载时不再发起第二次 include，避免重复依赖。
仅依靠头文件内部的 include guard 不能防止这次依赖路径重复记录。
所有配置值及手动选择 overlay 的方式保持不变；修正后需要重新 pristine 构建。

## 保留的硬件配置

| 功能 | 当前配置 |
| --- | --- |
| 按键扫描 | SPIM0，SCK=P0.27，MISO=P0.26，CE#=P1.13，LOAD=P1.11 |
| 扫描时钟 | TIMER3，prescaler=4，1 MHz；保留 TIMER0/MPSL 和 TIMER2/Gazell 的分工 |
| 键盘供电 | P1.05，高有效 |
| 唤醒输入 | P1.07，高有效、下拉 |
| 模式选择 | 有线=P1.01、BLE=P1.02、2.4G=P1.03，低有效、上拉 |
| 旋钮 | A=P0.11，B=P0.25，沿用外部偏置及现有方向 |
| 指示灯 | NumLock=P0.14，CapsLock=P0.13，ScrollLock=P0.15，低有效 |
| RGB | SPIM1，MOSI=P1.15，SCK=P1.14，电源=P0.24 高有效 |
| 灯带协议 | 86 颗、GRB、4 MHz、5 bits/symbol、0x1c/0x10、reset-delay=300 |

还保留了原固件继承的 REG0 启用、REG1 DCDC、GPIO 复位、GPREGRET
boot-mode，以及 GPIO0 的保留范围 `<0 2>, <6 1>, <8 3>, <17 7>`。
这些设置在新 board 中显式声明，本次没有重新推断或调整 PCB 设计。
低频时钟保持外部 32.768 kHz 晶振、50 ppm 配置。

内部 Flash 继续引用同一个 SDK `nordic/nrf52840_partition.dtsi`，
Settings/NVS 的 `storage_partition` 保持在 `0xF8000`，大小 `0x8000`。
沿用分区描述不代表启用 MCUboot；本次没有修改启动方式或应用加载地址。

没有引入 DK 按钮、Arduino 接口、PWM 指示灯或 MX25R64 外部 Flash 节点，
未使用的 UART、I2C、SPI 等外设沿用芯片定义中的禁用状态。

本次只新增板级文件；固件编译、烧录和实机验证由用户执行。
