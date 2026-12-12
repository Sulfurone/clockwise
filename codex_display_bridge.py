"""Push the signed-in Codex account's remaining quota to a Clockwise board on the LAN."""

import argparse
import asyncio
import ipaddress
import json
import logging
import os
from pathlib import Path
import socket
import struct
import subprocess


PORT = 42190
ACK = b"CQ1+"
UNAVAILABLE = 255


def runtime_dir():
    return Path(os.environ.get("LOCALAPPDATA", Path.home())) / "ClockwiseCodex"


async def read_limits(codex):
    process = await asyncio.create_subprocess_exec(
        codex, "app-server", "--listen", "stdio://",
        stdin=asyncio.subprocess.PIPE,
        stdout=asyncio.subprocess.PIPE,
        stderr=asyncio.subprocess.DEVNULL,
        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
    )

    async def send(method, **fields):
        message = json.dumps({"method": method, **fields}) + "\n"
        process.stdin.write(message.encode())
        await process.stdin.drain()

    async def receive(request_id):
        while line := await process.stdout.readline():
            try:
                message = json.loads(line)
            except ValueError:
                continue
            if not isinstance(message, dict) or message.get("id") != request_id:
                continue
            if message.get("error"):
                method = "initialize" if request_id == 0 else "account/rateLimits/read"
                raise RuntimeError(f"Codex rejected {method}")
            return message["result"]
        raise RuntimeError("Codex app-server exited before replying")

    try:
        client = {"name": "clockwise_codex_display", "title": "Clockwise Codex Display", "version": "1.0.0"}
        await send("initialize", id=0, params={"clientInfo": client})
        await asyncio.wait_for(receive(0), timeout=20)
        await send("initialized", params={})
        await send("account/rateLimits/read", id=1)
        return await asyncio.wait_for(receive(1), timeout=20)
    finally:
        process.stdin.close()
        try:
            await asyncio.wait_for(process.communicate(), timeout=3)
        except TimeoutError:
            if process.returncode is None:
                process.kill()
            await process.communicate()


def window_values(window):
    window = window or {}
    minutes = window.get("windowDurationMins")
    used = window.get("usedPercent")
    duration = minutes if type(minutes) is int and 0 < minutes <= 65535 else 0
    remaining = 100 - max(0, min(100, used)) if type(used) is int else UNAVAILABLE
    return duration, remaining


def main_windows(limits):
    by_limit = limits.get("rateLimitsByLimitId") or {}
    bucket = by_limit.get("codex")
    if bucket is None:
        legacy = limits.get("rateLimits") or {}
        bucket = legacy if legacy.get("limitId") in (None, "codex") else {}
    return window_values(bucket.get("primary")), window_values(bucket.get("secondary"))


def send_to_display(host, windows):
    address = socket.gethostbyname(host)
    if not ipaddress.IPv4Address(address).is_private:
        raise ValueError("the display must resolve to a private IPv4 address")
    payload = struct.pack("!3sHBHB", b"CQ1", *windows[0], *windows[1])
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as connection:
        connection.settimeout(1.5)
        connection.connect((address, PORT))
        for _ in range(3):
            connection.send(payload)
            try:
                if connection.recv(32) == ACK:
                    return
            except TimeoutError:
                continue
    raise TimeoutError(f"no acknowledgement from {host}")


async def bridge(args):
    previous = None
    last_error = None
    while True:
        try:
            windows = main_windows(await read_limits(args.codex))
            await asyncio.to_thread(send_to_display, args.host, windows)
            if windows != previous or last_error is not None:
                summary = ", ".join(
                    f"{duration}m {remaining}%" if remaining != UNAVAILABLE else f"{duration}m unavailable"
                    for duration, remaining in windows
                )
                logging.info("Display acknowledged %s remaining", summary)
            previous = windows
            last_error = None
            if args.once:
                return 0
        except (OSError, RuntimeError, ValueError) as error:
            message = str(error) or error.__class__.__name__
            if message != last_error:
                logging.warning("%s", message)
            last_error = message
            if args.once:
                return 1
        await asyncio.sleep(args.interval)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="clockwise.local", help="Clockwise hostname or LAN IPv4 address")
    parser.add_argument("--codex", default="codex", help="path to the Codex CLI executable")
    parser.add_argument("--interval", type=int, default=60, help="seconds between live quota reads (min 30)")
    parser.add_argument("--once", action="store_true", help="read once and wait for the display to acknowledge")
    args = parser.parse_args()
    if args.interval < 30:
        parser.error("--interval must be at least 30 seconds")
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    if args.once or os.name != "nt":
        return asyncio.run(bridge(args))

    import msvcrt

    state_dir = runtime_dir()
    state_dir.mkdir(parents=True, exist_ok=True)
    with (state_dir / "bridge.lock").open("a+b") as lock:
        lock.seek(0)
        try:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except PermissionError:
            logging.info("The display bridge is already running")
            return 0
        return asyncio.run(bridge(args))


if __name__ == "__main__":
    raise SystemExit(main())
