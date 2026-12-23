# 麦金塔桌面 AI 伙伴（BK7258）

一台只有掌心大小的复古"小麦金塔"桌面摆件，里面装着一个能听、能说、能看表情的 AI 伙伴。

<p align="center">
  <img src="docs/images/enclosure-front.png" width="45%" alt="外壳正面渲染" />
  <img src="docs/images/enclosure-xray.png" width="45%" alt="外壳透视，内部为屏幕、电池和电路板" />
</p>

外形致敬经典一体机：米白色机身，前面一块 2 寸方形 AMOLED 屏幕当"显示器"，下面是软盘口造型的装饰槽，背面有散热格栅、铭牌、电源开关和 USB-C 口。主控用立创开源 BK7258 模组，联网后接入大模型语音对话。屏幕显示表情和信息，还能通过触摸和姿态感应和它互动。

硬件、外壳和固件全部开源。

## 主要特性

- **AI 语音对话**：板载 MEMS 麦克风采集语音，D 类功放驱动喇叭播放回复，Wi-Fi 联网接入云端大模型
- **2 寸 AMOLED 方屏**：460×460 分辨率，QSPI 接口（CO5300 驱动），用于显示表情、动画和信息
- **触摸互动**：机身触摸感应（TTP223），可以摸头、唤醒
- **姿态感应**：六轴 IMU（QMI8658A），能识别拿起、晃动、倾斜等动作
- **电池供电**：内置锂电池，TP4056 充电，USB-C 一根线完成充电和串口烧录/调试
- **复古外壳**：参数化建模、3D 打印，前面板磁吸，整机约 50 × 52 × 69 mm

## 仓库结构

```text
.
├── hardware/                 电路（嘉立创EDA 专业版）
│   ├── easyeda/              工程源文件（可直接导入嘉立创EDA）
│   ├── main-board/           主板：原理图 PDF、PCB 分层 PDF、3D STEP、制造文件
│   ├── usb-board/            USB 小板：同上
│   └── bom/                  采购清单（两块板合并，带立创编号）
├── enclosure/                外壳（SolidCraft）
│   ├── cad/                  SolidCraft 工程（含电路板的完整装配，源文件）与 STEP
│   ├── stl/                  四个打印件的 STL（底座、上壳、面框、按键）
│   └── print/                拓竹 A1 切片工程（3MF，合并前的五件版本，待重新切片）
├── firmware/                 固件（开发中）
└── docs/                     图片与设计说明
```

各部分的详细说明见 [hardware/README.md](hardware/README.md)、[enclosure/README.md](enclosure/README.md)、[firmware/README.md](firmware/README.md)。

## 硬件概览

| 板子 | 尺寸 | 层数 | 主要器件 |
| ---- | ---- | ---- | ---- |
| 主板 | 35 × 40 mm | 4 层 | BK7258 模组、屏幕座 OK-14GF024-04、TLV62569、TP4056、HT6872、QMI8658A、TTP223、CH340N |
| USB 小板 | 25 × 22 mm | 2 层 | USB-C、电源拨动开关、SK62606 过压保护、保险丝、TVS、USBLC6 |

两块板之间用 1.25 mm 8P 排线连接（主板 J5 ↔ 小板 J6）。

## 制作

1. **PCB 打样**：把 `hardware/*/fabrication/*_gerber.zip` 上传到嘉立创下单。过孔为 0.3/0.4 mm，属于常规工艺，不会加收费用
2. **买元件**：按 [hardware/bom/purchase-bom-v1.0.xlsx](hardware/bom/purchase-bom-v1.0.xlsx) 采购。屏幕和屏幕母座立创没有，见 [hardware/README.md](hardware/README.md#屏幕)
3. **焊接**：对照 `hardware/*/` 下的原理图和 PCB 分层 PDF 手工焊接
4. **打印外壳**：用 `enclosure/stl/` 切片打印，装配顺序见 [enclosure/README.md](enclosure/README.md)
5. **烧录固件**：USB-C 直连电脑，板载 CH340N 串口自动复位下载，见 [firmware/README.md](firmware/README.md)

## 状态

- [x] 原理图
- [x] 主板 PCB（DRC 通过，布线完成）
- [x] USB 小板 PCB（DRC 通过，布线完成）
- [x] 3D 外壳和整机装配检查
- [ ] 打样、焊接、调试
- [ ] 固件

## 许可证

| 部分 | 许可证 |
| ---- | ---- |
| 硬件 `hardware/` | [CERN-OHL-S-2.0](hardware/LICENSE) |
| 外壳 `enclosure/`、文档 `docs/` | [CC BY-SA 4.0](enclosure/LICENSE) |
| 固件 `firmware/` | [MIT](firmware/LICENSE) |

详见 [LICENSE.md](LICENSE.md)。
