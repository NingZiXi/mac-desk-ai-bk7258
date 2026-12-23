# 第三方内容 / Third-party components

本仓库的许可证（见 [LICENSE.md](LICENSE.md)）只覆盖我们自己写的部分。下面这些内容归各自的作者所有，按它们自己的许可证使用。

## 固件里的代码和库

| 内容 | 位置 | 来源 | 许可证 |
| ---- | ---- | ---- | ---- |
| 小智方案（固件的底子） | `firmware/app/`，除下面单列的和我们新增的文件 | [bekencorp/smp_ai_xiaozhi](https://gitee.com/bekencorp/smp_ai_xiaozhi) `projects/xiaozhi`，commit b2a3182e | Apache-2.0，见 [LICENSE-APACHE](firmware/app/LICENSE-APACHE)；我们改了哪些见 [firmware/README.md](firmware/README.md) |
| webnet（配网网页的服务器） | `firmware/app/ap/main/ap_config/` | RT-Thread，随小智方案而来 | **GPL-2.0**，或向 RT-Thread 购买商业授权，见目录内 LICENSE |
| Eclipse Paho MQTT Embedded C | `firmware/app/ap/components/paho-mqtt/` | Eclipse / IBM，随小智方案而来 | EPL-1.0 / EDL-1.0，见目录内 LICENSE |
| KWS 唤醒词（闭源） | `firmware/app/ap/components/bk_kws/bk7258/libkws_model.a` | 博通，随小智方案而来 | 没有源码；使用需要向博通购买授权码 |
| TensorFlow Lite Micro（预编译） | `firmware/app/ap/components/bk_kws/bk7258/libtensorflow-microlite.a` | 随小智方案而来 | Apache-2.0 |
| HMAC（闭源） | `firmware/app/ap/components/hmac/libhmac.a` | 博通，随小智方案而来 | 没有源码 |
| mklittlefs（预编译工具） | `firmware/app/ap/main/fs/mklittlefs` | [earlephilhower/mklittlefs](https://github.com/earlephilhower/mklittlefs)，随小智方案而来 | MIT |
| 提示音和表情图 | `firmware/app/ap/main/fs/` | 随小智方案而来 | 随小智方案 |
| Noto Sans SC 字形 | `firmware/app/ap/main/ui/font_cn_28.c`、`font_pix16.c` | [Noto CJK](https://github.com/notofonts/noto-cjk)，由 `firmware/scripts/gen_font*.py` 转成点阵 | SIL OFL 1.1 |

`paho-mqtt/client/mqtt_tls_port.c` 里的证书和私钥是上游自带的公开示例，不是任何人的真实密钥，也不要拿去做正式用途。

编译还需要博通的 [bk_avdk_smp](https://github.com/bekencorp/bk_avdk_smp) SDK，由 `wsl_setup.sh` 下载，不在本仓库里。

### 发布编译好的固件之前

webnet 是 GPL-2.0，和上面的闭源库、Apache-2.0 代码链接在同一个固件里，许可证互相冲突。源码可以各按各的许可证放在一起，但在把 webnet 换掉（或取得商业授权）之前，**不要发布编译好的固件**。

## 硬件

- 丝印字体 [Ark Pixel](https://github.com/TakWolf/ark-pixel-font)：SIL OFL 1.1
- 元件的符号、封装和 3D 模型来自嘉立创EDA 元件库；立创·开源 BK7258 模组和 OSPTEK 屏幕的资料归各自权利人所有

## 商标

Macintosh 和苹果标志是 Apple Inc. 的商标。本项目是个人致敬作品，与 Apple 没有关系，也未获其认可。制作来销售时请换掉外壳按键上的标志和相关名称。开源许可证不授予任何商标权。

---

**English summary.** Our licences cover only our own work. The firmware is derived from Beken's smp_ai_xiaozhi (Apache-2.0) and also contains RT-Thread webnet (GPL-2.0), Eclipse Paho MQTT (EPL-1.0/EDL-1.0), closed-source Beken libraries (wake word, HMAC) and glyphs from Noto Sans SC (OFL-1.1). Because GPL-2.0 code is linked with closed libraries, do not distribute firmware binaries until webnet has been replaced. Macintosh and the Apple logo are trademarks of Apple Inc.; this project is not affiliated with Apple.
