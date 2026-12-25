"""Stage two protected flow inputs, retaining remote wiring and project metadata."""
from pathlib import Path
import copy, hashlib, json, math, shutil, uuid
import sexpdata as s
ROOT=Path(__file__).resolve().parent
SRC=(Path(__file__).resolve().parent / 'Test001')
OUT=ROOT/'esp32-protected-design';OUT.mkdir(exist_ok=True)
def key(x):return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k):return next(z for z in x if key(z)==k)
def prop(x,n):return next(z for z in x if key(z)=='property' and z[1]==n)
def uid():return str(uuid.uuid4())
def ex(t):return s.loads(t)
def save(p,x):p.write_text(s.dumps(x),encoding='utf-8')
def field(x,n,v):
    p=next((z for z in x if key(z)=='property' and z[1]==n),None)
    if p is not None:p[2]=v
    else:
        p=copy.deepcopy(prop(x,'Value'));p[1:3]=[n,v];get(p,'effects').append(ex('(hide yes)'));x.append(p)
names=['Test001.kicad_sch','FlowInputs.kicad_sch','Test001.kicad_pro','WiringModules.kicad_sym','sym-lib-table','fp-lib-table']
hashes={n:hashlib.sha256((SRC/n).read_bytes()).hexdigest() for n in names}
for n in names:shutil.copy2(SRC/n,OUT/n)
shutil.copytree(SRC/'CarrierModules.pretty',OUT/'CarrierModules.pretty',dirs_exist_ok=True)
(OUT/'source-hashes.json').write_text(json.dumps(hashes,indent=2))
root=s.load((OUT/'Test001.kicad_sch').open(encoding='utf-8'))
d=s.load((OUT/'FlowInputs.kicad_sch').open(encoding='utf-8'));lib=get(d,'lib_symbols')
parts={prop(z,'Reference')[2]:z for z in d if key(z)=='symbol'}
assert not any(r in parts for r in ['R9','D2']),'Already has protection; review before rerun'
library=s.load(open(r'C:\Program Files\KiCad\10.0\share\kicad\symbols\Device.kicad_sym',encoding='utf-8'))
diode=copy.deepcopy(next(z for z in library if key(z)=='symbol' and z[1]=='D'));diode[1]='Device:D';lib.append(diode)
instancepath=get(get(get(parts['R6'],'instances'),'project'),'path')[1]
def place(r,lid,x,y,value,rot=0):
    if r in parts:
        z=parts[r];get(z,'at')[1:]=[x,y,rot]
    else:
        z=ex(f'(symbol (lib_id "{lid}") (at {x} {y} {rot}) (unit 1) (in_bom yes) (on_board yes) (uuid {uid()}))')
        for name,v in [('Reference',r),('Value',value)]:z.append(ex(f'(property "{name}" {json.dumps(v)} (at {x} {y} 0) (effects (font (size 1.016 1.016)) (justify left)))'))
        z.append(ex(f'(instances (project "Test001" (path "{instancepath}" (reference "{r}") (unit 1))))'))
        definition=next(a for a in lib if key(a)=='symbol' and a[1]==lid)
        for sub in definition:
            if key(sub)=='symbol':
                for p in sub:
                    if key(p)=='pin':z.append(ex(f'(pin "{get(p,"number")[1]}" (uuid {uid()}))'))
        d.append(z);parts[r]=z
    field(z,'Value',value)
    if lid=='Device:R' and rot:rp=(x-2.54,y-6.35);vp=(x-2.54,y-3.81)
    elif lid=='Device:D':rp=(x+12.7,y-1.27);vp=(x+12.7,y+1.27)
    elif lid=='Device:R':rp=(x+3.81,y-1.27);vp=(x+3.81,y+1.27)
    else:rp=(x-5.08,y-10.16);vp=(x-5.08,y-7.62)
    if lid=='WiringModules:FlowSensor':rp=(x-10.16,y-17.78);vp=(x-10.16,y-15.24)
    for name,pos in [('Reference',rp),('Value',vp)]:get(prop(z,name),'at')[1:]=[*pos,rot]
    return z
