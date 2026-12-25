"""Stage revision F without altering the open KiCad project. Native schematic edits."""
from pathlib import Path
import copy, hashlib, json, math, shutil, uuid
import sexpdata as s
ROOT=Path(__file__).resolve().parent
SRC=(Path(__file__).resolve().parent / 'Test001')
OUT=ROOT/'esp32-tank-design'; OUT.mkdir(exist_ok=True)
LIB=Path(r'C:\Program Files\KiCad\10.0\share\kicad\symbols')
def key(x): return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k): return next(z for z in x if key(z)==k)
def uid(): return str(uuid.uuid4())
def ex(x): return s.loads(x)
def prop(x,n): return next(z for z in x if key(z)=='property' and z[1]==n)
def save(n,d): (OUT/n).write_text(s.dumps(d),encoding='utf8')
names=['Test001.kicad_sch','FlowInputs.kicad_sch','PulseConditioning.kicad_sch','WiringModules.kicad_sym','Test001.kicad_pro','sym-lib-table','fp-lib-table']
newnames=['TankFloats.kicad_sch','TankPower.kicad_sch','TankLatches.kicad_sch','PumpDriver.kicad_sch','ValveDriver.kicad_sch']
assert not any((SRC/n).exists() for n in newnames)
hashes={n:hashlib.sha256((SRC/n).read_bytes()).hexdigest() for n in names}
hashes.update({n:None for n in newnames})
(OUT/'source-hashes.json').write_text(json.dumps(hashes,indent=2))
for n in names: shutil.copy2(SRC/n,OUT/n)
shutil.copytree(SRC/'CarrierModules.pretty',OUT/'CarrierModules.pretty',dirs_exist_ok=True)
docs={n:s.load((OUT/n).open(encoding='utf8')) for n in names if n.endswith(('.kicad_sch','.kicad_sym'))}
root=docs['Test001.kicad_sch']; rid=get(root,'uuid')[1]
get(root,'paper')[1]='A3'
for n,d in docs.items():
    if n.endswith('.kicad_sch'): get(get(d,'title_block'),'rev')[1]='F'
cache={}; expected={}; components={}; positions={}
def definition(lid):
    if lid in cache:return copy.deepcopy(cache[lid])
    fn,n=lid.split(':'); data=s.load((LIB/(fn+'.kicad_sym')).open(encoding='utf8'))
    z=copy.deepcopy(next(z for z in data if key(z)=='symbol' and z[1]==n))
    ext=next((t for t in z if key(t)=='extends'),None)
    if ext:
        parent=definition(fn+':'+ext[1]); parent[1]=lid
        for t in parent:
            if key(t)=='symbol':t[1]=n+'_'+t[1].split('_')[-2]+'_'+t[1].split('_')[-1]
        for t in z:
            if key(t)=='property':
                parent[:]=[v for v in parent if not(key(v)=='property' and v[1]==t[1])];parent.append(t)
        z=parent
    z[1]=lid;cache[lid]=z;return copy.deepcopy(z)
def fields(mpn,lcsc,fp,mfr,cls='Extended'):
    return {'MPN':mpn,'LCSC':lcsc,'Footprint':fp,'Manufacturer':mfr,'JLCPCB Class':cls,'Sourcing note':'Recheck stock and assembly classification before order'}
