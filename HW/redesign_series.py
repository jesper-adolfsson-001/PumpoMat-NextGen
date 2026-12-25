from pathlib import Path
import copy,math,shutil,json,uuid,hashlib,csv
import sexpdata as s
base=Path('add_tank_controls.py').read_text()
exec(base[base.index('def key'):base.index('names=')])
exec(base[base.index('def definition'):base.index('# Everlight')])
exec(base[base.index('class Sheet:'):base.index('# Custom native')])
src=(Path(__file__).resolve().parent / 'Test001');OUT=Path('tank-series-floats');OUT.mkdir(exist_ok=True)
LIB=Path('C:/Program Files/KiCad/10.0/share/kicad/symbols')
components={};cache={};expected={};docs={}; hashes={}
for n in ['Test001.kicad_pro','sym-lib-table','fp-lib-table','WiringModules.kicad_sym']+[x.name for x in src.glob('*.kicad_sch') if 'before' not in x.name]:
 shutil.copy2(src/n,OUT/n);hashes[n]=hashlib.sha256((src/n).read_bytes()).hexdigest()
 if n.endswith('kicad_sch'):
  d=s.loads((src/n).read_text(encoding='utf8'));docs[n]=d
  cache.update({z[1]:z for z in get(d,'lib_symbols') if key(z)=='symbol'})
shutil.copytree(src/'CarrierModules.pretty',OUT/'CarrierModules.pretty',dirs_exist_ok=True)
rid=get(docs['Test001.kicad_sch'],'uuid')[1];(OUT/'baseline.json').write_text(json.dumps(hashes))
parts['nand']=fields('74HC00D,653','C5586',SO,'Nexperia')
parts['pnp']=fields('MMBT3906 2A(RANGE:100-300)','C2143','Package_TO_SOT_SMD:SOT-23','JSCJ')
parts['conn']=fields('B2B-PH-SM4-TB(LF)(SN)','C160352','Connector_JST:JST_PH_B2B-PH-SM4-TB_1x02-1MP_P2.00mm_Vertical','JST')
def mm(x):return round(x*1.27,4)
class Draw(Sheet):
 def __init__(self,n):
  self.name=n;self.d=docs[n+'.kicad_sch'];self.sid=get(self.d,'uuid')[1];self.pos={};self.pins={};self.used=set()
  self.d[:]=[z for z in self.d if key(z) not in ('symbol','wire','junction','global_label','label','text','no_connect')]
  get(get(self.d,'title_block'),'rev')[1]='G'
 def put(self,r,l,x,y,v,part,angle=0,unit=1):
  z=self.place(r,l,mm(x),mm(y),v,part,unit,angle)
  if l.startswith('Device:') and angle==90: dx,dy=0,-4
  elif l.startswith('Device:') or 'Transistor' in l:dx,dy=6,-1
  else:dx,dy=0,-7
  if unit==5:dx,dy=-9,0
  for i,n in enumerate(['Reference','Value']):
   p=prop(z,n);get(p,'at')[1:3]=[mm(x+dx),mm(y+dy+1.7*i-1.7)];e=get(p,'effects');e[:]=[v for v in e if key(v)!='justify']
 def P(self,p):return tuple(round(v/1.27,3) for v in self.pos[p]) if isinstance(p,str) else p
 def path(self,*points):
  points=list(map(self.P,points))
  for a,b in zip(points,points[1:]):
   if a[0]!=b[0] and a[1]!=b[1]:raise ValueError((self.name,a,b))
   self.wire(tuple(map(mm,a)),tuple(map(mm,b)))
 def glob(self,p,n,ang=0):self.label(n,tuple(map(mm,self.P(p))),ang)
 def dot(self,p):x,y=map(mm,p);self.d.append(ex(f'(junction (at {x} {y}) (diameter 0) (color 0 0 0 0) (uuid {uid()}))'))
 def note(self,x,y,t,size=1.6):self.text(t,mm(x),mm(y),size)
 def resistor(self,n,x,y,value='1k',a=90):self.put('R'+str(n),'Device:R',x,y,value,'R'+value,a)
 def gpin(self,p,n,dir):
  x,y=self.P(p);dx,dy={0:(6,0),180:(-6,0),90:(0,-6),270:(0,6)}[dir];q=x+dx,y+dy;self.path(p,q);self.glob(q,n,dir)
 def pinmap(self):return {p:self.P(p) for p in self.pos}
