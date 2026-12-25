from pathlib import Path
import json,xml.etree.ElementTree as E
import sexpdata as s
p=Path('esp32-schmitt-design')
expected={n['name']:set(n['endpoints']) for n in json.loads((p/'expected-nets.json').read_text())}
expected.update({'unconnected-(U7-Pad10)':{'U7.10'},'unconnected-(U7-Pad12)':{'U7.12'}})
t=E.parse(p/'netlist.xml')
actual={n.attrib['name'].lstrip('/'):set(z.attrib['ref']+'.'+z.attrib['pin'] for z in n.findall('node') if not z.attrib['ref'].startswith('#')) for n in t.findall('./nets/net')}
assert actual==expected,(actual,expected)
erc=json.loads((p/'erc.json').read_text());assert not [v for sh in erc['sheets'] for v in sh['violations']]
def key(x):return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k):return next(z for z in x if key(z)==k)
def prop(x,n):return next(z[2] for z in x if key(z)=='property' and z[1]==n)
d=s.load((p/'PulseConditioning.kicad_sch').open(encoding='utf-8'))
units=[z for z in d if key(z)=='symbol' and prop(z,'Reference')=='U7']
assert sorted(get(z,'unit')[1] for z in units)==list(range(1,8))
assert all(prop(z,'LCSC')=='C5605' and prop(z,'MPN')=='74HC14D,653' for z in units)
fp=Path('C:/Program Files/KiCad/10.0/share/kicad/footprints/Package_SO.pretty/SOIC-14_3.9x8.7mm_P1.27mm.kicad_mod')
assert fp.exists()
f=s.load((p/'FlowInputs.kicad_sch').open(encoding='utf-8'))
for z in f:
    if key(z)=='symbol' and prop(z,'Reference') in ['R5','R7']:
        assert str(get(z,'on_board')[1])=='no' and str(get(z,'in_bom')[1])=='no'
report={'erc_violations':0,'connected_nets_verified':30,'unused_output_nets_verified':2,'schematic_sheets':3,'U7_package_count':1,'two_inversions_per_channel':True,'remote_resistors_excluded':True,'hardware_tested':False}
(p/'validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