SO='Package_SO:SOIC-14_3.9x8.7mm_P1.27mm'
parts={
 'R1k':fields('1206W4F1001T5E','C4410','Resistor_SMD:R_1206_3216Metric','UNI-ROYAL','Basic'),
 'R10k':fields('0603WAF1002T5E','C25804','Resistor_SMD:R_0603_1608Metric','UNI-ROYAL','Basic'),
 'R75k':fields('0603WAF7502T5E','C23242','Resistor_SMD:R_0603_1608Metric','UNI-ROYAL','Basic'),
 'R220':fields('0603WAF2200T5E','C22962','Resistor_SMD:R_0603_1608Metric','UNI-ROYAL','Basic'),
 'C':fields('CC0603KRX7R9BB104','C14663','Capacitor_SMD:C_0603_1608Metric','YAGEO','Basic'),
 'D':fields('1N4148WS','C2128','Diode_SMD:D_SOD-323','JSCJ','Basic'),
 'opto':fields('EL357N(C)(TA)-VG','C108648','CarrierModules:EL357N_SOP4_P2.54','Everlight'),
 'NPN':fields('MMBT5551(RANGE:200-300)','C2145','Package_TO_SOT_SMD:SOT-23','JSCJ','Basic'),
 'MOS':fields('IRFR120NTRPBF','C3008','Package_TO_SOT_SMD:TO-252-2','Infineon'),
 'Z12':fields('BZT52C12','C43491','Diode_SMD:D_SOD-123','JSCJ'),
 'TVS':fields('SMAJ12A','C908766','Diode_SMD:D_SMA','GOODWORK'),
 'rect':fields('SS110','C2482','Diode_SMD:D_SMA','MDD'),
 'HC14':fields('74HC14D,653','C5605',SO,'Nexperia','Basic'),
 'HC74':fields('74HC74D,653','C27597',SO,'Nexperia'),
 'HC08':fields('74HC08D,653','C5593',SO,'Nexperia'),
 'supervisor':fields('TLV803SDBZR','C132016','Package_TO_SOT_SMD:SOT-23','Texas Instruments'),
 'TL431':fields('TL431AIDBZR','C23892','Package_TO_SOT_SMD:SOT-23','Texas Instruments'),
}
# Everlight DPC-0000014 rev 9 p7 recommended land: 1.5 x 0.6 mm pads,
# 4.85 mm inner gap, 7.85 mm outer span, 2.54 mm pitch. Top view pin 1 upper left.
fp='(footprint "EL357N_SOP4_P2.54" (version 20240108) (generator "pcbnew") (layer "F.Cu") (attr smd) (fp_rect (start -2.2 -2.05) (end 2.2 2.05) (stroke (width 0.1) (type default)) (fill none) (layer "F.Fab")) (fp_rect (start -4.2 -2.5) (end 4.2 2.5) (stroke (width 0.05) (type default)) (fill none) (layer "F.CrtYd")) (fp_line (start -2.2 -2.3) (end 2.2 -2.3) (stroke (width 0.12) (type default)) (layer "F.SilkS")) (fp_circle (center -3.175 -2.35) (end -3.025 -2.35) (stroke (width 0.12) (type default)) (fill none) (layer "F.SilkS"))'
for pin,x,y in [(1,-3.175,-1.27),(2,-3.175,1.27),(3,3.175,1.27),(4,3.175,-1.27)]:fp+=f'(pad "{pin}" smd roundrect (at {x} {y}) (size 1.5 0.6) (layers "F.Cu" "F.Paste" "F.Mask") (roundrect_rratio 0.2))'
(OUT/'CarrierModules.pretty/EL357N_SOP4_P2.54.kicad_mod').write_text(fp+')')

