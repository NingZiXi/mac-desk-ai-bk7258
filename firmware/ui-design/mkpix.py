import json
from PIL import Image,ImageDraw,ImageFont
f=ImageFont.truetype(r"C:\Windows\Fonts\simsun.ttc",16)
T=["按一下按键，开始聊天","我在听，你说","今天天气怎么样？","今天晴，最高十二度，","早晚有点凉，出门记得","加件外套。","嘿嘿","晚安","网络断开了，正在重连","欢迎回来","HI!","14:32"]
o={}
for s in T:
    w=int(f.getlength(s))+1; m=Image.new("1",(w,17),0); d=ImageDraw.Draw(m); d.fontmode="1"; d.text((0,0),s,font=f,fill=1)
    o[s]=["".join("1" if m.getpixel((x,y)) else "0" for x in range(w)) for y in range(17)]
html=open("pix.src.html",encoding="utf-8").read().replace("/*TXT*/{}",json.dumps(o,ensure_ascii=False,separators=(",",":")))
open("mac.html","w",encoding="utf-8").write(html)
