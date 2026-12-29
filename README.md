# DESK AI：巴掌大的 AI 复古小电脑

![DESK AI](promo/publish/oshwhub/cover.jpg)

一台只有掌心大小的复古小电脑，里面装着一个能听、能说、有表情的 AI 伙伴。按一下就能聊，摸摸它会变成猫，晃它会头晕，没人理它的时候自己会玩。

<p align="center">
  <img src="docs/images/enclosure-front.png" width="45%" alt="外壳正面渲染" />
  <img src="docs/images/enclosure-xray.png" width="45%" alt="外壳透视，内部为屏幕、电池和电路板" />
</p>

外形致敬上世纪八十年代的一体机：米白色机身，前面一块 2 寸方形 AMOLED 屏幕当"显示器"，下面是软盘口造型的装饰槽，背面有散热格栅、铭牌、电源开关和 USB-C 口。主控用立创开源 BK7258 模组，联网后接入大模型语音对话。屏幕显示表情和信息，还能通过触摸和姿态感应和它互动。

<p align="center">
  <img src="docs/images/skin-mac.png" width="80%" alt="小 Mac 皮肤：待机、聆听、喜欢、头晕、睡觉和小剧场" /><br />
  <img src="docs/images/skin-face.png" width="80%" alt="大表情皮肤和做梦的画面" />
</p>

电路、外壳和我们写的固件代码都在这个仓库里。固件基于博通的小智方案，其中少量库没有源码，见 [THIRD_PARTY.md](THIRD_PARTY.md)。

> **English:** A palm-sized, Macintosh-inspired desktop AI companion built around the Beken BK7258: 2" 460×460 AMOLED, microphone, speaker, touch, IMU and battery. This repository holds the PCB sources, the 3D-printable enclosure and the firmware. Documentation is in Chinese; licences are summarised in English in [LICENSE.md](LICENSE.md) and [THIRD_PARTY.md](THIRD_PARTY.md).

## 主要特性

- **AI 语音对话**：板载 MEMS 麦克风采集语音，D 类功放驱动喇叭播放回复，Wi-Fi 联网接入云端大模型
- **2 寸 AMOLED 方屏**：460×460 分辨率，QSPI 接口（CO5300 驱动），动画约 30 帧/秒
- **两套皮肤**：大表情和小 Mac，手指按住屏幕 3 秒切换；待机时会做梦、演小剧场，夜里自动调暗
- **充电海**：充电时屏幕变成一片海，水位就是电量，声音、倾斜和手指都能掀起浪
- **互动**：摸屏幕的不同部位有不同反应，用力晃几下会头晕（六轴 IMU QMI8658A）
- **语音工具**：调音量和亮度、换皮肤、倒计时、番茄钟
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
│   └── print/                拓竹 A1 打印工程（3MF，摆好盘，需自己切片）
├── firmware/                 固件
│   ├── app/                  源码（基于博通小智方案）
│   ├── scripts/              编译、烧录和调试脚本
│   ├── tests/                不用板子的电脑端测试
│   └── ui-design/            两套皮肤的设计稿（浏览器打开）
├── promo/                    宣传片源文件、平台封面和详情图
└── docs/                     图片、电源说明和焊接排查向导（浏览器打开）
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

## 注意

- **不要带电插拔屏幕**：先拔 USB、再断开电池。实测有一块屏插拔后不再发光
- 电池用带保护板的 1S 锂电池，插之前核对正负极
- 屏幕、功放、麦克风、充电不正常时，用浏览器打开 `docs/` 里的 `lcd-debug`、`amp-debug`、`mic-debug`、`charge-debug`，照着一步步量

## 状态

- [x] 原理图
- [x] 主板 PCB（DRC 通过，布线完成）
- [x] USB 小板 PCB（DRC 通过，布线完成）
- [x] 3D 外壳和整机装配检查
- [x] 打样、焊接，主要功能调通
- [x] 固件 1.1.0：对话、两套皮肤、触摸、摇晃、语音工具、在线升级

还没解决的问题：

- [x] 顶部触摸键（TTP223）：电池和手机充电头下可用；插着电脑 USB 时有干扰，固件自动忽略它。下一版不贴 C44
- [ ] 正常距离说话时麦克风偏弱，靠近才识别得准
- [ ] 电池电量百分比没有校准（记录和换算的工具已有，还差一次完整放电）
- [ ] 2026-12-22 版外壳还没有打印验证
- [ ] 发布编译好的固件之前，要先向博通确认两个闭源库能否再分发
- “你好小智”唤醒词需要向博通购买授权码；没有授权码时用按键唤醒

## 许可证

| 部分 | 许可证 |
| ---- | ---- |
| 硬件 `hardware/` | [CERN-OHL-S-2.0](hardware/LICENSE) |
| 外壳 `enclosure/`、文档 `docs/` | [CC BY-SA 4.0](enclosure/LICENSE) |
| 固件 `firmware/` 中我们写的部分 | [MIT](firmware/LICENSE) |
| 固件中的博通小智方案和其他第三方内容 | Apache-2.0、EPL-1.0 等，见 [THIRD_PARTY.md](THIRD_PARTY.md) |

详见 [LICENSE.md](LICENSE.md)。更新记录见 [CHANGELOG.md](CHANGELOG.md)，参与方式见 [CONTRIBUTING.md](CONTRIBUTING.md)。

本项目与 Apple 没有关系。Macintosh 和苹果标志是 Apple Inc. 的商标。
