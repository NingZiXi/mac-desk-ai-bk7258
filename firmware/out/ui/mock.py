from PIL import Image, ImageDraw, ImageFont
P=4; G=115; W=460
NOTO=r"C:\Windows\Fonts\NotoSansSC-VF.ttf"; SIM=r"C:\Windows\Fonts\simsun.ttc"
noto=ImageFont.truetype(NOTO,28); noto.set_variation_by_axes([500])
lab=ImageFont.truetype(NOTO,26); lab.set_variation_by_axes([500])
head=ImageFont.truetype(NOTO,38); head.set_variation_by_axes([700])
sim=ImageFont.truetype(SIM,16)
ST=["待机","聆听中","思考中","说话中","断网"]
ACC=["#8A93A0","#35B8FF","#F0B040","#3DDC84","#FF5A4F"]
SIX=["#5EBD3E","#FFB900","#F78200","#E23838","#973999","#009CDF"]
USER="今天天气怎么样"
ANS="今天晴，最高十二度，早晚有点凉，出门记得加件外套。"

class Px:
    """drawing in 4 px cells"""
    def __init__(s,bg): s.i=Image.new("RGB",(G,G),bg); s.d=ImageDraw.Draw(s.i)
    def r(s,x,y,w,h,c): s.d.rectangle((x,y,x+w-1,y+h-1),fill=c)
    def big(s): return s.i.resize((W,W),Image.NEAREST)

def face(p,cx,cy,u,st,c,t=None):
    """Happy-Mac style face; u = stroke width in cells, about 14u wide, 15u high"""
    R=lambda x,y,w,h:p.r(cx+round(x*u),cy+round(y*u),max(1,round(w*u)),max(1,round(h*u)),c)
    # eyes
    if st==4:
        for ex in(-6,4):
            for k in range(3): R(ex+k,-6+k,1,1); R(ex+2-k,-6+k,1,1)
    elif st==1:
        R(-6,-7,2,4); R(4,-7,2,4)
    elif st==2:
        R(-5,-8,1.5,2); R(5,-8,1.5,2)
    else:
        R(-5.5,-6.5,1.2,3); R(4.5,-6.5,1.2,3)
    # nose
    if st!=4:
        R(0,-6,1,6); R(-1.5,-1,1.5,1)
    # mouth
    if st==0:
        R(-5,2,1,1);R(-4,3,1.5,1);R(-2.5,4,5.5,1);R(3,3,1.5,1);R(4.5,2,1,1)
    elif st==1:
        R(-1.5,3,4,1); 
    elif st==2:
        R(-1,3.5,5,1)
    elif st==3:
        R(-4,2,9,1);R(-4,3,1,2);R(4,3,1,2);R(-3,5,7,1)
    else:
        R(-2.5,1,5.5,1);R(-4,2,1.5,1);R(3,2,1.5,1);R(-5,3,1,1);R(4.5,3,1,1)

def wrap(d,s,f,w,k=1):
    out=[];cur=""
    for ch in s:
        if d.textlength(cur+ch,font=f)*k>w and ch not in "，。、！？": out.append(cur);cur=ch
        else: cur+=ch
    return out+[cur]
