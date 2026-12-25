import asyncio, json, os, shutil, tomllib, uuid
from pathlib import Path
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

ROOT = Path(__file__).resolve().parent
OUT = ROOT/'esp32-design'
OUT.mkdir(exist_ok=True)
def uid(): return str(uuid.uuid4())
def q(s): return json.dumps(s)

def module(name, value, pins, width=15.24, height=25.4):
    parts=[f'(symbol "{name}" (pin_names (offset 1.016)) (pin_numbers hide) (in_bom yes) (on_board no)',
           f'(property "Reference" "U" (at 0 {height+5.08} 0) (effects (font (size 1.27 1.27))))',
           f'(property "Value" {q(value)} (at 0 {height+2.54} 0) (effects (font (size 1.27 1.27))))',
           f'(symbol "{name}_0_1" (rectangle (start {-width} {height}) (end {width} {-height}) (stroke (width 0.254) (type default)) (fill (type background))))',
           f'(symbol "{name}_1_1"']
    for number,label,x,y,angle,kind in pins:
        parts.append(f'(pin {kind} line (at {x} {y} {angle}) (length 5.08) (name {q(label)} (effects (font (size 1.27 1.27)))) (number {q(number)} (effects (font (size 1.27 1.27)))))')
    return '\n'.join(parts)+'))'

gpio=['18','23','21','22','27','25','32','33']
u1pins=[(p,'GPIO'+p,20.32,17.78-i*5.08,180,'bidirectional') for i,p in enumerate(gpio)]
u1pins += [('3V3','3V3',-20.32,12.7,0,'power_out'),('5V','USB_5V',-20.32,2.54,0,'power_out'),('GND','GND',-20.32,-12.7,0,'power_out')]
u2pins=[(p,label,-20.32,17.78-i*5.08,0,'input') for i,(p,label) in enumerate([('SCK','SCK / SCL'),('SDA','SDA / MOSI'),('CS','CS'),('DC','DC / A0'),('RST','RESET / RES')])]
u2pins += [('VCC','VCC',0,30.48,270,'power_in'),('GND','GND',0,-30.48,90,'power_in'),('LED','LED / BL',-20.32,-17.78,0,'power_in')]
(OUT/'WiringModules.kicad_sym').write_text('(kicad_symbol_lib (version 20231120) (generator "codex")\n'+module('ESP32_USB','ESP32 USB dev board',u1pins)+'\n'+module('ST7735','ST7735 1.8in 128x160',u2pins)+'\n)',encoding='utf-8')
(OUT/'sym-lib-table').write_text('(sym_lib_table (version 7) (lib (name "WiringModules") (type "KiCad") (uri "${KIPRJMOD}/WiringModules.kicad_sym") (options "") (descr "Logical module connections; not physical header numbering")))',encoding='utf-8')
if not (OUT/'Test001.kicad_pro').exists(): (OUT/'Test001.kicad_pro').write_text('{}')
if not (OUT/'Test001.kicad_sch').exists():
    (OUT/'Test001.kicad_sch').write_text(f'(kicad_sch (version 20250114) (generator "eeschema") (uuid {uid()}) (paper "A4") (lib_symbols))')

symbols=[]
def sym(ref,lib,name,x,y,value,rotation=0):
    symbols.append(dict(reference=ref,library=lib,symbol_name=name,x_mm=x,y_mm=y,value=value,rotation=rotation))
sym('U1','WiringModules','ESP32_USB',63.5,63.5,'ESP32 USB dev board')
sym('U2','WiringModules','ST7735',180.34,63.5,'ST7735 1.8in 128x160')
sym('R1','Device','R',35.56,121.92,'330')
sym('D1','Device','LED',35.56,139.7,'Red LED',90)
for i,x in enumerate([86.36,127.0],2):
    sym(f'R{i}','Device','R',x,116.84,'10k')
    sym(f'SW{i-1}','Switch','SW_Push',x,139.7,f'BUTTON {i-1}')
    sym(f'C{i-1}','Device','C',x+17.78,139.7,'100nF')
sym('JP1','Connector_Generic','Conn_01x03',226.06,121.92,'TFT VCC select')
sym('R4','Device','R',226.06,78.74,'100 (BL limit)')
sym('C3','Device','C',180.34,121.92,'100nF')
sym('C4','Device','C',198.12,121.92,'10uF')

