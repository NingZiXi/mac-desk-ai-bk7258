# 界面设计稿

用浏览器打开 `mac.html` 可以看两套皮肤的动画。大表情的表情后来直接在固件里重画了（`big_face.inc`），以固件为准；14 个梦仍按这份设计稿。

- `pix.src.html`：源文件，固件里的 `face_draw.c`（14 个梦）照它的代码写成，`tests/face_test.py` 也拿它对比
- `wifi-setup.html`：手机配网页面，直接打开时用假数据演示。改完运行 `scripts/gen_setup_page.py`
- `mkpix.py`：把说明文字转成点阵，生成 `mac.html`
