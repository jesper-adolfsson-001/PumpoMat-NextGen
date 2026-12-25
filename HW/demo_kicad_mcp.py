import asyncio
import json
import os
import shutil
import tomllib
from pathlib import Path
from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

PROJECT = (Path(__file__).resolve().parent / 'Test001')

async def main():
    cfg = tomllib.loads((Path.home()/'.codex/config.toml').read_text(encoding='utf-8-sig'))['mcp_servers']['kicad']
    env = {**os.environ, **cfg['env'], 'KICAD_MCP_PROJECT_DIR': str(PROJECT),
           'KICAD_MCP_WORKSPACE_ROOT': str(PROJECT), 'KICAD_MCP_PROFILE': 'expert'}
    schematic = PROJECT/'Test001.kicad_sch'
    backup = schematic.with_suffix('.before-mcp-demo.kicad_sch')
    if backup.exists():
        raise RuntimeError('Demo backup already exists; inspect before repeating')
    shutil.copy2(schematic, backup)
    async with stdio_client(StdioServerParameters(command=cfg['command'], args=cfg['args'], env=env, cwd=str(PROJECT))) as (r,w):
        async with ClientSession(r,w) as client:
            await client.initialize()
            await client.list_tools()
            for name, args in [
                ('sch_add_symbol', dict(library='Device', symbol_name='R', x_mm=101.6, y_mm=76.2, reference='R1', value='1k')),
                ('sch_set_title_block_info', dict(title='MCP connection test', comment1='Created through KiCad MCP Pro')),
            ]:
                result = await client.call_tool(name, args)
                print(name, json.dumps(result.model_dump(mode='json')))
                if result.isError:
                    raise RuntimeError(name+' failed')

asyncio.run(main())
