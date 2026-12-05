# Cardputer ADV AudioScope

**[中文](#中文) · [English](#english)**

![AudioScope on Cardputer ADV (web simulator)](docs/device.png)

---

## 中文

**AudioScope** 是一个给 **M5Stack Cardputer ADV** 用的实时音频频谱仪固件：用板载麦克风采集声音，在 240×135 的屏幕上画出频谱、瀑布图、波形、调音器和电平表。不同音高显示成不同颜色，从低音的红色渐变到高音的紫色。

> 状态：v0.1.0，第一版。编译通过，还没有在实机上做完整测试，欢迎提 issue。

### 功能

| 页面 | 内容 |
|---|---|
| **SPEC** 频谱 | 48 段 LED 风格频谱柱，带峰值保持，右上角显示主频和音名 |
| **WFALL** 瀑布图 | 时间向左滚动，色相表示音高，亮度表示响度 |
| **SCOPE** 波形 | 过零触发，显示 20 ms，削波时提示 |
| **TUNER** 调音器 | 音名、频率、±50 音分指针，再加一条音高位置色带 |
| **LEVEL** 电平 | RMS / 峰值（dBFS）、40 段电平表、最近约 8 秒的电平曲线 |

- 采样率 16 kHz，1024 点 FFT（汉宁窗），显示范围 50 Hz – 8 kHz
- 音高彩虹配色（低 → 高：红 橙 黄 绿 青 蓝 紫，连续渐变），按 C 可切换成传统电平配色
- 屏幕文字使用 Inter 字体转出的抗锯齿 VLW 字体
- 内置演示信号，不用麦克风也能看效果

| | | |
|---|---|---|
| ![频谱](docs/screenshots/spectrum.png) | ![瀑布图](docs/screenshots/waterfall.png) | ![波形](docs/screenshots/scope.png) |
| ![调音器](docs/screenshots/tuner.png) | ![电平](docs/screenshots/level.png) | |

*截图来自网页模拟器（`web/simulator.html`），布局和配色与固件一致，字形细节可能略有差别。*

### 按键

| 按键 | 作用 |
|---|---|
| `,`  `/` | 上一页 / 下一页（Cardputer 的左右方向键） |
| `1` – `5` | 直接跳到某一页 |
| `;`  `.` | 增益 +3 dB / −3 dB（0 – 30 dB） |
| `M` | 演示信号（扫频锯齿波 + 3 kHz 正弦 + 白噪声） |
| `Enter` | 切回麦克风 |
| `F` / 空格 | 冻结画面 |
| `H` | 峰值保持开 / 关 |
| `L` | 对数 / 线性频率轴 |
| `C` | 音高彩虹配色 / 电平配色 |

### 安装

在 [Releases](https://github.com/INLEI12138/Cardputer-ADV-AudioScope/releases) 下载：

- **`AudioScope-v0.1.0-launcher.bin`**：app 固件。放到 SD 卡里，用 [Launcher](https://github.com/bmorcelli/Launcher) 安装。
- **`AudioScope-v0.1.0-full.bin`**：完整合并固件（含 bootloader 和分区表），从地址 `0x0` 烧录，适用于 M5Burner 或 esptool：
  ```
  esptool.py --chip esp32s3 write_flash 0x0 AudioScope-v0.1.0-full.bin
  ```

也可以直接在 **M5Burner** 里搜索 *AudioScope* 安装。

### 自己编译

需要 [PlatformIO](https://platformio.org/)：

```
pio run                  # 编译
pio run -t upload        # 通过 USB 烧录
```

依赖 `M5Cardputer` 和 `M5Unified`（ADV 的 ES8311 麦克风和 TCA8418 键盘由官方库驱动）。

字体数组 `src/fonts_inter.h` 由 `tools/mkvlw.py` 生成：

```
pip install freetype-py
python tools/mkvlw.py <Inter 字体文件夹> src/fonts_inter.h
```

### 网页版

- `web/simulator.html`：按 240×135 实机分辨率渲染的模拟器，键位和固件一样
- `web/desktop.html`：桌面大屏版频谱仪

用 Chrome / Edge 直接打开即可，浏览器会询问麦克风权限。

### 目录

```
src/main.cpp          固件源码
src/fonts_inter.h     Inter 抗锯齿字体（VLW）
tools/mkvlw.py        TTF → VLW 转换脚本
web/                  网页模拟器和桌面版
docs/                 截图
```

### 许可

代码使用 MIT 许可。Inter 字体使用 SIL Open Font License 1.1，见 `licenses/Inter-OFL.txt`。

作者：INLEI

---

## English

**AudioScope** is a real-time audio spectrum analyzer firmware for the **M5Stack Cardputer ADV**. It captures sound from the built-in microphone and draws a spectrum, waterfall, oscilloscope, tuner and level meter on the 240×135 screen. Each pitch gets its own color, blending from red for low notes to violet for high notes.

> Status: v0.1.0, first release. It builds cleanly but has not been fully tested on hardware yet. Issues are welcome.

### Features

| Page | What it shows |
|---|---|
| **SPEC** | 48 LED-style spectrum bars with peak hold, plus the dominant frequency and note name |
| **WFALL** | Scrolling waterfall: hue is pitch, brightness is loudness |
| **SCOPE** | Zero-crossing-triggered waveform (20 ms) with a clipping indicator |
| **TUNER** | Note name, frequency, a ±50-cent needle and a pitch-position color strip |
| **LEVEL** | RMS / peak in dBFS, a 40-segment meter and roughly the last 8 s of level history |

- 16 kHz sampling, 1024-point FFT (Hann window), 50 Hz – 8 kHz display range
- Pitch rainbow colors (low → high: red, orange, yellow, green, cyan, blue, violet, smoothly blended); press C for classic level colors
- On-screen text uses anti-aliased VLW fonts converted from Inter
- Built-in demo signal, so you can try it without the microphone

| | | |
|---|---|---|
| ![Spectrum](docs/screenshots/spectrum.png) | ![Waterfall](docs/screenshots/waterfall.png) | ![Scope](docs/screenshots/scope.png) |
| ![Tuner](docs/screenshots/tuner.png) | ![Level](docs/screenshots/level.png) | |

*Screenshots come from the web simulator (`web/simulator.html`). Layout and colors match the firmware; glyph details may differ slightly.*

### Keys

| Key | Action |
|---|---|
| `,`  `/` | Previous / next page (the Cardputer's left / right arrow keys) |
| `1` – `5` | Jump to a page |
| `;`  `.` | Gain +3 dB / −3 dB (0 – 30 dB) |
| `M` | Demo signal (swept sawtooth + 3 kHz sine + white noise) |
| `Enter` | Back to the microphone |
| `F` / Space | Freeze the display |
| `H` | Peak hold on / off |
| `L` | Log / linear frequency axis |
| `C` | Pitch rainbow / level colors |

### Install

Download from [Releases](https://github.com/INLEI12138/Cardputer-ADV-AudioScope/releases):

- **`AudioScope-v0.1.0-launcher.bin`**: app-only firmware. Copy it to the SD card and install it with [Launcher](https://github.com/bmorcelli/Launcher).
- **`AudioScope-v0.1.0-full.bin`**: merged image (bootloader, partition table and app). Flash it at `0x0` with M5Burner or esptool:
  ```
  esptool.py --chip esp32s3 write_flash 0x0 AudioScope-v0.1.0-full.bin
  ```

You can also find *AudioScope* in **M5Burner**.

### Build from source

With [PlatformIO](https://platformio.org/):

```
pio run                  # build
pio run -t upload        # flash over USB
```

It depends on `M5Cardputer` and `M5Unified`; the official libraries drive the ADV's ES8311 microphone and TCA8418 keyboard.

`src/fonts_inter.h` is generated by `tools/mkvlw.py`:

```
pip install freetype-py
python tools/mkvlw.py <folder with Inter TTFs> src/fonts_inter.h
```

### Web versions

- `web/simulator.html`: a simulator rendered at the real 240×135 resolution, with the same keys as the firmware
- `web/desktop.html`: a full-size desktop spectrum analyzer

Open either file in Chrome or Edge and allow microphone access when asked. The web pages' UI text is in Chinese.

### Layout

```
src/main.cpp          firmware source
src/fonts_inter.h     Inter anti-aliased fonts (VLW)
tools/mkvlw.py        TTF → VLW converter
web/                  web simulator and desktop version
docs/                 screenshots
```

### License

Code is released under the MIT License. The Inter font is under the SIL Open Font License 1.1; see `licenses/Inter-OFL.txt`.

Author: INLEI
