# Codex 32×32 LED 额度点阵屏

基于 **ESP32-S3 + 32×32 单扫 HUB75 RGB LED 点阵屏** 的桌面 Codex 剩余额度显示器，配套局域网配额推送脚本与 Windows 图形化控制端。

## 功能特性

- **实时额度显示**：同时展示主窗口（`5H`）与次窗口（`7D`）的剩余额度百分比与双色立体渐变进度条（低余量自动切换橙/红警示色）。
- **5 套动态像素场景**：内置 `32×8` 真彩像素画与 12.5 FPS 轻柔微动画（`像素跳台`、`月下山脊`、`海底巡游`、`落日公路`、`森林萤火`），离屏差分刷新无闪烁。
- **桌面上位机控制**：Windows Tkinter 界面支持一键切换背景主题（立即生效）、调节亮度（0–255）和屏幕方向（0°/90°/180°/270°），并自动在后台同步 Codex 额度；同时支持通过浏览器访问 `http://clockwise.local/` 进行设置。
- **开箱即用配网**：首次上电或连网超时后自动开启热点 `Codex-Display-WiFi`，配网后凭证持久化保存在 NVS 中，局域网内通过 mDNS `clockwise.local` 自动发现。

## 目录结构

```text
.
├── codex_display_bridge.py     # 读取本地 Codex CLI 限额并通过 UDP 42190 推送至点阵屏
├── codex_display_control.py    # Windows 上位机（主题预览切换、亮度/方向调节、自动拉起推送）
└── firmware/
    ├── platformio.ini          # ESP32-S3 PlatformIO 构建配置
    └── src/
        ├── main.cpp            # 入口与 HUB75 32×32 单扫面板初始化
        ├── CodexDisplay.h      # 额度渲染、定制像素字体、渐变进度条与 UDP 接收
        ├── CodexBackground.h   # 5 套主题配色、环境天光与实时像素动画
        ├── CodexScenes.inc     # 5 套 32×8 RGB565 像素画数据（固件与上位机共用）
        ├── DeviceConfig.h      # NVS 持久化配置
        ├── DeviceStatus.h      # 开机与配网状态指示
        ├── DeviceWebServer.h   # HTTP 设置接口（/、/get、/set、/restart）
        └── WiFiProvisioner.h   # Wi-Fi 连接、AP 配网门户与 mDNS
```

## 硬件引脚（ESP32-S3）

| 信号 | GPIO | 信号 | GPIO |
| --- | --- | --- | --- |
| R1 / G1 / B1 | 6 / 7 / 8 | A / B / C / D / E | 9 / 10 / 5 / 17 / 18 |
| R2 / G2 / B2 | 14 / 12 / 13 | LAT / OE / CLK | 4 / 15 / 16 |
| 光敏电阻 (LDR) | 1 | | |

## 快速开始

### 1. 编译与烧录固件

使用 PlatformIO（或 `uvx --from platformio pio`）：

```bash
pio run -d firmware -e esp32s3
pio run -d firmware -e esp32s3 -t upload
```

### 2. 运行桌面控制端（含自动配额同步）

确保本机已登录 Codex CLI（`codex` 在 `PATH` 中），与点阵屏处于同一局域网：

```bash
python codex_display_control.py --host clockwise.local
```

或仅在后台运行额度推送桥接脚本：

```bash
python codex_display_bridge.py --host clockwise.local --interval 60
```

## 通信协议

- **UDP 端口 `42190`**：PC 端发送 9 字节报文 `!3sHBHB`（魔数 `CQ1` + 两个窗口的大端分钟数与剩余百分比 `0..100`，`255` 表示不可用），点阵屏校验通过后回复 `CQ1+`。
- **HTTP 端口 `80`**：
  - `GET /`：内置网页控制端
  - `GET /get`：通过 `X-*` 响应头返回当前配置（`204 No Content`）
  - `POST /set?<key>=<value>`：写入并保存配置
  - `POST /restart`：重启设备

## 许可证

MIT License（见 [LICENSE](LICENSE)）。