class Sheet:
    def __init__(self,name,title,page):
        self.name=name;self.sid=uid();self.d=ex(f'(kicad_sch (version 20250114) (generator "eeschema") (uuid {uid()}) (paper "A3") (title_block (title {json.dumps(title)}) (rev "F") (comment 1 "24 V tank control; prototype verification required")) (lib_symbols))')
        docs[name]=self.d;self.pos={};self.pins={};self.used=set()
        x=307.34;y=35.56+(page-4)*40.64
        root.append(ex(f'(sheet (at {x} {y}) (size 88.9 22.86) (stroke (width 0.254) (type default)) (fill (color 0 0 0 0)) (uuid {self.sid}) (property "Sheetname" {json.dumps(title)} (at {x} {y-1.27} 0) (effects (font (size 1.27 1.27)) (justify left bottom))) (property "Sheetfile" "{name}" (at {x} {y+24.13} 0) (effects (font (size 1.016 1.016)) (justify left top))) (instances (project "Test001" (path "/{rid}" (page "{page}")))))'))
        self.text(title.upper(),20.32,15.24,1.8)
    def text(self,t,x,y,size=1.27):self.d.append(ex(f'(text {json.dumps(t)} (at {x} {y} 0) (effects (font (size {size} {size})) (justify left bottom)) (uuid {uid()}))'))
    def wire(self,a,b):
        if a==b:return
        self.d.append(ex(f'(wire (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0) (type default)) (uuid {uid()}))'))
    def label(self,n,p,a=0):
        justify='right' if a in [180,270] else 'left'
        self.d.append(ex(f'(global_label "{n}" (shape passive) (at {p[0]} {p[1]} {a}) (effects (font (size 1.016 1.016)) (justify {justify})) (uuid {uid()}))'))
    def place(self,ref,lid,x,y,val,part=None,unit=1,angle=0):
        x=round(round(x/1.27)*1.27,4);y=round(round(y/1.27)*1.27,4)
        lib=get(self.d,'lib_symbols');de=definition(lid)
        if not any(key(z)=='symbol' and z[1]==lid for z in lib):lib.append(de)
        fs=copy.deepcopy(parts[part] if isinstance(part,str) else part or {})
        # All passives/IC fields placed above the body to avoid pin stubs.
        top=18 if lid.startswith('74xx:') else 13
        z=ex(f'(symbol (lib_id "{lid}") (at {x} {y} {angle}) (unit {unit}) (in_bom yes) (on_board yes) (uuid {uid()}))')
        for n,v,yy in [('Reference',ref,y-top),('Value',val,y-top+2.54)]+[(n,v,y) for n,v in fs.items()]:
            hide='' if n in ['Reference','Value'] else '(hide yes)'
            z.append(ex(f'(property "{n}" {json.dumps(v)} (at {x+5.08} {yy} {angle}) (effects (font (size 1.016 1.016)) (justify left) {hide}))'))
        for sub in de:
            if key(sub)!='symbol':continue
            u,style=map(int,sub[1].split('_')[-2:])
            if u not in [0,unit] or style not in [0,1]:continue
            for p in sub:
                if key(p)!='pin':continue
                n=get(p,'number')[1];px,py,pa=get(p,'at')[1:];a=math.radians(angle)
                pos=(round(x+px*math.cos(a)-py*math.sin(a),4),round(y-px*math.sin(a)-py*math.cos(a),4))
                self.pos[ref+'.'+n]=pos; self.pins[ref+'.'+n]=(pa+angle)%360
                z.append(ex(f'(pin "{n}" (uuid {uid()}))'))
        z.append(ex(f'(instances (project "Test001" (path "/{rid}/{self.sid}" (reference "{ref}") (unit {unit}))))'))
        self.d.append(z);components[ref]={'value':val,**fs};return z
    def net(self,endpoint,net,length=7.62):
        p=self.pos[endpoint];a=self.pins[endpoint];r=math.radians(a)
        q=(round(p[0]-length*math.cos(r),4),round(p[1]+length*math.sin(r),4))
        self.wire(p,q);self.label(net,q,(a+180)%360);expected.setdefault(net,set()).add(endpoint);self.used.add(endpoint)
    def nc(self,endpoint):
        p=self.pos[endpoint];self.d.append(ex(f'(no_connect (at {p[0]} {p[1]}) (uuid {uid()}))'));self.used.add(endpoint)
    def connect(self,ref,nets):
        for pin,net in nets.items():self.net(ref+'.'+str(pin),net)
    def res(self,ref,val,x,y,n1,n2):
        self.place(ref,'Device:R',x,y,val,'R'+val);self.connect(ref,{1:n1,2:n2})
    def cap(self,ref,x,y,n1,n2):
        self.place(ref,'Device:C',x,y,'100nF','C');self.connect(ref,{1:n1,2:n2})
    def diode(self,ref,x,y,cathode,anode,part='D'):
        lid='Device:D_Zener' if part in ['Z12','TVS'] else 'Device:D'
        self.place(ref,lid,x,y,parts[part]['MPN'],part,angle=270);self.connect(ref,{1:cathode,2:anode})

# Custom native definitions for generic optocoupler and exact supervisor pinout.
op=definition('Isolator:PC817');op[1]='WiringModules:EL357N'
for v in op:
    if key(v)=='symbol':v[1]=v[1].replace('PC817','EL357N')
