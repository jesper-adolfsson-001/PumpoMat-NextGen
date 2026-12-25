"""Add a Basic-parts 74HC14 pulse-conditioning sheet to the active project."""
from pathlib import Path
import copy,hashlib,json,shutil,uuid
import sexpdata as s
ROOT=Path(__file__).resolve().parent
SRC=(Path(__file__).resolve().parent / 'Test001')
OUT=ROOT/'esp32-schmitt-design';OUT.mkdir(exist_ok=True)
def key(x):return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k):return next(z for z in x if key(z)==k)
def uid():return str(uuid.uuid4())
def ex(t):return s.loads(t)
def save(n,d):(OUT/n).write_text(s.dumps(d),encoding='utf-8')
names=['Test001.kicad_sch','FlowInputs.kicad_sch','Test001.kicad_pro','WiringModules.kicad_sym','sym-lib-table','fp-lib-table']
hashes={n:hashlib.sha256((SRC/n).read_bytes()).hexdigest() for n in names}
assert not (SRC/'PulseConditioning.kicad_sch').exists(),'Sheet already exists'
hashes['PulseConditioning.kicad_sch']=None
(OUT/'source-hashes.json').write_text(json.dumps(hashes,indent=2))
for n in names:shutil.copy2(SRC/n,OUT/n)
shutil.copytree(SRC/'CarrierModules.pretty',OUT/'CarrierModules.pretty',dirs_exist_ok=True)
root=s.load((OUT/'Test001.kicad_sch').open(encoding='utf-8'))
flow=s.load((OUT/'FlowInputs.kicad_sch').open(encoding='utf-8'))
for z in flow:
    if key(z)=='global_label' and z[1] in ['FLOW_B1','FLOW_B10']:z[1]+='_RAW'
    if key(z)=='text' and z[1].startswith('FLOW_B'):z[1]=z[1].split(' ->')[0]+'_RAW -> Schmitt sheet'
get(get(root,'title_block'),'rev')[1]='E';get(get(flow,'title_block'),'rev')[1]='E'
rid=get(root,'uuid')[1];sid=uid()
root.append(ex(f'(sheet (at 223.52 93.98) (size 58.42 17.78) (stroke (width 0.254) (type default)) (fill (color 0 0 0 0)) (uuid {sid}) (property "Sheetname" "Pulse conditioning" (at 223.52 92.71 0) (effects (font (size 1.27 1.27)) (justify left bottom))) (property "Sheetfile" "PulseConditioning.kicad_sch" (at 223.52 113.03 0) (effects (font (size 1.016 1.016)) (justify left top))) (instances (project "Test001" (path "/{rid}" (page "3")))))'))
root.append(ex(f'(text "3.3 V Schmitt triggers\nU7: two stages per sensor" (at 227.33 101.6 0) (effects (font (size 1.016 1.016)) (justify left)) (uuid {uid()}))'))
d=ex(f'(kicad_sch (version 20250114) (generator "eeschema") (uuid {uid()}) (paper "A4") (title_block (title "Flow pulse conditioning - 3.3 V") (rev "E") (comment 1 "JLCPCB Basic: U7 C5605; C5 C14663")) (lib_symbols))')
lib=get(d,'lib_symbols')
ls=s.load(open(r'C:\Program Files\KiCad\10.0\share\kicad\symbols\74xx.kicad_sym',encoding='utf-8'))
hc=copy.deepcopy(next(z for z in ls if key(z)=='symbol' and z[1]=='74HC14'));hc[1]='74xx:74HC14';lib.append(hc)
cap=copy.deepcopy(next(z for z in get(root,'lib_symbols') if key(z)=='symbol' and z[1]=='Device:C'));lib.append(cap)
positions={}
def place(ref,unit,lid,x,y,value,fields):
    z=ex(f'(symbol (lib_id "{lid}") (at {x} {y} 0) (unit {unit}) (in_bom yes) (on_board yes) (uuid {uid()}))')
    for name,v,xx,yy in [('Reference',ref,x-5.08,y-10.16),('Value',value,x-5.08,y-7.62)]+[(n,v,x,y) for n,v in fields.items()]:
        hide='(hide yes)' if name not in ['Reference','Value'] else ''
        z.append(ex(f'(property "{name}" {json.dumps(v)} (at {xx} {yy} 0) (effects (font (size 1.016 1.016)) (justify left) {hide}))'))
    definition=hc if lid=='74xx:74HC14' else cap
    for sub in definition:
        if key(sub)=='symbol' and int(sub[1].split('_')[-2]) in [0,unit]:
            for p in sub:
                if key(p)=='pin':
                    n=get(p,'number')[1];px,py=get(p,'at')[1:3];positions[ref+'.'+n]=(round(x+px,4),round(y-py,4))
                    z.append(ex(f'(pin "{n}" (uuid {uid()}))'))
    if ref=='U7' and unit==7:
        for a in z:
            if key(a)=='property' and a[1] in ['Reference','Value']:get(a,'at')[1]=x+7.62
    z.append(ex(f'(instances (project "Test001" (path "/{rid}/{sid}" (reference "{ref}") (unit {unit}))))'))
    d.append(z)
