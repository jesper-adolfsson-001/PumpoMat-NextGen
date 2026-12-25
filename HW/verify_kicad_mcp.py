import asyncio
import json
import os
import tomllib
from pathlib import Path

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def main():
    config = tomllib.loads((Path.home() / '.codex/config.toml').read_text(encoding='utf-8-sig'))
    server = config['mcp_servers']['kicad']
    params = StdioServerParameters(command=server['command'], args=server['args'],
                                   env={**os.environ, **server['env']}, cwd=server['cwd'])
    async with stdio_client(params) as (reader, writer):
        async with ClientSession(reader, writer) as session:
            initialized = await session.initialize()
            catalog = await session.list_tools()
            project = await session.call_tool('kicad_get_project_info', {})
            print(project.model_dump_json())
            info = await session.call_tool('kicad_get_server_info', {})
            result = {'server': initialized.serverInfo.model_dump(),
                      'tool_count': len(catalog.tools),
                      'project_info': project.model_dump(mode='json'),
                      'tools': [tool.name for tool in catalog.tools],
                      'server_info': info.model_dump(mode='json')}
            Path('kicad-mcp-verification.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
            print(json.dumps({'server': result['server'], 'tool_count': result['tool_count'],
                              'server_info_error': info.isError}))
            if info.isError:
                raise RuntimeError('Server info call failed')


asyncio.run(main())
