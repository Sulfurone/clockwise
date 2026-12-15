# Codex & Gemini 32×32 LED 额度点阵屏

基于 **ESP32-S3 + 32×32 单扫 HUB75 RGB LED 点阵屏** 的桌面 Codex & Gemini 剩余额度显示器（支持电脑关机自动切动态像素钟表），配套局域网配额推送脚本与 Windows 图形化控制端。

## 功能特性

- **双平台同屏实时额度**：上行显示 **Codex (`CX`)**、下行显示 **Gemini (`✦G`)**，同屏展示双方主窗口剩余百分比与 **5H（上层）/ 7D（下层）双层渐变进度条**（低余量自动切换橙/红警示色）。
- **电脑关机自动切钟表 & 背景自动轮播**：内置后台 SNTP 自动对时（默认东八区 `CST-8`）；电脑关机/退出桥接时发送 `CQ0` 立即切换，或超过 3 分钟未收到电脑推送时自动切换为 **32×32 动态像素钟表**（接入 DHT22 后在时钟下方常驻显示 `24.6° 52%` 实时温湿度，未接传感器时自动显示日期），同时每 **30 分钟自动轮播切换**下一套动态背景；电脑重新开机后自动恢复双额度界面与你选定的背景。
- **全自动夜间降亮度**：无需手动开启，每天 **00:00 – 08:00** 自动将屏幕亮度调至 **`10`**，早上 **08:00** 自动恢复正常亮度。
- **15 套动态像素场景**：内置 `32×8` 真彩像素画与 12.5 FPS 轻柔微动画（`像素跳台`、`月下山脊`、`海底巡游`、`落日公路`、`森林萤火`、`霓虹赛博`、`樱花神社`、`极光雪夜`、`星际飞船`、`冬日壁炉`、`雨夜灯塔`、`沙漠绿洲`、`竹林灯影`、`熔岩火山`、`蒸汽列车`），离屏差分刷新无闪烁。
- **桌面上位机控制**：Windows Tkinter 界面支持一键切换背景主题与「时钟模式」开关（均立即生效）、调节亮度（0–255）和屏幕方向（0°/90°/180°/270°），并自动在后台同步 Codex & Gemini 双额度；同时支持通过浏览器访问 `http://clockwise.local/` 进行设置。
- **开箱即用配网**：首次上电或连网超时后自动开启热点 `Codex-Display-WiFi`，配网后凭证持久化保存在 NVS 中，局域网内通过 mDNS `clockwise.local` 自动发现。

## 目录结构

```text
.
├── codex_display_bridge.py     # 通过 Cockpit Tools（优先）或 codex/agy CLI 读取双额度并经 UDP 42190 推送
├── codex_display_control.py    # Windows 上位机（主题预览切换、亮度/方向调节、自动拉起推送）
└── firmware/
    ├── platformio.ini          # ESP32-S3 PlatformIO 构建配置
    └── src/
        ├── main.cpp            # 入口与 HUB75 32×32 单扫面板初始化
        ├── CodexDisplay.h      # 额度渲染、定制像素字体、渐变进度条与 UDP 接收
        ├── CodexBackground.h   # 15 套主题配色、环境天光与实时像素动画
        ├── CodexScenes.inc     # 15 套 32×8 RGB565 像素画数据（固件与上位机共用）
        ├── DeviceConfig.h      # NVS 持久化配置
        ├── DeviceStatus.h      # 开机与配网状态指示
        ├── DeviceWebServer.h   # HTTP 设置接口（/、/get、/set、/restart）
        ├── Dht22Sensor.h       # DHT22 温湿度传感器驱动（默认 GPIO 21）
        └── WiFiProvisioner.h   # Wi-Fi 连接、AP 配网门户与 mDNS
```

## 硬件引脚（ESP32-S3）

| 信号 | GPIO | 信号 | GPIO |
| --- | --- | --- | --- |
| R1 / G1 / B1 | 6 / 7 / 8 | A / B / C / D / E | 9 / 10 / 5 / 17 / 18 |
| R2 / G2 / B2 | 14 / 12 / 13 | LAT / OE / CLK | 4 / 15 / 16 |
| 光敏电阻 (LDR) | 1 | DHT22 温湿度 (DATA) | 21（VCC 接 3.3V，GND 接 GND） |

## 快速开始

### 1. 编译与烧录固件

使用 PlatformIO（或 `uvx --from platformio pio`）：

```bash
pio run -d firmware -e esp32s3
pio run -d firmware -e esp32s3 -t upload
```

### 2. 运行桌面控制端（含自动配额同步）

支持自动检测本机已安装的 **Cockpit Tools**（优先通过 `cockpit-cli-bundled.exe` 同时读取 Codex 与 Antigravity/Gemini 5H & 7D 额度，无需额外登录 CLI），若未安装 Cockpit Tools 则自动回退到 `codex` / `agy` CLI：

```bash
python codex_display_control.py --host clockwise.local
```

或单独运行额度推送桥接脚本（支持 `--source auto|cockpit|cli`、`--refresh`、`--once`）：

```bash
python codex_display_bridge.py --host clockwise.local --interval 60
```

## 通信协议

- **UDP 端口 `42190`**：
  - `CQ2`（15 字节，`!3sHBHBHBHB`）：魔数 `CQ2` + Codex（5H、7D）+ Gemini（5H、7D）的大端分钟数与剩余百分比（`0..100`，`255` 表示不可用），校验通过后回复 `CQ2+`。
  - `CQ0`（3 字节）：通知设备电脑即将关机/休眠，立即切换至待机钟表模式并回复 `CQ0+`（亦支持 3 分钟无心跳自动切换）。
  - 兼容旧版 `CQ1`（9 字节，仅 Codex，回复 `CQ1+`）。
- **HTTP 端口 `80`**：
  - `GET /`：内置网页控制端
  - `GET /get`：通过 `X-*` 响应头返回当前配置（`204 No Content`）
  - `POST /set?<key>=<value>`：写入并保存配置
  - `POST /restart`：重启设备

## 许可证

MIT License（见 [LICENSE](LICENSE)）。
