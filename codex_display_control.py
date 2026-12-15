"""Windows 链接 Clockwise 点阵屏的上位机。"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from http.client import HTTPConnection, HTTPException
from pathlib import Path
import re
import subprocess
import sys
import time
import tkinter as tk
from tkinter import ttk
from urllib.parse import urlencode

from codex_display_bridge import runtime_dir


PROJECT_DIR = Path(__file__).resolve().parent
SCENE_FILE = PROJECT_DIR / "firmware" / "src" / "CodexScenes.inc"
ROTATIONS = ("0°", "90°", "180°", "270°")
MODES = ("自动额度", "时钟模式")


def load_scenes():
    entries = SCENE_FILE.read_text(encoding="utf-8-sig")
    scenes = []
    for name, data in re.findall(r'CODEX_SCENE\(\s*"([^"]+)"\s*,([^)]*)\)', entries):
        pixels = [int(value, 16) for value in re.findall(r"0x[0-9a-fA-F]{4}", data)]
        if len(pixels) == 0 or len(pixels) % 32 != 0:
            raise ValueError(f"{name} 的预览尺寸不正确")
        scenes.append((name, pixels))
    if not scenes:
        raise ValueError("找不到背景")
    return scenes


@dataclass(frozen=True)
class PanelSettings:
    scene: int
    brightness: int
    rotation: int
    display_mode: int = 0
    dht_temp: str = "--"
    dht_humidity: str = "--"


class PanelClient:
    def __init__(self, host):
        self.host = host
        self.last_address = None

    def request(self, method, path):
        targets = [self.host]
        if self.last_address and self.last_address != self.host:
            targets.insert(0, self.last_address)
        for address in targets:
            connection = HTTPConnection(address, timeout=3)
            try:
                connection.connect()
                connected_address = connection.sock.getpeername()[0]
                connection.request(method, path)
                response = connection.getresponse()
                if response.status != 204:
                    raise RuntimeError(f"点阵屏返回 HTTP {response.status}")
                self.last_address = connected_address
                return {key.lower(): value for key, value in response.getheaders()}
            except (OSError, HTTPException):
                if address == targets[-1]:
                    raise
            finally:
                connection.close()

    def read(self):
        config = self.request("GET", "/get")
        if "x-codextheme" not in config:
            raise RuntimeError("这台点阵屏还没有安装支持背景切换的固件")
        try:
            return PanelSettings(
                scene=int(config["x-codextheme"]),
                brightness=int(config["x-displaybright"]),
                rotation=int(config["x-displayrotation"]),
                display_mode=int(config.get("x-displaymode", "0")),
                dht_temp=config.get("x-dhttemp", "--").strip(),
                dht_humidity=config.get("x-dhthumidity", "--").strip(),
            )
        except (KeyError, ValueError) as error:
            raise RuntimeError("点阵屏返回的设置不完整") from error

    def set(self, key, value):
        self.request("POST", "/set?" + urlencode({key: value}))

    def set_scene(self, scene):
        self.set("codexTheme", scene)
        return self.read()

    def set_mode(self, mode):
        self.set("displayMode", mode)
        return self.read()

    def set_display(self, brightness, rotation):
        previous = self.read()
        if previous.brightness == brightness and previous.rotation == rotation:
            return previous
        if previous.brightness != brightness:
            self.set("displayBright", brightness)
        if previous.rotation != rotation:
            self.set("displayRotation", rotation)
        self.request("POST", "/restart")
        time.sleep(2)
        deadline = time.monotonic() + 22
        while time.monotonic() < deadline:
            try:
                applied = self.read()
                if applied.brightness == brightness and applied.rotation == rotation:
                    return applied
            except (OSError, HTTPException):
                pass
            time.sleep(0.8)
        raise RuntimeError("重启后未能确认显示设置")


def preview_image(root, pixels):
    height = len(pixels) // 32
    image = tk.PhotoImage(master=root, width=32, height=height)
    colors = []
    for value in pixels:
        red = ((value >> 11) & 31) * 255 // 31
        green = ((value >> 5) & 63) * 255 // 63
        blue = (value & 31) * 255 // 31
        colors.append(f"#{red:02x}{green:02x}{blue:02x}")
    for y in range(height):
        image.put("{" + " ".join(colors[32 * y:32 * (y + 1)]) + "}", to=(0, y))
    return image.zoom(4)


class ControlApp:
    def __init__(self, root, host):
        self.root = root
        self.host = host
        self.client = PanelClient(host)
        self.scenes = load_scenes()
        self.worker = ThreadPoolExecutor(max_workers=1)
        self.pending = None
        self.connected = False
        self.display_mode = 0
        self.buttons = []
        self.mode_buttons = []
        self.brightness = tk.DoubleVar(value=32)
        self.brightness_text = tk.StringVar(value="32")
        self.rotation = tk.StringVar(value="0°")
        self.subtitle = tk.StringVar(value=self.host)
        self.connection = tk.StringVar(value="正在连接")
        self.status = tk.StringVar(value="正在读取设备设置…")
        self.build()
        self.root.protocol("WM_DELETE_WINDOW", self.close)
        self.refresh()

    def build(self):
        root = self.root
        root.title("Codex & Gemini 点阵屏 · 上位机")
        root.geometry("850x572")
        root.minsize(804, 572)
        style = ttk.Style(root)
        style.theme_use("clam")
        style.configure(".", font=("Microsoft YaHei UI", 10))
        style.configure("Panel.TFrame", background="#121923")
        style.configure("Panel.TLabel", background="#121923", foreground="#f2f7fb")
        style.configure("Title.Panel.TLabel", font=("Microsoft YaHei UI", 20, "bold"))
        style.configure("Muted.Panel.TLabel", foreground="#acb9c7")
        style.configure("Scene.TButton", background="#252e3a", foreground="#edf5fd",
                        borderwidth=1, padding=(8, 12))
        style.configure("Chosen.Scene.TButton", background="#b5eccd", foreground="#123624")
        style.map("Scene.TButton", background=[("active", "#364354")],
                  foreground=[("disabled", "#8492a0")])
        style.map("Chosen.Scene.TButton", background=[("active", "#cff6dc")])
        style.configure("Mode.TButton", background="#252e3a", foreground="#edf5fd",
                        borderwidth=1, padding=(12, 6))
        style.configure("On.Mode.TButton", background="#b5eccd", foreground="#123624",
                        borderwidth=1, padding=(12, 6))
        style.map("Mode.TButton", background=[("active", "#364354")],
                  foreground=[("disabled", "#8492a0")])
        style.map("On.Mode.TButton", background=[("active", "#cff6dc")])
        style.configure("Panel.Horizontal.TScale", background="#121923", troughcolor="#405165")

        frame = ttk.Frame(root, padding=22, style="Panel.TFrame")
        frame.pack(fill="both", expand=True)
        header = ttk.Frame(frame, style="Panel.TFrame")
        header.pack(fill="x")
        ttk.Label(header, text="Codex & Gemini 点阵屏", style="Title.Panel.TLabel").pack(side="left")
        ttk.Label(header, textvariable=self.connection, style="Panel.TLabel").pack(side="right")
        mode_bar = ttk.Frame(header, style="Panel.TFrame")
        mode_bar.pack(side="right", padx=(0, 12))
        for index, label in enumerate(MODES):
            btn = ttk.Button(mode_bar, text=label, style="Mode.TButton",
                             command=lambda mode=index: self.select_mode(mode))
            btn.pack(side="left", padx=(0, 4 if index + 1 < len(MODES) else 0))
            self.mode_buttons.append(btn)
        ttk.Label(frame, textvariable=self.subtitle, style="Muted.Panel.TLabel").pack(anchor="w", pady=(2, 13))

        ttk.Label(frame, text="背景", style="Panel.TLabel").pack(anchor="w", pady=(0, 7))
        themes = ttk.Frame(frame, style="Panel.TFrame")
        themes.pack(fill="x")
        self.previews = [preview_image(root, pixels) for _, pixels in self.scenes]
        columns = 5
        total_rows = (len(self.scenes) + columns - 1) // columns
        for col in range(columns):
            themes.columnconfigure(col, weight=1, uniform="theme")
        for index, ((name, _), preview) in enumerate(zip(self.scenes, self.previews)):
            row, col = divmod(index, columns)
            button = ttk.Button(themes, text=name, image=preview, compound="top",
                                style="Scene.TButton", command=lambda index=index: self.select(index))
            button.grid(
                row=row,
                column=col,
                sticky="ew",
                padx=(0, 7 if col + 1 < columns else 0),
                pady=(0, 7 if row + 1 < total_rows else 0),
            )
            self.buttons.append(button)

        controls = ttk.Frame(frame, style="Panel.TFrame")
        controls.pack(fill="x", pady=(21, 14))
        ttk.Label(controls, text="亮度", style="Panel.TLabel").grid(row=0, column=0)
        self.slider = ttk.Scale(controls, from_=0, to=255, variable=self.brightness,
                                style="Panel.Horizontal.TScale",
                                command=lambda value: self.brightness_text.set(str(round(float(value)))))
        self.slider.grid(row=0, column=1, sticky="ew", padx=10)
        controls.columnconfigure(1, weight=1)
        ttk.Label(controls, textvariable=self.brightness_text, width=4,
                  style="Panel.TLabel").grid(row=0, column=2, padx=(0, 15))
        ttk.Label(controls, text="方向", style="Panel.TLabel").grid(row=0, column=3, padx=(0, 8))
        self.directions = ttk.Combobox(controls, textvariable=self.rotation, values=ROTATIONS,
                                      width=5, state="readonly")
        self.directions.grid(row=0, column=4)
        self.apply_button = ttk.Button(controls, text="应用亮度和方向", command=self.apply_display)
        self.apply_button.grid(row=0, column=5, padx=(12, 0))

        footer = ttk.Frame(frame, style="Panel.TFrame")
        footer.pack(fill="x")
        ttk.Label(footer, textvariable=self.status, style="Muted.Panel.TLabel",
                  wraplength=640).pack(side="left")
        self.refresh_button = ttk.Button(footer, text="重新连接", command=self.refresh)
        self.refresh_button.pack(side="right")

    def set_controls(self, busy):
        enabled = "normal" if self.connected and not busy else "disabled"
        for button in self.buttons:
            button.configure(state=enabled)
        for button in self.mode_buttons:
            button.configure(state=enabled)
        self.slider.configure(state=enabled)
        self.apply_button.configure(state=enabled)
        self.directions.configure(state="readonly" if enabled == "normal" else "disabled")
        self.refresh_button.configure(state="disabled" if busy else "normal")

    def submit(self, message, operation):
        if self.pending is not None:
            return
        self.status.set(message)
        self.set_controls(busy=True)
        self.pending = self.worker.submit(operation)
        self.root.after(75, self.check_result)

    def check_result(self):
        if not self.pending.done():
            self.root.after(75, self.check_result)
            return
        result, self.pending = self.pending, None
        try:
            settings = result.result()
            if not (0 <= settings.scene < len(self.scenes) and 0 <= settings.rotation < len(ROTATIONS)):
                raise ValueError("设备返回了未知的背景或方向")
            self.connected = True
            self.display_mode = settings.display_mode if 0 <= settings.display_mode < len(MODES) else 0
            self.connection.set("已连接")
            for index, button in enumerate(self.buttons):
                button.configure(style="Chosen.Scene.TButton" if index == settings.scene else "Scene.TButton")
            for index, button in enumerate(self.mode_buttons):
                button.configure(style="On.Mode.TButton" if index == self.display_mode else "Mode.TButton")
            if settings.dht_temp != "--" and settings.dht_humidity != "--":
                self.subtitle.set(f"{self.host}  ·  温度 {settings.dht_temp}°C  ·  湿度 {settings.dht_humidity}%")
            else:
                self.subtitle.set(f"{self.host}  ·  DHT22 未接入 (GPIO 21)")
            self.brightness.set(settings.brightness)
            self.brightness_text.set(str(settings.brightness))
            self.rotation.set(ROTATIONS[settings.rotation])
            mode_label = MODES[self.display_mode]
            self.status.set(f"当前背景　{self.scenes[settings.scene][0]}　·　模式：{mode_label}")
        except (OSError, HTTPException, RuntimeError, ValueError) as error:
            self.connected = False
            self.connection.set("未连接")
            self.status.set(str(error) if isinstance(error, (RuntimeError, ValueError))
                            else "无法连接点阵屏，请确认电脑和点阵屏在同一局域网。")
        self.set_controls(busy=False)

    def refresh(self):
        self.submit("正在读取设备设置…", self.client.read)

    def select(self, scene):
        name = self.scenes[scene][0]
        self.submit(f"正在切换到{name}…", lambda: self.client.set_scene(scene))

    def select_mode(self, mode):
        self.submit(f"正在切换到{MODES[mode]}…", lambda: self.client.set_mode(mode))

    def apply_display(self):
        brightness = round(self.brightness.get())
        rotation = ROTATIONS.index(self.rotation.get())
        self.submit("正在应用亮度和方向，设备可能短暂重启…",
                    lambda: self.client.set_display(brightness, rotation))

    def close(self):
        self.worker.shutdown(wait=False, cancel_futures=True)
        self.root.destroy()


def start_quota_sync(host):
    folder = runtime_dir()
    folder.mkdir(parents=True, exist_ok=True)
    interpreter = Path(sys.executable)
    if interpreter.name.lower() == "pythonw.exe":
        interpreter = interpreter.with_name("python.exe")
    with (folder / "bridge-control.log").open("ab") as log:
        subprocess.Popen(
            [str(interpreter), "-u", str(PROJECT_DIR / "codex_display_bridge.py"), "--host", host],
            cwd=PROJECT_DIR, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="clockwise.local", help="点阵屏的局域网主机名或地址")
    args = parser.parse_args()
    root = tk.Tk()
    app = ControlApp(root, args.host)
    start_quota_sync(args.host)
    root.mainloop()


if __name__ == "__main__":
    main()
