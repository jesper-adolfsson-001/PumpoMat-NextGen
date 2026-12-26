import numpy as np, sys
def read(name):
 d=np.load(name+'.npz')
 xyz,tri,tet=d['xyz'],d['tri'],d['tet']
 f=open(name+'.frd')
 def values(field,k):
    for s in f:
        if s.startswith(' -4  '+field):break
    a=np.zeros((len(xyz),k))
    cnt=0
    for s in f:
        if s.startswith(' -3'):break
        if s.startswith(' -1'):
            a[int(s[3:13])]=[float(s[j:j+12]) for j in range(13,13+12*k,12)]
            cnt+=1
    assert cnt==len(xyz)-1
    return a
 u=values('DISP',3);s=values('STRESS',6)
 x,y,z,a,b,c=s.T
 vm=np.sqrt(.5*((x-y)**2+(y-z)**2+(z-x)**2)+3*(a*a+b*b+c*c))
 return xyz,tri,tet,u,s,vm
if __name__=='__main__':
 for name in sys.argv[1:]:
    xyz,tri,tet,u,s,v=read(name)
    print(name,len(xyz)-1,len(tet),np.linalg.norm(u,axis=1).max(),np.percentile(v,[95,99,99.9,100]))
    for i in np.argsort(-v)[:1]:print('max',i,xyz[i],s[i])
    zones={}
    for face in np.unique(tri[:,0]):
        ids=tri[tri[:,0]==face,1:].ravel()
        i=ids[v[ids].argmax()]
        zones[int(face)]=(round(float(v[i]),3),xyz[i].round(1).tolist())
    print(sorted(zones.items(),key=lambda r:-r[1][0])[:16])
    print([(i,zones[i]) for i in [46,51,72,73,90,132,133,134,135,136]])
