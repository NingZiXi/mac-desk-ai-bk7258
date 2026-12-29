# 发布材料

先运行 `screens.py`，再用这几个脚本出图：

- `python promo/tools/posters.py`：横幅、海报和说明图，文字和画面都在 `promo/src/posters.js`
- `python promo/tools/badges.py`：标题条和徽章条，固件升级后要改里面的版本号
- `python promo/tools/gifs.py`：表格里的屏幕动图
- `python promo/tools/preview.py`：把详情排成网页 `preview.html` 先看效果

## 立创开源平台（`oshwhub/`）

2026-12-29 已发布：https://oshwhub.com/nzxhj/project_lhrkjbrz 。上传新附件后平台可能重新审核。

| 要填的 | 内容 |
| ---- | ---- |
| 标题 | DESK AI：巴掌大的 AI 复古小电脑（BK7258） |
| 简介 | 能聊天、有表情、摸一摸会变成猫的桌面小电脑。立创 BK7258 模组 + 2 寸 AMOLED，电路、外壳、固件源码全开放。 |
| 封面 | `cover.jpg`（23:16，小于 1 MB，符合平台要求） |
| 标签 | BK7258、AI、桌面摆件、AMOLED、3D打印 |
| 协议 | CERN-OHL-S-2.0；列表里没有就在详情里写明，并选最接近的 |
| 详情 | `详情.md`，图片粘贴进编辑器会自动传到平台（外链不显示）。平台会去掉颜色、背景、斜体和引用框，每张图单独占一行 |
| 附件 | `enclosure/stl/`、`hardware/bom/` 的采购清单、`firmware/` 源码压缩包；宣传片可选 |

- [x] 仓库先公开，否则详情里的链接打不开
- [ ] 复刻成本按自己的实际订单填
- [x] 参加活动的工程要在活动页里创建，先看活动的流程文档

## MakerWorld（`makerworld/`）

2026-12-20 起的规则：封面要和实物照片一致，另外至少要 3 张不同角度的实物照片；打印配置也要有实物照片。外壳已打印验证，拍好照片就能发。

- [ ] 拍至少 4 张：正面 45°（当封面）、背面、侧面、拆开的零件
- [ ] `cover-draft.jpg` 是渲染图，只是构图参考，不能直接当封面
- [ ] 上传 3MF 和 4 个 STL，详情用 `详情.md`，许可选 CC BY-SA
