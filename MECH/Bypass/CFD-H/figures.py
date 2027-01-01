"""Build the MECH README figures using the saved H sweep. Requires NumPy and Pillow."""
from pathlib import Path
from collections import defaultdict
import sys, csv, math
from PIL import Image,ImageDraw,ImageFont
import numpy as np
here=Path(__file__).resolve().parent
raw=here.parents[1]/'tmp/CFD-H'
with (here/'Sweep/results.csv').open() as f:
    rows={(int(r['K']),int(r['total_Lmin'])):{k:float(v) for k,v in r.items()} for r in csv.DictReader(f)}
bg='#0b1c2d'
white='#f3f8fc'
soft='#aec5d9'
def canvas(w,h,fill=bg):
    im=Image.new('RGB',(2*w,2*h),fill)
    pen=ImageDraw.Draw(im)
    def label(x,y,t,size=22,col=white,bold=False,anchor='lm'):
        try:font=ImageFont.truetype('segoeui'+('b' if bold else '')+'.ttf',2*size)
        except OSError:font=ImageFont.truetype('DejaVuSans'+('-Bold' if bold else '')+'.ttf',2*size)
        pen.text((2*x,2*y),t,fill=col,font=font,anchor=anchor)
    return im,pen,label
def chart():
    im,p,t=canvas(1280,510)
    t(46,45,'How stable is the split?',33,bold=True)
    t(674,45,'Dose error after calibration',33,bold=True)
    t(46,90,'Share of total flow through the YF-B10',22,soft)
    t(674,90,'Calibrated at 50 L/min for each curve',22,soft)
    colors=['#7dd0ff','#44dec2','#ffcc68','#ff8691']
    keys=[0,5,20,80]
    for j,(field,low,high,ticks) in enumerate([('meter_pct',10,26,[10,15,20,25]),('dose_error_pct',-7,3,[-6,-4,-2,0,2])]):
        x=lambda q:105+628*j+8*(q-20)
        y=lambda v:380-242*(v-low)/(high-low)
        # Highlight the three tested points nearest the reference flow.
        p.rectangle((2*x(40),276,2*x(60),760),fill='#17364a')
        for v in ticks:
            p.line((2*x(20),2*y(v),2*x(80),2*y(v)),fill='#839eae' if v==0 else '#335069',width=2)
            t(x(20)-14,y(v),f'{v}%',19,soft,anchor='rm')
        for q in range(20,81,10):
            t(x(q),404,str(q),19,soft,anchor='mm')
        for k,c in zip(keys,colors):
            pts=[(2*x(q),2*y(rows[k,q][field])) for q in range(20,81,10)]
            p.line(pts,fill=c,width=6)
            for a,b in pts:p.ellipse((a-9,b-9,a+9,b+9),fill=c,outline=bg,width=2)
        t(x(50),439,'Total discharge (L/min)',20,anchor='mm')
    t(52,480,'Assumed rotor loss',21,soft)
    for x,n,c,k in zip([307,523,738,1005],['Open','Low','Medium','High'],colors,keys):
        t(x,480,f'●  {n}  (K = {k})',21,c,True)
    im.resize((1280,510),Image.Resampling.LANCZOS).save(here/'split-and-dose.png')
