"""Netlist/footprint checks and explicit restart-sequence regression scenarios.

Digital scenarios model stable logic states, not analogue timing or component faults.
"""
from pathlib import Path
import csv,json,xml.etree.ElementTree as E
import sexpdata as s
P=Path('esp32-tank-design')
expected={k:set(v) for k,v in json.loads((P/'expected-nets.json').read_text()).items()}
expected.update({'unconnected-(U13-Pad12)':{'U13.12'},'unconnected-(U15A-~{Q}-Pad6)':{'U15.6'},'unconnected-(U15B-~{Q}-Pad8)':{'U15.8'}})
t=E.parse(P/'netlist.xml')
actual={n.attrib['name'].lstrip('/'):set(z.attrib['ref']+'.'+z.attrib['pin'] for z in n.findall('node') if not z.attrib['ref'].startswith('#')) for n in t.findall('./nets/net')}
assert actual==expected, {k:(actual.get(k),expected.get(k)) for k in actual.keys()|expected.keys() if actual.get(k)!=expected.get(k)}
erc=json.loads((P/'erc.json').read_text());assert not [v for sh in erc['sheets'] for v in sh['violations']]
pin_net={p:n for n,eps in actual.items() for p in eps}
def net(p):return pin_net[p]
for i,tag in enumerate(['PUMP','VALVE']):
    top,bottom=2+i*4,4+i*4
    assert net(f'Q{top}.2')==f'{tag}_COIL_MINUS'
    assert net(f'Q{top}.3')==net(f'Q{bottom}.2')==f'{tag}_SERIES'
    assert net(f'Q{bottom}.3')=='GND_FIELD'
    for j,q in enumerate([top,bottom]):
        z=6+i*4+j; rev=14+i*2+j;op=16+i*2+j;pd=45+i*20+j*10
        assert net(f'Q{q}.1')==net(f'D{z}.1')==net(f'R{pd}.1')==net(f'U{op}.3')==net(f'D{rev}.2')
        assert net(f'Q{q}.3')==net(f'D{z}.2')==net(f'R{pd}.2')
        assert net(f'U{op}.4')==net(f'D{rev}.1')
    d,tvs=8+i*4,9+i*4
    assert net(f'D{d}.2')==f'{tag}_COIL_MINUS'
    assert net(f'D{d}.1')==net(f'D{tvs}.1')==f'{tag}_CLAMP_MID'
    assert net(f'D{tvs}.2')=='+24V_FIELD'
assert net('U15.4')==net('U15.10')=='+3V3'
assert net('U15.1')=='PUMP_CLEAR_N' and net('U15.13')=='VALVE_CLEAR_N'
assert net('U15.2')=='PUMP_CMD_OFF' and net('U15.12')=='VALVE_CMD_OFF'
assert net('U15.3')=='PUMP_CLOCK' and net('U15.11')=='VALVE_CLOCK'
assert net('U12.1')=='GND' and net('U12.2')=='LOGIC_OK' and net('U12.3')=='+3V3'
assert net('U10.1')=='FIELD_SINK' and net('U10.2')=='FIELD_REF' and net('U10.3')=='GND_FIELD'
assert net('U1.25')=='FLOW_B1' and net('U1.26')=='FLOW_B10' and net('U1.16')=='LED_CTRL'
assert net('U1.17')=='PUMP_CMD' and net('U1.19')=='VALVE_CMD'
assert net('U1.13')=='PUMP_REARM' and net('U1.14')=='VALVE_REARM'
assert net('U1.34')=='LOW_LEVEL_OK' and net('U1.35')=='HIGH_LEVEL_OK'

def key(z):return str(z[0]) if isinstance(z,list) and z else ''
new=json.loads((P/'new-components.json').read_text())
for ref,c in new.items():
    if ref in ['J2','J3','J4','J5']:continue
    assert c.get('LCSC') and c.get('MPN') and c.get('Footprint'),ref
    lib,name=c['Footprint'].split(':')
    fp=P/'CarrierModules.pretty'/(name+'.kicad_mod') if lib=='CarrierModules' else Path('C:/Program Files/KiCad/10.0/share/kicad/footprints')/(lib+'.pretty')/(name+'.kicad_mod')
    assert fp.exists(),fp
    pads={str(z[1]) for z in s.load(fp.open(encoding='utf8')) if key(z)=='pad'}
    pins={p.split('.')[1] for p in pin_net if p.startswith(ref+'.')}
    assert pins<=pads,(ref,pins,pads)
