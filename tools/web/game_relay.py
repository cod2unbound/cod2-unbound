"""Forward each browser's game datagrams to one operator-selected CoD2 server."""
import argparse
import asyncio
import socket
import re
from urllib.parse import urlsplit
from contextlib import closing

from websockets.asyncio.server import serve
from websockets.exceptions import ConnectionClosed


async def run(args):
    identity = None
    if args.local_cod2x_identity:
        origin = urlsplit(args.origin)
        if (args.bind != '127.0.0.1' or
                origin.hostname != '127.0.0.1' or origin.scheme not in ('http', 'https')):
            raise ValueError('Local CoD2x identity requires a loopback browser origin and relay')
        helper = await asyncio.create_subprocess_exec(args.local_cod2x_identity, stdout=asyncio.subprocess.PIPE)
        output, _ = await helper.communicate()
        identity = output.strip()
        if helper.returncode or not re.fullmatch(b'[0-9a-fA-F]{32}', identity):
            raise ValueError('The native client identity provider failed')

    local = args.bind == '127.0.0.1' and urlsplit(args.origin).hostname == '127.0.0.1'
    protocols = (['cod2x.local.v1'] if identity else []) + (['cod2.auth.v1'] if local else [])

    async def session(client):
        authorize = local and client.request.path == "/authorize" and client.subprotocol == 'cod2.auth.v1'
        destination = ('cod2master.activision.com', 20700) if authorize else (args.server, args.port)
        if not authorize and (client.request.path != "/game" or client.subprotocol == "cod2.auth.v1"):
            await client.close(1008, "Unknown game endpoint")
            return
        if identity and not authorize:
            if client.subprotocol != 'cod2x.local.v1':
                await client.close(1008, "CoD2x client required")
                return
            await client.send(identity.decode('ascii'))
        loop = asyncio.get_running_loop()
        with closing(socket.socket(socket.AF_INET, socket.SOCK_DGRAM)) as udp:
            udp.setblocking(False)
            await loop.sock_connect(udp, destination)

            async def to_server():
                async for data in client:
                    if not isinstance(data, bytes):
                        await client.close(1003, "Expected a binary game packet")
                        return
                    if authorize and not data.startswith(b'\xff\xff\xff\xffgetKeyAuthorize '):
                        await client.close(1008, "Unexpected authorization request")
                        return
                    await loop.sock_sendall(udp, data)

            async def to_browser():
                while True:
                    data = await loop.sock_recv(udp, 65535)
                    await client.send(data)

            tasks = [asyncio.create_task(to_server()), asyncio.create_task(to_browser())]
            try:
                done, _ = await asyncio.wait(tasks, return_when=asyncio.FIRST_COMPLETED)
                for task in done:
                    task.result()
            except (ConnectionClosed, ConnectionRefusedError):
                pass
            finally:
                for task in tasks:
                    task.cancel()
                await asyncio.gather(*tasks, return_exceptions=True)

    async with serve(session, args.bind, args.listen, origins=[args.origin],
                     subprotocols=protocols or None,
                     select_subprotocol=lambda _, offered: next((p for p in protocols if p in offered), None),
                     max_size=65507, max_queue=32, compression=None):
        await asyncio.Future()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True)
    parser.add_argument("--port", type=int, default=28960)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--listen", type=int, default=28961)
    parser.add_argument("--origin", required=True, help="Exact origin of the browser client")
    parser.add_argument("--local-cod2x-identity", metavar="HELPER",
                        help="Use the local player's native identity for the configured CoD2x server")
    asyncio.run(run(parser.parse_args()))
