from ctypes import *
import os,sys,pathlib
b=pathlib.Path(sys.executable).parent
dll=os.add_dll_directory(str(b))
g=CDLL(str(b/'gmsh.dll'))
err=c_int()
def call(name,*args):
    getattr(g,'gmsh'+name)(*args,byref(err))
    if err.value: raise RuntimeError(name)
name,h=sys.argv[1:3]
geo=f'''SetFactory("OpenCASCADE");
Merge "y.brep";
Mesh.MeshSizeMax={h};
Mesh.MeshSizeMin=0.45;
Mesh.MeshSizeFromCurvature=0;
Mesh.MeshSizeExtendFromBoundary=0;
Mesh.ElementOrder=2;
Mesh.SecondOrderLinear=1;
Mesh.MshFileVersion=2.2;
Mesh.Algorithm3D=1;
Mesh.Optimize=1;
Mesh.OptimizeThreshold=0.35;
'''
if name in ('local','detail'):
    r=0.95 if name=='local' else 0.65
    for i,(x,y,z,rad) in enumerate([(51,-1.6,0,7),(89,-5.6,21.3,4),(89,-5.6,-21.3,4),(87,19.8,0,4)],1):
        geo+=f'''Field[{i}]=Ball;
Field[{i}].XCenter={x};
Field[{i}].YCenter={y};
Field[{i}].ZCenter={z};
Field[{i}].Radius={rad};
Field[{i}].Thickness=4;
Field[{i}].VIn={r};
Field[{i}].VOut={h};
'''
    geo+='Field[5]=Min; Field[5].FieldsList={1,2,3,4}; Background Field=5;\n'
pathlib.Path(name+'.geo').write_text(geo)
call('Initialize',0,None,0,0)
call('Open',(name+'.geo').encode())
call('ModelMeshGenerate',3)
call('Write',(name+'.msh').encode())
call('Finalize')