for n,val in [('Value','EL357N(C)(TA)-VG'),('Footprint',parts['opto']['Footprint']),('Datasheet','https://www.everlighteurope.com/custom/files/datasheets/DPC-0000014.pdf'),('Description','80 V phototransistor optocoupler; C CTR bin; SOP4')]:prop(op,n)[2]=val
cache['WiringModules:EL357N']=op
sup=ex('(symbol "WiringModules:TLV803S" (pin_names (offset 0.5)) (in_bom yes) (on_board yes) (property "Reference" "U" (at 0 7.62 0) (effects (font (size 1.27 1.27)))) (property "Value" "TLV803S" (at 0 5.08 0) (effects (font (size 1.27 1.27)))) (symbol "TLV803S_0_1" (rectangle (start -5.08 3.81) (end 5.08 -3.81) (stroke (width 0.254) (type default)) (fill (type background)))) (symbol "TLV803S_1_1"))')
for n,name,typ,x,y,a in [('1','GND','power_in',0,-7.62,90),('2','~{RESET}','open_collector',10.16,0,180),('3','VDD','power_in',0,7.62,270)]:
    get(sup,'symbol') if False else None
    sup[-1].append(ex(f'(pin {typ} line (at {x} {y} {a}) (length 3.81) (name "{name}" (effects (font (size 1.016 1.016)))) (number "{n}" (effects (font (size 1.016 1.016)))))'))
cache['WiringModules:TLV803S']=sup
# HC08 uses the pin-compatible standard quad-AND symbol geometry.
anddef=definition('74xx:74LS08');anddef[1]='WiringModules:74HC08'
for v in anddef:
    if key(v)=='symbol':v[1]=v[1].replace('74LS08','74HC08')
prop(anddef,'Value')[2]='74HC08';prop(anddef,'Datasheet')[2]='https://assets.nexperia.com/documents/data-sheet/74HC_HCT08.pdf'
cache['WiringModules:74HC08']=anddef
for lid in ['WiringModules:EL357N','WiringModules:TLV803S','WiringModules:74HC08']:
    z=copy.deepcopy(cache[lid]);z[1]=lid.split(':')[1];docs['WiringModules.kicad_sym'].append(z)

# ESP32 GPIO connections; preserve previous pins and wiring.
u1=next(z for z in root if key(z)=='symbol' and prop(z,'Reference')[2]=='U1')
mapping=[('17','PUMP_CMD',-20.32,22.86),('19','VALVE_CMD',-20.32,17.78),('13','PUMP_REARM',-20.32,7.62),('14','VALVE_REARM',20.32,22.86),('34','LOW_LEVEL_OK',-20.32,-17.78),('35','HIGH_LEVEL_OK',-20.32,-22.86)]
for lib in [get(root,'lib_symbols'),docs['WiringModules.kicad_sym']]:
    de=next(z for z in lib if key(z)=='symbol' and z[1].endswith('ESP32_USB'))
    unit=next(z for z in de if key(z)=='symbol' and z[1].endswith('_1_1'))
    for n,net,x,y in mapping:
        typ='input' if n in ['34','35'] else 'output';a=0 if x<0 else 180
        unit.append(ex(f'(pin {typ} line (at {x} {y} {a}) (length 5.08) (name "GPIO{n}" (effects (font (size 1.27 1.27)))) (number "{n}" (effects (font (size 1.27 1.27)))))'))
for n,net,x,y in mapping:
    u1.append(ex(f'(pin "{n}" (uuid {uid()}))'))
    px=63.5+x;py=63.5-y;qx=px+(-12.7 if x<0 else 12.7);a=0 if x<0 else 180
    root.append(ex(f'(wire (pts (xy {px} {py}) (xy {qx} {py})) (stroke (width 0) (type default)) (uuid {uid()}))'))
    root.append(ex(f'(global_label "{net}" (shape passive) (at {qx} {py} {180 if x<0 else 0}) (effects (font (size 1.016 1.016)) (justify {"right" if x<0 else "left"})) (uuid {uid()}))'))
    expected.setdefault(net,set()).add('U1.'+n)
