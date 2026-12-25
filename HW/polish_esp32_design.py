from pathlib import Path
import sexpdata as s
import uuid, json

P=Path('esp32-design/Test001.kicad_sch')
d=s.load(P.open())
def key(x): return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k): return next(z for z in x if key(z)==k)
def ref(x): return next(z[2] for z in x if key(z)=='property' and z[1]=='Reference')
def expr(t): return s.loads(t)
def uid(): return str(uuid.uuid4())
symbols={ref(x):x for x in d if key(x)=='symbol'}
flags=[x for r,x in symbols.items() if get(x,'lib_id')[1]=='power:PWR_FLAG']
d=[x for x in d if key(x) not in ('wire','label','global_label','junction') and not (key(x)=='symbol' and ref(x).startswith('#'))]
parts={r:x for r,x in symbols.items() if not r.startswith('#')}
get(parts['D1'],'at')[3]=0
get(parts['JP1'],'at')[1]=251.46
for r,x in parts.items():
    px,py=get(x,'at')[1:3]
    for prop in [p for p in x if key(p)=='property' and p[1] in ('Reference','Value')]:
        if r.startswith('U'):
            yy=py-30.48 if prop[1]=='Reference' else py-27.94
            xx=px-12.7
        elif r.startswith('SW') or r=='D1':
            xx=px-5.08; yy=py-6.35 if prop[1]=='Reference' else py+6.35
        else:
            xx=px+3.81; yy=py-1.27 if prop[1]=='Reference' else py+1.27
        get(prop,'at')[1:]=[round(xx,4),round(yy,4),0]
        eff=get(prop,'effects')
        eff[:]=[e for e in eff if key(e)!='justify']
        eff.append(expr('(justify left)'))

lib=get(d,'lib_symbols')
def pin(r,n):
    instance=parts[r]; px,py=get(instance,'at')[1:3]
    definition=next(x for x in lib[1:] if x[1]==get(instance,'lib_id')[1])
    p=next(p for child in definition if key(child)=='symbol' for p in child if key(p)=='pin' and str(get(p,'number')[1])==str(n))
    x,y=get(p,'at')[1:3]
    return (round(px+x,4),round(py-y,4))
def wire(a,b):
    if a==b:return
    d.append(expr(f'(wire (pts (xy {a[0]} {a[1]}) (xy {b[0]} {b[1]})) (stroke (width 0) (type default)) (uuid {uid()}))'))
def path(*pts):
    for a,b in zip(pts,pts[1:]):wire(a,b)
def label(name,pt):
    d.append(expr(f'(label {json.dumps(name)} (at {pt[0]} {pt[1]} 0) (effects (font (size 1.016 1.016)) (justify left bottom)) (uuid {uid()}))'))
def stub(r,n,dx=0,dy=-5.08,name=''):
    a=pin(r,n); b=(round(a[0]+dx,4),round(a[1]+dy,4));wire(a,b);label(name,b)
def junction(pt):d.append(expr(f'(junction (at {pt[0]} {pt[1]}) (diameter 0) (color 0 0 0 0) (uuid {uid()}))'))
for gp,dp,nn in [('18','SCK','TFT_SCK'),('23','SDA','TFT_MOSI'),('21','CS','TFT_CS'),('22','DC','TFT_DC'),('27','RST','TFT_RST')]:
    a,b=pin('U1',gp),pin('U2',dp);wire(a,b);label(nn,(109.22,a[1]))
for p,n in [('25','LED_CTRL'),('32','BTN1_N'),('33','BTN2_N')]:stub('U1',p,7.62,0,n)
for p,n in [('3V3','+3V3'),('5V','+5V'),('GND','GND')]:stub('U1',p,-12.7,0,n)
stub('U2','VCC',0,-5.08,'TFT_VCC');stub('U2','GND',0,5.08,'GND');stub('U2','LED',-12.7,0,'TFT_BL')
stub('R4',1,0,-5.08,'+3V3');stub('R4',2,0,5.08,'TFT_BL')
stub('R1',1,0,-5.08,'LED_CTRL')
a=pin('R1',2);b=pin('D1',2); path(a,(a[0],132.08),(45.72,132.08),(45.72,b[1]),b);label('LED_A',(45.72,132.08))
stub('D1',1,-7.62,0,'GND')
for i,x in enumerate([86.36,127.0],1):
    r=f'R{i+1}';sw=f'SW{i}';cap=f'C{i}';y=128.27
    stub(r,1,0,-5.08,'+3V3')
    wire(pin(r,2),(x,y))
    a=pin(sw,1);path((x,y),(x-10.16,y),(x-10.16,a[1]),a)
    b=pin(cap,1);path((x,y),(b[0],y),b)
    junction((x,y));label(f'BTN{i}_N',(x-10.16,y))
    a=pin(sw,2);path(a,(a[0],149.86));label('GND',(a[0],149.86))
    stub(cap,2,0,6.35,'GND')
for r in ('C3','C4'):
    stub(r,1,0,-5.08,'TFT_VCC');stub(r,2,0,5.08,'GND')
for p,n in [('1','+3V3'),('2','TFT_VCC'),('3','+5V')]:stub('JP1',p,-10.16,0,n)
# PWR_FLAG documents power delivered through the fitted selector / BL resistor.
if not flags:
    root_uuid=get(d,'uuid')[1]
    for i in range(2):
        suid=uid()
        flags.append(expr(f'(symbol (lib_id "power:PWR_FLAG") (at 0 0 0) (unit 1) (in_bom yes) (on_board yes) (uuid {suid}) (property "Reference" "#FLG0{i+1}" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes))) (property "Value" "PWR_FLAG" (at 0 0 0) (effects (font (size 1.27 1.27)))) (pin "1" (uuid {uid()})) (instances (project "Test001" (path "/{root_uuid}" (reference "#FLG0{i+1}") (unit 1)))))'))
for i,(f,n) in enumerate(zip(flags,['TFT_BL','TFT_VCC'])):
    at=(35.56+i*38.1,180.34);get(f,'at')[1:3]=at
    for prop in f:
        if key(prop)=='property':get(prop,'at')[1:3]=[at[0],at[1]-5.08]
    d.append(f);label(n,at)
P.write_text(s.dumps(d),encoding='utf-8')
