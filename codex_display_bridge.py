"""Push signed-in Codex and Gemini remaining quotas to the LED matrix on the LAN.

Supports reading quotas via Cockpit Tools (`cockpit-cli-bundled.exe`, auto-detected
from PATH or Windows Uninstall registry) as well as official `codex` / `agy` CLIs.
"""

import argparse
import asyncio
import ipaddress
import json
import logging
import os
from pathlib import Path
import shutil
import signal
import socket
import struct
import subprocess
import time


PORT = 42190
ACK = b"CQ2+"
STANDBY_ACK = b"CQ0+"
UNAVAILABLE = 255
EMPTY_WINDOW = (0, UNAVAILABLE)
EMPTY_PAIR = (EMPTY_WINDOW, EMPTY_WINDOW)


def runtime_dir():
    return Path(os.environ.get("LOCALAPPDATA", Path.home())) / "ClockwiseCodex"


def find_cockpit_cli(explicit=None):
    """Locate cockpit-cli / cockpit-cli-bundled.exe from arg, PATH, or Windows registry."""
    if explicit:
        path = Path(explicit)
        if path.is_file():
            return str(path)
        found = shutil.which(explicit)
        if found:
            return found
        raise FileNotFoundError(f"Cockpit CLI not found: {explicit}")

    for name in ("cockpit-cli", "cockpit-cli-bundled", "cockpit-cli-bundled.exe"):
        found = shutil.which(name)
        if found:
            return found

    candidates = []
    if os.name == "nt":
        import winreg

        for root in (winreg.HKEY_CURRENT_USER, winreg.HKEY_LOCAL_MACHINE):
            for sub in (
                r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall",
                r"SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall",
            ):
                try:
                    with winreg.OpenKey(root, sub) as key:
                        for i in range(winreg.QueryInfoKey(key)[0]):
                            try:
                                with winreg.OpenKey(key, winreg.EnumKey(key, i)) as sk:
                                    display_name = str(winreg.QueryValueEx(sk, "DisplayName")[0])
                                    if "cockpit" not in display_name.lower():
                                        continue
                                    install_loc = str(winreg.QueryValueEx(sk, "InstallLocation")[0]).strip().strip('"')
                                    if install_loc:
                                        candidates.append(Path(install_loc))
                            except OSError:
                                pass
                except OSError:
                    pass

        for env_key in ("LOCALAPPDATA", "ProgramFiles", "ProgramFiles(x86)"):
            base = os.environ.get(env_key)
            if base:
                candidates.append(Path(base) / "Cockpit Tools")
                candidates.append(Path(base) / "Programs" / "Cockpit Tools")

    for directory in candidates:
        for exe in ("cockpit-cli-bundled.exe", "cockpit-cli.exe", "cockpit-cli"):
            candidate = directory / exe
            if candidate.is_file():
                return str(candidate)
    return None


async def _run_json_command(*cmd, timeout=25):
    process = await asyncio.create_subprocess_exec(
        *cmd,
        stdin=asyncio.subprocess.DEVNULL,
        stdout=asyncio.subprocess.PIPE,
        stderr=asyncio.subprocess.PIPE,
        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
    )
    try:
        stdout, stderr = await asyncio.wait_for(process.communicate(), timeout=timeout)
    except TimeoutError:
        if process.returncode is None:
            process.kill()
        await process.communicate()
        raise RuntimeError(f"{Path(cmd[0]).name} timed out")

    out_text = stdout.decode("utf-8", errors="replace").strip()
    err_text = stderr.decode("utf-8", errors="replace").strip()
    if process.returncode != 0:
        detail = err_text or out_text or f"exit code {process.returncode}"
        raise RuntimeError(f"{Path(cmd[0]).name} failed: {detail}")

    try:
        return json.loads(out_text)
    except ValueError as error:
        raise RuntimeError(f"{Path(cmd[0]).name} returned invalid JSON") from error


def _clamp_percent(value):
    return max(0, min(100, int(round(value))))