def wire(a,b):d.append(ex(f'(wire (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0) (type default)) (uuid {uid()}))'))
def label(n,p,glob=True):
    typ='global_label' if glob else 'label';shape='(shape passive)' if glob else ''
    d.append(ex(f'({typ} "{n}" (at {p[0]} {p[1]} 0) {shape} (effects (font (size 1.016 1.016)) (justify left)) (uuid {uid()}))'))
def stub(pin,net,dx=0,dy=0,glob=True):
    a=positions[pin];b=(round(a[0]+dx,4),round(a[1]+dy,4));wire(a,b);label(net,b,glob)
def text(t,x,y,size=1.27):d.append(ex(f'(text {json.dumps(t)} (at {x} {y} 0) (effects (font (size {size} {size})) (justify left bottom)) (uuid {uid()}))'))
fields={'Footprint':'Package_SO:SOIC-14_3.9x8.7mm_P1.27mm','Manufacturer':'Nexperia','MPN':'74HC14D,653','LCSC':'C5605','JLCPCB Class':'Basic (checked 2026-09-12)','Datasheet':'https://assets.nexperia.com/documents/data-sheet/74HC_HCT14.pdf'}
for unit,x,y in [(1,91.44,50.8),(2,157.48,50.8),(3,91.44,88.9),(4,157.48,88.9),(5,60.96,134.62),(6,111.76,134.62),(7,203.2,134.62)]:place('U7',unit,'74xx:74HC14',x,y,'74HC14D',fields)
place('C5',1,'Device:C',248.92,134.62,'100nF',{'Footprint':'Capacitor_SMD:C_0603_1608Metric','Manufacturer':'YAGEO','MPN':'CC0603KRX7R9BB104','LCSC':'C14663','JLCPCB Class':'Basic (checked 2026-09-12)'})
for raw,inp,midout,midin,out,clean in [('FLOW_B1_RAW','1','2','3','4','FLOW_B1'),('FLOW_B10_RAW','5','6','9','8','FLOW_B10')]:
    stub('U7.'+inp,raw,-30.48)
    wire(positions['U7.'+midout],positions['U7.'+midin]);label(clean+'_INV',positions['U7.'+midout],False)
    stub('U7.'+out,clean,35.56)
for n in ['11','13']:stub('U7.'+n,'GND',-10.16)
for n in ['10','12']:
    p=positions['U7.'+n];d.append(ex(f'(no_connect (at {p[0]} {p[1]}) (uuid {uid()}))'))
stub('U7.14','+3V3',0,-5.08);stub('U7.7','GND',0,5.08)
stub('C5.1','+3V3',0,-7.62);stub('C5.2','GND',0,7.62)
text('FLOW PULSE CONDITIONING',20.32,15.24,1.524)
text('One 74HC14 at 3.3 V; two inverter stages per channel preserve the existing polarity.',20.32,24.13)
text('From optocoupler collectors',20.32,36.83,1.016)
text('To ESP32 GPIO25 / GPIO26',193.04,36.83,1.016)
text('Unused gates: inputs tied LOW, outputs unconnected.',20.32,113.03,1.016)
text('Power and local bypass',185.42,109.22,1.016)
text('C5: place directly beside U7 pins 14 and 7.',182.88,161.29,1.016)
text('All U7 units are one SOIC-14 IC. Use 74HC14, not 74HCT14, on this 3.3 V rail.',20.32,175.26,1.016)
text('Schmitt hysteresis cleans edges. Field protection and firmware filtering still apply.',20.32,181.61,1.016)
text('Verify optocoupler LOW/HIGH margin and pulse timing on the prototype.',20.32,187.96,1.016)
save('Test001.kicad_sch',root);save('FlowInputs.kicad_sch',flow);save('PulseConditioning.kicad_sch',d)
expected=json.loads((ROOT/'esp32-protected-design/expected-nets.json').read_text())
for n in expected:
    if n['name']=='FLOW_B1':n['endpoints']=['U1.25','U7.4']
    if n['name']=='FLOW_B10':n['endpoints']=['U1.26','U7.8']
    if n['name']=='+3V3':n['endpoints']+=['U7.14','C5.1']
    if n['name']=='GND':n['endpoints']+=['U7.7','U7.11','U7.13','C5.2']
expected += [dict(name='FLOW_B1_RAW',endpoints=['U3.4','R6.2','U7.1']),dict(name='FLOW_B10_RAW',endpoints=['U4.4','R8.2','U7.5']),dict(name='Pulse conditioning/FLOW_B1_INV',endpoints=['U7.2','U7.3']),dict(name='Pulse conditioning/FLOW_B10_INV',endpoints=['U7.6','U7.9'])]
(OUT/'expected-nets.json').write_text(json.dumps(expected,indent=2))
print('Staged revision E: U7 74HC14D and C5 100nF; all seven IC units placed.')
