# 参与贡献

欢迎提问题、提建议、提交改动。

## 报告问题

请说明是硬件、外壳还是固件，用的哪个版本，怎么重现，最好附上照片或日志。

**贴串口日志之前，先删掉 Wi-Fi 名称和密码，以及唤醒词授权码（`auth_id`、`auth_key`）**：固件会把它们打印出来。

## 提交改动

1. 从 `main` 建分支，一次只改一件事
2. 改完先自己检查：
   - 固件：`bash firmware/scripts/build.sh` 能编译。改了表情或小 Mac 的画法，先跑 [firmware/tests](firmware/tests/README.md) 里的电脑端测试
   - 外壳：在 SolidCraft 里做干涉检查，再重新导出 STL 和 STEP
   - 电路：DRC 为 0，并重新导出 `hardware/` 里的 PDF、Gerber、坐标和 BOM
3. 开 Pull Request，写明改了什么、在什么板子上试过

不要提交编译结果、日志、烧录工具或任何密钥。加入第三方代码或素材时，写进 [THIRD_PARTY.md](THIRD_PARTY.md)。

提交即表示同意按所在目录的许可证发布，见 [LICENSE.md](LICENSE.md)。