def pin(r,n):
    z=parts[r];x,y,a=get(z,'at')[1:];c=math.cos(math.radians(a));t=math.sin(math.radians(a))
    definition=next(v for v in lib if key(v)=='symbol' and v[1]==get(z,'lib_id')[1])
    p=next(p for sub in definition if key(sub)=='symbol' for p in sub if key(p)=='pin' and str(get(p,'number')[1])==str(n))
    px,py=get(p,'at')[1:3];return(round(x+px*c-py*t,4),round(y-px*t-py*c,4))
def wire(a,b):
    if a!=b:d.append(ex(f'(wire (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0) (type default)) (uuid {uid()}))'))
def label(n,p,glob=False):
    typ='global_label' if glob else 'label';shape='(shape passive)' if glob else ''
    d.append(ex(f'({typ} "{n}" (at {p[0]} {p[1]} 0) {shape} (effects (font (size 1.016 1.016)) (justify left)) (uuid {uid()}))'))
def stub(r,n,dx,dy,net,glob=False):
    p=pin(r,n);q=(round(p[0]+dx,4),round(p[1]+dy,4));wire(p,q);label(net,q,glob)
def text(t,x,y,size=1.016):d.append(ex(f'(text {json.dumps(t)} (at {x} {y} 0) (effects (font (size {size} {size})) (justify left bottom)) (uuid {uid()}))'))
def dot(p):d.append(ex(f'(junction (at {p[0]} {p[1]}) (diameter 0) (color 0 0 0 0) (uuid {uid()}))'))
def source(z,mpn,code,foot,manufacturer):
    for n,v in [('MPN',mpn),('LCSC',code),('Footprint',foot),('Manufacturer',manufacturer),('JLCPCB Class','Basic (checked 2026-09-12)')]:field(z,n,v)

