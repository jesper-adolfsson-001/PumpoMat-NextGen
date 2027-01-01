"""Render speed at z=0 with a common velocity scale across all resistance settings at each rate."""
from pathlib import Path
from collections import defaultdict
from PIL import Image,ImageDraw
import numpy as np
import sys,math
folder=Path(__file__).resolve().parent
root=folder.parents[2]/'tmp/CFD-H'
sys.path.insert(0,str(folder.parent))
sys.argv=[sys.argv[0],str(root/'base')]
from measure import points,ids,start,counts,owner,nei,n,array
a=points[ids]
b=np.roll(a,-1,axis=0)
b[start+counts-1]=a[start]
mask=(a[:,2]>0)!=(b[:,2]>0)
faces=np.repeat(np.arange(len(counts)),counts)[mask]
a,b=a[mask],b[mask]
pts=(a+(b-a)*(-a[:,2]/(b[:,2]-a[:,2]))[:,None])*1000
cells=defaultdict(list)
for f,(x,y,z) in zip(faces,pts):
    pt=(round(1520+(x-150)*7.52),round(350-y*7.52))
    cells[owner[f]].append(pt)
    if f<n:cells[nei[f]].append(pt)
for P in cells.values():
    x,y=np.mean(P,axis=0)
    P.sort(key=lambda t:math.atan2(t[1]-y,t[0]-x))
pal=np.array([[45,66,139],[22,136,208],[19,199,189],[147,219,109],[253,213,83],[255,109,66],[206,55,72]])
for k in [0,5,20,80]:
    for q in range(20,81,10):
        d=root/'sweep'/(f'K{k}-Q{q}'+('-continued' if q==50 else ''))
        if not (d/'done').exists():continue
        if (d/'speed.png').exists() and (d/'speed.png').stat().st_mtime>(d/'done').stat().st_mtime:continue
        speed=np.linalg.norm(array((d/'200/U').read_text(),3),axis=1)
        u=np.minimum(speed*1.5*50/q,5.99999)
        i=u.astype(int)
        colors=(pal[i]+(u-i)[:,None]*(pal[i+1]-pal[i])).astype('uint8')
        im=Image.new('RGB',(3040,700),'#101e31')
        pen=ImageDraw.Draw(im)
        for j,P in cells.items():pen.polygon(P,fill=tuple(colors[j]))
        im.resize((1064,245),Image.Resampling.LANCZOS).save(d/'speed.png')
