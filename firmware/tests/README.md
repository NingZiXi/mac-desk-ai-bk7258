# 电脑端测试

画面和气泡的代码不依赖板子，可以先在电脑上看。需要 Python 3、Pillow、gcc 和 Node.js（只有 `face_test.py` 用）。gcc 不在 PATH 里时，用环境变量 `CC` 指定。

| 命令（在 `firmware/` 下运行） | 作用 |
| ---- | ---- |
| `python tests/face_test.py` | 大表情皮肤的 14 个梦：C 代码画的和设计稿 `ui-design/pix.src.html` 逐格对比 |
| `python tests/mac_sheet.py 图.png 4 idle:20 love:20 globe:50` | 小 Mac 皮肤：把几帧拼成一张图，`4` 是列数；输出名用 `.gif` 就是动图。名字前加 `*`（要加引号）画的是大表情皮肤 |
| `python tests/speech_check.py` | 用串口日志 `out/serial.log` 里的真实回答检验气泡的出字时间 |
| `python tests/setup_test.py [板子的 IP]` | 配网请求和域名查询的解析：正常、残缺和随机乱码的输入；屏幕二维码能否读出（要装 OpenCV）；给出 IP 时再测板子上的页面，先发 `ap_cmd env page` |

接着板子时，用 `scripts/face_check.py` 和 `scripts/mac_check.py` 读回屏幕内容再比一次。