nets=[]
def net(name,*pins): nets.append(dict(name=name,endpoints=list(pins),scope='local'))
for gp,dp,nn in [('18','SCK','TFT_SCK'),('23','SDA','TFT_MOSI'),('21','CS','TFT_CS'),('22','DC','TFT_DC'),('27','RST','TFT_RST')]: net(nn,f'U1.{gp}',f'U2.{dp}')
net('LED_CTRL','U1.25','R1.1')
net('LED_A','R1.2','D1.2')
net('BTN1_N','U1.32','R2.2','SW1.1','C1.1')
net('BTN2_N','U1.33','R3.2','SW2.1','C2.1')
net('+3V3','U1.3V3','R2.1','R3.1','JP1.1','R4.1')
net('+5V','U1.5V','JP1.3')
net('TFT_VCC','JP1.2','U2.VCC','C3.1','C4.1')
net('TFT_BL','R4.2','U2.LED')
net('GND','U1.GND','U2.GND','D1.1','SW1.2','SW2.2','C1.2','C2.2','C3.2','C4.2')
spec=dict(symbols=symbols,nets=nets)
(OUT/'circuit-spec.json').write_text(json.dumps(spec,indent=2))

async def main():
    cfg=tomllib.loads((Path.home()/'.codex/config.toml').read_text(encoding='utf-8-sig'))['mcp_servers']['kicad']
    env={**os.environ,**cfg['env'],'KICAD_MCP_PROJECT_DIR':str(OUT),'KICAD_MCP_WORKSPACE_ROOT':str(OUT),'KICAD_MCP_PROFILE':'expert'}
    params=StdioServerParameters(command=cfg['command'],args=cfg['args'],env=env,cwd=str(OUT))
    async with stdio_client(params) as (r,w):
        async with ClientSession(r,w) as c:
            await c.initialize()
            await c.list_tools()
            for tool,args in [('sch_build_circuit',spec),('sch_set_title_block_info',dict(title='ESP32 - LED, two buttons and ST7735 TFT',rev='A - wiring draft',comment1='Logical signal connections; header positions not specified',comment2='USB powered. Confirm display supply / backlight before wiring.'))]:
                result=await c.call_tool(tool,args)
                (OUT/(tool+'.json')).write_text(result.model_dump_json(indent=2))
                print(tool, result.isError, str(result.content)[:1000])
                if result.isError: raise RuntimeError(tool)

asyncio.run(main())

# Add explanatory notes, leaving the MCP-generated symbols and wiring intact.
notes=[(22.86,17.78,'USB DEVELOPMENT BOARD + SPI TFT'),
       (22.86,22.86,'Follow GPIO / module signal labels, NOT connector positions. Unused board pins omitted.'),
       (22.86,96.52,'U1: power through its USB socket. 3.3 V logic on every GPIO. SD-card socket not used.'),
       (22.86,104.14,'LED OUTPUT'),(76.2,104.14,'ACTIVE-LOW BUTTONS'),(172.72,104.14,'DISPLAY POWER'),
       (22.86,154.94,'GPIO25 HIGH = LED on'),
       (76.2,154.94,'10k pull-ups + 100nF filters'),
       (76.2,160.02,'Use 20 ms debounce in firmware.'),
       (172.72,139.7,'JP1: 1=3V3, 2=TFT VCC, 3=USB 5V'),
       (172.72,144.78,'Fit ONE shunt only; start with 1-2 (3.3 V).'),
       (172.72,149.86,'Use 2-3 ONLY for a verified 5 V VCC module.'),
       (172.72,154.94,'R4 limits backlight current; brightness may be low.'),
       (172.72,160.02,'Confirm onboard backlight resistor before changing R4.'),
       (22.86,170.18,'WIRING SCHEMATIC ONLY - no module footprints assigned. Confirm header order before PCB layout.')]
path=OUT/'Test001.kicad_sch'
text=path.read_text()
blocks=[]
for x,y,t in notes:
    blocks.append(f'(text {q(t)} (at {x} {y} 0) (effects (font (size 1.016 1.016)) (justify left bottom)) (uuid {uid()}))')
path.write_text(text.rstrip()[:-1]+'\n'+'\n'.join(blocks)+'\n)')
