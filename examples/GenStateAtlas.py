#!/usr/bin/env python3
"""生成 InkingButton 三态图集 StateAtlas.png。

图集布局：横向三帧，每帧 128x48（宽高比 8:3，适合按钮底板）：
  帧 0 x=[0,128)   常态   深蓝底 + 亮蓝描边
  帧 1 x=[128,256) 悬停   亮蓝底 + 更亮描边 + 顶部高光
  帧 2 x=[256,384) 按下   绿底 + 浅绿描边 + 底部压暗（下陷感）

圆角 10px、4x 超采样抗锯齿、帧外透明，用于验证 SDL 图集子图 + alpha 混合。

用法：
  python3 examples/GenStateAtlas.py <输出路径>
资源登记口径（Demo 侧手动 RegisterAsset）：
  页：{10, "Button/StateAtlas.png"}
  子图：11 = 常态(0,0,128,48)，12 = 悬停(128,0,128,48)，13 = 按下(256,0,128,48)
"""

import sys

from PIL import Image, ImageDraw

FRAME_W, FRAME_H = 128, 48
SS = 4  # 超采样倍率

# (填充色, 描边色, 顶部高光色, 底部压暗色)
NORMAL = ((52, 101, 164, 255), (130, 180, 235, 255), (86, 135, 198, 255), (44, 88, 142, 255))
HOVER = ((76, 155, 232, 255), (190, 228, 255, 255), (120, 185, 248, 255), (62, 132, 204, 255))
PRESSED = ((28, 150, 84, 255), (150, 235, 190, 255), (52, 178, 112, 255), (20, 118, 64, 255))

RADIUS = 10
BORDER = 2
BAND = 8  # 顶部高光 / 底部压暗条的高度


def draw_frame(fill, border, highlight, shade):
    img = Image.new("RGBA", (FRAME_W * SS, FRAME_H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    r = RADIUS * SS
    b = BORDER * SS
    box = (0, 0, FRAME_W * SS - 1, FRAME_H * SS - 1)
    # 底板：填充 + 描边（描边画在圆角矩形外圈）
    d.rounded_rectangle(box, radius=r, fill=fill, outline=border, width=b)
    # 顶部高光条 / 底部压暗条：用矩形贴圆角内缘，两端被圆角裁掉的部分手工收窄
    inner_left = r
    inner_right = FRAME_W * SS - 1 - r
    if highlight is not None:
        d.rectangle((inner_left, b, inner_right, b + BAND * SS), fill=highlight)
    if shade is not None:
        d.rectangle((inner_left, FRAME_H * SS - 1 - b - BAND * SS,
                     inner_right, FRAME_H * SS - 1 - b), fill=shade)
    # 收尾：超采样图缩回 1x，圆角边缘获得抗锯齿
    return img.resize((FRAME_W, FRAME_H), Image.LANCZOS)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    out = sys.argv[1]
    atlas = Image.new("RGBA", (FRAME_W * 3, FRAME_H), (0, 0, 0, 0))
    for i, style in enumerate([NORMAL, HOVER, PRESSED]):
        atlas.paste(draw_frame(*style), (i * FRAME_W, 0))
    atlas.save(out)
    print(f"atlas written: {out} ({atlas.width}x{atlas.height}, 3 frames {FRAME_W}x{FRAME_H})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