def layout(i):
 t=['PUMP','VALVE'][i];level=['LOW','HIGH'][i];f=Draw(['PumpDriver','ValveDriver'][i]);q=1+i*4;r=38+i*20;op=16+i*2;j=4+i;u=1+i*2
 def U(pin):return 'U20.'+str(pin)
 def Q(pin):return f'Q{q}.{pin}'
 def M(pin):return f'Q{q+1}.{pin}'
 def O(pin):return f'U{op}.{pin}'
 def R(off,pin):return f'R{r+off}.{pin}'
 def J(pin):return f'J{j}.{pin}'
 off=[(1,2,3),(9,10,8)][i];on=[(4,5,6),(12,13,11)][i]
 f.put('U20','74xx:74HC00',62,42,'74HC00D','nand',unit=u)
 f.put('U20','74xx:74HC00',62,83,'74HC00D','nand',unit=u+1)
 f.resistor(r,88,83);f.put('Q'+str(q),'Transistor_BJT:Q_PNP_BEC',113,83,'MMBT3906','pnp',angle=0)
 f.resistor(r+3,140,97,'220');f.put('U'+str(op),'WiringModules:EL357N',168,99,'EL357N-C','opto')
 for k in range(3):f.resistor(r+4+k,200+k*16,62)
 f.put('Q'+str(q+1),'Transistor_FET:Q_NMOS_GDS',260,101,'IRFR120N','MOS')
 f.resistor(r+7,208,123,'10k',0);f.put('D'+str(6+i*4),'Device:D_Zener',231,123,'BZT52C12','Z12',270)
 f.put('J'+str(j),'Connector_Generic:Conn_01x02',260,165,'24V '+t+' COIL','conn')
 for k,part in enumerate(['rect','TVS']):f.put('D'+str(8+4*i+k),('Device:D_Zener' if k else 'Device:D'),160+k*25,180,parts[part]['MPN'],part,0 if k else 180)

 f.note(16,17,t.title()+' coil control',2.6)
 f.note(16,30,'Restart latch samples CMD_OFF on the REARM edge.')
 f.note(16,69,'Command and permission must both be high to light the optocoupler.')
 f.path(U(off[0]),(51,40),(51,42),(51,44),U(off[1]));f.dot((51,42));f.path((44,42),(51,42));f.glob((44,42),t+'_CMD',180)
 f.gpin(U(off[2]),t+'_CMD_OFF',0)
 for n,y,dx,name in [(on[0],81,49,'CMD'),(on[1],85,46,'ARMED')]:
  yy=y+(-3 if name=='CMD' else 3);f.path(U(n),(dx,y),(dx,yy),(40,yy));f.glob((40,yy),t+'_'+name,180)
 f.path(U(on[2]),R(0,1));f.path(R(0,2),Q(1))
 f.path(Q(2),(115,92),(103,92));f.glob((103,92),'+3V3',180)
 f.path(Q(3),(115,74),(130,74),(130,97),R(3,1));f.path(R(3,2),O(1));f.gpin(O(2),'GND',180)
 f.path(O(4),(183,97),(183,62),R(4,1));f.path(R(4,2),R(5,1));f.path(R(5,2),R(6,1));f.gpin(R(6,2),'+24V_FIELD',0)
 for x in [208,231]:f.dot((x,101));f.dot((x,134))
 f.path(O(3),(208,101),(231,101),M(1));f.path((208,101),R(7,1));f.path((231,101),f'D{6+i*4}.1')
 f.path(R(7,2),(208,134));f.path(f'D{6+i*4}.2',(231,134));f.path(M(3),(262,134),(231,134),(208,134),(198,134));f.glob((198,134),'GND_FIELD',180)
 f.gpin(M(2),t+'_COIL_MINUS',90)
 f.note(16,150,'Load connector and flyback path',2)
 f.note(16,158,'Pin 1 receives power through the external float. Pin 2 returns through the MOSFET.')
 # Join the clamp to the exact two socket pins. Cathode bands meet in the centre.
 f.path(f'D{8+i*4}.1',f'D{9+i*4}.1');f.path(f'D{8+i*4}.2',(148,180),(148,192),(244,192),(244,167),J(2))
 f.dot((244,192));f.path((244,192),(256,192));f.glob((256,192),t+'_COIL_MINUS')
 f.path(f'D{9+i*4}.2',(208,180),(208,165),J(1));f.dot((208,165));f.path((208,165),(197,165));f.glob((197,165),t+'_FLOAT_24V',180)
 f.note(16,208,'Fuse the incoming 24 V field supply to protect the harness. External load: '+('Finder 66.82.9.024.0000 relay coil.' if i==0 else 'normally closed 24 V DC / 6.3 W valve.'))
 if i==0:
  f.put('U20','74xx:74HC00',62,185,'74HC00D','nand',unit=5);f.put('C13','Device:C',86,185,'100nF','C')
  for pin,c,n in [(14,1,'+3V3'),(7,2,'GND')]:
   a=f.P(U(pin));b=f.P('C13.'+str(c));f.path(a,(b[0],a[1]),b);f.glob((b[0],a[1]),n)
