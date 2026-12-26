import FreeCAD as App,Part,os
d=App.openDocument(os.path.abspath('../Bypass-300-H.FCStd'))
s=d.Objects[0].Shape
assert s.isValid() and len(s.Solids)==1
print(d.Objects[0].Label,s.Volume)
s.exportBrep('y.brep')
for i,f in enumerate(s.Faces,1):
 b=f.optimalBoundingBox()
 print(i,type(f.Surface).__name__[:4],*[round(x,2) for x in (f.Area,b.XMin,b.XMax,b.YMin,b.YMax,b.ZMin,b.ZMax)])
