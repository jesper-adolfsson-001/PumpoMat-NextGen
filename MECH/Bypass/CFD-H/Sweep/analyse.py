"""Read the coarse OpenFOAM sweep. Keep raw results in the local case folder."""
from pathlib import Path
import sys, csv, re, json
import numpy as np
here=Path(__file__).resolve().parent
root=here.parents[2]/'tmp/CFD-H'
sys.path.insert(0,str(here.parent))
sys.argv=[sys.argv[0],str(root/'base')]
from measure import array, owner, nei, face, centres, n
assert len(centres)==104902
cuts=[]
for x in [.09,.15,.21]:
    right=(centres[:,0]>x).astype(int)
    sign=right[nei]-right[owner[:n]]
    cuts.extend((sign*(face[:n,1]>0),sign*(face[:n,1]<0)))
def read(t):
    s=(t/'phi').read_text()
    flux=array(s)*60000
    inlet=-array(s.split('inlet')[1])*60000
    outlet=array(s.split('outlet')[1])*60000
    p=array((t/'p').read_text())
    dp=np.average(p[owner[n:n+len(inlet)]],weights=inlet)*998.2
    assert len(flux)==n and np.isfinite(dp)
    return [inlet.sum(),outlet.sum(),dp]+[np.sum(flux*cut) for cut in cuts]
rows=[]
for k in (0,5,20,80):
    seed=None
    for q in (50,20,80,30,70,40,60):
        d=root/'sweep'/(f'K{k}-Q{q}'+('-continued' if q==50 else ''))
        if not (d/'done').exists():continue
        cache=d/'summary.json'
        if not cache.exists() or cache.stat().st_mtime < (d/'done').stat().st_mtime:
            cache.write_text(json.dumps([read(d/str(i)) for i in [100,150,200]]))
        a,b,c=json.loads(cache.read_text())
        log=(d/'solve.log').read_text()
        assert 'End' in log and ('selecting model: DarcyForchheimer' in log)==(k!=0)
        assert abs(c[0]-q)<0.001 and abs(c[1]-q)<0.1
        if k: assert 'cellZoneSet rotor now size 7700' in (d/'zone.log').read_text()
        m=c[6]
        if q==50:seed=m/50
        resid=lambda field: float(re.findall('Solving for '+field+', Initial residual = ([^,]+)',log)[-1])
        row=dict(K=k,total_Lmin=q,meter_Lmin=m,bypass_Lmin=c[5],meter_pct=m/q*100,
                 indicated_error_pct=100*(m/q/seed-1),dose_error_pct=100*(seed*q/m-1),
                 pulse_per_total_L=476*m/q,static_drop_Pa=c[2],out_Lmin=c[1],
                 meter90=c[4],meter210=c[8],meter100iter=a[6],meter150iter=b[6],
                 drift_pp=100*(m-b[6])/q,cut_spread_Lmin=np.ptp(c[4::2]),
                 pressure_resid=resid('p'),velocity_resid=max(resid('U'+j) for j in 'xyz'))
        rows.append({key:round(float(v),7) if key not in ('K','total_Lmin') else v for key,v in row.items()})
rows.sort(key=lambda r:(r['K'],r['total_Lmin']))
for r in rows:
    print('K{K:2} {total_Lmin:2}  {meter_Lmin:6.3f} L/min  {meter_pct:5.2f}%  drift {drift_pp:+.3f} pp  dose {dose_error_pct:+.2f}%'.format(**r))
if len(rows)==28:
    with (here/'results.csv').open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=rows[0])
        w.writeheader()
        w.writerows(rows)
