from pathlib import Path
import copy,hashlib,json
code=Path('redesign_series.py').read_text().split('def layout(i):')[0].replace("Path('tank-series-floats')","Path('display-key-h')")
exec(code)
def items(d,k):return [v for v in d if key(v)==k]
def ref(d,n):return next(v for v in items(d,'symbol') if prop(v,'Reference')[2]==n)
def mod(z,n,v):
 try:prop(z,n)[2]=v
 except StopIteration:
  x=copy.deepcopy(prop(z,'Footprint'));x[1:3]=[n,v];z.append(x)
def putfields(z,vals):
 for n,v in vals.items():mod(z,n,v)
def frame(n):
 f=Draw.__new__(Draw);f.d=docs[n+'.kicad_sch'];f.sid=get(f.d,'uuid')[1];f.pos={};f.pins={};f.used=set();f.name=n;return f
def zap(d,pred):
 d[:]=[z for z in d if not pred(z)]
def remove_rect(d,x1,x2,y1,y2):
 def inside(p):return x1<=p[0]<=x2 and y1<=p[1]<=y2
 def rm(z):
  if key(z)=='wire':return all(inside(v[1:]) for v in get(z,'pts')[1:])
  return key(z) in ('label','global_label','junction','symbol') and inside(get(z,'at')[1:3])
 zap(d,rm)
three=fields('SDR10EZPF3001','C7075365','Resistor_SMD:R_0805_2012Metric','ROHM')
four=fields('PS06W2F3901T5E','C2785682','Resistor_SMD:R_1206_3216Metric','UNI-ROYAL')
for sheet,r1 in [('PumpDriver',42),('ValveDriver',62),('TankFloats',15),('TankFloats',21)]:
 f=frame(sheet);d=f.d;floatmode=sheet=='TankFloats';count=4 if floatmode else 3
 old=[ref(d,'R'+str(n)) for n in range(r1,r1+count)]
 xs=[round(get(z,'at')[1]/1.27) for z in old];y=round(get(old[0],'at')[2]/1.27)
 putfields(old[0],four if floatmode else three);mod(old[0],'Value',('3.9k' if floatmode else '3k')+' / 0.5W')
 for z in old[1:]:d.remove(z)
 for z in items(d,'wire'):
  ends=get(z,'pts')[1:];pts=[v[1:] for v in ends]
  if all(abs(pt[1]-mm(y))<.001 and mm(xs[0]+3)-.001<=pt[0]<=mm(xs[-1]-3)+.001 for pt in pts):d.remove(z)
 f.path((xs[0]+3,y),(xs[-1]+3,y))
f=frame('TankPower');remove_rect(f.d,204,335,48,90)
f.put('R29','Device:R',199,51,'3k / 0.5W',three,90);f.gpin('R29.1','+24V_FIELD',180);f.gpin('R29.2','FIELD_LED_A',0)
f=frame('Test001');d=f.d
f.sid=None
# The root instance path contains the root UUID only.
def rootput(*args):
 f.put(*args);z=items(d,'symbol')[-1];get(get(get(z,'instances'),'project'),'path')[1]='/'+str(rid);return z
library=s.loads((src/'WiringModules.kicad_sym').read_text(encoding='utf8'))
for container in [library,get(d,'lib_symbols')]:
 de=next(z for z in items(container,'symbol') if z[1].split(':')[-1]=='ESP32_USB')
 sub=next(z for z in items(de,'symbol') if items(z,'pin'))
 outline=next(z for z in items(de,'symbol') if items(z,'rectangle'));get(get(outline,'rectangle'),'end')[2]=-30.48
 for n,yy in [('4',-22.86),('39',-27.94)]:
  v=copy.deepcopy(next(v for v in items(sub,'pin') if get(v,'number')[1]=='33'));get(v,'at')[2]=yy;get(v,'name')[1]='GPIO'+n;get(v,'number')[1]=n
  if n=='39':v[1]=s.Symbol('input')
  sub.append(v)
for n,y,net in [('4',68,'TFT_BL_N'),('39',72,'BTN3_N')]:
 ref(d,'U1').append(ex(f'(pin "{n}" (uuid {uid()}))'));f.path((66,y),(74,y));f.glob((74,y),net)
(OUT/'WiringModules.kicad_sym').write_text(s.dumps(library),encoding='utf8')
# Move the backlight feed from the always-on rail to the switched rail.
z=next(v for v in items(d,'global_label') if get(v,'at')[1:3]==[226.06,69.85]);assert z[1]=='+3V3';z[1]='BL_SUPPLY'
parts['PMOS']=fields('AO3401A','C15127','Package_TO_SOT_SMD:SOT-23','Alpha & Omega Semiconductor')
rootput('Q9','Transistor_FET:Q_PMOS_GSD',180,178,'AO3401A','PMOS')
rootput('R80','Device:R',151,161,'1k','R1k')
rootput('SW3','Switch:SW_Push',73,185,'BUTTON 3',fields('KMR221GLFS','C72443','Button_Switch_SMD:SW_Push_1P1T-SH_NO_CK_KMR2xxG','C&K'))
rootput('R81','Device:R',51,170,'10k','R10k')
rootput('C14','Device:C',51,197,'100nF','C')
print(f.pinmap())
f.note(28,157,'KEY 3  /  GPIO39',1.8);f.note(131,149,'TFT BACKLIGHT  /  GPIO4 LOW = ON',1.8)
for n,signal in [('R81.1','+3V3'),('C14.2','GND')]:f.gpin(n,signal,90 if n=='R81.1' else 270)
f.path('R81.2',(51,185),'C14.1');f.path((51,185),'SW3.1');f.dot((51,185));f.glob((51,185),'BTN3_N',180);f.gpin('SW3.2','GND',0)
gate=f.P('Q9.1');f.path('R80.2',(151,gate[1]),gate);f.glob((151,gate[1]),'TFT_BL_N',180)
f.gpin('R80.1','+3V3',90);f.gpin('Q9.2','+3V3',90 if f.P('Q9.2')[1]<178 else 270);f.gpin('Q9.3','BL_SUPPLY',90 if f.P('Q9.3')[1]<178 else 270)
for n,d in docs.items():
 get(get(d,'title_block'),'rev')[1]='H';save(n,d)
