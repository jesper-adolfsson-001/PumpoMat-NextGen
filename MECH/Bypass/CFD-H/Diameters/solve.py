"""Launch in CfdOF v2512 with H case as template and five new FreeCAD surfaces."""
from pathlib import Path
import concurrent.futures as cf, shutil,subprocess
# Shared setup for H sweep. Use identical pressure tolerance and 30 mm porous zone.
lib=Path('/scripts/Sweep/solve.py').read_text()
exec(lib[:lib.index('def seed(')])
def solve(pair):
    mm,k=pair
    key=f'D{mm}K{k}'
    dest=out/key
    if (dest/'done').exists():return
    d=Path('/tmp')/key
    dest.mkdir(exist_ok=True)
    try:
        # Prepare before topoSet, which requires the newly meshed case.
        shutil.copytree(base/'system',d/'system')
        shutil.copytree(base/'constant',d/'constant',ignore=shutil.ignore_patterns('polyMesh'))
        shutil.copytree(base/'0',d/'0')
        shutil.copyfile(out/str(mm)/'water.stl',d/'water.stl')
        command(d,'surfaceFeatureEdges -angle 40 water.stl water.fms','feature.log')
        command(d,'cartesianMesh','mesh.log')
        command(d,'checkMesh','check.log')
        assert 'Mesh OK' in (d/'check.log').read_text()
        # Apply the same source as in Sweep/solve.py without copying the baseline mesh.
        setup=lib[lib.index("    (d/'system/topoSetDict')"):lib.index('def seed(')]
        exec('def configure(d,K):\n'+setup+'\nconfigure(d,k)',globals(),dict(d=d,k=k))
        p=d/'system/controlDict'
        p.write_text(p.read_text().replace('endTime 200;', 'endTime 400;'))
        for sub in ['constant','system']:shutil.copytree(d/sub,dest/sub,dirs_exist_ok=True)
        print('Meshed',key,flush=True)
        command(d,'simpleFoam','solve.log')
        for t in (300,350,400):
            shutil.copytree(d/str(t),dest/str(t),dirs_exist_ok=True)
        (dest/'done').touch()
        print('Finished',key,flush=True)
    finally:
        for log in d.glob('*.log'):shutil.copyfile(log,dest/log.name)
pairs=[(mm,20) for mm in range(14,19)]+[(18,k) for k in (0,5,80)]
with cf.ProcessPoolExecutor(8) as pool:list(pool.map(solve,pairs))