def _extract_remaining_percent(bucket):
    if not isinstance(bucket, dict):
        return UNAVAILABLE
    for key in ("remainingFraction", "remaining_fraction"):
        val = bucket.get(key)
        if isinstance(val, (int, float)) and not isinstance(val, bool):
            return _clamp_percent(val * 100.0 if val <= 1.0 else val)
    for key in ("remainingPercent", "remaining_percent", "percentage", "remaining"):
        val = bucket.get(key)
        if isinstance(val, (int, float)) and not isinstance(val, bool):
            return _clamp_percent(val * 100.0 if 0.0 <= val <= 1.0 and isinstance(val, float) else val)
    for key in ("usedFraction", "used_fraction"):
        val = bucket.get(key)
        if isinstance(val, (int, float)) and not isinstance(val, bool):
            return _clamp_percent((1.0 - val) * 100.0)
    for key in ("usedPercent", "used_percent"):
        val = bucket.get(key)
        if isinstance(val, (int, float)) and not isinstance(val, bool):
            return _clamp_percent(100.0 - val)
    return UNAVAILABLE


def parse_cockpit_codex_quota(payload):
    """Parse `cockpit-cli account quota codex <id> --json` into ((5h_min, pct), (7d_min, pct))."""
    quota = payload.get("quota") if isinstance(payload, dict) else None
    data = quota.get("data") if isinstance(quota, dict) else None
    if not isinstance(data, dict):
        raise RuntimeError("Cockpit Tools returned no Codex quota data")

    def read_bucket(key, default_minutes):
        entry = data.get(key)
        if not isinstance(entry, dict):
            return EMPTY_WINDOW
        mins = entry.get("windowMinutes")
        duration = mins if type(mins) is int and 0 < mins <= 65535 else default_minutes
        rem = _extract_remaining_percent(entry)
        return (duration, rem) if rem != UNAVAILABLE else EMPTY_WINDOW

    primary = read_bucket("hourly", 300)
    secondary = read_bucket("weekly", 10080)
    if primary[1] == UNAVAILABLE and secondary[1] == UNAVAILABLE:
        raise RuntimeError("Cockpit Tools Codex quota unavailable")
    return primary, secondary


def parse_cockpit_antigravity_quota(payload):
    """Parse `cockpit-cli account quota antigravity <id> --json` for Gemini 5H & 7D limits."""
    quota = payload.get("quota") if isinstance(payload, dict) else None
    data = quota.get("data") if isinstance(quota, dict) else None
    models = data.get("models") if isinstance(data, dict) else None
    if not isinstance(models, list):
        raise RuntimeError("Cockpit Tools returned no Antigravity quota models")

    primary = EMPTY_WINDOW
    secondary = EMPTY_WINDOW
    gemini_model_pcts = []

    for entry in models:
        if not isinstance(entry, dict):
            continue
        rem = _extract_remaining_percent(entry)
        if rem == UNAVAILABLE:
            continue
        name = str(entry.get("name") or "").strip().lower()
        display_name = str(entry.get("display_name") or "").strip().lower()

        if name == "gemini-5h":
            primary = (300, rem)
        elif name == "gemini-weekly":
            secondary = (10080, rem)
        elif "gemini" in display_name or "gemini" in name:
            gemini_model_pcts.append(rem)

    if primary[1] == UNAVAILABLE and gemini_model_pcts:
        primary = (300, min(gemini_model_pcts))

    if primary[1] == UNAVAILABLE and secondary[1] == UNAVAILABLE:
        raise RuntimeError("Cockpit Tools Antigravity Gemini quota unavailable")
    return primary, secondary


async def _pick_cockpit_account(cli, platform, explicit_id=None):
    if explicit_id:
        return explicit_id
    if platform == "codex":
        try:
            status = await _run_json_command(cli, "account", "codex-status", "--json", timeout=10)
            bound = status.get("boundAccountId") if isinstance(status, dict) else None
            if bound:
                return str(bound)
        except RuntimeError:
            pass

    accounts = await _run_json_command(cli, "account", "list", platform, "--json", timeout=10)
    items = accounts if isinstance(accounts, list) else (accounts.get("accounts") if isinstance(accounts, dict) else [])
    if not items:
        raise RuntimeError(f"No saved {platform} account in Cockpit Tools")
    for item in items:
        if isinstance(item, dict) and (item.get("current") or item.get("is_current") or item.get("active")):
            acc_id = item.get("id") or item.get("accountId") or item.get("account_id")
            if acc_id:
                return str(acc_id)
    first = items[0]
    acc_id = first.get("id") or first.get("accountId") or first.get("account_id") if isinstance(first, dict) else None
    if not acc_id:
        raise RuntimeError(f"Unable to resolve {platform} account ID in Cockpit Tools")
    return str(acc_id)