# Share the existing 24 V field power across the new pages.
flow=docs['FlowInputs.kicad_sch']
for z in flow:
    if key(z)=='label' and z[1] in ['+24V_FIELD','GND_FIELD']:
        z[0]=s.Symbol('global_label');z.append(ex('(shape passive)'))

floats=Sheet('TankFloats.kicad_sch','Tank float inputs',4)
for i,(tag,uref,jref,y) in enumerate([('LOW','U8','J2',65),('HIGH','U9','J3',165)]):
    b=15+i*6
    floats.text(('LOW FLOAT: closed with enough water; opens at empty' if i==0 else 'HIGH FLOAT: closed below full; opens at full'),20.32,y-30)
    nets=['+24V_FIELD',tag+'_FEED_MID',tag+'_FLOAT_FEED',tag+'_FLOAT_RETURN',tag+'_RETURN_MID',tag+'_LED_A']
    floats.res('R'+str(b),'1k',35,y,nets[0],nets[1]);floats.res('R'+str(b+1),'1k',80,y,nets[1],nets[2])
    floats.place(jref,'Connector_Generic:Conn_01x02',135,y,'FLOAT '+tag,{'Assembly':'Connector selection pending','Footprint':''})
    floats.connect(jref,{1:nets[2],2:nets[3]})
    floats.res('R'+str(b+2),'1k',185,y,nets[3],nets[4]);floats.res('R'+str(b+3),'1k',230,y,nets[4],nets[5])
    floats.place(uref,'WiringModules:EL357N',290,y,'EL357N-C','opto');floats.connect(uref,{1:nets[5],2:'GND_FIELD',3:'GND',4:tag+'_FLOAT_RAW'})
    floats.diode('D'+str(4+i),365,y,nets[5],'GND_FIELD')
    floats.res('R'+str(b+4),'10k',290,y+40,'+3V3',tag+'_FLOAT_RAW')
    floats.cap('C'+str(6+i),365,y+40,tag+'_FLOAT_RAW','GND')
    # R number b+5 intentionally reserved for future connector surge option.
floats.text('Two-wire remote switches. No resistor is needed at either float. Approximately 5.7 mA closed-loop current at 24 V.',20.32,235)
floats.text('Input resistors limit current; reverse diodes protect optocoupler LEDs. RC filtering is approximately 1 ms, not long debounce.',20.32,242)
floats.text('LOW_LEVEL_OK / HIGH_LEVEL_OK: HIGH = loop closed. Schmitt gates U7E/F are on PulseConditioning.',20.32,249)
floats.text('A short across float wiring is not detected. These are functional interlocks, not a certified safety circuit.',20.32,256)

# Reuse U7E/F. Remove only the old unused-input labels and output no-connects.
pulse=docs['PulseConditioning.kicad_sch'];hc=definition('74xx:74HC14')
# Spread the two newly used gates so the longer float net names do not collide.
for z in pulse:
    if key(z)=='symbol' and prop(z,'Reference')[2]=='U7' and get(z,'unit')[1]==6:
        get(z,'at')[1]+=27.94
        for p in z:
            if key(p)=='property':get(p,'at')[1]+=27.94
    if key(z) in ['global_label','no_connect']:
        a=get(z,'at')
        if abs(a[2]-134.62)<.001 and 93<a[1]<120:a[1]+=27.94
    if key(z)=='wire':
        pts=get(z,'pts')[1:]
        if all(abs(p[2]-134.62)<.001 and 93<p[1]<120 for p in pts):
            for p in pts:p[1]+=27.94
