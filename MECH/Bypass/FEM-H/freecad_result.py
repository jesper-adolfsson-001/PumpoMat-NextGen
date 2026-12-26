import FreeCAD as App,Fem,os
from feminout import importCcxFrdResults
# Linear rescaling of CCX reference fields from 10 to 4.7 bar.
scale=False
with open('detail.frd') as src,open('pressure47.frd','w') as dst:
 for line in src:
    if line.startswith(' -4'):scale=line.split()[1] in ('DISP','STRESS')
    if scale and line.startswith(' -1'):
        line=line[:13]+''.join('%12.5E'%(float(line[i:i+12])*.47) for i in range(13,len(line.strip('\n')),12))+'\n'
    dst.write(line)
import ObjectsFem
analysis=ObjectsFem.makeAnalysis(App.newDocument('RevisionH'))
importCcxFrdResults.importFrd(os.path.abspath('pressure47.frd'),analysis)
doc=App.ActiveDocument
doc.recompute()
for o in doc.Objects:
 print(o.Name,o.TypeId)
 if hasattr(o,'vonMises'):
    print('VM',max(o.vonMises))
    assert abs(max(o.vonMises)-2.208365)<.002
    o.Label='Revision H - 4.7 bar - linear static'
from pathlib import Path
import zipfile,shutil
dest=Path('Stress-4.7bar.FCStd').resolve()
if dest.exists():
    raise FileExistsError(dest)
before=set(dest.parent.glob(dest.name+'.*'))
try:
    doc.saveAs(str(dest))
except PermissionError:
    # Some Windows installations leave a complete archive before final rename.
    tmp,=set(dest.parent.glob(dest.name+'.*'))-before
    with zipfile.ZipFile(tmp) as archive:
        assert archive.testzip() is None and 'Document.xml' in archive.namelist()
    shutil.copyfile(tmp,dest)
App.closeDocument(doc.Name)
check=App.openDocument(str(dest))
assert check.Results_Mesh.FemMesh.VolumeCount==68479 and abs(max(check.Results.vonMises)-2.208365)<.002