async def read_cockpit_quota(cli, platform, parser_fn, explicit_id=None, max_age=300, force_refresh=False):
    account_id = await _pick_cockpit_account(cli, platform, explicit_id=explicit_id)
    args = [cli, "account", "quota", platform, account_id, "--json"]
    if force_refresh:
        args.append("--refresh")
    payload = await _run_json_command(*args, timeout=25)

    if not force_refresh:
        quota = payload.get("quota") if isinstance(payload, dict) else None
        updated_at = quota.get("updatedAt") if isinstance(quota, dict) else None
        status = quota.get("status") if isinstance(quota, dict) else None
        # Trust Cockpit Tools' own background cache (40ms read) unless missing or >max_age old.
        stale = (
            status != "available"
            or not isinstance(updated_at, (int, float))
            or (time.time() - float(updated_at)) > max_age
        )
        if stale:
            try:
                payload = await _run_json_command(
                    cli, "account", "quota", platform, account_id, "--json", "--refresh", timeout=20
                )
            except RuntimeError:
                if status != "available":
                    raise
    return parser_fn(payload)


async def read_codex_limits(codex):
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


def _classify_gemini_bucket(bucket):
    mins = bucket.get("windowDurationMins") or bucket.get("window_duration_mins")
    if isinstance(mins, int) and 0 < mins <= 65535:
        return ("primary" if mins <= 1440 else "secondary"), mins

    label = " ".join(
        str(bucket.get(k) or "")
        for k in ("window", "bucketId", "bucket_id", "displayName", "display_name", "name")
    ).lower()
    if any(tok in label for tok in ("5h", "5-hour", "five hour", "five-hour", "short", "primary", "session", "daily", "24h")):
        return "primary", 300
    if any(tok in label for tok in ("week", "7d", "7-day", "secondary")):
        return "secondary", 10080
    return "unknown", 0


def parse_gemini_usage(payload):
    """Extract (primary_5h, secondary_7d) windows from `agy usage --json` output."""
    if not isinstance(payload, dict):
        return EMPTY_PAIR

    container = payload
    for key in ("command", "result", "data"):
        sub = container.get(key)
        if isinstance(sub, dict):
            container = sub

    groups = container.get("groups")
    if not isinstance(groups, list):
        groups = payload.get("groups") if isinstance(payload.get("groups"), list) else []

    buckets = []
    for group in groups:
        if not isinstance(group, dict):
            continue
        group_text = " ".join(
            str(group.get(k) or "")
            for k in ("displayName", "display_name", "groupId", "group_id", "name", "description")
        ).lower()
        if "gemini" in group_text:
            group_buckets = group.get("buckets")
            if isinstance(group_buckets, list):
                buckets.extend(b for b in group_buckets if isinstance(b, dict))
            elif _extract_remaining_percent(group) != UNAVAILABLE:
                buckets.append(group)

    if not buckets:
        for list_key in ("buckets", "models", "quotas"):
            entries = container.get(list_key)
            if isinstance(entries, list):
                for entry in entries:
                    if not isinstance(entry, dict):
                        continue
                    text = " ".join(
                        str(entry.get(k) or "")
                        for k in ("bucketId", "modelId", "displayName", "name", "id")
                    ).lower()
                    if "gemini" in text:
                        buckets.append(entry)

    if not buckets:
        raise RuntimeError("Gemini quota group not found in agy usage output")

    primary = EMPTY_WINDOW
    secondary = EMPTY_WINDOW
    extras = []

    for bucket in buckets:
        remaining = _extract_remaining_percent(bucket)
        if remaining == UNAVAILABLE:
            continue
        kind, duration = _classify_gemini_bucket(bucket)
        if kind == "primary":
            if primary[1] == UNAVAILABLE or remaining < primary[1]:
                primary = (duration or 300, remaining)
        elif kind == "secondary":
            if secondary[1] == UNAVAILABLE or remaining < secondary[1]:
                secondary = (duration or 10080, remaining)
        else:
            extras.append((duration, remaining))

    for extra in extras:
        if primary[1] == UNAVAILABLE:
            primary = extra
        elif secondary[1] == UNAVAILABLE:
            secondary = extra

    if primary[1] == UNAVAILABLE and secondary[1] == UNAVAILABLE:
        raise RuntimeError("No readable Gemini remaining quota in agy usage output")
    return primary, secondary


