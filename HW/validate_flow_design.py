import json,xml.etree.ElementTree as E
from pathlib import Path
root=Path('esp32-flow-design')
expected={n['name']:set(n['endpoints']) for n in json.loads((root/'expected-nets.json').read_text())}
tree=E.parse(root/'netlist.xml')
actual={n.attrib['name'].lstrip('/'):set(p.attrib['ref']+'.'+p.attrib['pin'] for p in n.findall('node') if not p.attrib['ref'].startswith('#')) for n in tree.findall('./nets/net')}
assert actual==expected,{'expected':expected,'actual':actual}
erc=json.loads((root/'erc.json').read_text())
violations=[v for sh in erc['sheets'] for v in sh['violations']]
assert not violations,violations
report={'exact_netlist_match':True,'verified_nets':len(expected),'schematic_sheets':len(erc['sheets']),'erc_errors_and_warnings':0,'gpio_assignments':{'LED':16,'YF-B1':25,'YF-B10':26},'hardware_tested_by_agent':False}
(root/'validation.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
