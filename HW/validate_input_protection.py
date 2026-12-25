from pathlib import Path
import itertools, json, xml.etree.ElementTree as E
import sexpdata as s
p=Path('esp32-protected-design')
expected={n['name']:set(n['endpoints']) for n in json.loads((p/'expected-nets.json').read_text())}
tree=E.parse(p/'netlist.xml')
actual={n.attrib['name'].lstrip('/'):set(z.attrib['ref']+'.'+z.attrib['pin'] for z in n.findall('node') if not z.attrib['ref'].startswith('#')) for n in tree.findall('./nets/net')}
assert actual==expected,{'unexpected':actual,'expected':expected}
erc=json.loads((p/'erc.json').read_text());assert not [v for sh in erc['sheets'] for v in sh['violations']]
def key(x):return str(x[0]) if isinstance(x,list) and x else ''
def get(x,k):return next(z for z in x if key(z)==k)
def prop(x,n):return next(z[2] for z in x if key(z)=='property' and z[1]==n)
d=s.load((p/'FlowInputs.kicad_sch').open(encoding='utf-8'))
parts={prop(z,'Reference'):z for z in d if key(z)=='symbol'}
for r in ['R5','R7']:
    assert str(get(parts[r],'on_board')[1])=='no'
    assert str(get(parts[r],'in_bom')[1])=='no'
    assert prop(parts[r],'Footprint')==''
for i in range(9,15):
    assert prop(parts['R'+str(i)],'LCSC')=='C4410'
    assert str(get(parts['R'+str(i)],'on_board')[1])=='yes'
for r in ['D2','D3']:assert prop(parts[r],'LCSC')=='C2128'
for r in ['R6','R8']:assert prop(parts[r],'Value')=='10k' and prop(parts[r],'LCSC')=='C25804'
# Conservative +/-30 V sustained signal miswire: no credit for diode forward drop.
corners=list(itertools.product([990.,1010.],repeat=3))
max_power=max((30/sum(rs))**2*r for rs in corners for r in rs)
assert max_power<0.11
max_current=30/(3*990)
normal_current=(24-1.2)/13000
min_current=(20.4-1.4)/(10100+3030)
required_ctr=((3.465-0.3)/9900)/min_current
report={'nets_verified':len(actual),'erc_violations':0,'remote_resistors_excluded':True,
        'normal_LED_current_mA':normal_current*1000,'assumed_supply_range_V':[20.4,28.8],
        'signal_fault_calculation_V':[-30,30],'max_resistor_power_W_at_30V':max_power,
        'max_fault_current_mA':max_current*1000,'required_effective_CTR_at_low_VCE_percent':required_ctr*100,
        'low_current_optocoupler_operation_requires_hardware_validation':True,
        'surge_qualification_performed':False}
(p/'validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
