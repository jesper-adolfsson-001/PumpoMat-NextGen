import sys,numpy as np
name=sys.argv[1]
f=open(name+'.msh')
for l in f:
 if l.strip()=='$Nodes': break
xyz=np.vstack((np.zeros((1,3)),np.loadtxt(f,max_rows=int(next(f)))[:,1:]))
for l in f:
 if l.strip()=='$Elements':break
tri=[];tet=[]
for _ in range(int(next(f))):
 w=next(f).split()
 if w[1]=='9':tri.append(w[4:])
 if w[1]=='11':tet.append(w[5:])
tri=np.array(tri,int);tet=np.array(tet,int)
print(len(xyz)-1,len(tet),tet.shape)
def cross(t):
 a,b,c=xyz[t[:,1:4]].transpose(1,0,2)
 return np.cross(b-a,c-a)/2
# Gmsh tetra10 and CalculiX C3D10 differ in the last two edge nodes.
tet[:,[8,9]]=tet[:,[9,8]]
corn=xyz[tet[:,:4]]
vol=np.linalg.det(corn[:,1:]-corn[:,0,None])/6
assert vol.min()>0 and abs(vol.sum()/176231.22-1)<0.015
print('Volume',vol.sum())
for k,(i,j) in enumerate([(0,1),(1,2),(2,0),(0,3),(1,3),(2,3)]):
 assert abs(xyz[tet[:,k+4]]-(corn[:,i]+corn[:,j])/2).max()<1e-5
wet=[46,51,72,73,90,132,133,134,135,136]
t=tri[np.isin(tri[:,0],wet)]
# Consistent integrated surface traction for flat quadratic triangles at 1 MPa.
F=np.zeros_like(xyz)
for j in (4,5,6):np.add.at(F,t[:,j],-cross(t)/3)
print('wet forces and moments',F.sum(0),np.cross(xyz,F).sum(0))
# Axial thrust from pipe ends; distribute flange thrust over washer bearing lands.
# Adjust axial weights to equilibrate the faceted mesh (3 equations).
W=np.zeros(len(F))
for face,area in [(45,-np.pi*12.7**2),(28,np.pi*12.7**2)]:
 u=tri[tri[:,0]==face]
 v=np.abs(cross(u)[:,0])
 for j in [4,5,6]: np.add.at(W,u[:,j],area*v/(3*v.sum()))
lands=[16,18,21,23,30,32,33,34,100,109,113,117]
u=tri[np.isin(tri[:,0],lands)]
for angle in np.radians(np.arange(30,360,60)):
 p0=np.array([89,-30+29*np.cos(angle),29*np.sin(angle)])
 w=np.zeros(len(F))
 for j in [4,5,6]:np.add.at(w,u[:,j],abs(cross(u)[:,0])/3)
 w[np.linalg.norm(xyz-p0,axis=1)>5.05]=0
 assert w.sum()>5
 W+=w*np.pi*7**2/(6*w.sum())
A=np.array([np.ones(len(W)),xyz[:,2],-xyz[:,1]])
res=np.r_[F.sum(0)[0],np.cross(xyz,F).sum(0)[1:]]+A@W
dw=abs(W)*(A.T@np.linalg.solve((A*abs(W))@A.T,res))
print('axial correction fraction',abs(dw).sum()/abs(W).sum())
assert abs(dw).sum()/abs(W).sum()<0.025
F[:,0]+=W-dw
print('residual',F.sum(0),np.cross(xyz,F).sum(0))
assert np.linalg.norm(F.sum(0))<1e-4 and np.linalg.norm(np.cross(xyz,F).sum(0))<0.001
pins=[np.linalg.norm(xyz-p,axis=1).argmin() for p in [(0,16,0),(0,0,16),(0,-16,0)]]
print('datum',xyz[pins])
np.savez(name,xyz=xyz,tet=tet,tri=tri,F=F)
with open(name+'.inp','w') as out:
 out.write('*HEADING\nRevision H / unit pressure 1 MPa / mm N\n*NODE,NSET=ALLN\n')
 for i,p in enumerate(xyz[1:],1):out.write('%d,%.10f,%.10f,%.10f\n'%(i,*p))
 out.write('*ELEMENT,TYPE=C3D10,ELSET=SOLID\n')
 for i,v in enumerate(tet,1):out.write(str(i)+','+','.join(map(str,v))+'\n')
 out.write('*MATERIAL,NAME=PETG\n*ELASTIC\n2000.,0.38\n*SOLID SECTION,ELSET=SOLID,MATERIAL=PETG\n*BOUNDARY\n')
 for i,p in enumerate(pins):out.write(f'{p},1,{3-i}\n')
 out.write('*STEP\n*STATIC\n*CLOAD\n')
 for i,j in zip(*np.where(abs(F)>1.e-10)):out.write(f'{i},{j+1},{F[i,j]:.10e}\n')
 out.write('*NODE FILE\nU\n*EL FILE\nS\n*END STEP\n')
