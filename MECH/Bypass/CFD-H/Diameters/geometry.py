"""Use the H water macro with only the meter throat size varied, in isolated folders."""
import FreeCAD,sys
from pathlib import Path
here=Path(__file__).resolve().parent
macro=here.parent/'Water.FCMacro'
width=int(sys.argv[1])
assert width in range(14,19)
folder=here.parents[2]/'tmp/CFD-H/diameters'/str(width)
folder.mkdir(parents=True,exist_ok=True)
s=macro.read_text().replace('folder=Path(__file__).resolve().parent','folder=output')
s=s.replace("folder.parent/'MakeBypass300H.FCMacro'","generator")
s=s.replace('exec(source[:source.index',"""source=source.replace('33.249, 13, 14','33.249, 13, '+str(width))
exec(source[:source.index""")
s=s.replace('a=face+gasket','assert branch_id==width\na=face+gasket')
s=s.replace('H water volume - open 25 mm meter',f'H study - {width} mm branch - 25 mm meter')
exec(compile(s,str(macro),'exec'),dict(output=folder,generator=here.parent.parent/'MakeBypass300H.FCMacro',width=width))
