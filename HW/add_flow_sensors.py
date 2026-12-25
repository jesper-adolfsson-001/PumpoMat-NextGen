"""Add the confirmed two-channel flow interface to a staged copy of Test001."""
from pathlib import Path
import copy, hashlib, json, shutil, uuid
import sexpdata as s

ROOT=Path(__file__).resolve().parent
SOURCE=(Path(__file__).resolve().parent / 'Test001')
OUT=ROOT/'esp32-flow-design'
OUT.mkdir(exist_ok=True)
def key(x): return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k): return next(z for z in x if key(z)==k)
def uid(): return str(uuid.uuid4())
def ex(t):return s.loads(t)
def ref(x):return next(z[2] for z in x if key(z)=='property' and z[1]=='Reference')
def save(path,d):path.write_text(s.dumps(d),encoding='utf-8')

for name in ['Test001.kicad_sch','Test001.kicad_pro','WiringModules.kicad_sym','sym-lib-table']:
    shutil.copy2(SOURCE/name,OUT/name)
(OUT/'source-hash.txt').write_text(hashlib.sha256((SOURCE/'Test001.kicad_sch').read_bytes()).hexdigest())
d=s.load((OUT/'Test001.kicad_sch').open())
rootid=get(d,'uuid')[1]
if any(key(x)=='sheet' for x in d):raise RuntimeError('Existing hierarchy requires review')
lib=get(d,'lib_symbols')
u1def=next(x for x in lib[1:] if x[1]=='WiringModules:ESP32_USB')
ulib=s.load((OUT/'WiringModules.kicad_sym').open())
standalone=next(x for x in ulib[1:] if x[1]=='ESP32_USB')
for definition in [u1def,standalone]:
    pins=next(z for z in definition if key(z)=='symbol' and str(z[1]).endswith('_1_1'))
    get(next(z for z in pins if key(z)=='pin' and get(z,'number')[1]=='5V'),'name')[1]='5V / USB'
    p=next(z for z in pins if key(z)=='pin' and get(z,'number')[1]=='25')
    get(p,'number')[1]='16';get(p,'name')[1]='GPIO16'
    for pinno,y in [('25',-2.54),('26',-7.62)]:
        pins.append(ex(f'(pin input line (at -20.32 {y} 0) (length 5.08) (name "GPIO{pinno}" (effects (font (size 1.27 1.27)))) (number "{pinno}" (effects (font (size 1.27 1.27)))))'))
u1=next(x for x in d if key(x)=='symbol' and ref(x)=='U1')
for p in u1:
    if key(p)=='pin' and p[1]=='25':p[1]='16'
for n in ['25','26']:u1.append(ex(f'(pin "{n}" (uuid {uid()}))'))
for x in d:
    if key(x)=='text' and 'GPIO25 HIGH' in x[1]:x[1]=x[1].replace('GPIO25','GPIO16')
    if key(x)=='text' and x[1].startswith('U1: power through'):
        x[1]='U1: 5 V from existing DC/DC or USB (one source). 3.3 V GPIO logic. SD-card socket unused.'

def wire(doc,a,b):
    if a!=b:doc.append(ex(f'(wire (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0) (type default)) (uuid {uid()}))'))
def path(doc,*points):
    for a,b in zip(points,points[1:]):wire(doc,a,b)
def label(doc,n,p,global_=False,rot=0):
    typ='global_label' if global_ else 'label'
    shape='(shape passive)' if global_ else ''
    justification='right' if rot==180 else 'left'
    doc.append(ex(f'({typ} {json.dumps(n)} (at {p[0]} {p[1]} {rot}) {shape} (effects (font (size 1.016 1.016)) (justify {justification})) (uuid {uid()}))'))
def text(doc,t,x,y,size=1.27):doc.append(ex(f'(text {json.dumps(t)} (at {x} {y} 0) (effects (font (size {size} {size})) (justify left bottom)) (uuid {uid()}))'))
def dot(doc,p):doc.append(ex(f'(junction (at {p[0]} {p[1]}) (diameter 0) (color 0 0 0 0) (uuid {uid()}))'))

# Existing local supply labels now also connect across the two sheets.
for net in ['+3V3','GND']:
    oldlabels=[x for x in d if key(x)=='label' and x[1]==net]
    for i,old in enumerate(oldlabels):
        at=get(old,'at')[1:3]
        rightward=False
        for w in [v for v in d if key(v)=='wire']:
            ends=[p[1:3] for p in get(w,'pts')[1:]]
            if list(at) in ends and any(p[1]==at[1] and p[0]>at[0] for p in ends):rightward=True
        d.remove(old);label(d,net,at,True,180 if rightward else 0)
for net,y in [('FLOW_B1',66.04),('FLOW_B10',71.12)]:
    wire(d,(43.18,y),(30.48,y));label(d,net,(30.48,y),True,180)
