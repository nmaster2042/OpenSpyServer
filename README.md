# OpenSpyServer

**OpenSpyServer** is an open-source, lightweight, SpyServer-compatible SDR streaming server powered by **SoapySDR**, **FFTW3**, and **Liquid-DSP**.

While the official SpyServer software is closed-source and restricted to Airspy and RTL-SDR hardware, OpenSpyServer uses SoapySDR as a hardware abstraction layer—allowing you to stream **any SoapySDR-compatible receiver** (Perseus, Airspy, RTL-SDR, HackRF, LimeSDR, PlutoSDR, SDRplay, etc.) to clients like **SDR#**, **SDR++**, and **SDR++ (VFO+FFT)**.

Designed from the ground up in modern C++20, it runs seamlessly on both desktop PCs (`x86_64`) and headless single-board computers like the **Raspberry Pi** (`aarch64`).

---

## Features

* **Universal Hardware Support**: Works with any receiver supported by SoapySDR.
* **Automatic Hardware Probing**: Automatically detects frequency ranges, multi-stage gain limits (`LNA`, `MIX`, `AMP`, `VGA`), Hardware AGC support, ADC resolution, antennas, Bias-Tee capability, and supported sample rates.
* **Real-Time DSP Engine (`FFTW3` & `Liquid-DSP`)**:
  * **Panoramic FFT Waterfall**: Generates shared real-time `UINT8_FFT` spectrum frames calibrated to the client's display resolution, dB offset, and dynamic range.
  * **Per-Client VFO & Half-Band Decimation**: Uses a numerically controlled oscillator (`nco_crcf`) and cascaded 2:1 half-band decimators (`resamp2_crcf`) so multiple clients can independently tune and listen to narrowband channels inside the active capture bandwidth at minimal network bandwidth.
* **Multi-Client Architecture**: Supports multiple simultaneous listeners with automatic **Master / Read-Only** control handover.
* **Multiple Stream Formats**: Supports **8-bit**, **16-bit**, **24-bit**, and **Float32** IQ streaming with automatic ADC dynamic range scaling.
* **Flexible Configuration**: Configure via `/etc/openspyserver/openspyserver.conf` or override any parameter via CLI flags.
* **Headless & Systemd Ready**: Includes single-instance and multi-instance (`openspyserver@.service`) systemd units with clean signal handling (`SIGINT` / `SIGTERM`).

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

*(Make sure you also have the SoapySDR driver module installed for your specific hardware, e.g., `soapysdr-module-rtlsdr`, `soapysdr-module-airspy`, `soapysdr-module-hackrf`, `soapysdr-module-perseus`, etc.)*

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

Use the `-l` (`--list-devices`) flag to inspect detected receivers, exact driver strings, antenna ports, Bias-Tee support, Hardware AGC capability, gain stages, and supported sample rates:

```bash
openspyserver -l
```

```text
Found 2 SoapySDR device(s):

  [0] driver=airspy | label=AirSpy One [0000000000000000] | serial=0000000000000000
      - Antennas : RX
      - Bias-Tee : Supported (biastee)
      - HW AGC   : Supported
      - Gains    : LNA, MIX, VGA
      - Rates    : 3 MSPS (3000000), 6 MSPS (6000000)

  [1] driver=perseus | label=Perseus 1.0 [00000] | serial=00000 | device_index=0
      - Antennas : RX
      - Bias-Tee : Not supported
      - HW AGC   : Not supported
      - Gains    : Attenuator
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
      --bias-tee           Enable hardware Bias-Tee power (disabled by default)
      --agc                Enable hardware AGC if supported (disabled by default)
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

## Client Connection (SDR# / SDR++)

1. Open **SDR#**, **SDR++**, or **SDR++ JP (VFO+FFT)** and select **SpyServer** as your source.
2. Enter your server's IP address and port (default: `5555`) and click **Connect**.
3. Choose your streaming mode:
   * **VFO + FFT Mode (Recommended over Wi-Fi / WAN)**: Uncheck **Use Full IQ** and select your desired channel bandwidth from the decimation dropdown. The server will stream the full panoramic FFT waterfall alongside a narrowband decimated IQ channel at minimal network bandwidth.
   * **Full IQ Mode (LAN)**: Check **Use Full IQ** to stream the full raw hardware sample rate directly to the client.

---

## Linux Hardware Notes

* **Airspy Kernel Module Conflict**: On Linux distributions where the V4L2 `airspy` kernel module loads automatically upon plugging in an Airspy Mini/R2, it may lock USB control transfers and prevent SoapySDR from adjusting RF/IF gains. Unload and blacklist it if needed:
  ```bash
  sudo modprobe -r airspy
  echo "blacklist airspy" | sudo tee /etc/modprobe.d/blacklist-airspy.conf
  ```

---


## Acknowledgements

* **Youssef Touil (Airspy)**: For designing the SpyServer network protocol and advancing remote SDR streaming.
* **PothosWare / SoapySDR**: For providing the vendor-neutral SDR abstraction framework that makes universal hardware support possible.
* **Alexandre Rouma (SDR++)**: For his open-source SpyServer client implementation, which served as a valuable reference for protocol compatibility.
* **SDR++ JP (`cropinghigh` / `sdrplusplus-jp`)**: For the open-source `spyserver_vfo` client implementation.


---

> **Disclaimer**: OpenSpyServer is an independent, community-driven open-source project and is not affiliated with or endorsed by Airspy. 
To respect intellectual property, this project strictly implements only standard, open stream formats and excludes any proprietary compression methods held by Airspy.

## License

This project is licensed under the MIT License. See the `LICENSE` file for details.
