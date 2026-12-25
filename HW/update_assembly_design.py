"""Stage assembly metadata and an ESP32 socket-pair footprint without changing nets."""
from pathlib import Path
import copy, hashlib, json, shutil
import sexpdata as s

ROOT=Path(__file__).resolve().parent
SRC=(Path(__file__).resolve().parent / 'Test001')
OUT=ROOT/'esp32-assembly-design'
OUT.mkdir(exist_ok=True)
def key(x):return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k):return next(z for z in x if key(z)==k)
def prop(x,n):return next(z for z in x if key(z)=='property' and z[1]==n)
def save(p,x):p.write_text(s.dumps(x),encoding='utf-8')
def field(x,n,v):
    old=next((z for z in x if key(z)=='property' and z[1]==n),None)
    if old is not None:old[2]=v
    else:
        p=copy.deepcopy(prop(x,'Value'));p[1:3]=[n,v]
        effects=get(p,'effects');effects.append([s.Symbol('hide'),s.Symbol('yes')]);x.append(p)
def flag(x,n,v):
    old=next((z for z in x if key(z)==n),None)
    if old is None:x.append([s.Symbol(n),s.Symbol(v)])
    else:old[1]=s.Symbol(v)

names=['Test001.kicad_sch','FlowInputs.kicad_sch','Test001.kicad_pro','WiringModules.kicad_sym','sym-lib-table']
hashes={n:hashlib.sha256((SRC/n).read_bytes()).hexdigest() for n in names}
for n in names:shutil.copy2(SRC/n,OUT/n)
(OUT/'source-hashes.json').write_text(json.dumps(hashes,indent=2))
docs={n:s.load((OUT/n).open(encoding='utf-8')) for n in names if n.endswith('.kicad_sch')}
parts={prop(z,'Reference')[2]:z for d in docs.values() for z in d if key(z)=='symbol'}

# The combined footprint represents two sockets, not a soldered ESP32 module.
u=parts['U1'];flag(u,'on_board','yes');flag(u,'in_bom','no')
field(u,'Footprint','CarrierModules:ESP32_38pin_SocketPair_P2.54_Row25.4')
field(u,'Assembly','Two 1x19 female sockets; ESP32 plugs in; manual-fit assembly item')
field(u,'Socket pitch','2.54 mm; row centres 25.4 mm')
field(u,'Value','ESP32 plug-in / 2x19 sockets')
for r in ['R5','R7','U5','U6','U2']:
    flag(parts[r],'on_board','no');flag(parts[r],'in_bom','no')
    field(parts[r],'Footprint','')
    field(parts[r],'Assembly','External; not fitted to carrier PCB')
for r in ['R5','R7']:
    field(parts[r],'Value','10k REMOTE - NOT ON PCB')
    field(parts[r],'Location','At flow sensor, between +24V and signal')

for r in ['R1','R2','R3','R6','R8']:
    field(parts[r],'Footprint','Resistor_SMD:R_0603_1608Metric')
field(parts['R4'],'Footprint','Resistor_SMD:R_1206_3216Metric')
field(parts['R4'],'Assembly note','100 ohm; require at least 0.25 W')
for r in ['C1','C2','C3']:
    field(parts[r],'Footprint','Capacitor_SMD:C_0603_1608Metric')
    field(parts[r],'Manufacturer','YAGEO');field(parts[r],'MPN','CC0603KRX7R9BB104')
    field(parts[r],'LCSC','C14663');field(parts[r],'JLCPCB Class','Basic (checked 2026-09-12)')
for r in ['R2','R3']:
    field(parts[r],'Manufacturer','UNI-ROYAL');field(parts[r],'MPN','0603WAF1002T5E')
    field(parts[r],'LCSC','C25804');field(parts[r],'JLCPCB Class','Basic (checked 2026-09-12)')
for r,mpn,code in [('R1','0603WAF3300T5E','C23138'),('R6','0603WAF3301T5E','C22978'),('R8','0603WAF3301T5E','C22978')]:
    field(parts[r],'Candidate MPN',mpn);field(parts[r],'Candidate LCSC',code)
    field(parts[r],'Sourcing status','Candidate only; JLCPCB listing to verify')

