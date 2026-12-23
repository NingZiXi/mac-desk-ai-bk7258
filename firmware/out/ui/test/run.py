# compares the firmware's C pictures with the design's JavaScript, cell by cell
import subprocess,os,sys
here=os.path.dirname(os.path.abspath(__file__)); ui=os.path.join(here,'..','..','..','app','ap','main','ui')
F="boot idle listen think talk happy sleep off wink love laugh shock shy cool sad cry angry dizzy pet eat ouchL ouchR".split()
D="planet fall giant hole train fish garden melt blocks snake pong clock kaleido ghost".split()
exe=os.path.join(here,'host.exe')
subprocess.run(['D:/MinGW/mingw64/bin/gcc','-O2','-Wall','-Wextra','-I',ui,os.path.join(here,'host.c'),*[os.path.join(ui,f) for f in('face_draw.c',)],'-o',exe,'-lm'],check=True)
bad=0
for ids,ns in((F,list(range(0,151))),(D,[i*1.37 for i in range(0,125)])):
    for i in ids:
        a=[f'{i}:{n:.3f}' for n in ns]+[f'{i}:{n}:{g}' for n in(3,33,77)for g in('0.8:-0.5','-0.6:0.9')]
        subprocess.run([exe,here+'/c.bin']+a,check=True); subprocess.run(['node',here+'/ref.js',here+'/j.bin']+a,check=True)
        c=open(here+'/c.bin','rb').read(); j=open(here+'/j.bin','rb').read(); N=115*115
        d=[sum(x!=y for x,y in zip(c[k*N:(k+1)*N],j[k*N:(k+1)*N])) for k in range(len(a))]
        m=max(d); w=a[d.index(m)]; print(f'{i:10s} frames {len(a)}  identical {d.count(0):3d}  mean {sum(d)/len(d):7.1f}  worst {m:5d} cells at {w}')
