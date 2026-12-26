from results import read,np
import vtk,sys,csv
from vtk.util.numpy_support import numpy_to_vtk as arr,vtk_to_numpy as vec,numpy_to_vtkIdTypeArray as ids
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.colors import LinearSegmentedColormap
from matplotlib.tri import Triangulation
from matplotlib.cm import ScalarMappable
from matplotlib.colors import Normalize
cases=[2.5,4.7,7.5,10]
zones={'Divider':[134],'Bypass bend':[136],'Meter bend':[90],'Socket':[46,72,73,132,133,135],'Web':[5,11,14,25],'Washer slots':[137,139,16,18,21,23,30,32,33,34,100,109,113,117]}
with open('cases.csv','w',newline='') as f:
 w=csv.writer(f);w.writerow(['Mesh','Nodes','Elements','Pressure_bar','Peak_VM_MPa','Max_displacement_mm','Max_principal_MPa','Max_print_axis_tension_MPa']+[z+'_VM_MPa' for z in zones])
 for name in sys.argv[1:]:
    xyz,tri,tet,u,s,v=read(name)
    mx=[v[tri[np.isin(tri[:,0],ff),1:]].max() for ff in zones.values()]
    principal=np.linalg.eigvalsh(s[:,[0,3,5,3,1,4,5,4,2]].reshape(-1,3,3))[:,2]
    for bar in cases:
        row=np.array([v.max(),np.linalg.norm(u,axis=1).max(),principal.max(),s[:,0].max(),*mx])*bar/10
        w.writerow([name,len(xyz)-1,len(tet),bar,*row.round(6)])
        if bar==4.7:print(name,row.round(4),xyz[v.argmax()].round(2))
g=vtk.vtkUnstructuredGrid();points=vtk.vtkPoints()
points.SetData(arr(xyz[1:].copy(),deep=True));g.SetPoints(points)
cells=vtk.vtkCellArray()
cells.SetData(10,ids((tet-1).astype(np.int64).ravel(),deep=True))
g.SetCells(vtk.VTK_QUADRATIC_TETRA,cells)
def field(n,a):
 b=arr(a[1:].astype(np.float32),deep=True);b.SetName(n);g.GetPointData().AddArray(b)
for bar in cases:
 field('VM_MPa_'+str(bar)+'bar',v*bar/10)
 field('U_mm_'+str(bar)+'bar',u*bar/10)
field('MaxPrincipal_MPa_4.7bar',principal*.47)
field('PrintAxis_MPa_4.7bar',s[:,0]*.47)
g.GetPointData().SetActiveScalars('VM_MPa_4.7bar')
writer=vtk.vtkXMLUnstructuredGridWriter();writer.SetInputData(g);writer.SetFileName('Revision-H.vtu');assert writer.Write()
def cut(z):
 plane=vtk.vtkPlane();plane.SetOrigin(0,0,z);plane.SetNormal(0,0,1)
 clip=vtk.vtkCutter();clip.SetInputData(g);clip.SetCutFunction(plane);clip.Update()
 o=clip.GetOutput()
 p=vec(o.GetPoints().GetData());m=vec(o.GetPolys().GetConnectivityArray()).reshape(-1,3)
 return Triangulation(p[:,0],p[:,1],m.copy()),vec(o.GetPointData().GetScalars()).copy()
ink='#162f45';accent='#086e76'
fig=plt.figure(figsize=(12,6.6),facecolor='#f5f8fa')
def label(x,y,t,size=11,col=ink,weight='normal'):
 fig.text(x,y,t,fontsize=size,color=col,fontweight=weight)
label(.044,.93,'PUMPOMAT    /    MECH     +     REV H                                      LINEAR STATIC FEM      /      4.7 bar differential',11,accent,'bold')
label(.043,.855,'Pressure stress in the Y body',25,ink,'bold')
cmap=LinearSegmentedColormap.from_list('stress',['#243560','#176997','#11a79e','#82cf98','#f4dd69','#fc8b40','#c42836'])
norm=Normalize(0,np.ceil(v.max()*.47*10)/10)
for pos,z,lim in [([.035,.145,.47,.66],.001,(-68,54)),([.55,.405,.415,.40],9.8,(-5,53))]:
 ax=fig.add_axes(pos)
 t,m=cut(z)
 ax.tripcolor(t,m,shading='gouraud',cmap=cmap,norm=norm)
 ax.set_aspect('equal');ax.set_ylim(*lim);ax.set_xlim(-2,114);ax.axis('off')
 if z<1:
    ax.annotate('Divider',xy=(51.2,-1.6),xytext=(5,-38),arrowprops=dict(arrowstyle='->',color=ink,lw=1.4),color=ink,fontsize=11,weight='bold')
    ax.text(2,35,'Centre plane',color=ink,fontsize=10,weight='bold')
 else:
    ax.text(0,42,'Bypass bend',color=ink,fontsize=11,weight='bold')
    ax.text(0,36,'9.8 mm off centre',color=ink,fontsize=9)
label(.56,.37,'Von Mises stress (MPa)',11,ink,'bold')
fig.colorbar(ScalarMappable(norm=norm,cmap=cmap),cax=fig.add_axes([.56,.302,.38,.03]),orientation='horizontal')
label(.56,.185,'Peak at the divider     %.2f MPa'%(mx[0]*.47),14,accent,'bold')
label(.045,.059,'Undeformed sections   /   Homogeneous PETG   /   Pressure and end thrust only   /   No bolt preload or pressure rating',10)
fig.savefig('Stress-4.7bar.png',dpi=145)