for unit,tag,out in [(5,'LOW','LOW_LEVEL_OK'),(6,'HIGH','HIGH_LEVEL_OK')]:
    inst=next(z for z in pulse if key(z)=='symbol' and prop(z,'Reference')[2]=='U7' and get(z,'unit')[1]==unit)
    x,y=get(inst,'at')[1:3];inp='11' if unit==5 else '13';outpin='10' if unit==5 else '12'
    pincoords={get(p,'number')[1]:(x+get(p,'at')[1],y-get(p,'at')[2]) for sub in hc if key(sub)=='symbol' and sub[1].split('_')[-2:][0]==str(unit) and sub[1].split('_')[-1] in ['0','1'] for p in sub if key(p)=='pin'}
    a=pincoords[inp];b=(a[0]-10.16,a[1]);c=pincoords[outpin]
    for z in pulse:
        if key(z)=='global_label' and abs(get(z,'at')[1]-b[0])<.001 and abs(get(z,'at')[2]-b[1])<.001:
            z[1]=tag+'_FLOAT_RAW';get(z,'at')[3]=180;get(get(z,'effects'),'justify')[1]=s.Symbol('right')
    pulse[:]=[z for z in pulse if not(key(z)=='no_connect' and abs(get(z,'at')[1]-c[0])<.001 and abs(get(z,'at')[2]-c[1])<.001)]
    e=(c[0]+12.7,c[1]);pulse.append(ex(f'(wire (pts (xy {c[0]} {c[1]}) (xy {e[0]} {e[1]})) (stroke (width 0) (type default)) (uuid {uid()}))'))
    pulse.append(ex(f'(global_label "{out}" (shape passive) (at {e[0]} {e[1]} 0) (effects (font (size 1.016 1.016)) (justify left)) (uuid {uid()}))'))
    expected.setdefault(tag+'_FLOAT_RAW',set()).add('U7.'+inp);expected.setdefault(out,set()).add('U7.'+outpin)
for z in pulse:
    if key(z)=='text' and z[1].startswith('Unused gates:'):z[1]='U7E/F: float status, HIGH = closed / permitted.'

power=Sheet('TankPower.kicad_sch','Tank supply monitoring',5)
power.text('24 V threshold detector: nominal 21.2 V. A field brownout clears both latches, including while ESP32 stays powered by USB.',20.32,26)
power.res('R27','75k',40,65,'+24V_FIELD','FIELD_REF');power.res('R28','10k',95,65,'FIELD_REF','GND_FIELD')
power.place('U10','Reference_Voltage:TL431DBZ',155,65,'TL431AIDBZR','TL431');power.connect('U10',{1:'FIELD_SINK',2:'FIELD_REF',3:'GND_FIELD'})
for n,x,n1,n2 in [(29,220,'+24V_FIELD','FIELD_LED_M1'),(30,270,'FIELD_LED_M1','FIELD_LED_M2'),(31,320,'FIELD_LED_M2','FIELD_LED_A')]:power.res('R'+str(n),'1k',x,65,n1,n2)
power.place('U11','WiringModules:EL357N',90,135,'EL357N-C','opto');power.connect('U11',{1:'FIELD_LED_A',2:'FIELD_SINK',3:'GND',4:'FIELD_OK_RAW'})
power.res('R32','10k',160,135,'+3V3','FIELD_OK_RAW');power.cap('C8',215,135,'FIELD_OK_RAW','GND')
power.text('Collector LOW when field supply is healthy; U13C converts to FIELD_OK.',35,166)
power.place('U12','WiringModules:TLV803S',90,220,'TLV803SDBZR','supervisor');power.connect('U12',{1:'GND',2:'LOGIC_OK',3:'+3V3'})
power.res('R33','10k',170,220,'+3V3','LOGIC_OK');power.cap('C9',240,220,'+3V3','GND')
power.text('2.93 V logic supervisor; approximately 200 ms release delay. Loss of either supply disarms both outputs.',20.32,258)

logic=Sheet('TankLatches.kicad_sch','Tank restart latches',6)
logic.text('Trip dominates re-arm. Float restoration alone cannot set a latch. Power-up / undervoltage forces OFF.',20.32,25)
# U13 HC14: invert commands, field indication, and re-arm pulses; unit 6 unused.
for unit,x,y,inn,out in [(1,155,55,'PUMP_REARM_INV','PUMP_CLOCK'),(2,155,105,'VALVE_REARM_INV','VALVE_CLOCK'),(3,65,155,'FIELD_OK_RAW','FIELD_OK'),(4,65,55,'PUMP_REARM','PUMP_REARM_INV'),(5,65,105,'VALVE_REARM','VALVE_REARM_INV'),(6,65,225,'GND',None)]:
    logic.place('U13','74xx:74HC14',x,y,'74HC14D','HC14',unit)
    pinpairs={1:(1,2),2:(3,4),3:(5,6),4:(9,8),5:(11,10),6:(13,12)};a,b=pinpairs[unit]
    logic.net('U13.'+str(a),inn)
    if out:logic.net('U13.'+str(b),out)
    else:logic.nc('U13.'+str(b))