sheetid=uid();childid=uid()
d.append(ex(f'(sheet (at 223.52 35.56) (size 58.42 22.86) (stroke (width 0.254) (type default)) (fill (color 0 0 0 0)) (uuid {sheetid}) (property "Sheetname" "Flow inputs" (at 223.52 34.29 0) (effects (font (size 1.27 1.27)) (justify left bottom))) (property "Sheetfile" "FlowInputs.kicad_sch" (at 223.52 59.69 0) (effects (font (size 1.27 1.27)) (justify left top))) (instances (project "Test001" (path "/{rootid}" (page "2")))))'))
text(d,'YF-B1  -> GPIO25\nYF-B10 -> GPIO26',227.33,45.72,1.016)
tb=get(d,'title_block');get(tb,'title')[1]='ESP32 - controls, TFT and flow inputs';get(tb,'rev')[1]='B - flow inputs'
for item in tb:
    if key(item)=='comment' and item[1]==2:item[2]='24 V to 5 V conversion is external. Confirm TFT supply before wiring.'

# A logical off-board sensor symbol: no physical connector pin-order claim.
sensor=ex('''(symbol "FlowSensor" (pin_names (offset 1.016)) (pin_numbers hide) (in_bom yes) (on_board no)
 (property "Reference" "U" (at 0 17.78 0) (effects (font (size 1.27 1.27))))
 (property "Value" "Flow sensor" (at 0 15.24 0) (effects (font (size 1.27 1.27))))
 (symbol "FlowSensor_0_1" (rectangle (start -12.7 12.7) (end 12.7 -12.7) (stroke (width 0.254) (type default)) (fill (type background))))
 (symbol "FlowSensor_1_1"
 (pin power_in line (at 17.78 10.16 180) (length 5.08) (name "V+" (effects (font (size 1.27 1.27)))) (number "V+" (effects (font (size 1.27 1.27)))))
 (pin open_collector line (at 17.78 0 180) (length 5.08) (name "SIGNAL" (effects (font (size 1.27 1.27)))) (number "SIG" (effects (font (size 1.27 1.27)))))
 (pin power_in line (at 17.78 -10.16 180) (length 5.08) (name "GND" (effects (font (size 1.27 1.27)))) (number "GND" (effects (font (size 1.27 1.27)))))))''')
ulib.append(sensor);save(OUT/'WiringModules.kicad_sym',ulib)
child=ex(f'(kicad_sch (version 20250114) (generator "eeschema") (uuid {childid}) (paper "A4") (title_block (title "Two flow inputs - confirmed existing wiring") (rev "B") (comment 1 "PC817 + 3.3k pull-ups; no added protection components")) (lib_symbols))')
clib=get(child,'lib_symbols')
def adddef(definition,qualified):
    new=copy.deepcopy(definition);new[1]=qualified;clib.append(new);return new
adddef(sensor,'WiringModules:FlowSensor')
for name in ['Device:R','power:PWR_FLAG']:
    adddef(next(x for x in lib[1:] if x[1]==name),name)
for lname,names in [('Isolator',['PC817']),('Connector_Generic',['Conn_01x02'])]:
    library=s.load(open(Path(r'C:\Program Files\KiCad\10.0\share\kicad\symbols')/(lname+'.kicad_sym'),encoding='utf-8'))
    for name in names:adddef(next(x for x in library[1:] if key(x)=='symbol' and x[1]==name),lname+':'+name)
parts={}
def place(r,libid,x,y,value):
    definition=next(z for z in clib[1:] if z[1]==libid)
    symbol=ex(f'(symbol (lib_id "{libid}") (at {x} {y} 0) (unit 1) (in_bom yes) (on_board yes) (uuid {uid()}))')
    if libid=='WiringModules:FlowSensor':get(symbol,'on_board')[1]=s.Symbol('no')
    if libid=='Device:R':rp=(x+3.81,y-1.27);vp=(x+3.81,y+1.27)
    else:rp=(x-10.16,y-17.78) if libid=='WiringModules:FlowSensor' else (x-5.08,y-8.89);vp=(rp[0],rp[1]+2.54)
    for pname,pvalue,pt in [('Reference',r,rp),('Value',value,vp)]:
        hidden='(hide yes)' if r.startswith('#') and pname=='Reference' else ''
        symbol.append(ex(f'(property "{pname}" {json.dumps(pvalue)} (at {pt[0]} {pt[1]} 0) (effects (font (size 1.27 1.27)) (justify left) {hidden}))'))
    for item in definition:
        if key(item)=='property' and item[1] in ['Footprint','Datasheet']:symbol.append(copy.deepcopy(item))
        if key(item)=='symbol':
            for p in item:
                if key(p)=='pin':symbol.append(ex(f'(pin {json.dumps(str(get(p,"number")[1]))} (uuid {uid()}))'))
    symbol.append(ex(f'(instances (project "Test001" (path "/{rootid}/{sheetid}" (reference "{r}") (unit 1))))'))
    child.append(symbol);parts[r]=symbol