def para(im,s,y,fill,w=372,lh=38,maxl=3,x0=None):
    d=ImageDraw.Draw(im)
    for i,l in enumerate(wrap(d,s,noto,w)[:maxl]):
        if x0 is None: d.text((W//2,y+i*lh),l,font=noto,fill=fill,anchor="ma")
        else: d.text((x0,y+i*lh),l,font=noto,fill=fill)
def bit(im,s,x,y,fill,k=2,center=False):
    """bitmap font scaled k times"""
    w=int(sim.getlength(s))+2; m=Image.new("1",(w,18),0); d=ImageDraw.Draw(m); d.fontmode="1"; d.text((0,1),s,font=sim,fill=1)
    m=m.resize((w*k,18*k),Image.NEAREST)
    if center: x-=w*k//2
    im.paste(Image.new("RGB",m.size,fill),(x,y),m); return w*k

def A(st):
    p=Px("#000"); talk=st==3; wh="#F4F1E8"
    if talk: face(p,57,33,3,st,wh)
    else: face(p,57,47,5,st,wh)
    a=ACC[st]
    if st==1:
        for sx in(-1,1):
            for k,(dx,h) in enumerate(((40,10),(45,20))):
                x=57+sx*dx+(0 if sx>0 else -1); p.r(x,44-h//2,2,h,a)
    if st==2:
        for k in range(3): p.r(48+k*8,80,4,4,a if k<2 else "#5A4620")
    im=p.big()
    if st==0: para(im,"按一下按键，和我聊天",392-28,"#8A93A0")
    if st==1: para(im,"我在听",364,a)
    if st==2: para(im,USER,368,"#9AA3AF")
    if st==3: para(im,ANS,276,"#FFFFFF")
    if st==4: para(im,"网络断开了，正在重连",364,a)
    return im

def B(st):
    ink="#111111"; pap="#E9E6DA"
    p=Px(pap)
    for y in range(12,G):
        for x in range(G):
            if (x+y)%2==0: p.i.putpixel((x,y),(150,147,138))
    p.r(0,0,G,12,pap); p.r(0,12,G,1,ink)
    x,y,w,h=9,19,97,86
    p.r(x+1,y+1,w,h,ink); p.r(x,y,w,h,ink); p.r(x+1,y+1,w-2,h-2,pap)
    for k in range(5): p.r(x+2,y+2+k*2,w-4,1,ink)
    p.r(x+1,y+12,w-2,1,ink); p.r(x+5,y+2,9,9,pap); p.r(x+6,y+2,7,9,ink); p.r(x+7,y+3,5,7,pap)
    p.r(38,y+1,39,11,pap)
    if st==3: face(p,57,50,2,st,ink)
    else: face(p,57,60,3,st,ink)
    if st==1:
        for sx in(-1,1):
            for dx,hh in((28,8),(33,16)): p.r(57+sx*dx,56-hh//2,2,hh,ink)
    if st==2:       # wrist-watch cursor
        p.r(86,42,6,4,ink);p.r(84,46,10,10,ink);p.r(85,47,8,8,pap);p.r(88,48,1,4,ink);p.r(89,51,2,1,ink);p.r(86,56,6,4,ink)
    im=p.big()
    bit(im,"小智",44,8,ink); bit(im,"对话",124,8,ink); bit(im,"14:32",324,8,ink)
    bit(im,ST[st],W//2+2,86,ink,center=True)
    if st==3:
        d=ImageDraw.Draw(im)
        for i,l in enumerate(wrap(d,ANS,sim,340,2)[:4]): bit(im,l,56,268+i*38,ink)
    else:
        bit(im,{0:"按一下按键开始",1:"请说话",2:USER,4:"正在重新连接"}[st],W//2,340,ink,center=True)
    return im

def C(st):
    p=Px("#000"); wh="#F4F1E8"
    face(p,57,34,3,st,wh)
    lv={0:[1]*6,1:[4,8,12,9,6,3],2:[2,2,5,2,2,2],3:[9,15,19,13,17,8],4:[1]*6}[st]
    im=None
    base=72
    if st==3: lv=[max(2,v*3//5) for v in lv]; base=62
    for k in range(6):
        v=lv[k]; c=SIX[k] if st!=4 else "#4A4A4A"
        p.r(35+k*8,base-v//2,5,max(2,v),c)
    im=p.big()
    if st==3: para(im,ANS,296,"#FFFFFF")
    elif st==2: para(im,USER,356,"#9AA3AF")
    else: para(im,{0:"按一下按键，和我聊天",1:"我在听",4:"网络断开了，正在重连"}[st],356,{0:"#8A93A0",1:"#F4F1E8",4:ACC[4]}[st])
    return im

def rounded(im):
    m=Image.new("L",(W*2,W*2),0); ImageDraw.Draw(m).rounded_rectangle((0,0,W*2-1,W*2-1),72,fill=255)
    return m.resize((W,W))
rows=[("A  大脸",A),("B  1984 桌面",B),("C  六色条",C)]
gap=36; top=70; L=60
S=Image.new("RGB",(L*2+5*W+4*gap,40+3*(W+top+58)),"#2B2B2E"); d=ImageDraw.Draw(S)
for r,(n,f) in enumerate(rows):
    y=30+r*(W+top+58); d.text((L,y),n,font=head,fill="#FFFFFF")
    one=Image.new("RGB",(L*2+5*W+4*gap,W+top+70),"#2B2B2E")
    for c in range(5):
        im=f(c); im.save(f"{n[0]}{c}.png"); x=L+c*(W+gap)
        S.paste(im,(x,y+top),rounded(im)); d.text((x+W//2,y+top+W+8),ST[c],font=lab,fill="#B8B8BE",anchor="ma")
S.save("sheet.png"); print(S.size)
