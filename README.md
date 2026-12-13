# LanVid Intercom — Cross-Platform Broadcast Intercom System (macOS, Windows, Linux)

Standalone native desktop intercom application (`LanVidIntercom`), pure C++20 / C ABI core library (`lanvid_intercom_core`), and headless CLI (`lanvid_intercom_cli`) built on the **LanVid Video & Tally/Intercom Protocol (`LVSP v1` / `LanVidSDK v3.0.1`)**.

Designed in the exact unified **LanVid Studio** visual style (Dark Studio & Light Studio themes, Ukrainian default + English UI, Retina HiDPI, live UI zoom) matching **LanVid Monitor** and **obs-lanvid**.

## Key Capabilities

- **Dual Operation Roles (Switchable Live):**
  - **Director Desk (Пульт режисера / Server):** Manages up to **16 operator / camera channels** simultaneously over UDP (`:5022` standard LanVid Camera / Studio port with automatic fallback to `:5024` if OBS/Video occupies `:5022`). Supports **Direct Call** (short click = latch toggle, hold ≥ 220 ms = momentary PTT), **Partyline Groups A & B**, **All Call**, **Exclusive PGM ON AIR Tally** (`STBY` / `PVW` / `PGM`), **Remote REC trigger**, inline operator renaming, and **VideoConfigSync Badge** sync.
  - **Operator Beltpack (Белтпак / Client):** Connects any macOS, Windows, or Linux workstation to a LanVid Intercom Director Desk or **obs-lanvid / LanVid Studio** host. Features a full-width broadcast **Tally Banner** (`STANDBY` / `PREVIEW` / `PROGRAM ON AIR` + `REC`), live **Director Speaking & Program Ducking (-12 dB)** indicator, giant tactile **PTT (Space)** + **LATCH** + **Call Director Chime**.
- **Isolated 48 kHz Full-Duplex Opus VOIP (`10 ms` frames) + Voice DSP:**
  - Native cross-platform full-duplex audio I/O: **CoreAudio / AudioQueue** (macOS), **WASAPI Shared Mode + Pro Audio MMCSS** (Windows), and runtime-loaded **PulseAudio / PipeWire → ALSA → Null** (Linux).
  - Built-in **Hysteresis Noise Gate**, **Mic Gain**, **IFB RX Volume**, **Sidetone**, **Call Alert Chime** (880 Hz → 1175 Hz), and **Wi-Fi 1+1 Staggered Redundancy** (`250..10000 µs` duplicate packets with sequence deduplication).
- **Zero-Config Discovery & QR Pairing:**
  - UDP LAN Auto-Discovery (`:5025` `ROLE=intercom` + optional `:5023` for **LanVid Camera iOS/Android**), cross-platform mDNS (`_lanvid._udp` via Bonjour / Win32 DNS-SD / Avahi), and built-in ISO QR code (`lanvid://connect?host=...&tport=...&role=intercom`).
- **Keyboard Shortcuts:**
  - `Space` (hold) — Push-To-Talk (PTT)
  - `L` — Toggle Latch
  - `A` — Toggle All Call (Director mode)
  - `G` / `H` — Toggle Partyline Group A / Group B (Director mode)
  - `1`..`8` — Toggle Direct Talk on Slots 1..8 (Director mode)
  - `M` / `Shift+M` — Mute Headphones (RX) / Mute Microphone (TX)
  - `B` — Trigger Call Alert Chime
  - `Cmd/Ctrl +` / `-` / `0` — Adjust or reset UI scale (`75%`–`150%`)

## Build & Run

### macOS / Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DLANVID_SDK_DIR=/path/to/LanVidSDK
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# Launch Native Desktop UI
./build/apps/intercom_ui/LanVidIntercom
```

### Windows (Visual Studio 2022 Developer Shell)

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DLANVID_SDK_DIR="C:\Program Files\LanVidSDK"
cmake --build build --parallel
ctest --test-dir build --output-on-failure

.\build\apps\intercom_ui\LanVidIntercom.exe
```

### UI Launch Options

```bash
./build/apps/intercom_ui/LanVidIntercom --role director --theme dark --lang uk
./build/apps/intercom_ui/LanVidIntercom --role beltpack --host 198.51.100.24 --port 5022
./build/apps/intercom_ui/LanVidIntercom --demo-loopback
```

### Headless CLI (`lanvid_intercom_cli`)

```bash
./build/lanvid_intercom_cli --runtime-info
./build/lanvid_intercom_cli --list-nics
./build/lanvid_intercom_cli --list-audio
./build/lanvid_intercom_cli --scan-desks
./build/lanvid_intercom_cli --director --port 5022 --name "Main Studio"
./build/lanvid_intercom_cli --beltpack --host 198.51.100.24 --port 5022 --id 2 --name "Sound"
```
