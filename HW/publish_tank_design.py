"""Publish the already validated revision with hashes and a dated backup."""
from pathlib import Path
import datetime,hashlib,json,shutil
ROOT=Path(__file__).resolve().parent
STAGE=ROOT/'esp32-tank-design'
TARGET=(Path(__file__).resolve().parent / 'Test001')
hashes=json.loads((STAGE/'source-hashes.json').read_text())
for name,want in hashes.items():
    p=TARGET/name
    got=hashlib.sha256(p.read_bytes()).hexdigest() if p.exists() else None
    assert got==want,f'Project changed since staging: {name}'
report=json.loads((STAGE/'validation.json').read_text())
assert report['erc_violations']==0 and report['scenario_count']==17
newfp='CarrierModules.pretty/EL357N_SOP4_P2.54.kicad_mod'
assert not (TARGET/newfp).exists(),'New footprint unexpectedly exists'
backup=TARGET/('before-tank-controls-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
backup.mkdir()
changed=['FlowInputs.kicad_sch','PulseConditioning.kicad_sch','WiringModules.kicad_sym','Test001.kicad_sch']
for name in changed:shutil.copy2(TARGET/name,backup/name)
new=['TankFloats.kicad_sch','TankPower.kicad_sch','TankLatches.kicad_sch','PumpDriver.kicad_sch','ValveDriver.kicad_sch',newfp,'TANK-CONTROL.md','TANK-BOM.csv','Test001-revF.pdf']
for name in new+changed:
    shutil.copy2(STAGE/name,TARGET/name)
    assert hashlib.sha256((STAGE/name).read_bytes()).digest()==hashlib.sha256((TARGET/name).read_bytes()).digest(),name
result={'backup':str(backup),'published_files':new+changed,'verified_copy':True}
(STAGE/'publish.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