async def read_gemini_limits(agy):
    payload = await _run_json_command(agy, "usage", "--json", timeout=20)
    return parse_gemini_usage(payload)


def send_to_display(host, codex_windows, gemini_windows):
    address = socket.gethostbyname(host)
    if not ipaddress.IPv4Address(address).is_private:
        raise ValueError("the display must resolve to a private IPv4 address")
    payload = struct.pack(
        "!3sHBHBHBHB",
        b"CQ2",
        *codex_windows[0],
        *codex_windows[1],
        *gemini_windows[0],
        *gemini_windows[1],
    )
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


def send_standby(host):
    """Notify the display that the PC is shutting down so it switches to clock immediately."""
    try:
        address = socket.gethostbyname(host)
        if not ipaddress.IPv4Address(address).is_private:
            return
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as connection:
            connection.settimeout(0.8)
            connection.connect((address, PORT))
            for _ in range(2):
                connection.send(b"CQ0")
                try:
                    if connection.recv(32) == STANDBY_ACK:
                        return
                except TimeoutError:
                    continue
    except (OSError, ValueError):
        pass


def _install_shutdown_hook(host):
    """Send CQ0 standby packet when Windows shuts down, logs off, or closes the bridge."""
    sent = {"done": False}

    def notify_once():
        if not sent["done"]:
            sent["done"] = True
            send_standby(host)

    def handle_signal(_signum, _frame):
        notify_once()
        raise SystemExit(0)

    for sig_name in ("SIGINT", "SIGTERM"):
        sig = getattr(signal, sig_name, None)
        if sig is not None:
            try:
                signal.signal(sig, handle_signal)
            except (OSError, ValueError):
                pass

    if os.name == "nt":
        import ctypes

        handler_type = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_uint)

        def win_ctrl_handler(ctrl_type):
            # 0=CTRL_C, 1=CTRL_BREAK, 2=CTRL_CLOSE, 5=CTRL_LOGOFF, 6=CTRL_SHUTDOWN
            if ctrl_type in (0, 1, 2, 5, 6):
                notify_once()
            return False

        callback = handler_type(win_ctrl_handler)
        ctypes.windll.kernel32.SetConsoleCtrlHandler(callback, True)
        return callback, notify_once

    return None, notify_once


def _format_pair(name, windows):
    parts = [
        f"{duration}m {remaining}%" if remaining != UNAVAILABLE else "--"
        for duration, remaining in windows
    ]
    return f"{name}[{', '.join(parts)}]"


async def read_all_quotas(args, cockpit_cli):
    max_age = max(args.interval * 5, 300)

    async def fetch_codex():
        if args.no_codex:
            return EMPTY_PAIR
        if args.source in ("auto", "cockpit") and cockpit_cli:
            try:
                return await read_cockpit_quota(
                    cockpit_cli, "codex", parse_cockpit_codex_quota,
                    explicit_id=args.codex_account, max_age=max_age, force_refresh=args.refresh,
                )
            except (OSError, RuntimeError):
                if args.source == "cockpit":
                    raise
        return main_windows(await read_codex_limits(args.codex))

    async def fetch_gemini():
        if args.no_gemini:
            return EMPTY_PAIR
        if args.source in ("auto", "cockpit") and cockpit_cli:
            try:
                return await read_cockpit_quota(
                    cockpit_cli, "antigravity", parse_cockpit_antigravity_quota,
                    explicit_id=args.gemini_account, max_age=max_age, force_refresh=args.refresh,
                )
            except (OSError, RuntimeError):
                if args.source == "cockpit":
                    raise
        return await read_gemini_limits(args.agy)

    return await asyncio.gather(fetch_codex(), fetch_gemini(), return_exceptions=True)