for ref in ['R5','R7']:
    d=s.load((P/'FlowInputs.kicad_sch').open(encoding='utf8'))
    z=next(z for z in d if key(z)=='symbol' and any(key(v)=='property' and v[1:3]==['Reference',ref] for v in z))
    assert str(next(v[1] for v in z if key(v)=='on_board'))=='no'
    assert str(next(v[1] for v in z if key(v)=='in_bom'))=='no'

# Evaluate the HC14/HC08/DFF signal paths from the exported netlist.
inv=[(9,8),(11,10),(1,2),(3,4),(5,6)]
ands=[(1,2,3),(4,5,6),(9,10,8),(12,13,11)]
class Circuit:
    def __init__(self):self.q=[False,False];self.clk=[False,False]
    def step(self,lo=True,hi=True,field=True,logic=True,cmd=(False,False),arm=(False,False)):
        vals={'LOW_LEVEL_OK':lo,'HIGH_LEVEL_OK':hi,'FIELD_OK_RAW':not field,'LOGIC_OK':logic,'PUMP_CMD_OFF':not cmd[0],'VALVE_CMD_OFF':not cmd[1],'PUMP_REARM':arm[0],'VALVE_REARM':arm[1]}
        for a,b in inv:vals[net('U13.'+str(b))]=not vals[net('U13.'+str(a))]
        for a,b,c in ands:vals[net('U14.'+str(c))]=vals[net('U14.'+str(a))] and vals[net('U14.'+str(b))]
        for i,(c,d,k) in enumerate([(1,2,3),(13,12,11)]):
            clock=vals[net('U15.'+str(k))]
            if not vals[net('U15.'+str(c))]:self.q[i]=False
            elif clock and not self.clk[i]:self.q[i]=vals[net('U15.'+str(d))]
            self.clk[i]=clock
        return tuple(self.q),tuple(q and c for q,c in zip(self.q,cmd))
scenarios=[]
def check(name,result,want):assert result==want,(name,result,want);scenarios.append(name)
c=Circuit()
check('power-up unsafe',c.step(logic=False,arm=(True,True)),((False,False),(False,False)))
check('held rearm through startup cannot arm',c.step(arm=(True,True)),((False,False),(False,False)))
c.step();check('fresh pulses arm both without running',c.step(arm=(True,True)),((True,True),(False,False)))
check('commands energize both',c.step(cmd=(True,True)),((True,True),(True,True)))
check('empty trips pump only',c.step(lo=False,cmd=(True,True)),((False,True),(False,True)))
check('float restoration does not restart',c.step(cmd=(True,True)),((False,True),(False,True)))
check('stuck-high command blocks fresh rearm',c.step(cmd=(True,True),arm=(True,False)),((False,True),(False,True)))
check('command-low alone does not rearm',c.step(cmd=(False,True),arm=(True,False)),((False,True),(False,True)))
c.step(cmd=(False,True));check('valid pump rearm',c.step(cmd=(False,True),arm=(True,False)),((True,True),(False,True)))
check('full trips valve only',c.step(hi=False,cmd=(True,True)),((True,False),(True,False)))
check('trip overrides simultaneous rearm',c.step(lo=False,hi=False,arm=(True,True)),((False,False),(False,False)))
check('held-high rearm through float restoration',c.step(arm=(True,True)),((False,False),(False,False)))
c.step();c.step(arm=(True,True));check('field brownout disarms both',c.step(field=False,cmd=(True,True)),((False,False),(False,False)))
check('field restoration cannot restart',c.step(cmd=(True,True)),((False,False),(False,False)))
c.step();c.step(arm=(True,True));check('logic brownout disarms both',c.step(logic=False,cmd=(True,True)),((False,False),(False,False)))
check('logic restoration with no new pulse',c.step(cmd=(True,True)),((False,False),(False,False)))
check('MCU reset low pins does not rearm',c.step(),((False,False),(False,False)))

with (P/'TANK-BOM.csv').open('w',newline='',encoding='utf8') as f:
    w=csv.writer(f);w.writerow(['Designator','Value','MPN','LCSC','Footprint','JLCPCB Class'])
    for ref,c in new.items():w.writerow([ref,c['value'],c.get('MPN','TBD'),c.get('LCSC','TBD'),c.get('Footprint',''),c.get('JLCPCB Class','Connector pending')])
report={'erc_violations':0,'nets_verified':len(actual),'new_components':len(new),'scenario_count':len(scenarios),'scenarios':scenarios,'ground_domains_separate':net('Q2.3')!='GND','remote_flow_pullups_excluded':True,'analogue_simulation':False,'hardware_tested':False,'pending_connectors':['J2','J3','J4','J5']}
(P/'validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