for unit,x,y,na,nb,no in [(1,250,55,'LOW_LEVEL_OK','FIELD_OK','PUMP_SAFE'),(2,250,105,'HIGH_LEVEL_OK','FIELD_OK','VALVE_SAFE'),(3,340,55,'PUMP_SAFE','LOGIC_OK','PUMP_CLEAR_N'),(4,340,105,'VALVE_SAFE','LOGIC_OK','VALVE_CLEAR_N')]:
    logic.place('U14','WiringModules:74HC08',x,y,'74HC08D','HC08',unit)
    a,b,c={1:(1,2,3),2:(4,5,6),3:(9,10,8),4:(12,13,11)}[unit];logic.connect('U14',{a:na,b:nb,c:no})
for unit,x,y,tag in [(1,240,180,'PUMP'),(2,345,180,'VALVE')]:
    logic.place('U15','74xx:74HC74',x,y,'74HC74D','HC74',unit)
    clear,D,clk,preset,Q,Qn=(1,2,3,4,5,6) if unit==1 else (13,12,11,10,9,8)
    logic.connect('U15',{clear:tag+'_CLEAR_N',D:tag+'_CMD_OFF',clk:tag+'_CLOCK',preset:'+3V3',Q:tag+'_ARMED'});logic.nc('U15.'+str(Qn))
for ref,lid,part,u,x,c in [('U13','74xx:74HC14','HC14',7,145,'C10'),('U14','WiringModules:74HC08','HC08',5,235,'C11'),('U15','74xx:74HC74','HC74',3,325,'C12')]:
    logic.place(ref,lid,x,232,part.replace('HC','74HC')+'D',part,u);logic.connect(ref,{14:'+3V3',7:'GND'});logic.cap(c,x+40,232,'+3V3','GND')
logic.text('REARM is a LOW -> HIGH -> LOW pulse; its RISING edge clocks the latch. Keep CMD LOW throughout re-arm.',20.32,278,1.016)
logic.text('Wait >= 50 ms after stable safe floats / supply, then pulse REARM HIGH for >= 1 ms. Held levels cannot repeatedly re-arm.',20.32,284,1.016)
# Pull-downs prevent boot/reset pins floating. Put these on the power page.
for n,x,net in [(34,35,'PUMP_CMD'),(35,100,'VALVE_CMD'),(36,165,'PUMP_REARM'),(37,230,'VALVE_REARM')]:power.res('R'+str(n),'10k',x,185,net,'GND')

