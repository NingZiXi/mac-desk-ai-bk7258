# 许可证 / Licenses

本项目的不同部分使用不同的开源许可证：

| 目录 | 内容 | 许可证 | 全文 |
| ---- | ---- | ---- | ---- |
| `hardware/` | 原理图、PCB、制造文件、BOM | CERN-OHL-S-2.0（CERN 开源硬件许可证 v2，强互惠） | [hardware/LICENSE](hardware/LICENSE) |
| `enclosure/` | CAD、STL、打印工程 | CC BY-SA 4.0（署名-相同方式共享） | [enclosure/LICENSE](enclosure/LICENSE) |
| `firmware/` | 固件中我们自己写的部分 | MIT | [firmware/LICENSE](firmware/LICENSE) |
| `firmware/app/` | 来自博通小智方案的部分 | Apache-2.0 | [firmware/app/LICENSE-APACHE](firmware/app/LICENSE-APACHE) |
| `docs/`、`promo/` 及各 README | 文档与图片 | CC BY-SA 4.0 | [docs/LICENSE](docs/LICENSE) |

简单说明（以许可证全文为准）：

- **硬件**：可以自由制作、修改、销售；如果分发修改后的硬件或其设计文件，需要以同样的 CERN-OHL-S-2.0 公开修改后的设计源文件。
- **外壳和文档**：可以自由使用、修改、商用，需要署名，修改后的版本须以 CC BY-SA 4.0 发布。
- **固件**：我们写的部分是 MIT，保留版权声明即可自由使用。固件里还有博通的闭源库等第三方内容，**整个固件不能当作 MIT 使用**，发布编译好的固件前请先看 [THIRD_PARTY.md](THIRD_PARTY.md)。

| Directory | License |
| ---- | ---- |
| `hardware/` | CERN-OHL-S-2.0 |
| `enclosure/`, `docs/`, `promo/` | CC-BY-SA-4.0 |
| `firmware/` (our own code) | MIT |
| `firmware/app/` (from Beken) | Apache-2.0 |
| third-party parts | see [THIRD_PARTY.md](THIRD_PARTY.md) |

第三方内容不在上述许可范围内，完整清单和商标说明见 [THIRD_PARTY.md](THIRD_PARTY.md)。
