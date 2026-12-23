// runs the design page's own code and writes the same cells: node ref.js out.bin name:n ...
const fs=require("fs"),html=fs.readFileSync(__dirname+"/../ui-design/pix.src.html","utf8");
let src=html.split("<script>")[1].split("</script>")[0];
src=src.replace("/*TXT*/{}",'new Proxy({},{get:()=>[" "]})');src=src.slice(0,src.indexOf('const dcv=document'))+"\nreturn {render,bigFace,DREAM,G,BY,setGaze:g=>{gaze=g}}";
const RD=Date;global.Date=class extends RD{constructor(){super(2026,0,1,14,32,20)}};
const P=new Function(src)();
const col={"#000":0,"#F3ECDB":1,"#8D8778":2,"#FF6B5E":3,"#C9C2B1":1};
const W=230;
function ctx(){const a=new Uint8Array(W*W);const c={a,fillStyle:"#000",
 fillRect(x,y,w,h){const v=col[this.fillStyle];if(v===undefined)throw this.fillStyle;x=Math.round(x);y=Math.round(y);w=Math.round(w);if(!c.fine)h=Math.round(h/2)*2;
  for(let j=Math.max(0,y);j<Math.min(W,y+h);j++)for(let i=Math.max(0,x);i<Math.min(W,x+w);i++)a[j*W+i]=v},
 drawImage(im,sx,sy,sw,sh,dx,dy){const s=a.slice();for(let j=0;j<sh;j++)for(let i=0;i<sw;i++){const X=dx+i;if(X>=0&&X<W)a[(dy+j)*W+X]=s[(sy+j)*W+sx+i]}}};
 c.canvas=c;return c}
const out=[];
for(const e of process.argv.slice(3)){
 if(e.startsWith("mac-")){const[id,n]=e.slice(4).split(":"),c=ctx();c.fine=1;P.render(c,id,"dark",+n,+n%25);out.push(Buffer.from(c.a));continue}
 const[id,n,gx,gy]=e.split(":");P.setGaze(gx!==undefined?{x:+gx,y:+gy}:null);const o=new Uint8Array(115*115);
 if(id in P.DREAM){P.DREAM[id](+n);for(let i=0;i<115*115;i++)o[i]=P.G[i]>P.BY[(i/115&7)*8+(i%115&7)]?1:0}
 else{const c=ctx();P.bigFace(c,id,"dark",+n|0);for(let y=0;y<115;y++)for(let x=0;x<115;x++)o[y*115+x]=c.a[y*2*W+x*2]}
 out.push(Buffer.from(o))}
fs.writeFileSync(process.argv[2],Buffer.concat(out));