async def bridge(args):
    cockpit_cli = None
    if args.source in ("auto", "cockpit"):
        try:
            cockpit_cli = find_cockpit_cli(args.cockpit_cli)
        except FileNotFoundError as error:
            if args.source == "cockpit":
                logging.error("%s", error)
                return 1
            logging.warning("%s; falling back to direct CLIs", error)
        if cockpit_cli:
            logging.info("Using Cockpit Tools CLI: %s", cockpit_cli)
        elif args.source == "cockpit":
            logging.error("Cockpit Tools CLI not found")
            return 1

    previous = None
    last_errors = {"codex": None, "gemini": None, "send": None}
    while True:
        codex_res, gemini_res = await read_all_quotas(args, cockpit_cli)

        if isinstance(codex_res, Exception):
            msg = str(codex_res) or codex_res.__class__.__name__
            if msg != last_errors["codex"]:
                logging.warning("Codex: %s", msg)
            last_errors["codex"] = msg
            codex_windows = EMPTY_PAIR
        else:
            last_errors["codex"] = None
            codex_windows = codex_res

        if isinstance(gemini_res, Exception):
            msg = str(gemini_res) or gemini_res.__class__.__name__
            if msg != last_errors["gemini"]:
                logging.warning("Gemini: %s", msg)
            last_errors["gemini"] = msg
            gemini_windows = EMPTY_PAIR
        else:
            last_errors["gemini"] = None
            gemini_windows = gemini_res

        if codex_windows == EMPTY_PAIR and gemini_windows == EMPTY_PAIR:
            if args.once:
                return 1
            await asyncio.sleep(args.interval)
            continue

        snapshot = (codex_windows, gemini_windows)
        try:
            await asyncio.to_thread(send_to_display, args.host, codex_windows, gemini_windows)
            if snapshot != previous or last_errors["send"] is not None:
                logging.info(
                    "Display acknowledged %s %s",
                    _format_pair("Codex", codex_windows),
                    _format_pair("Gemini", gemini_windows),
                )
            previous = snapshot
            last_errors["send"] = None
            if args.once:
                return 0
        except (OSError, RuntimeError, ValueError) as error:
            message = str(error) or error.__class__.__name__
            if message != last_errors["send"]:
                logging.warning("Display: %s", message)
            last_errors["send"] = message
            if args.once:
                return 1
        await asyncio.sleep(args.interval)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="clockwise.local", help="Display hostname or LAN IPv4 address")
    parser.add_argument(
        "--source",
        choices=("auto", "cockpit", "cli"),
        default="auto",
        help="quota source: auto (prefer Cockpit Tools, fallback to CLIs), cockpit, or cli",
    )
    parser.add_argument("--cockpit-cli", default=None, help="path to cockpit-cli-bundled.exe")
    parser.add_argument("--codex-account", default=None, help="optional Cockpit Tools Codex account ID")
    parser.add_argument("--gemini-account", default=None, help="optional Cockpit Tools Antigravity account ID")
    parser.add_argument("--refresh", action="store_true", help="force Cockpit Tools to refresh quota from server")
    parser.add_argument("--codex", default="codex", help="path to the Codex CLI executable")
    parser.add_argument("--agy", default="agy", help="path to the Antigravity CLI executable for Gemini quota")
    parser.add_argument("--no-codex", action="store_true", help="disable Codex quota polling")
    parser.add_argument("--no-gemini", action="store_true", help="disable Gemini quota polling")
    parser.add_argument("--interval", type=int, default=60, help="seconds between live quota reads (min 30)")
    parser.add_argument("--once", action="store_true", help="read once and wait for the display to acknowledge")
    parser.add_argument("--standby", action="store_true", help="switch the display to standby clock immediately")
    args = parser.parse_args()
    if args.interval < 30:
        parser.error("--interval must be at least 30 seconds")
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    if args.standby:
        send_standby(args.host)
        logging.info("Sent standby clock command to %s", args.host)
        return 0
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
        _keep_handler, notify_standby = _install_shutdown_hook(args.host)
        try:
            return asyncio.run(bridge(args))
        finally:
            notify_standby()


if __name__ == "__main__":
    raise SystemExit(main())