def animate():
    sys.argv=[sys.argv[0],str(raw/'base')]
    from measure import points,ids,start,counts,owner,nei,n,array
    U=array((raw/'sweep/K20-Q50-continued/200/U').read_text(),3)
    r=rows[20,50]
    # Cut the mesh at z=0. Assign OpenFOAM's cell velocity to each cut polygon.
    a=points[ids]
    b=np.roll(a,-1,axis=0)
    b[start+counts-1]=a[start]
    cross=(a[:,2]>0)!=(b[:,2]>0)
    faces=np.repeat(np.arange(len(counts)),counts)[cross]
    a,b=a[cross],b[cross]
    pts=(a+(b-a)*(-a[:,2]/(b[:,2]-a[:,2]))[:,None])*1000
    cells=defaultdict(list)
    for f,(x,y,z) in zip(faces,pts):
        pt=(round(1280+6*(x-150)),round(522-6*y))
        cells[owner[f]].append(pt)
        if f<n:cells[nei[f]].append(pt)
    grid=Image.new('I',(2560,1040),-1)
    g=ImageDraw.Draw(grid)
    for cell,P in cells.items():
        x,y=np.mean(P,axis=0)
        P.sort(key=lambda t:math.atan2(t[1]-y,t[0]-x))
        g.polygon(P,fill=int(cell))
    indices=np.asarray(grid)
    pal=np.array([[45,66,139],[22,136,208],[19,199,189],[147,219,109],[253,213,83],[255,109,66],[206,55,72]])
    def colour(speed):
        v=np.clip(speed*1.5,0,5.99999)
        i=v.astype(int)
        return (pal[i]+(v-i)[...,None]*(pal[i+1]-pal[i])).astype('uint8')
    im,p,t=canvas(1280,520)
    pix=colour(np.linalg.norm(U,axis=1))[indices]
    im.paste(Image.fromarray(pix),mask=Image.fromarray((indices>=0).astype('uint8')*255))
    t(50,42,'Revision H   /   50 L/min through the assembly',33,bold=True)
    t(50,79,'14 mm meter branch     ·     20.4 mm bypass     ·     Medium rotor resistance (K = 20)',22,soft)
    t(640,115,f"Bypass     {r['bypass_Lmin']:.1f} L/min",24,white,True,'mm')
    t(640,414,f"YF-B10 branch     {r['meter_Lmin']:.1f} L/min",24,white,True,'mm')
    t(58,204,'INLET  →',18,soft,True)
    t(1220,204,'OUTLET  →',18,soft,True,'rm')
    t(50,470,'Speed (m/s)',21,white,True)
    for j,c in enumerate(colour(np.linspace(0,4,1121))):
        p.line((440+j,918,440+j,952),fill=tuple(c))
    for j in range(5):t(220+j*140,494,str(j) if j<4 else '4+',18,soft,anchor='mm')
    t(1228,470,'Centre plane   /   OpenFOAM',20,soft,False,'rm')
    # Trace the projected steady field. Each substep is 25 microseconds.
    # A periodic train of marks makes timing continuous across the GIF loop.
    pos=np.array([[112.,522+6*y] for y in np.linspace(-9,9,11)]+
                 [[928.,522+6*y] for y in (26,31,36)])
    paths=[]
    for _ in range(14000):
        xy=np.rint(pos).astype(int)
        index=indices[xy[:,1],xy[:,0]]
        paths.append(np.where((index>=0)[:,None],pos,np.nan))
        pos+=np.where((index>=0)[:,None],U[index,:2]*[.15,-.15],0)
    paths=np.array(paths)
    frames=[]
    base=im.resize((1280,520),Image.Resampling.LANCZOS).quantize(245)
    palette=base.getpalette()[:735]+[255,255,255,6,36,64]
    base.putpalette(palette)
    for frame in range(40):
        result=base.copy()
        draw=ImageDraw.Draw(result)
        for j in range(len(pos)):
            for idx in range((frame*18+197*j)%720,len(paths),720):
                pt=paths[idx,j]
                if not np.isfinite(pt[0]):continue
                tail=paths[max(0,idx-57),j]
                if np.linalg.norm(pt-tail)<2.5:continue
                line=[tuple(tail/2),tuple(pt/2)]
                draw.line(line,fill=246,width=4)
                draw.line(line,fill=245,width=2)
        frames.append(result)
    frames[0].save(here/'flow-H.gif',save_all=True,append_images=frames[1:],duration=50,loop=0,optimize=False,disposal=1)
if __name__=='__main__':
    chart()
    animate()