d[:]=[z for z in d if key(z) not in ['wire','label','global_label','text','junction']]
text('TWO FLOW INPUTS - CURRENT LIMITING AND REVERSE PROTECTION',15.24,15.24,1.524)
text('Remote 10k pull-ups stay at the sensors. All added parts are on the PCB.',15.24,21.59)
text('REMOTE SENSOR / CABLE',20.32,33.02)
text('PCB: 3 x 1k SERIES + REVERSE DIODE',104.14,33.02)
expected=json.loads((ROOT/'esp32-flow-design/expected-nets.json').read_text())
for i,y in enumerate([60.96,121.92]):
    sr=f'U{5+i}';op=f'U{3+i}';remote=f'R{5+2*i}';pull=f'R{6+2*i}'
    rs=[f'R{9+3*i+j}' for j in range(3)];dr=f'D{2+i}'
    suffix='B1' if i==0 else 'B10';net='FLOW_'+suffix;sig='SENSOR_'+suffix+'_SIG';anode='OPTO_'+suffix+'_A'
    place(sr,'WiringModules:FlowSensor',35.56,y,'YF-'+suffix)
    place(remote,'Device:R',76.2,y-15.24,'10k REMOTE')
    field(parts[remote],'Assembly','REMOTE - excluded from PCB and BOM')
    place(op,'Isolator:PC817',185.42,y,'PC817')
    z=place(pull,'Device:R',236.22,y-15.24,'10k')
    z[:]=[a for a in z if not(key(a)=='property' and a[1] in ['Candidate MPN','Candidate LCSC','Sourcing status'])]
    source(z,'0603WAF1002T5E','C25804','Resistor_SMD:R_0603_1608Metric','UNI-ROYAL')
    for r,x in zip(rs,[106.68,124.46,142.24]):
        z=place(r,'Device:R',x,y,'1k / 0.25W',90)
        source(z,'1206W4F1001T5E','C4410','Resistor_SMD:R_1206_3216Metric','UNI-ROYAL')
    z=place(dr,'Device:D',165.1,y+12.7,'1N4148WS',270)
    source(z,'1N4148WS','C2128','Diode_SMD:D_SOD-323','Jiangsu Changjing Electronics Technology Co., Ltd.')
    field(z,'Protection','Cathode pin 1 to optocoupler anode; anode pin 2 to field return')
    stub(sr,'V+',10.16,0,'+24V_FIELD');stub(sr,'GND',10.16,0,'GND_FIELD')
    stub(remote,1,0,-5.08,'+24V_FIELD')
    p=(76.2,y);wire(pin(sr,'SIG'),p);wire(pin(remote,2),p);wire(p,pin(rs[0],1));dot(p);label(sig,(81.28,y))
    for a,b in zip(rs,rs[1:]):wire(pin(a,2),pin(b,1))
    for j,r in enumerate(rs[:-1]):label('LIMIT_'+suffix+'_'+str(j+1),pin(r,2))
    p=(165.1,y);wire(pin(rs[-1],2),p);wire(p,pin(dr,1));dot(p)
    a=pin(op,1);wire(p,(165.1,a[1]));wire((165.1,a[1]),a);label(anode,(165.1,a[1]))
    stub(dr,2,0,5.08,'GND_FIELD');stub(op,2,0,20.32,'GND_FIELD')
    stub(pull,1,0,-5.08,'+3V3',True)
    p=(236.22,pin(op,4)[1]);wire(pin(op,4),p);wire(pin(pull,2),p);dot(p);wire(p,(264.16,p[1]));label(net,(264.16,p[1]),True)
    stub(op,3,0,17.78,'GND',True)
    text(net+' -> GPIO'+str(25+i),231.14,y+12.7)
    text('D'+str(2+i)+': reverse clamp; band towards opto pin 1',104.14,y+34.29)
    for n in expected:
        if n['name']=='Flow inputs/'+sig:n['endpoints']=[sr+'.SIG',remote+'.2',rs[0]+'.1']
        if n['name']=='Flow inputs/GND_FIELD':n['endpoints'].append(dr+'.2')
    expected.extend([{'name':'Flow inputs/LIMIT_'+suffix+'_'+str(j+1),'endpoints':[rs[j]+'.2',rs[j+1]+'.1']} for j in range(2)])
    expected.append({'name':'Flow inputs/'+anode,'endpoints':[rs[-1]+'.2',op+'.1',dr+'.1']})

place('J1','Connector_Generic:Conn_01x02',38.1,170.18,'Existing 24V supply')
stub('J1',1,-12.7,0,'+24V_FIELD');stub('J1',2,-12.7,0,'GND_FIELD')
for r,net,x in [('#FLG03','+24V_FIELD',78.74),('#FLG04','GND_FIELD',111.76)]:
    z=place(r,'power:PWR_FLAG',x,172.72,'PWR_FLAG');label(net,(x,172.72))
    get(next(a for a in z if key(a)=='property' and a[1]=='Value'),'effects').append(ex('(hide yes)'))
text('24 V nominal; calculations cover signal faults to +/-30 V, not a surge qualification.',15.24,181.61)
text('R6/R8 are now 10k PCB pull-ups to reduce optocoupler load. R5/R7 remain remote.',15.24,185.42)
text('Field/logic grounding follows existing DC/DC. No galvanic-isolation claim.',15.24,189.23)
text('Verify low-current PC817 switching and pulse timing on the assembled prototype.',15.24,193.04)
get(get(d,'title_block'),'title')[1]='Protected flow inputs'
get(get(d,'title_block'),'rev')[1]='D'
for z in get(d,'title_block'):
    if key(z)=='comment':z[2]='JLCPCB Basic: C4410 resistors; C2128 reverse diodes; C25804 pull-ups'
get(get(root,'title_block'),'rev')[1]='D'
save(OUT/'FlowInputs.kicad_sch',d);save(OUT/'Test001.kicad_sch',root)
(OUT/'expected-nets.json').write_text(json.dumps(expected,indent=2))
print('Staged revision D: 6 series resistors, 2 reverse diodes, 2 changed output pull-ups.')
