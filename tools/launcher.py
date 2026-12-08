"""Forward a loopback port to the HTTP WebUI shown on the Cardputer ADV."""
import argparse
import asyncio
import ipaddress


async def copy_stream(reader, writer):
    while data := await reader.read(65536):
        writer.write(data)
        await writer.drain()
    if writer.can_write_eof():
        writer.write_eof()


async def forward(reader, writer, address):
    peer = None
    try:
        source, peer = await asyncio.wait_for(asyncio.open_connection(address, 80), 5)
        await asyncio.gather(copy_stream(reader, peer), copy_stream(source, writer))
    except (OSError, asyncio.TimeoutError) as error:
        print(f"Launcher connection failed: {error}", flush=True)
    finally:
        writer.close()
        if peer:
            peer.close()


async def serve(address, port):
    server = await asyncio.start_server(
        lambda reader, writer: forward(reader, writer, address), "127.0.0.1", port
    )
    async with server:
        print(f"Open http://127.0.0.1:{port}/ (Ctrl+C to stop)", flush=True)
        await server.serve_forever()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("address", type=ipaddress.IPv4Address, help="Launcher Wi-Fi IPv4 address")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    try:
        asyncio.run(serve(str(args.address), args.port))
    except KeyboardInterrupt:
        pass