for n,d in docs.items():
    get(get(d,'title_block'),'rev')[1]='C'
    for z in d:
        if key(z)=='text' and z[1].startswith('WIRING SCHEMATIC ONLY'):
            z[1]='ESP32 socket footprint assigned: 19 pins/row, 2.54 mm pitch, 25.4 mm row centres. PCB layout pending.'
    for z in get(d,'title_block'):
        if key(z)=='comment' and z[1]==1 and 'Logical signal connections' in z[2]:
            z[2]='ESP32 socket pair assigned; remaining assembly parts under review.'
    save(OUT/n,d)

# Build from KiCad's standard socket pad, silk, fab and courtyard geometry.
base=Path(r'C:\Program Files\KiCad\10.0\share\kicad\footprints')
template=s.load((base/'Connector_PinSocket_2.54mm.pretty/PinSocket_1x19_P2.54mm_Vertical.kicad_mod').open(encoding='utf-8'))
fp=s.loads('(footprint "ESP32_38pin_SocketPair_P2.54_Row25.4" (version 20260206) (generator "pcbnew") (layer "F.Cu") (attr through_hole exclude_from_bom) (descr "Two 1x19 sockets at 25.4 mm row centres; component side, antenna at top, USB at bottom. Signal-named pads match logical ESP32 symbol. Socket body and drill use standard KiCad geometry; verify purchased sockets."))')
left=['3V3','EN','36','39','34','35','32','33','25','26','27','14','12','GND','13','9','10','11','5V']
right=['GND','23','22','1','3','21','GND','19','18','5','17','16','4','0','2','15','8','7','6']
for offset,order in [(0,left),(25.4,right)]:
    for z in template:
        if key(z) not in ['pad','fp_line','fp_rect']:continue
        z=copy.deepcopy(z)
        for v in z:
            if key(v) in ['at','start','end']:v[1]=round(v[1]+offset,4)
        if key(z)=='pad':
            # Standard socket template numbers progress down the row.
            z[1]=order[int(z[1])-1]
        fp.append(z)
for text,where,layer in [('ANTENNA',-4,'F.SilkS'),('USB',50,'F.SilkS')]:
    fp.append(s.loads(f'(fp_text user "{text}" (at 12.7 {where}) (layer "{layer}") (effects (font (size 1 1) (thickness 0.15))))'))
for name,value,y,layer in [('Reference','REF**',-7,'F.SilkS'),('Value','ESP32 socket pair',53,'F.Fab')]:
    fp.append(s.loads(f'(property "{name}" "{value}" (at 12.7 {y}) (layer "{layer}") (effects (font (size 1 1) (thickness 0.15))))'))
libdir=OUT/'CarrierModules.pretty';libdir.mkdir(exist_ok=True)
save(libdir/'ESP32_38pin_SocketPair_P2.54_Row25.4.kicad_mod',fp)
table=SRC/'fp-lib-table'
ft=s.load(table.open()) if table.exists() else s.loads('(fp_lib_table (version 7))')
assert not any(key(z)=='lib' and get(z,'name')[1]=='CarrierModules' for z in ft),'Library exists; review first'
ft.append(s.loads('(lib (name "CarrierModules") (type "KiCad") (uri "${KIPRJMOD}/CarrierModules.pretty") (options "") (descr "Carrier module sockets"))'))
save(OUT/'fp-lib-table',ft)
if table.exists():hashes['fp-lib-table']=hashlib.sha256(table.read_bytes()).hexdigest()
else:hashes['fp-lib-table']=None
(OUT/'source-hashes.json').write_text(json.dumps(hashes,indent=2))

pads=[z for z in fp if key(z)=='pad']
assert len(pads)==38
for x,order in [(0,left),(25.4,right)]:
    row=sorted([z for z in pads if get(z,'at')[1]==x],key=lambda z:get(z,'at')[2])
    assert [z[1] for z in row]==order
    assert all(abs(get(z,'at')[2]-i*2.54)<1e-5 for i,z in enumerate(row))
assert sum(z[1]=='GND' for z in pads)==3
print('Staged assembly revision; verified 38 socket pads and remote part exclusions.')
