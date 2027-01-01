"""Render an exact polygon cut of cell-centred speed at z=0. Requires NumPy and Pillow."""
from measure import *
from PIL import Image,ImageDraw,ImageFont
from collections import defaultdict
import math
step=steps[-1]
r=flow(step)
speed=np.linalg.norm(array((step/'U').read_text(),3),axis=1)
# Intersect every straddling face edge with the plane and collect points by cell.
a=points[ids]
b=np.roll(a,-1,axis=0)
b[start+counts-1]=a[start]
mask=(a[:,2]>0)!=(b[:,2]>0)
faces=np.repeat(np.arange(len(counts)),counts)[mask]
a,b=a[mask],b[mask]
pts=(a+(b-a)*(-a[:,2]/(b[:,2]-a[:,2]))[:,None])*1000
cells=defaultdict(list)
for f,(x,y,z) in zip(faces,pts):
    pt=(800+(x-150)*3.76,365-y*3.76)
    cells[owner[f]].append(pt)
    if f<n: cells[nei[f]].append(pt)
S=2
im=Image.new('RGB',(1600*S,740*S),'#101e31')
d=ImageDraw.Draw(im)
def label(x,y,t,size=24,color='#f2f7fc',bold=False,anchor='lm'):
    font=ImageFont.truetype('segoeui'+('b' if bold else '')+'.ttf',size*S)
    d.text((x*S,y*S),t,font=font,fill=color,anchor=anchor)
pal=np.array([[45,66,139],[22,136,208],[19,199,189],[147,219,109],[253,213,83],[255,109,66],[206,55,72]])
def color(v):
    u=min(v*1.5,5.999)
    i=int(u)
    return tuple((pal[i]+(u-i)*(pal[i+1]-pal[i])).astype(int))
for cell,P in cells.items():
    x,y=np.mean(P,axis=0)
    P.sort(key=lambda t:math.atan2(t[1]-y,t[0]-x))
    d.polygon([(round(px*S),round(py*S)) for px,py in P],fill=color(speed[cell]))
label(65,49,'Revision H   /   Water velocity through the bypass',38,bold=True)
label(65,102,f'50 L/min inlet     •     Open meter bore, no rotor     •     Centre plane     •     {len(speed):,} cells     •     Iteration {step.name}',23,'#b3c9df')
label(800,171,f'Bypass    {r[6]:.1f} L/min',27,bold=True,anchor='mm')
label(800,569,f'Meter branch    {r[7]:.1f} L/min',27,bold=True,anchor='mm')
label(70,296,'INLET   →',20,'#b3c9df',True)
label(1530,296,'OUTLET   →',20,'#b3c9df',True,'rm')
label(68,664,'Speed (m/s)',25,bold=True)
for j in range(841):
    d.line(((310+j)*S,649*S,(310+j)*S,671*S),fill=color(j/210),width=S)
for j in range(5):label(310+j*210,696,str(j) if j<4 else '4+',20,anchor='mm')
label(1530,664,'OpenFOAM  /  k–ω SST',22,'#b3c9df',anchor='rm')
im.resize((1600,740),Image.Resampling.LANCZOS).save(sys.argv[2])
# Save 0.25 m/s bands as real-scale triangles for the optional FreeCAD cut.
import json
bands=[dict(rgb=color((i+.5)/4),tri=[]) for i in range(17)]
for cell,P in cells.items():
    xy=list(dict.fromkeys((round((x-800)/3.76+150,5),round((365-y)/3.76,5),0.) for x,y in reversed(P)))
    if len(xy)<3:continue
    for j in range(1,len(xy)-1):
        bands[min(16,int(speed[cell]*4))]['tri'].extend([xy[0],xy[j],xy[j+1]])
(case/'bands.json').write_text(json.dumps(bands,default=int))
