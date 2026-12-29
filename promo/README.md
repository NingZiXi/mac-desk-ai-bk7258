# 宣传片

成片 `desk-ai-promo.mp4`（60 秒，1920×1080）太大，不放进仓库，可以按下面的步骤渲染。平台封面和详情图见 [publish/](publish/README.md)。分镜和字幕见 [STORYBOARD.md](STORYBOARD.md)。

## 重新渲染

要 gcc、ffmpeg、本机 Chrome、Python（numpy、Pillow、playwright），系统里要装思源黑体（Noto Sans SC，SIL OFL）。在仓库根目录运行：

```bash
python promo/tools/screens.py                               # 从固件的画图代码导出真实界面
python promo/tools/music.py promo/.work/raw.wav             # 算出配乐和音效
ffmpeg -y -i promo/.work/raw.wav -af "volume=-1.2dB,alimiter=limit=0.85:level=false" -ar 48000 promo/.work/music.wav
python promo/tools/render.py film promo/desk-ai-promo.mp4 promo/.work/music.wav     # 约 15 分钟
```

只看几个时刻：`python promo/tools/render.py sheet promo/.work/a.png 4.5 21 40`（单位是秒）。

## 文件

- `src/film.js`：全部画面和字幕，每个镜头是 `film` 里的一项
- `tools/music.py`：配乐，全部用代码合成，没有采样，也没有用现成音乐
- `assets/*.glb`：两块电路板，由 `hardware/*/3d/*.step` 用 KiCad 转换；外壳直接读 `enclosure/stl/`
- `vendor/`：three.js（MIT，见 `vendor/LICENSE`）
- `.work/`：中间文件，不进 git
