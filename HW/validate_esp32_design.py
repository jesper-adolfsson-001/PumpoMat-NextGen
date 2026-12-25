import json
from pathlib import Path
import xml.etree.ElementTree as ET

root=Path('esp32-design')
spec=json.loads((root/'circuit-spec.json').read_text())
tree=ET.parse(root/'netlist.xml')
actual={n.attrib['name'].lstrip('/'): {x.attrib['ref']+'.'+x.attrib['pin'] for x in n.findall('node') if not x.attrib['ref'].startswith('#')} for n in tree.findall('./nets/net')}
expected={n['name']:set(n['endpoints']) for n in spec['nets']}
assert actual==expected, {'expected':expected,'actual':actual}
erc=json.loads((root/'erc.json').read_text())
violations=[v for sh in erc['sheets'] for v in sh['violations']]
assert not violations,violations
report={'intended_nets':len(expected),'exact_netlist_match':True,'erc_errors_and_warnings':0,'hardware_tested':False}
(root/'validation.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report))
