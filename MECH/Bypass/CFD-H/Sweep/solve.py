"""Run in the CfdOF v2512 container. /base is the read-only H coarse case."""
from pathlib import Path
import shutil, subprocess, sys, os, re, concurrent.futures as cf
import numpy as np
base=Path('/base')
out=Path('/out')
def command(d,cmd,log):
    with (d/log).open('w') as f:
        subprocess.run(cmd.split(),cwd=d,stdout=f,stderr=subprocess.STDOUT,check=True)
def prepare(d,K):
    for sub in ['constant','system']:
        shutil.copytree(base/sub,d/sub)
    (d/'system/topoSetDict').write_text("""FoamFile
{ version 2.0; format ascii; class dictionary; object topoSetDict; }
actions
(
 { name rotorCells; type cellSet; action new; source boxToCell;
   box (0.135 -0.044 -0.014) (0.165 -0.016 0.014); }
 { name rotor; type cellZoneSet; action new; source setToCellZone; set rotorCells; }
);
""")
    if K:
        command(d,'topoSet','zone.log')
        f=K/0.03
        (d/'constant/fvOptions').write_text(f"""FoamFile
{{ version 2.0; format ascii; class dictionary; object fvOptions; }}
rotorResistance
{{
 type explicitPorositySource;
 active true;
 explicitPorositySourceCoeffs
 {{
  selectionMode cellZone;
  cellZone rotor;
  type DarcyForchheimer;
  DarcyForchheimerCoeffs
  {{
    d (0 0 0);
    f ({f} {f} {f});
    coordinateSystem
    {{
     type cartesian;
     origin (0 0 0);
     coordinateRotation {{ type axesRotation; e1 (1 0 0); e2 (0 1 0); }}
    }}
  }}
 }}
}}
""")
    p=d/'system/fvSolution'
    p.write_text(p.read_text().replace('relTol 0.05','relTol 0.005'))
    p=d/'system/controlDict'
    p.write_text(p.read_text().replace('endTime 350;', 'endTime 200;').replace('purgeWrite 2;', 'purgeWrite 3;'))
def seed(d,src,Q):
    (d/'0').mkdir()
    for name,power in [('U',1),('phi',1),('p',2),('nut',1),('omega',1),('k',2)]:
        s=(src/name).read_text().replace('"350"','"0"').replace('"200"','"0"')
        factor=(Q/50)**power
        def scale(m):
            a=m[2]
            x=np.fromstring(a.replace('(',' ').replace(')',' '),sep=' ')*factor
            rows=(('(%g %g %g)'%tuple(v)) for v in x.reshape(-1,3)) if '(' in a else ('%.10g'%v for v in x)
            return m[1]+'\n'.join(rows)+'\n)'
        if Q!=50:
            s=re.sub(r'(nonuniform List<\w+>\s+\d+\s+\(\n)(.*?)\n\)',scale,s,flags=re.S)
            s=re.sub(r'(value\s+uniform\s+)([^;]+)',lambda m:m[1]+re.sub(r'[-+\d.eE]+',lambda n:'%.11g'%(float(n[0])*factor),m[2]),s)
            s=re.sub(r'volumetricFlowRate constant [^;]+;',f'volumetricFlowRate constant {Q/60000:.13g};',s)
        (d/'0'/name).write_text(s)
def run(item):
    K,Q=item
    extend=os.getenv('EXTEND')=='1'
    key=f'K{K}-Q{Q}'+('-continued' if extend else '')
    d=Path('/tmp')/key
    target=out/key
    if (target/'done').exists():return
    target.mkdir(exist_ok=True)
    try:
        prepare(d,K)
        src=base/'350' if Q==50 and not extend else out/f'K{K}-Q50/200'
        seed(d,src,Q)
        command(d,'simpleFoam','solve.log')
        for t in (100,150,200):
            (target/str(t)).mkdir(exist_ok=True)
            for name in (['phi','p','U'] if t<200 or Q!=50 else ['phi','p','U','k','omega','nut']):
                shutil.copyfile(d/str(t)/name,target/str(t)/name)
        (target/'done').touch()
        print('Finished',key,flush=True)
    finally:
        for name in ('zone.log','solve.log','constant/fvOptions'):
            if (d/name).exists():shutil.copyfile(d/name,target/Path(name).name)
Ks=[0,5,20,80]
with cf.ProcessPoolExecutor(8) as pool:
    list(pool.map(run,[(k,50) for k in Ks]))
    if os.getenv('EXTEND')!='1':
        list(pool.map(run,[(k,q) for q in (20,80,30,70,40,60) for k in Ks]))
