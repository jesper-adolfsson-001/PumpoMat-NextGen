"""Use the H flux integration and velocity slice code for each new mesh."""
from pathlib import Path
import numpy as np, runpy, re, sys, csv, json,base64
from PIL import Image,ImageDraw
from collections import defaultdict
import math
here=Path(__file__).resolve().parent
root=here.parents[2]/'tmp/CFD-H/diameters'
pairs=[(w,20) for w in range(14,19)]+[(18,k) for k in (0,5,80)]
def section(m,d):
    a=m['points'][m['ids']]
    b=np.roll(a,-1,axis=0)
    start=m['start']
    b[start+m['counts']-1]=a[start]
    cross=(a[:,2]>0)!=(b[:,2]>0)
    faces=np.repeat(np.arange(len(start)),m['counts'])[cross]
    a,b=a[cross],b[cross]
    pts=(a+(b-a)*(-a[:,2]/(b[:,2]-a[:,2]))[:,None])*1000
    cells=defaultdict(list)
    for f,(x,y,z) in zip(faces,pts):
        pt=(round(1520+(x-150)*7.52),round(350-y*7.52))
        cells[m['owner'][f]].append(pt)
        if f<m['n']:cells[m['nei'][f]].append(pt)
    pal=np.array([[45,66,139],[22,136,208],[19,199,189],[147,219,109],[253,213,83],[255,109,66],[206,55,72]])
    speed=np.linalg.norm(m['array']((d/'400/U').read_text(),3),axis=1)
    u=np.minimum(speed*1.5,5.99999)
    i=u.astype(int)
    colors=(pal[i]+(u-i)[:,None]*(pal[i+1]-pal[i])).astype('uint8')
    im=Image.new('RGB',(3040,700),'#101e31')
    pen=ImageDraw.Draw(im)
    for j,P in cells.items():
        x,y=np.mean(P,axis=0)
        P.sort(key=lambda t:math.atan2(t[1]-y,t[0]-x))
        pen.polygon(P,fill=tuple(colors[j]))
    im.resize((1064,245),Image.Resampling.LANCZOS).save(d/'speed.png')
def measure(pair):
    w,k=pair
    d=root/f'D{w}K{k}'
    assert (d/'done').exists() and 'Mesh OK' in (d/'check.log').read_text()
    log=(d/'solve.log').read_text()
    assert 'End' in log and ('selecting model: DarcyForchheimer' in log)==(k!=0)
    if k:assert 'cellZoneSet rotor now size 7700' in (d/'zone.log').read_text()
    sys.argv=['measure',str(d)]
    m=runpy.run_path(str(here.parent/'measure.py'))
    a,b,c=[m['flow'](d/str(i)) for i in [300,350,400]]
    assert abs(c[1]-50)<.001 and abs(c[2]-50)<.1
    resid=lambda field:float(re.findall('Solving for '+field+', Initial residual = ([^,]+)',log)[-1])
    q=c[7]
    row=dict(diameter_mm=w,K=k,cells=len(m['centres']),inlet_Lmin=c[1],outlet_Lmin=c[2],
        meter_Lmin=q,bypass_Lmin=c[6],meter_share_pct=q/c[1]*100,meter_range_pct=q*2,
        pulses_per_total_litre=476*q/c[1],pressure_drop_Pa=c[3],
        meter_90mm=c[5],meter_210mm=c[9],meter_iter300=a[7],meter_iter350=b[7],
        pressure_resid=resid('p'),velocity_resid=max(resid('U'+j) for j in 'xyz'))
    # The same centre-plane sampling and 0–4 m/s palette as the previous sweep.
    section(m,d)
    return {key:round(float(v),7) if key not in ('diameter_mm','K','cells') else v for key,v in row.items()}
if __name__=='__main__':
    rows=list(map(measure,pairs))
    with (here/'results.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)
    for r in rows:
        d=root/('D{diameter_mm}K{K}'.format(**r))
        r['img']=base64.b64encode((d/'speed.png').read_bytes()).decode('ascii')
    (here/'Diameters.html').write_text((here/'viewer.template').read_text(encoding='utf8').replace('__DATA__',json.dumps(rows)),encoding='utf8')