def floats():
 f=Draw('TankFloats');f.note(16,16,'Float contacts and independent level sensing',2.6)
 for i,(lev,t,y) in enumerate([('LOW','PUMP',67),('HIGH','VALVE',155)]):
  j=2+i;u=8+i;r=15+6*i
  f.note(16,y-31,('Low float opens at empty' if i==0 else 'High float opens at full')+'  /  '+t.lower()+' supply interrupt',2)
  f.put('J'+str(j),'Connector_Generic:Conn_01x02',62,y,lev+' FLOAT','conn')
  f.gpin(f'J{j}.1','+24V_FIELD',180)
  # The return feeds the coil directly. All current limiting is in the sense branch.
  f.path(f'J{j}.2',(50,y+2),(50,y+14),(75,y+14),(75,y),(88,y));f.dot((75,y+14));f.path((75,y+14),(85,y+14));f.glob((85,y+14),t+'_FLOAT_24V')
  for k in range(4):f.resistor(r+k,100+16*k,y)
  f.path((88,y),f'R{r}.1')
  for k in range(3):f.path(f'R{r+k}.2',f'R{r+k+1}.1')
  f.put('U'+str(u),'WiringModules:EL357N',194,y+2,'EL357N-C','opto')
  f.put('D'+str(4+i),'Device:D',166,y+10,'1N4148WS','D',270)
  f.path(f'R{r+3}.2',(166,y),f'U{u}.1');f.dot((166,y));f.path((166,y),f'D{4+i}.1')
  f.path(f'U{u}.2',(182,y+4),(182,y+22),(166,y+22),f'D{4+i}.2');f.dot((166,y+22));f.path((166,y+22),(157,y+22));f.glob((157,y+22),'GND_FIELD',180)
  f.resistor(r+4,230,y-14,'10k',0);f.put('C'+str(6+i),'Device:C',251,y+12,'100nF','C')
  f.path(f'U{u}.4',(230,y),(251,y),(266,y));f.glob((266,y),lev+'_FLOAT_RAW')
  for x,pin in [(230,f'R{r+4}.2'),(251,f'C{6+i}.1')]:f.path((x,y),pin);f.dot((x,y))
  f.gpin(f'R{r+4}.1','+3V3',90);f.gpin(f'C{6+i}.2','GND',270);f.gpin(f'U{u}.3','GND',0)
 f.note(16,208,'J2/J3 pin 1: fused +24 V. Pin 2: switched return. An open contact removes coil power even with CMD high.')
for i in range(2):layout(i)
floats()
for n,d in docs.items():
 get(get(d,'title_block'),'rev')[1]='G';save(n,d)
