# 硬件

用嘉立创EDA 专业版设计。工程名「麦金塔桌面AI伙伴-BK7258」，包含两块板：主板（Board1 / PCB1）和 USB 小板（USB小板 / PCB_USB）。

本目录以 [CERN-OHL-S-2.0](LICENSE) 授权。

Source Location: https://github.com/NingZiXi/mac-desk-ai-bk7258

## 文件

| 路径 | 内容 |
| ---- | ---- |
| `easyeda/` | 工程源文件，嘉立创EDA 专业版「文件 → 导入」即可打开 |
| `main-board/main-board_schematic.pdf` | 主板原理图（3 页：电源、MCU、显示与音频） |
| `main-board/main-board_pcb-layers.pdf` | 主板 PCB 各层图 |
| `main-board/3d/pcb1.step` | 主板 3D 模型（带元件） |
| `main-board/fabrication/` | Gerber、坐标文件、EDA 导出的 BOM |
| `usb-board/…` | USB 小板，结构同上 |
| `bom/purchase-bom-v1.0.xlsx` | 采购清单：两块板合并，同型号合并成一行，带立创编号和位号 |

## 主板（35 × 40 mm，4 层）

| 功能 | 器件 |
| ---- | ---- |
| 主控 | 立创·开源 BK7258 模组（Wi-Fi + BLE），贴在底面 |
| 屏幕接口 | J3：OK-14GF024-04，0.35 mm 24P 板对板母座 |
| 电源 | TLV62569 降压到 3.3 V；AO3401 + SS34 做 USB / 电池电源路径切换 |
| 充电 | TP4056，1 A 线性充电 |
| 音频 | ZTS6117 MEMS 麦克风；HT6872 D 类功放，喇叭接 J4（1.25 mm 2P） |
| 传感 | QMI8658A 六轴 IMU；TTP223 触摸检测（触摸铜箔接 J7） |
| 调试 | CH340N USB 转串口，RTS 经二极管自动复位；H1 调试焊盘 |
| 接口 | SW3 按键；J2 电池（GH 1.25 mm 2P）；J5 接 USB 小板（1.25 mm 8P） |

叠层：顶层信号 + GND 铺铜，内层 1 完整 GND 平面，内层 2 为 3.3 V 铺铜（带少量信号），底层信号 + GND 铺铜。

## USB 小板（25 × 22 mm，2 层）

| 功能 | 器件 |
| ---- | ---- |
| 接口 | TYPE-C-31-M-12 USB-C 母座，CC 各接 5.1 kΩ 下拉 |
| 电源开关 | MSK12C02 拨动开关 |
| 保护 | SK62606D8 可编程过压保护、SMD1206P110 自恢复保险丝、SMBJ20A TVS、USBLC6-2SC6 数据线 ESD |
| 连接 | J6：1.25 mm 8P，排线连主板 J5 |

## 制造参数

- 过孔：孔径 0.3 mm / 外径 0.4 mm（嘉立创常规工艺，不加收费用）
- 走线全部手工布置，拐角均为 45°；两块板 DRC 均为 0
- 丝印使用 [Ark Pixel](https://github.com/TakWolf/ark-pixel-font) 10px 像素字体，笔画不小于 8 mil
- 泪滴需在嘉立创EDA 中自行添加（工具 → 泪滴）

## 屏幕

OSPTEK（鱼鹰光电）**AM200Q460460FLS1**：2.0 寸 460×460 AMOLED，QSPI，驱动 IC CO5300，触摸 IC CST820。资料见 [OSPTEK 的 Gitee 仓库](https://gitee.com/osptek/display-amoled-2inch-460x460/tree/main/versions/AM200Q460460FLS1)。

屏幕 FPC 上是亚奇公座 OK-14GM024-04，主板 J3 用配套母座 **OK-14GF024-04**。立创商城没有这颗座子，建议和屏幕一起在鱼鹰光电店铺购买。下单时请和客服确认买的是带 CST820 触摸的版本。

## 烧录接口

按[立创 BK7258 模组硬件设计指南](https://wiki.lckfb.com/zh-hans/bk7258md/bk7258-mod/hardware.html)设计：

- 下载口为 UART0（模组 36 脚 P10 = RX，37 脚 P11 = TX），经 CH340N 接 USB-C
- CH340N 的 RTS# 经 1N4148（D4）拉低模组 RST，兼容立创网页烧录工具的 DTR/RTS 复位时序
- CH340N 没有 DTR 脚，串口助手看日志时请关掉 RTS，否则芯片会停在复位状态
- 备用复位：拨电源开关断电重启，或把 H1 第 5 脚（SYS_RST_N）短接到 GND
- 模组 65 脚 VDDGPIO 接 1 µF（C45）到地（立创审核意见）