# Two series low-side MOSFETs per load. Floating command gate referenced to its own source.
for i,tag in enumerate(['PUMP','VALVE']):
    sh=Sheet(('Pump' if i==0 else 'Valve')+'Driver.kicad_sch',tag.title()+' coil driver',7+i)
    sh.text(('External Finder 66.82.9.024.0000: 24 V DC coil, approximately 70.5 mA.' if i==0 else 'External normally-closed, non-latching valve: 24 V DC, 6.3 W, 262.5 mA nominal.'),20.32,25)
    sh.text('Two independent series switches: command AND latched permission are both required. Field and logic grounds stay separate.',20.32,32)
    for j,(signal,drain,source,y) in enumerate([(tag+'_CMD',tag+'_COIL_MINUS',tag+'_SERIES',80),(tag+'_ARMED',tag+'_SERIES','GND_FIELD',175)]):
        prefix=tag+('_CMD' if j==0 else '_PERMIT');nr=38+i*20+j*10;qu=1+i*4+j*2;opref='U'+str(16+i*2+j)
        # 3.3 V NPN buffer gives the optocoupler about 8 mA without loading CMOS outputs.
        sh.res('R'+str(nr),'1k',35,y,signal,prefix+'_B_MID');sh.res('R'+str(nr+1),'1k',75,y,prefix+'_B_MID',prefix+'_BASE')
        ledk=tag+'_CMD_OFF' if j==0 else prefix+'_LED_K'
        sh.place('Q'+str(qu),'Transistor_BJT:Q_NPN_BEC',125,y,'MMBT5551','NPN');sh.connect('Q'+str(qu),{1:prefix+'_BASE',2:'GND',3:ledk})
        if j==0:sh.res('R'+str(nr+8),'10k',200,y+35,'+3V3',ledk)
        sh.res('R'+str(nr+2),'10k',125,y+35,prefix+'_BASE','GND')
        sh.res('R'+str(nr+3),'220',180,y-20,'+3V3',prefix+'_LED_A')
        sh.place(opref,'WiringModules:EL357N',230,y,'EL357N-C','opto');sh.connect(opref,{1:prefix+'_LED_A',2:ledk,4:prefix+'_OPTO_C',3:prefix+'_GATE'})
        for t,xx in enumerate([280,320,360]):
            n1='+24V_FIELD' if t==0 else prefix+'_GF'+str(t)
            n2=prefix+'_OPTO_C' if t==2 else prefix+'_GF'+str(t+1)
            sh.res('R'+str(nr+4+t),'1k',xx,y-15,n1,n2)
        sh.place('Q'+str(qu+1),'Transistor_FET:Q_NMOS_GDS',330,y+30,'IRFR120N','MOS');sh.connect('Q'+str(qu+1),{1:prefix+'_GATE',2:drain,3:source})
        sh.res('R'+str(nr+7),'10k',240,y+35,prefix+'_GATE',source)
        sh.diode('D'+str(6+i*4+j),285,y+35,prefix+'_GATE',source,'Z12')
        sh.diode('D'+str(14+i*2+j),385,y+35,prefix+'_OPTO_C',prefix+'_GATE')
    # Suppression current path: COIL_MINUS -> rectifier forward -> TVS avalanche -> +24.
    # It spans the coil, not a switch, and works when either series switch opens.
    jref='J'+str(4+i);sh.place(jref,'Connector_Generic:Conn_01x02',60,250,'24V COIL '+tag,{'Assembly':'Select 2-pin terminal block before layout','Footprint':''});sh.connect(jref,{1:'+24V_FIELD',2:tag+'_COIL_MINUS'})
    sh.diode('D'+str(8+i*4),150,250,tag+'_CLAMP_MID',tag+'_COIL_MINUS','rect')
    sh.diode('D'+str(9+i*4),235,250,tag+'_CLAMP_MID','+24V_FIELD','TVS')
    sh.text('Flyback: SS110 + SMAJ12A in opposing series. Validate pulse energy and release time on the actual coil.',20.32,278,1.016)
    sh.text('Use fused/current-limited 24 V supply. No 230 V connection to this PCB. Gate clamps reference EACH MOSFET source.',20.32,284,1.016)
    assert set(sh.pos)==sh.used,(sh.name,set(sh.pos)-sh.used)

for sh in [floats,power,logic]:assert set(sh.pos)==sh.used,(sh.name,set(sh.pos)-sh.used)
for n,d in docs.items():save(n,d)
old=json.loads((ROOT/'esp32-schmitt-design/expected-nets.json').read_text())
for v in old:
    name=v['name']
    if name.startswith('Flow inputs/') and name.split('/')[-1] in ['+24V_FIELD','GND_FIELD']:name=name.split('/')[-1]
    eps=set(v['endpoints'])
    if name=='GND':eps-= {'U7.11','U7.13'}
    expected.setdefault(name,set()).update(eps)
(OUT/'expected-nets.json').write_text(json.dumps({k:sorted(v) for k,v in expected.items()},indent=2))
(OUT/'new-components.json').write_text(json.dumps(components,indent=2))
print('Staged revision F: 5 new sheets; float inputs, supply supervision, restart latches, independent series coil drivers.')
