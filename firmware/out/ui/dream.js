// ---- dreams: the face as a function F(u,v), sampled through warps, shown with 1-bit ordered dither ----
const DR=[["planet","星球"],["fall","掉进眼睛"],["giant","巨眼"],["hole","黑洞"],["train","夜车"],["fish","鱼缸"],["garden","开花"],["melt","融化"],["blocks","积木"],["snake","贪吃蛇"],["pong","打乒乓"],["clock","报时"],["kaleido","万花筒"],["ghost","隐身"]];
const S=115,G=new Float32Array(S*S),G2=new Float32Array(S*S);
const BY=[0,32,8,40,2,34,10,42,48,16,56,24,50,18,58,26,12,44,4,36,14,46,6,38,60,28,52,20,62,30,54,22,3,35,11,43,1,33,9,41,51,19,59,27,49,17,57,25,15,47,7,39,13,45,5,37,63,31,55,23,61,29,53,21].map(v=>(v+.5)/64);
const hs=(a,b=0)=>{let h=Math.imul(a|0,374761393)+Math.imul(b|0,668265263);h=Math.imul(h^h>>>13,1274126177);return((h^h>>>16)>>>0)/4294967296};
const cl=(v,a=0,b=1)=>v<a?a:v>b?b:v,sm=v=>{v=cl(v);return v*v*(3-2*v)};
const eyeF=(a,b,w,h)=>{const p=Math.abs(a),q=Math.abs(b);return p<w&&q<h&&p+q<w+h-3?(h>7&&a>1&&a<4.5&&b>-h*.62&&b<-h*.2?0:1):-1};
const mouthF=(u,v)=>{const x=Math.abs(u-57);return x<19&&Math.abs(v-78+Math.max(0,x-12)*.85)<1.7};
function F(u,v,dx=0,dy=0,h=10){for(const e of[33,82]){const r=eyeF(u-e-dx,v-46-dy,6.6,h);if(r>=0)return r}return mouthF(u,v)?1:0}
const put=(x,y,v)=>{x=Math.round(x);y=Math.round(y);if(x>=0&&y>=0&&x<S&&y<S)G[y*S+x]=v};
const all=f=>{for(let y=0,i=0;y<S;y++)for(let x=0;x<S;x++,i++)G[i]=f(x,y,i)};
const rect=(x,y,w,h,v)=>{for(let j=0;j<h;j++)for(let i=0;i<w;i++)put(x+i,y+j,v)};
const oval=(x,y,a,b,v)=>{for(let j=-Math.ceil(b);j<=b;j++)for(let i=-Math.ceil(a);i<=a;i++)if(i*i/(a*a)+j*j/(b*b)<=1)put(x+i,y+j,v)};
const eyeB=(x,y,w=6.6,h=10)=>{for(let j=-Math.ceil(h);j<=h;j++)for(let i=-Math.ceil(w);i<=w;i++){const r=eyeF(i,j,w,h);if(r>=0)put(x+i,y+j,r)}};
const smileB=()=>{for(let y=60;y<84;y++)for(let x=36;x<80;x++)if(mouthF(x,y))put(x,y,1)};
const starsB=(n,k=26)=>{for(let i=0;i<k;i++){const x=hs(i,1)*S,y=hs(i,2)*S;if((n*.5+i*3|0)%19<16)put(x,y,1);if(i%7==0&&(n*.5+i|0)%19>9){put(x-1,y,.8);put(x+1,y,.8);put(x,y-1,.8);put(x,y+1,.8)}}};
const ripples=[];
const DREAM={
planet(n){G.fill(0);starsB(n);const cx=57,cy=58,r=34,rot=gaze?gaze.x*1.1:Math.sin(n*.045)*2.4,tl=.32;
 const ring=(x,y,front)=>{const a=(x-cx)*Math.cos(tl)+(y-cy)*Math.sin(tl),b=-(x-cx)*Math.sin(tl)+(y-cy)*Math.cos(tl);const d=Math.hypot(a,b*4.6);return(front?b>0:b<=0)&&d>43&&d<56&&!(d>49&&d<50.5)?.55+.45*Math.sin(d*1.1):-1};
 for(let y=0;y<S;y++)for(let x=0;x<S;x++){const X=(x-cx)/r,Y=(y-cy)/r,q=X*X+Y*Y;let v=ring(x,y,false);
  if(q<1){const Z=Math.sqrt(1-q),lon=Math.atan2(X,Z)-rot,lat=Math.asin(Y);v=cl(.12+.95*(X*-.5+Y*-.45+Z*.74));
   let L=((lon+Math.PI)%(2*Math.PI)+2*Math.PI)%(2*Math.PI)-Math.PI;
   if(F(57+L*46,60+lat*46))v=0;else if(Math.abs(L)>1.5&&Math.sin(L*9+lat*4)+Math.sin(lat*11-L*3)>1)v*=.45}
  const w=ring(x,y,true);if(w>=0)v=w;if(v>=0)G[y*S+x]=v}
 const a=n*.07,mx=cx+Math.cos(a)*52,my=cy-18+Math.sin(a)*14;if(Math.sin(a)>0||Math.hypot(mx-cx,my-cy)>r+5)for(let j=-5;j<=5;j++)for(let i=-5;i<=5;i++)if(i*i+j*j<26)put(mx+i,my+j,cl(.75-(i+j)*.09))},
fall(n){const k=115/14,hx=86,hy=30,z=Math.pow(k,(n%46)/46),fx=hx*k/(k-1),fy=hy*k/(k-1);
 const Q=(x,y,d)=>{for(;;){let inn=0;for(const e of[27,88]){const p=Math.abs(x-e),q=Math.abs(y-46);if(p<15&&q<26&&p+q<35){if(e==88&&x>=hx&&x<hx+14&&y>=hy&&y<hy+14&&d>0){x=(x-hx)*k;y=(y-hy)*k;d--;inn=1;break}
   if(e==27&&x>=26&&x<38&&y>=30&&y<44)return 0;return 1}}if(!inn)return mouthF(57+(x-57)*.8,78+(y-90)*.8)?1:0}};
 all((x,y)=>Q(fx+(x-fx)/z,fy+(y-fy)/z,3))},
giant(n){const c=(n/16|0),px=gaze?gaze.x*20:(hs(c,5)-.5)*42,py=gaze?gaze.y*14:(hs(c,6)-.5)*22,b=n%70;const op=b<3?1-b/3:b<6?(b-3)/3:1;
 const ix=57+px,iy=57+py;all((x,y)=>{const u=(x-57)/62,lid=Math.max(0,1-u*u)*44*op,t=57-lid,m=57+lid*.86;
  if(y<t||y>m){const d=y<t?t-y:y-m;return d<3?1:(d>9&&d<11&&y<t?.7:0)}
  const dx=x-ix,dy=y-iy,r=Math.hypot(dx,dy);
  if(r<13){const f=F(57+dx*5.2,57+dy*5.2);return f?1:0}
  if(Math.hypot(dx-13,dy+14)<5)return 1;
  if(r<31){if(r>29)return 0;const a=Math.atan2(dy,dx);return .22+.5*((r-13)/18)*(.6+.4*Math.sin(a*22+Math.sin(r*.5)))}
  const s=1-.55*Math.pow(Math.abs(u),2.2)-Math.max(0,1-(y-t)/11)*.55;if(Math.abs(u)>.62&&Math.abs(Math.sin(x*.35+Math.sin(y*.4)*1.8+y*.5))<.12)return .3;return s})},
hole(n){const p=(n%120)/120,k=p<.15?0:p<.6?sm((p-.15)/.45):p<.8?1:1-sm((p-.8)/.2),cx=57+(gaze?gaze.x*25:0),cy=57+(gaze?gaze.y*20:0);
 all((x,y)=>{const X=x-cx,Y=y-cy,r=Math.hypot(X,Y),h=13*k;if(r<h)return 0;if(k>.05&&r<h+1.6)return 1;
  const e=Math.hypot(X,Y*3.4),a=Math.atan2(Y*3.4,X);if(k>.2&&e>20*k&&e<52*k&&(Y>0||r>h))return cl((1-(e-20*k)/(32*k))*(.75+.35*Math.sin(a*3-n*.35+e*.12))+.08);
  const A=Math.atan2(Y,X)+k*k*70/(r+9),r2=r*(1+k*2.2*(30/(r+20))),u=cx+Math.cos(A)*r2,v=cy+Math.sin(A)*r2;
  return F(u-(cx-57)*(1-k),v-(cy-57)*(1-k))||(k>.1&&hs(u|0,v|0)>.994?1:0)})},
train(n){const m=n*1.1;all((x,y)=>{let v=0;const g=(q,w,s,b,z)=>{const i=Math.floor((x+m*q)/w),h=b+hs(i,s)*z,l=(x+m*q)-i*w;return[i,h,l]};
  if(Math.hypot(x-88,y-22)<8)v=.95;if(Math.hypot(x-84,y-20)<7)v=0;
  const f=g(.6,13,3,24,22);if(y>92-f[1])v=.16;
  const c=g(2,17,7,8,34);if(y>94-c[1]&&c[2]<15){v=0;const a=c[2]/3|0,b=(y-94+c[1])/4|0;if(c[2]%3>=1&&(y-94+c[1])%4>=2&&hs(c[0]*31+a,b)>.52)v=1}
  if(y>93)v=y<95?1:(Math.floor((x+m*7)/14)%2&&y>99&&y<101?1:0);
  const pole=((x+m*9)%190+190)%190;if(pole<4)v=1;
  const f2=F(x+Math.sin(n*.9)*.6,y+4+Math.round(Math.sin(n*1.3)*.6),4,0,n%40<2?1.5:10);if(f2)v=Math.max(v,.62);
  if(y>104)v=y<106?1:.3;if(x<3||x>111||y<3)v=1;return v})},
fish(n){all((x,y)=>{const s=11+Math.sin(x*.13+n*.25)*1.6+Math.sin(x*.31-n*.17);if(y<s)return 0;if(y<s+1.6)return 1;
  const c=Math.sin(x*.12+n*.08+Math.sin(y*.1))+Math.sin(x*.09-y*.13+n*.06);let v=Math.abs(c)<.1&&y<58?.4:.06;if(y>106+Math.sin(x*.2)*1.5)v=.5+hs(x,y)*.4;return v});
 for(const[b,h]of[[10,34],[17,22],[100,40],[107,26]])for(let i=0;i<h;i++){const X=b+Math.sin(i*.2+n*.14)*(i*.12);rect(X,107-i,2,1,1);if(i%5==2)rect(X+(i%10<5?2:-2),106-i,2,2,1)}
 const w=sm((Math.sin(n*.045-1.2)+.35)*1.4);
 [[33,46,0],[82,46,2.4]].forEach(([hx,hy,o])=>{const a=n*.09+o,tx=57+Math.cos(a)*36,ty=54+Math.sin(a*1.7)*20,x=hx+(tx-hx)*w,y=hy+(ty-hy)*w,d=Math.sin(a)>0?-1:1;
  const W=6.6+w*4.5,H=10-w*3.5;for(let i=0;i<9*w;i++){const t=Math.sin(n*.9+o)*2*(i/9);rect(x-d*(W+i-1),y-i*.7+t,1,i*1.4+1,1)}
  if(w<.15)eyeB(x,y);else{oval(x,y,W,H,1);rect(x+d*(W*.45),y-3,2,3,0);for(let i=0;i<4;i++)put(x-d*2,y-1+i,0)}});
 if(w<.5)smileB();else{oval(57,84,6,3,1);rect(53,84,9,1,0)}
 for(let i=0;i<5;i++){const t=(n*.7+i*17)%72;const X=57+Math.sin(t*.2+i)*5+i*2-4,Y=80-t,r=1+i%3;if(Y>15)for(let a=0;a<12;a++)put(X+Math.cos(a*.524)*r,Y+Math.sin(a*.524)*r,1)}},
garden(n){const t=n%170,g=sm(t/40),o=sm((t-32)/26),fade=t>150?1-(t-150)/20:1;G.fill(0);
 for(let x=0;x<S;x++){const h=(4+hs(x,9)*13)*g;for(let i=0;i<h;i++)put(x+Math.sin(n*.12+x*.1)*i*.16,114-i,x%3?.9:.45)}
 [[33,0],[82,1]].forEach(([x,k])=>{const H=68*g;for(let i=0;i<H;i++){const X=x+Math.sin(i*.09+k*3)*4*(1-i/68);rect(X,114-i,2,1,1);if(i==26||i==42){const d=i==26?1:-1;for(let j=0;j<11;j++)rect(X+d*j,114-i-Math.sin(j/11*3.1)*4,1,Math.sin(j/11*3.1)*5+1,.6)}}
  if(o>0)for(let p=0;p<8;p++){const a=p*.785+Math.sin(n*.05)*.12+k*.3,R=(14+(p%2)*1.5)*o;oval(x+Math.cos(a)*R,46+Math.sin(a)*R,6.5*o,6.5*o,p%2?.42:.72)}
  if(g>.98){oval(x,46,9.5,11.5,0);eyeB(x,46,6.6,n%40<2?1.5:10)}});
 [[14,34],[57,46],[101,30]].forEach(([x,h],k)=>{const q=sm((t-20-k*8)/30);for(let i=0;i<h*q;i++)put(x+Math.sin(i*.2+n*.08)*1.2,114-i,1);if(q>.9){const y=114-h;oval(x,y,4,3,.8);rect(x-4,y-4,2,3,1);rect(x-1,y-5,2,3,1);rect(x+3,y-4,2,3,1)}});
 for(let y=60;y<84;y++)for(let x=36;x<80;x++)if(mouthF(x,y))put(x,y,1);
 const bx=57+Math.sin(n*.06)*40,by=20+Math.sin(n*.13)*9,w=Math.abs(Math.sin(n*.9))*6+1;if(t>45){oval(bx-w*.6-1,by-2,w*.6,4,.7);oval(bx+w*.6+1,by-2,w*.6,4,.7);oval(bx-w*.5-1,by+3,w*.45,2.6,1);oval(bx+w*.5+1,by+3,w*.45,2.6,1);rect(bx,by-4,1,9,1)}
 if(fade<1)for(let i=0;i<S*S;i++)G[i]*=fade},
melt(n){const t=n%130,p=t<14?0:t<78?(t-14)/64:t<92?1:1-sm((t-92)/30);G.fill(0);const lvl=22*sm(p*1.1-.1);
 for(let x=0;x<S;x++){const dl=.45*(.5+.25*Math.sin(x*.55)+.25*Math.sin(x*.23+2)),q=Math.max(0,p-dl*.6)/(1-dl*.6),D=q*q*96;
  for(let y=0;y<S;y++)if(F(x,y))for(let j=0,L=1+Math.min(D*.32,20)*(hs(x,3)>.35?1:.4);j<L;j++){const Y=y+D+j-L*.3;put(x,Y,j>L-4?1:.85)}
  const w=114-lvl+Math.sin(x*.16+n*.2)*1.6+Math.sin(x*.4-n*.3)*.7;if(lvl>1)for(let y=Math.round(w);y<S;y++)put(x,y,y<w+2?1:.7-.45*(y-w)/lvl)}
 if(p>.7)for(const e of[40,74]){const y=112-lvl;rect(e-4,y+8,8,3,0)}},
blocks(n){const t=n%125;G.fill(0);for(let r=0;r<23;r++)for(let k=0;k<23;k++){let on=0;for(const[a,b]of[[1,1],[3,1],[1,3],[3,3],[2,2]])on+=F(k*5+a,r*5+b)>0;if(on<2)continue;
  const dl=(17-r)*2.6+hs(k,r)*9;let y=r*5-Math.max(0,dl+9-t)*6,x=k*5,v=1;if(t>95){const a=t-95-hs(r,k)*7;if(a>0){y+=a*a*.55-a*3;x+=(hs(k,r+9)-.5)*a*5}}
  if(t>62&&t<68&&t%2<1)v=.4;if(y>-6)rect(x,y,4,4,v)}
 for(let x=0;x<S;x+=5)for(let y=0;y<S;y+=5)if(G[y*S+x]==0)put(x+2,y+2,.35)},
snake(n){G.fill(0);const pts=[[41,78],[107,78],[107,11],[8,11],[8,103],[57,103],[57,90],[8+18,90],[26,78],[41,78]];let T=0;const seg=pts.slice(1).map((p,i)=>{const l=Math.abs(p[0]-pts[i][0])+Math.abs(p[1]-pts[i][1]);T+=l;return l});
 const at=s=>{s=((s%T)+T)%T;let i=0;while(s>seg[i])s-=seg[i++];const a=pts[i],b=pts[i+1],u=s/seg[i];return[a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u]};
 const t=n%150,s=33+(t<12?0:(t-12)/(138)*T),ate=s>33+66+67+40,len=33+(ate?14*(1-sm((t-125)/20)):0),h=at(s);
 for(let i=0;i<len;i++){const p=at(s-i);const X=Math.round(p[0]),Y=Math.round(p[1]);rect(X-1,Y-1,4,4,1)}
 if(t>=12){rect(h[0]-2,h[1]-2,6,6,1);put(h[0],h[1],0);put(h[0]+2,h[1],0)}else for(const x of[39,75]){rect(x-1,74,3,4,1)}
 if(!ate){const x=52,y=6;rect(x,y,11,11,1);rect(x+3,y,5,4,0);rect(x+2,y+6,7,5,0)}
 const d=[cl((h[0]-57)/50,-1,1)*6,cl((h[1]-50)/50,-1,1)*5];for(const e of[33,82])eyeB(e+d[0],46+d[1])},
pong(n){G.fill(0);const t=n%170,m=sm(t/14)*(1-sm((t-156)/14)),tri=(v,p)=>{v=((v%p)+p)%p;return Math.abs(v/p*2-1)};
 const bx=12+tri(t*2.4+45,90)*90,by=12+tri(t*1.7+20,97)*84;if(m>.6)for(let y=4;y<S;y+=8)rect(57,y,1,4,.7);
 [[33,7],[82,107]].forEach(([e,x],i)=>{const near=i?bx>50:bx<65,py=near?by:46+Math.sin(n*.1+i)*10;eyeB(e+(x-e)*m,46+(cl(py,16,98)-46)*m,6.6-m*3.2,10+m*4)});
 if(m>.9){oval(bx,by,3,3,1);const a=12+tri((t-2)*2.4+45,90)*90,b=12+tri((t-2)*1.7+20,97)*84;oval(a,b,2,2,.4)}
 if(m<.5)smileB();else{const o=bx<18||bx>96;if(o){oval(57,78,5,5,1);oval(57,78,2.5,2.5,0)}else rect(48,77,19,3,1)}
 const D=[t/45|0,(t+20)/50|0];D.forEach((v,i)=>dig(v%10,i?68:38,8,2,.8))},
clock(n){G.fill(0);const t=n%90,o=sm(t/8)*(1-sm((t-76)/8)),d=new Date(),H=d.getHours(),M=d.getMinutes(),s=d.getSeconds();
 if(o<.5){const h=Math.max(1.5,10*(1-o*2));for(const e of[33,82])eyeB(e,46,6.6,h);smileB()}
 else{const k=(o-.5)*2,h=v=>{for(let y=0;y<S;y++)if(Math.abs(y-46)>15*k)for(let x=0;x<S;x++)put(x,y,0)};dig(H/10|0,14,33,5,1);dig(H%10,33,33,5,1);dig(M/10|0,67,33,5,1);dig(M%10,86,33,5,1);h();if(s%2==0){rect(56,41,4,4,1);rect(56,51,4,4,1)}
  for(let y=60;y<90;y++)for(let x=20;x<95;x++){const q=Math.abs(x-57);if(q<34&&Math.abs(y-84+Math.max(0,q-20)*.8)<1.7)put(x,y,(x-23)/68<s/60?1:.3)}}},
kaleido(n){const w=Math.PI/4,ro=n*.018;all((x,y)=>{const X=x-57,Y=y-57,r=Math.hypot(X,Y);if(r>56)return 0;let a=Math.atan2(Y,X)+ro;a=((a%(2*w))+2*w)%(2*w);if(a>w)a=2*w-a;
  const u=57+Math.cos(a+n*.011)*r*1.25-18+Math.sin(n*.04)*26,v=56+Math.sin(a+n*.011)*r*1.25+Math.cos(n*.031)*22,f=F(u,v);if(f)return 1;return r>54?1:.13+.24*(Math.sin(u*.16+n*.05)*Math.sin(v*.16)>0?1:0)*(1-r/70)})},
ghost(n){const k=Math.floor(n*1.4);const D=[Math.sin(n*.05)*7,Math.sin(n*.07)*4];const big=(x,y)=>{for(const e of[33,82]){const p=Math.abs(x-e-D[0]),q=Math.abs(y-44-D[1]);if(p<13&&q<18&&p+q<25)return 1}const x2=Math.abs(x-57-D[0]);return x2<30&&Math.abs(y-86-D[1]+Math.max(0,x2-17)*.9)<5};
 all((x,y)=>big(x,y)?(hs(x>>1,((y>>1)+k)|0)>.5?1:0):(hs(x>>1,((y>>1)-k)|0)>.5?1:0))}
};
const DG=["111101101101111","010110010010111","111001111100111","111001111001111","101101111001001","111100111001111","111100111101111","111001001001001","111101111101111","111101111001111"];
function dig(d,x,y,k,v){for(let i=0;i<15;i++)if(DG[d][i]=="1")rect(x+(i%3)*k,y+(i/3|0)*k,k,k,v)}
const dcv=document.createElement("canvas");dcv.width=dcv.height=S;const dcx=dcv.getContext("2d"),dim=dcx.createImageData(S,S);
const rgb=h=>[1,3,5].map(i=>parseInt(h.length<7?"#000000".slice(i,i+2):h.slice(i,i+2),16));
function dream(ctx,id,th,n){DREAM[id](n);let B=G;const now=performance.now();while(ripples[0]&&now-ripples[0].t>1500)ripples.shift();
 if(ripples.length){B=G2;for(let y=0,i=0;y<S;y++)for(let x=0;x<S;x++,i++){let X=x,Y=y;for(const r of ripples){const a=(now-r.t)/1500,d=Math.hypot(x-r.x,y-r.y)||1,q=d-a*90;if(Math.abs(q)<11){const o=Math.sin(q*.57)*6*(1-a);X+=(x-r.x)/d*o;Y+=(y-r.y)/d*o}}G2[i]=G[Math.round(cl(Y,0,114))*S+Math.round(cl(X,0,114))]}}
 const f=rgb(TH[th].line),b=rgb(TH[th].bg),p=dim.data;for(let y=0,i=0;y<S;y++)for(let x=0;x<S;x++,i++){const o=B[i]>BY[(y&7)*8+(x&7)]?f:b;p[i*4]=o[0];p[i*4+1]=o[1];p[i*4+2]=o[2];p[i*4+3]=255}
 dcx.putImageData(dim,0,0);ctx.imageSmoothingEnabled=false;ctx.drawImage(dcv,0,0,230,230)}
const isDream=id=>id in DREAM;
// scene changes dissolve through the same dither
let shown="",prev=document.createElement("canvas"),cutT=0;prev.width=prev.height=230;
function stage(ctx,key,draw){const t=performance.now();if(key!=shown){prev.getContext("2d").drawImage(ctx.canvas,0,0);shown=key;cutT=t}draw();const a=(t-cutT)/420;
 if(a<1){const m=document.createElement("canvas");m.width=m.height=230;const g=m.getContext("2d");g.drawImage(prev,0,0);for(let y=0;y<S;y++)for(let x=0;x<S;x++)if(BY[(y&7)*8+(x&7)]<a)g.clearRect(x*2,y*2,2,2);ctx.drawImage(m,0,0)}}
window.dreams=(th,list)=>{const o=document.createElement("canvas");o.width=6*236;o.height=3*236;const g=o.getContext("2d");list.forEach((e,i)=>{const[id,n]=e.split(":"),q=document.createElement("canvas");q.width=q.height=230;dream(q.getContext("2d"),id,th,+n);g.drawImage(q,(i%6)*236+3,(i/6|0)*236+3)});return o};
