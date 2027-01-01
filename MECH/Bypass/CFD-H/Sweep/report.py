"""Make a self-contained, offline sweep viewer from the exported measurements."""
from pathlib import Path
import csv, json,base64
here=Path(__file__).resolve().parent
rows=[{k:float(v) for k,v in row.items()} for row in csv.DictReader((here/'results.csv').open())]
assert len(rows)==28
for r in rows:
    k,q=int(r['K']),int(r['total_Lmin'])
    d=here.parents[2]/'tmp/CFD-H/sweep'/(f'K{k}-Q{q}'+('-continued' if q==50 else ''))
    r['img']=base64.b64encode((d/'speed.png').read_bytes()).decode('ascii')
(here/'Flow-study.html').write_text((here/'viewer.template').read_text(encoding='utf8').replace('__DATA__',json.dumps(rows)),encoding='utf8')
