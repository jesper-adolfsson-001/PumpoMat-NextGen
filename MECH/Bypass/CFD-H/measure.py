"""Integrate signed OpenFOAM face fluxes across complete cell cuts. Requires NumPy."""
from pathlib import Path
import numpy as np, sys, re
case=Path(sys.argv[1])
mesh=case/'constant/polyMesh'
def array(s,dim=1,dtype=float):
    data=s.split('\n(\n',1)[1].split('\n)',1)[0].replace('(',' ').replace(')',' ')
    v=np.fromstring(data,sep=' ',dtype=dtype)
    return v if dim==1 else v.reshape(-1,dim)
points=array((mesh/'points').read_text(),3)
owner=array((mesh/'owner').read_text(),dtype=int)
nei=array((mesh/'neighbour').read_text(),dtype=int)
nei=nei[nei>=0]  # cfMesh pads boundary faces with -1
n=len(nei)
s=(mesh/'faces').read_text().split('\n(\n',1)[1].split('\n)',1)[0]
counts=np.fromstring(re.sub(r'\([^)]*\)','',s),sep=' ',dtype=int)
ids=np.fromstring(re.sub(r'\d+\(','',s).replace(')',' '),sep=' ',dtype=int)
start=counts.cumsum()-counts
face=np.add.reduceat(points[ids],start,axis=0)/counts[:,None]
def avg(a):
    return np.bincount(owner,a)+np.bincount(nei,a[:n],minlength=owner.max()+1)
centres=np.array([avg(x) for x in face.T]).T/avg(np.ones(len(face)))[:,None]
def flow(path):
    phi=(path/'phi').read_text()
    flux=array(phi)*60000
    inlet=-array(phi.split('inlet')[1])*60000
    outlet=array(phi.split('outlet')[1])*60000
    p=array((path/'p').read_text())
    pressure=np.average(p[owner[n:n+len(inlet)]],weights=inlet)*998.2
    result=[int(path.name),inlet.sum(),outlet.sum(),pressure]
    for plane in [.09,.15,.21]:
        downstream=(centres[:,0]>plane).astype(int)
        q=flux*(downstream[nei]-downstream[owner[:n]])
        above=face[:n,1]>0
        result.extend([q[above].sum(),q[~above].sum()])
    print(' '.join(f'{v:.5f}' for v in result))
    return result
steps=sorted([p for p in case.iterdir() if p.name.isdigit() and (p/'phi').exists()],key=lambda p:int(p.name))
print('iteration inlet outlet dP_Pa bypass90 meter90 bypass150 meter150 bypass210 meter210')
if __name__=='__main__':
    for step in steps: flow(step)
