# 固件

当前版本 1.1.0，语音对话、两套皮肤、触摸、摇晃、倒计时和在线升级都已在板上测试。我们写的部分以 [MIT](LICENSE) 授权，官方方案和第三方库各有许可证，见 [THIRD_PARTY.md](../THIRD_PARTY.md)。

| 目录 | 内容 |
| ---- | ---- |
| `app/` | 固件源码 |
| `scripts/` | 编译、烧录、看日志、生成字库和提示音、上板核对画面 |
| `tests/` | 不用板子的[电脑端测试](tests/README.md) |
| `ui-design/` | 两套皮肤的[设计稿](ui-design/README.md)，浏览器直接打开 |
| `out/`、`tools/` | 编译结果和烧录工具，不进仓库 |

## 第一次使用

1. 编译并烧录（见下面两节），第一次要连提示音一起烧：`flash.ps1 -Fs`
2. 屏幕显示等待配网时，用手机相机扫屏幕上的二维码，或连上名为 `MacDesk-XXXX` 的热点（没有密码，后四位是 MAC 地址末尾），配网页面一般会自己弹出来，没有的话用浏览器打开 `http://192.168.188.1`。选网络、填密码，只支持 2.4 GHz。以后想换网络，长按按键重新配网
3. 联网后按提示的验证码，在[小智控制台](https://xiaozhi.me)添加设备
4. 按一下按键开始聊天

基于立创·开源 BK7258 模组的 SDK，开发环境与烧录方法见[立创 BK7258 文档](https://wiki.lckfb.com/zh-hans/bk7258md/basic/programming-environment-setup.html)。

## 编译环境（WSL）

软件基于博通官方的小智方案 [bekencorp/smp_ai_xiaozhi](https://gitee.com/bekencorp/smp_ai_xiaozhi)（`projects/xiaozhi`），配合 Armino SMP SDK [bk_avdk_smp](https://github.com/bekencorp/bk_avdk_smp)。两者必须用同一个版本标签，目前用 `release/v3.1.1.9`。

在 Windows 的 WSL Ubuntu（24.04 实测）里编译。在仓库根目录运行：

```powershell
wsl -d Ubuntu -u root -- bash firmware/scripts/wsl_setup.sh
```

```powershell
wsl -d Ubuntu -u root -- bash firmware/scripts/build.sh
```

- `wsl_setup.sh` 只需运行一次。它会：
  - 安装 make、cmake、ninja。
  - 安装 SDK 指定的 ARM GCC 10.3-2021.10，装到 `/opt`。
  - 把 SDK 和小智工程拉到 `~/armino`。
  - 建 Python 虚拟环境。Ubuntu 24.04 的 Python 3.12 没有 distutils，所以额外装了 setuptools，并且锁定 `click<8.2`。
- `build.sh` 负责编译，加 `clean` 参数可以全量重编。
  - 编译结果复制到 `firmware/out/`，这个目录不进仓库。
  - 完整日志在 WSL 里的 `~/armino/build.log`。
- 产物：

  | 文件 | 烧录位置 | 说明 |
  | ---- | ---- | ---- |
  | `all-app.bin` | 0x0 | 整包固件 |
  | `bk_0x6f9000.bin` | `0x6f9000` | 提示音文件系统 |
  | `app_pack.rbl` | — | OTA 升级包，不用烧录 |

- 我们的工程在 `app/`，从官方 `projects/xiaozhi`（commit b2a3182e，Apache-2.0，见 `app/LICENSE-APACHE`）复制后改板级：
  - `ap/main/common/common.h`：功放使能 P41（模组 38 脚），按键 P43（模组 34 脚，低有效）+ 触摸 P23（高有效），都映射为“对话”，按键长按重新配网；去掉官方板的 LDO 控制脚
  - `ap/config/bk7258_ap/usr_gpio_cfg.h`：按本板重写 GPIO 表（官方表把 P14~P18 配成了 SD 卡口）
  - 音频（本板只有一个麦克风 MIC1，MIC2 两脚悬空；麦克风是 ZTS6117，-42 dBV）：
    - `ap/main/dialog/dialog_module.c`：AEC 用软件回采（官方的硬件回采要 MIC2 接喇叭当参考）；关掉本地 VAD，聆听时连续上传，由服务器判断说话；初始化后强制设麦克风增益（模拟 0x0f 最大、数字 0x39 = +12 dB），因为初始化后会被改成 0x10/0x1f
    - `ap/components/bk_app_audio/bk_app_audio.c`：降噪级别 7→2、DRC 开到最大；上传 Opus 改语音模式 32 kbps；新增 `bk_app_audio_set_mic_gain()`。模拟增益寄存器只用低 4 位（0~0x0f 逐级增大；0x10/0x20 等于 0；0x3f 实测信号不比 0x0f 大、只是直流偏移更大，所以用 0x0f）。官方 xiaozhi 默认是模拟 0、数字 0x2d（0 dB）
    - `ap/main/system_manager/system_manager.c`：播放结束、进入聆听时关闭功放（D 类功放开着会把噪声串进麦克风）
    - 现状：靠近麦克风说话能准确识别，正常距离偏弱，声音在麦克风这一级就丢了。2026-12-27 同时录下麦克风原声和处理后的声音：人在 30 cm 处说话，原声里几乎只剩 5~6 kHz 的气音，元音淹在底噪里，所以不是降噪或增益的问题。原理图、走线、封装引脚都核对过，ZTS6117 是顶部进声，板上不需要开孔。进声孔看过是干净的。按 `docs/mic-debug.html` 量过，供电（R51 压降 0.127 V，约 127 µA，和标称 120 µA 吻合）、输出电压（0.489 V）、C36（0.7 µF）、C37（0.8 µF）都没有异常，所以最可疑的是麦克风拆焊时受热损坏，还没证实。以后换一颗 ZTS6117（C481300）再录音对比；换了还不行，就查模组 17、18 脚的焊接。不要用镊子碰 C36 来测：会让录音电路一直有很大的沙沙声，重启才恢复
    - 查声音的命令：`ap_cmd lcd mic 10` 每秒报一次音量；`ap_cmd lcd micdump` 录 3 秒，再运行 `python scripts/mic_dump.py`，得到 `out/mic_raw.wav`（麦克风原声）和 `out/mic.wav`（回声消除、降噪之后，也就是上传的声音）
    - Wi-Fi 省电会干扰麦克风：每次醒来收信标（102.4 ms 的整数倍）都带来约 10 ms 的强脉冲。聊天时本来就关省电，插着 USB 时也关（`battery.c`）；用电池待机时脉冲还在，可能影响唤醒词，还没测。`ap_cmd lcd wifips 0|1` 可以手动开关
  - `ap/config/bk7258_ap/config`：关掉摄像头、SD 卡、USB、电机；`CONFIG_QSPI_LINE_MODE=4`（默认 1 只接通 SIO0，颜色会整体偏黄偏亮）
  - 屏幕（鱼鹰光电 AM200Q460460，CO5300，460×460，带 CST820 触摸 0x15）：
    - `ap/main/ui/lcd_qspi_co5300.c`：屏幕驱动，QSPI1、40 MHz、RGB565，横向偏移 10 列
    - `ap/main/cli/cli_app_lcd.c`：测试命令，都在界面运行时用，单独输入 `ap_cmd lcd` 看列表。查屏幕接线的命令（`lcd bars`、`lcdnet`、`lcdctl`、`lcdbb`、`lcdpin`、`lcdgram`）已删，新板子不亮时从 git 取回：`git show 5f6ac77:firmware/app/ap/main/cli/cli_app_lcd.c`
    - 首块板不亮是虚焊：模组 27 脚到 R35 的 SCK，以及 J3 的 5~8 脚一带。取回的 `lcdnet` 里 SCK、SIO0~3 插上屏幕后应到几千，只有一两百就是没接通
    - `ap/main/ui/display_module.c`、`app_ui_status.c`：LVGL 状态页（状态、动态条、用户说的话、回答），每 40 ms 读一次 `system_manager` 的状态。初始化前先把屏断电 500 ms、信号线全拉低：否则重启后屏没断干净电，能收数据但整屏发灰
    - 两套皮肤，默认大表情。手指按住屏幕不动 3 秒（或按住顶部触摸键 3 秒），在大表情和小 Mac 之间切换，断电后记得（easyflash 里的 `ui_skin`）。命令 `ap_cmd lcd skin face|mac|text`，`text` 是旧的文字页
    - 小 Mac 皮肤：`mac_draw.c/.h`，230×230 格，不依赖板子。
        - 机身是一个小图，每帧按姿势（表情、歪头、压扁拉长、长腿、软盘吐舌头、屏幕进水、墨镜）画一次，再旋转缩放贴到画面上
        - 机身倾斜、拉伸时边缘用过渡色（`_stamp`、`mac_rgb`），不然慢慢晃动时各行先后跳格，看着像撕裂；待机和表情按真实时间算姿势，约 30 帧/秒。画面只重写有变化的行（`_blit`）
        - 待机时轮流演 8 个小动作；待机 20 秒后开始演 14 幕小剧场，每幕 9 秒，中间回桌面 5 秒，点一下跳到下一幕；10 分钟后睡着
        - 分部位触摸：眼睛、屏幕其余部分、软驱、红心标志、机身、键盘、鼠标各有反应。说话时气泡不让位，服务器发来的情绪直接长在说话的脸上
        - 有状态栏、说明文字和逐字显示回答的气泡。像素字库 `font_pix16.c` 由 `scripts/gen_font_pix.py` 从思源黑体生成；画面里新写的字若不在字库，加到 `scripts/font_chars.py`
        - 改完先在电脑上看：`python tests/mac_sheet.py 图.png 列数 walk:20 idle:68 ...`，输出名用 `.gif` 就是动图；上板核对用 `python scripts/mac_check.py [名字:步数 ...]`，点阵多的画面读回很慢。测气泡用 `ap_cmd lcd say <文字>` 再 `lcd face talk`
    - 大表情皮肤：整屏就是一张脸。
        - `big_face.inc`（编在 `mac_draw.c` 里）：表情的画法，230×230 格。眼睛和嘴的每个数值都挂在弹簧上，所以画面和上一帧有关，换表情时会弹过去；很多状态下五官会变成别的东西（磁带转盘、齿轮、插头插座）。待机时轮流演 8 段小剧情，加新的写一个 `_act_xxx(t)`（44 步）放进 `_bidle` 的表里
        - 改完先在电脑上看：`python tests/mac_sheet.py 图.png 列数 '*love:20' '*idle:73' ...`，名字前加 `*` 就是大表情
        - `face_draw.c`：14 个梦的画法，115×115 格，设计稿和参考代码是 `ui-design/mac.html`。改完先在电脑上跑 `python tests/face_test.py`，和设计稿逐格对比；上板后用 `python scripts/face_check.py` 读回帧缓冲再比一次，合成图在 `out/faces_board.png`
        - `app_ui_face.c`：播放、触摸反应、画面过渡。帧不经过 LVGL（SDK 直写模式每帧要多复制整屏），两块帧缓冲轮流直接送屏，30 帧/秒；画面没变就不发。显示表情时不能改 LVGL 的控件，否则 LVGL 会画到表情上面
        - `app_ui_status.c`：设备状态和服务器情绪对应哪个表情。待机 20 秒开始做梦（大表情每个梦之间演一段小剧情），10 分钟后睡着，碰一下醒来。等待配网、配网中、等待激活各有一页，两套皮肤共用（`mac_draw.c` 的 `setup`、`join`、`active`），等待配网页的二维码由 `qr.c` 生成
        - 命令：`ap_cmd lcd face <名字|auto|none> [步数]`、`lcd emo <情绪>`、`lcd touch x y [dx ms]`（模拟手指）、`lcd cells`
    - `ap/main/sense/`：`mic_level.c` 从唤醒词的录音里算响度，聆听波形跟着它动；`imu_qmi8658.c` 读加速度，用力晃几下会头晕；`battery.c` 每 5 秒测一次电池，没接电池（低于 2.5 V）时不显示图标，大表情只在电量不超过 15% 时显示。`ap_cmd lcd sense` 看电池和加速度，`lcd shake` 模拟摇晃
    - 语音工具（MCP，服务器每次连接时来取列表）：`ap/main/iot/iot_desk.c`。查状态（电量、音量、亮度、皮肤、倒计时）、调亮度、换皮肤、点名表演、倒计时、番茄钟、停止。不连服务器也能试：`ap_cmd mcp list`、`ap_cmd mcp self.timer.start minutes=3 label=面条`，回复打印在日志里。`mcp_server.c` 顺便修了官方的两处：出错回复的 JSON 少一个括号，调用不存在的工具时不回复
    - 倒计时：`ap/main/ui/countdown.c`，自己一个任务，到点每 3 秒响一次、最多 30 秒，点屏幕或开始对话就停；计时期间不做梦、不睡觉，断电或重启后不保留。提示音 `chime_mp3.c` 由 `scripts/gen_chime.py` 合成（需要 numpy 和 ffmpeg），为此打开了 `CONFIG_PLAYER_SERVICE_SUPPORT_ARRAY_STREAM`
    - 亮度：5～100%，存在 easyflash 的 `ui_bright`，默认 80%。屏幕在传一帧时不能收命令，所以 `lcd_co5300_brightness()` 等下一帧发送前才写寄存器 0x51
    - 自动调暗（`app_ui_status.c` 的 `_dim`）：睡着时降到所设亮度的 25%；23 点到 7 点做梦时降到 40%；一碰、一说话就恢复。时间按服务器给的时区算。测试：`ap_cmd lcd hour 23`
    - 回答的气泡：`ap/main/ui/speech.c`，一次回答的几句接着写，字跟着声音出来。服务器只告诉每句何时开始，所以按"0.5 秒 + 每字 0.11 秒"估计，再用每句的实际用时校准。`python tests/speech_check.py` 用串口日志里的真实回答检验；上板测 `ap_cmd lcd talk`
    - 配网：`ap/main/net_config/`。`wifi_setup.c` 开热点、送页面、搜网络、收表单；域名服务在 `cp/captive_dns/`，把所有域名都指到板子，手机才会自己弹出页面；`setup_http.c` 解析请求，不依赖板子；`setup_page.c` 由 `scripts/gen_setup_page.py` 从 `ui-design/wifi-setup.html` 生成，改完页面要重新运行。`python tests/setup_test.py` 在电脑上测解析；板子连着局域网时，先发 `ap_cmd env page`，再给它加上板子的 IP，就能测真页面。`ap_cmd env page ap` 试完整的热点流程，已存的 Wi-Fi 保留，重启就恢复；开着热点时，`ap_cmd env page join` 用已存的 Wi-Fi 代替手机提交，`ap_cmd env page bad` 提交错误的密码，`ap_cmd lcd press` 相当于按键开始聊天
    - 时间：`ap/main/net_config/net_time.c` 联网后用 NTP 对时（阿里云、腾讯、pool.ntp.org），之后每小时一次，没人应答就 30 秒后重试。时区用小智服务器给的，默认 480 分钟（中国时间）
    - 低电量（`ap/main/sense/battery.c`）：电量到 15% 提醒一次充电；电压低于 3.4 V 持续 30 秒，提示 8 秒后进入深睡，期间插上 USB 就取消。按键、开始充电、串口收到数据都会唤醒它。深睡时 3.3 V 还开着，长期不用要拨电源开关。`ap_cmd lcd bat 3600` 假装在用电池、电压 3600 mV，`ap_cmd lcd bat 0` 恢复。
    - 充电画面“充电海”（`ap/main/ui/mac_sea.inc`，两种带图的皮肤共用）：水位就是电量，水面是一维波动模拟，由倾斜、敲桌子、声音、手指和插头滴下的电流推动。何时出现、何时息屏在 `app_ui_status.c` 的 `_charging()`。测试：`ap_cmd lcd bat 3900` 假装拔线，`bat 0` 假装插上，`bat 1` 假装充满，`ap_cmd lcd hour 23` 加一分钟不碰看息屏。电脑上看：`MAC_SEA="85 0 -1 0 0 0 0 14" python tests/mac_sheet.py out/sea.png 1 +charge:90`，参数含义见 `tests/mac_host.c`。倾斜方向反了就改 `imu_qmi8658.c` 的 `TILT_SIGN`。
    - 看电量：运行 `python scripts/battery_view.py`，浏览器打开 http://localhost:8765，烧录时会自动让出串口。
    - 校准电量：充满后拔掉 USB，放着用到自动关机，再插上 USB，发 `ap_cmd lcd bat` 读出每分钟的电压，运行 `python scripts/battery_curve.py out/serial.log` 得到新的表，填进 `battery.c` 的 `_percent()`。记录每 10 分钟存一次，中途断电重启会接着记，并记下重启原因；插过 USB 再拔才重新开始。
    - 电子木鱼（`ap/main/ui/muyu.c`，画面 `mac_muyu.inc`，两种带图的皮肤共用）：双击正面按键打开或关闭（两下间隔约 0.4 秒以内；单击因此晚约 0.3 秒才生效），也可以对小智说“我要敲木鱼”，它说完就结束对话并打开；点屏幕或顶部触摸键敲一下，功德 +1，断电后记得（easyflash 里的 `merit`）；长按屏幕 3 秒退出，3 分钟没人敲自动退出。声音由 `bk_app_audio_play_pcm()` 直接送进喇叭，不经过播放器，约 20 ms 就响。插着电脑 USB 时触摸键被忽略（见下一条）。`ap_cmd lcd muyu on|off|hit|clear`；电脑上看：`MAC_MUYU="1234 20 9 0 5" python tests/mac_sheet.py out/m.png 1 muyu:-1`，参数含义见 `tests/mac_host.c`
    - 顶部触摸键（TTP223，`ap/main/key/touch_key.c`）：点一下开始对话或打断，按住 3 秒换皮肤，木鱼里敲一下算一下。插着 USB 时要先安静 3 秒才相信它，5 秒内触发 4 次就停用到安静为止，点一下要等 0.5 秒确认；只用电池时没有这些限制。串口调试时用 `ap_cmd lcd pad on|off` 让它在插着电脑时也生效。2026-12-27 查到：接上铝箔后，插着电脑 USB 时没人碰也会乱触发（10%～85% 的时间是高电平），只用电池时 8 分钟里只记到 1 次触发；不接铝箔时不乱触发，和 Wi-Fi 省电无关。电池和手机充电头下不会自己触发；原来的 C44（10 pF）让它不够灵敏、常漏掉轻点，2026-12-27 在板上拆掉后更跟手，**下一版不贴 C44**。TTP223 闲置约 12 秒后进入省电，第一下最多慢约 0.2 秒（手册值）。模组引脚里能用 BK7258 自带触摸检测的只有 P28（已用于 VBUS 检测），下一版可以把铜箔改接到 P29 这类引脚，由固件读数值判断。`ap_cmd lcd pad 600` 记录 10 分钟，期间可以拔掉 USB，插回后发 `lcd pad 1` 就打印每 10 秒的统计。`app_key.c` 里 10 秒内触发 3 次就先不理它，安静 10 秒后恢复；日志是 `touch pad presses itself`
    - 刷屏速度：瓶颈是屏幕接口，不是 PSRAM（从 PSRAM 和 SRAM 发一样快）。QSPI 控制器每发 64 字节会先空跑一段命令阶段，SDK 没配置它，白占约三分之一时间；`lcd_co5300_fast_write()` 把它缩到最短，40 MHz 不变，整帧 34.8 ms 降到 23.9 ms
    - 屏幕同步：TE（P9，60 Hz）下降沿后 2 ms 内才开始送一帧，否则等下一次，这样扫描线不会扫到写了一半的画面。做法是链接时用 `--wrap` 包住 SDK 的 `bk_lcd_qspi_frame_display`（见 `lcd_qspi_co5300.c`），LVGL 界面和动画都生效；收不到 TE 时 40 ms 后照常送。日志里的 `SYNC` 行是统计
    - 查屏：`ap_cmd lcd dump` 加 `scripts/fb_dump.py` 导出内存里的画面；整屏发灰时，用取回的 `lcdgram` 读屏幕状态，`PREG 0f` 应为 c0，是 00 就说明屏自检没过；`scripts/bf.sh` 一次完成编译、烧录、发命令
    - `ap/main/ui/touch_cst820.c`：触摸，硬件 I2C1 轮询。没用 SDK 的触摸框架：它的模拟 I2C 默认占 P5/P8（屏幕引脚），而且只认芯片 ID 0xB6（这块是 0xB7）。I2C 引脚由 `usr_gpio_cfg.h` 的表决定，驱动自己不配
    - `ap/main/ui/font_cn_28.c`：由 `scripts/gen_font.py` 生成（Noto Sans SC，GB2312 一级字加常用字，约 700 KB）；字库没有的字和表情会跳过不显示
  - `build.sh` 会把 `app/` 同步到 WSL 的 `~/armino/smp_ai_xiaozhi/projects/mac` 再编译
- 官方工程按 8 MB Flash + 8 MB PSRAM（BK7258QN8868）配置，立创模组的实际容量还要确认。
- 官方的“你好小智”唤醒词用的是博通 KWS 算法，需要另外购买授权码。用 `ap_cmd asr_auth <auth_id> <auth_key>` 写进设备的 flash 后重启，首次启动会联网验证，串口出现 `auth success!!!!` 就是通过了。2026-12-27 已在板上测试，能喊醒；能喊多远等换了麦克风再测。授权码不要写进源码或提交到仓库。没有授权码时，用按键或触摸唤醒。

## 分区

`app/partitions/bk7258/auto_partitions.csv`。为了放下两套中文字库，AP 程序区比官方大 340 KB（3196K），OTA 区相应缩小（2856K，升级包约 2.3 MB）。提示音、Wi-Fi 配置和射频校准的位置没变。分区表在引导程序里，所以从旧分区换过来要用 USB 烧整包，不能走 OTA。

## 烧录

- USB-C 接电脑，**电源开关拨到开**（CH340N 由板上 3.3 V 供电，关机时识别不到串口）
- 命令行：把博通 BKFIL（V2.1.12.1）解压到 `firmware/tools/bkfil/`，运行 `powershell -ExecutionPolicy Bypass -File firmware/scripts/flash.ps1`，串口会自动找；加 `-Fs` 连提示音一起烧
- 也可以用[立创网页烧录工具](https://wiki.lckfb.com/storage/html/bk7258-web-flasher/)或 BKFIL 客户端，下载波特率默认 2 Mbps；偶尔失败可降到 1.5 Mbps 或 921600
- 看日志时串口助手请关掉 RTS

## 在线升级（OTA）

联网 1 分钟后、之后每天一次，查有没有新版本。升级包放在公开仓库 [mac-desk-ai-releases](https://github.com/NingZiXi/mac-desk-ai-releases)；国内的网络多半连不上 GitHub，所以板子从 jsDelivr 取同一份文件，`common.h` 的 `UPDATE_URLS` 里有四个地址，一个不通就换下一个。有新版本时屏幕问 20 秒：按键升级，点屏幕或不理就第二天再问，夜里不问。也可以说“升级系统”。没插电时电量要在 30% 以上。

发布一个版本：

    改 common.h 里的 USER_AGENT_VER，编译，在板子上试过
    python scripts/release.py "新内容，最多 12 个汉字"
    python scripts/release.py --publish      发布，所有设备一天内会收到

发布过的版本号不能换内容再发，jsDelivr 会一直保留旧文件；要改就加版本号。

升级包带签名（ECDSA P-256），板子只认 `update_key.h` 里的公钥，所以放在哪里、用不用 HTTPS 都不影响安全。私钥在 `~/.mac-desk-ai/update_key.pem`，不在仓库里：**丢了就只能用 USB 升级，泄露了别人就能给设备装固件**，请自己备份。自己做板子的话，先删掉 `update_key.h`，用 `release.py --new-key` 换成自己的密钥。

下载时最前面 4 KB 留在内存里，大小、校验值都对了才写进去；没有这一段，引导程序不会安装。分区表变了（`LAYOUT`）只能用 USB 烧。引导程序没有回退功能，新固件如果一开机就死机，也只能用 USB 救，所以发布前一定要在板子上试。

在局域网里测试：

    python scripts/ota_server.py <电脑的IP>
    ap_cmd update check http://<电脑的IP>:8070/ok/update.txt     （另有 cut、bad、forged）
    ap_cmd update install

2026-12-27 上板实测（1.0.9 升到 1.1.0）：

- 从 GitHub 仓库自动检查、询问、升级，成功一次：下载 61 秒。
- 局域网完整升级两次都成功：下载 56 秒，重启后安装约 45 秒，设置和 Wi-Fi 保留。
- 安装途中强行复位两次：重新开始安装，最后成功。真正拔电没有试。
- 下载中断、包里错一个字节：不安装，约 8 秒后自动重启恢复（写闪存会让麦克风停掉，不重启不会恢复）。
- 改过的 `update.txt`：签名不对，直接忽略。

SDK 自带的 `ap_cmd http_ota` 还在，它不验签，只能从串口用。

触摸和 IMU 必须用 `sense/i2c_bus.c` 读写，不要直接调 `bk_i2c_memory_read()`：它超时也返回成功，之后中断还会往调用者的缓冲区里写。擦闪存时一次读取要 20 到 60 ms，原来的 20 ms 超时会踩坏 LVGL 任务的栈，升级一开始就死机。

## 死机后的处理

死机后约 5 秒自动恢复，串口只留寄存器和各任务的调用栈（`boards/crash.c`）。SDK 默认会先把全部内存打到串口，要 6 分半。查疑难问题需要完整内存时，把 `ap/config/bk7258_ap/config` 里的 `CONFIG_MEMDUMP_ALL` 改回 `y`。测试：`ap_cmd exception dabort`。

## 引脚分配

| 功能 | 网络 |
| ---- | ---- |
| 屏幕 QSPI | QSPI_SCK / QSPI_CS / QSPI_IO0~3，LCD_RST，LCD_TE，LCD_PWR_EN |
| 屏幕触摸 | I2C1_SDA / I2C1_SCL，TP_INT，TP_RST |
| IMU | I2C1（与触摸共用），地址 0x6A（原理图写的 0x6B 不对），IMU_INT1 |
| 音频 | MIC1_P / MIC1_N，MICBIAS，AUD_OUT_P / AUD_OUT_N，PA_EN |
| 其它 | KEY1，TOUCH_OUT，BAT_ADC，VBUS_DET，CHG_STAT_N，CHG_DONE_N |

具体 GPIO 编号以 `hardware/main-board/main-board_schematic.pdf` 为准。