def pin(r,n):
    sym=parts[r];x,y=get(sym,'at')[1:3];definition=next(z for z in clib[1:] if z[1]==get(sym,'lib_id')[1])
    p=next(p for sub in definition if key(sub)=='symbol' for p in sub if key(p)=='pin' and str(get(p,'number')[1])==str(n))
    px,py=get(p,'at')[1:3];return(round(x+px,4),round(y-py,4))
def stub(r,n,dx,dy,name,global_=False):
    a=pin(r,n);b=(round(a[0]+dx,4),round(a[1]+dy,4));wire(child,a,b);label(child,name,b,global_)

text(child,'TWO FLOW SENSORS - EXISTING WORKING INTERFACE',20.32,15.24,1.524)
text(child,'10k resistors are remote, close to each sensor. PC817 receivers and 3.3k pull-ups are on the PCB.',20.32,21.59,1.016)
text(child,'REMOTE SENSOR / CABLE',25.4,33.02)
text(child,'PCB INPUT RECEIVER',132.08,33.02)
for index,(sensorname,gpio,y) in enumerate([('YF-B1','25',63.5),('YF-B10','26',124.46)]):
    sr=f'U{5+index}';op=f'U{3+index}';remote=f'R{5+2*index}';pull=f'R{6+2*index}';net='FLOW_B1' if index==0 else 'FLOW_B10';signal='SENSOR_B1_SIG' if index==0 else 'SENSOR_B10_SIG'
    place(sr,'WiringModules:FlowSensor',45.72,y,sensorname)
    place(op,'Isolator:PC817',147.32,y,'PC817')
    place(remote,'Device:R',88.9,y-15.24,'10k (remote)')
    place(pull,'Device:R',182.88,y-15.24,'3.3k')
    stub(sr,'V+',10.16,0,'+24V_FIELD');stub(sr,'GND',10.16,0,'GND_FIELD')
    stub(remote,'1',0,-5.08,'+24V_FIELD')
    wire(child,pin(remote,'2'),(88.9,y));dot(child,(88.9,y))
    a=pin(sr,'SIG');b=pin(op,1)
    path(child,a,(88.9,y),(119.38,y),(119.38,b[1]),b);label(child,signal,(96.52,y))
    a=pin(op,2);path(child,a,(130.81,a[1]),(130.81,y+15.24));label(child,'GND_FIELD',(130.81,y+15.24))
    stub(pull,1,0,-5.08,'+3V3',True)
    a=pin(op,4);node=(182.88,a[1]);wire(child,a,node);wire(child,pin(pull,2),node);dot(child,node)
    wire(child,node,(208.28,a[1]));label(child,net,(208.28,a[1]),True)
    stub(op,3,0,12.7,'GND',True)
    text(child,f'{sensorname} -> GPIO{gpio} / PCNT',208.28,y+10.16,1.016)
    text(child,'PC817 pins: 1=A, 2=K, 3=E, 4=C',130.81,y+25.4,1.016)

place('J1','Connector_Generic:Conn_01x02',38.1,165.1,'Existing 24V supply')
stub('J1',1,-12.7,0,'+24V_FIELD');stub('J1',2,-12.7,0,'GND_FIELD')
for r,n,x in [('#FLG03','+24V_FIELD',78.74),('#FLG04','GND_FIELD',111.76)]:
    place(r,'power:PWR_FLAG',x,170.18,'PWR_FLAG');label(child,n,(x,170.18))
text(child,'Field and logic returns are named separately here.',20.32,186.69,1.016)
text(child,'Existing DC/DC grounding determines isolation; no isolation claim is made.',20.32,191.77,1.016)
text(child,'Supply conversion is external to these sheets. No transient / reverse protection added.',20.32,196.85,1.016)
save(OUT/'Test001.kicad_sch',d);save(OUT/'FlowInputs.kicad_sch',child)

expected=json.loads((ROOT/'esp32-design/circuit-spec.json').read_text())['nets']
for n in expected:
    n['endpoints']=['U1.16' if p=='U1.25' else p for p in n['endpoints']]
    if n['name']=='+3V3':n['endpoints']+=['R6.1','R8.1']
    if n['name']=='GND':n['endpoints']+=['U3.3','U4.3']
expected += [
 dict(name='FLOW_B1',endpoints=['U1.25','U3.4','R6.2']),
 dict(name='FLOW_B10',endpoints=['U1.26','U4.4','R8.2']),
 dict(name='Flow inputs/+24V_FIELD',endpoints=['J1.1','U5.V+','U6.V+','R5.1','R7.1']),
 dict(name='Flow inputs/GND_FIELD',endpoints=['J1.2','U5.GND','U6.GND','U3.2','U4.2']),
 dict(name='Flow inputs/SENSOR_B1_SIG',endpoints=['U5.SIG','R5.2','U3.1']),
 dict(name='Flow inputs/SENSOR_B10_SIG',endpoints=['U6.SIG','R7.2','U4.1'])]
(OUT/'expected-nets.json').write_text(json.dumps(expected,indent=2))
print('Staged root schematic and FlowInputs child sheet in',OUT)
