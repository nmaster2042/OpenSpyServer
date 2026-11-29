# OpenSpyServer

**OpenSpyServer** is an open-source, lightweight, SpyServer-compatible SDR streaming server powered by **SoapySDR**.

While the official SpyServer software is closed-source and restricted to Airspy and RTL-SDR hardware, OpenSpyServer uses SoapySDR as a hardware abstraction layer—allowing you to stream **any SoapySDR-compatible receiver** (Perseus, Airspy, RTL-SDR, HackRF, LimeSDR, PlutoSDR, SDRplay, etc.) to clients like **SDR++** or **SDR#**.

Designed from the ground up in modern C++17, it runs seamlessly on both desktop PCs (`x86_64`) and headless single-board computers like the **Raspberry Pi** (`aarch64`).

---

## Features

* **Universal Hardware Support**: Works with any receiver supported by SoapySDR.
* **Automatic Hardware Probing**: Automatically detects frequency ranges, gain limits, ADC resolution, antennas, Bias-Tee capability, and supported sample rates.
* **Multi-Client Architecture**: Supports multiple simultaneous listeners with automatic **Master / Read-Only** control handover.
* **Multiple Stream Formats**: Supports **8-bit**, **16-bit**, and **Float32** IQ streaming with automatic dynamic range scaling.
* **Flexible Configuration**: Configure via `/etc/openspyserver/openspyserver.conf` or override any parameter via CLI flags.
* **Headless & Systemd Ready**: Includes single-instance and multi-instance (`openspyserver@.service`) systemd units with clean signal handling (`SIGINT` / `SIGTERM`).

> **Note on Current Status**: Full IQ streaming mode is currently implemented and functional. Real-time server-side FFT waterfall generation and per-client IQ channel decimation (for low-bandwidth remote listening without Full IQ) are currently in active development.

---

## Dependencies

Install the required development libraries on Debian, Ubuntu, or Raspberry Pi OS:

```bash
sudo apt update
sudo apt install -y \
    build-essential \
    cmake \
    pkg-config \
    libsoapysdr-dev \
    libasio-dev \
    libliquid-dev \
    libfftw3-dev
```

*(Make sure you also have the SoapySDR driver module installed for your specific hardware, e.g., `soapysdr-module-rtlsdr`, `soapysdr-module-airspy`, `soapysdr-module-perseus`, etc.)*

---

## Building & Installing

The build system uses standard CMake and compiles identically on `x86_64` and `aarch64` (Raspberry Pi):

```bash
git clone https://github.com
cd OpenSpyServer

mkdir build && cd build
cmake ..
make -j$(nproc)
```

### System-wide Installation

To install the `openspyserver` binary to `/usr/local/bin`, the default config to `/etc/openspyserver/`, and the systemd units to `/etc/systemd/system/`:

```bash
sudo make install
```

To cleanly remove all installed files later:

```bash
sudo make uninstall
```

---

## Usage

### List Connected SDR Devices

Use the `-l` (`--list-devices`) flag to inspect detected receivers, exact driver strings, antenna ports, Bias-Tee support, and supported sample rates:

```bash
openspyserver -l
```

Example output:
```text
Found 2 SoapySDR device(s):

  [0] driver=airspy | label=AirSpy One [0000000000000000] | serial=0000000000000000
      - Antennas : RX
      - Bias-Tee : Supported (biastee)
      - Rates    : 2.5 MSPS (2500000), 10 MSPS (10000000)

  [1] driver=perseus | label=Perseus 1.0 [00000] | serial=00000 | device_index=0
      - Antennas : RX
      - Bias-Tee : Not supported
      - Rates    : 0.048 MSPS (48000), 0.095 MSPS (95000), 0.125 MSPS (125000), 0.25 MSPS (250000), 0.5 MSPS (500000), 1 MSPS (1000000), 1.6 MSPS (1600000), 2 MSPS (2000000)
```

### Command-Line Options

```text
Usage: openspyserver [options]

Options:
  -c, --config <path>      Path to configuration file (default: openspyserver.conf)
  -b, --bind <ip>          IP address to bind to (default: 0.0.0.0)
  -p, --port <port>        TCP port to listen on (default: 5555)
  -d, --device <args>      SoapySDR device arguments (e.g. "driver=rtlsdr")
  -a, --antenna <name>     Antenna port name (e.g. "RX1", "LNAW")
      --bias-tee           Enable hardware Bias-Tee power (if supported)
  -l, --list-devices       List available SoapySDR devices and exit
  -r, --rate <hz>          Maximum sample rate in Hz (0 = hardware max)
  -f, --freq <hz>          Initial center frequency in Hz (default: 100000000)
  -g, --gain <db>          Initial hardware gain in dB (default: 10)
  -n, --no-control         Disable frequency/gain control for all clients
      --no-timestamp       Disable timestamps in log output (for systemd/journald)
  -h, --help               Show this help message and exit
```

### Examples

```bash
# Start with default config
openspyserver

# Target a specific SDR, cap sample rate to 2.5 MSPS (recommended on Raspberry Pi), and enable Bias-Tee
openspyserver -d "driver=airspy" -r 2500000 --bias-tee

# Lock frequency at 14.074 MHz (FT8) in read-only mode for public/shared listening
openspyserver -d "driver=perseus" -f 14074000 -n
```

---

## Running as a Systemd Service (Headless / Raspberry Pi)

### Single Receiver Setup

1. Edit `/etc/openspyserver/openspyserver.conf` with your receiver settings.
2. Reload systemd, enable, and start the service:

```bash
sudo systemctl daemon-reload
sudo systemctl enable --now openspyserver
```

3. View live logs:

```bash
sudo journalctl -u openspyserver -f
```

### Multiple Receivers Setup

You can run multiple SDRs simultaneously on different TCP ports using the template unit `openspyserver@.service`:

1. Create separate configuration files in `/etc/openspyserver/` (e.g., `airspy.conf` on port `5555` and `perseus.conf` on port `5556`).
2. Start each instance independently:

```bash
sudo systemctl enable --now openspyserver@airspy
sudo systemctl enable --now openspyserver@perseus
```

---

## Client Connection (SDR++ / SDR#)

1. Open **SDR++** or **SDR#** and select **SpyServer** as your source.
2. Enter your server's IP address and port (default: `5555`) and click **Connect**.
3. Ensure **Full IQ** is checked in the source settings before clicking **Play**.

---

## License

This project is licensed under the MIT License. See the `LICENSE` file for details.
