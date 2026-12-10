# Tested Hardware/Software Configurations

The table below reports the hardware/software configurations
that have been tested working (or not):

| RME ADI-2 Device | Architecture (2) | OS              | OS Version          | ALSA Version (3)        | Service Version (4) | Working? (1)       | Date       | Tester     | Notes                |
| ---------------- | ---------------- | --------------- | ------------------- | ----------------------- | ------------------- | ------------------ | ---------- | ---------- | -------------------- |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `4.0.0`             | :white_check_mark: | 2026-12-10 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.262`             | `k6.12.75-v8+`          | `4.0.0`             | :white_check_mark: | 2026-12-10 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.262`             | `k6.12.75-v7+`          | `4.0.0`             | :white_check_mark: | 2026-12-10 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `4.0.0`             | :white_check_mark: | 2026-12-10 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.258`             | `k6.12.57-volumio`      | `4.0.0`             | :white_check_mark: | 2026-12-10 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `3.0.0`             | :white_check_mark: | 2026-12-03 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.258`             | `k6.12.75-v8+`          | `3.0.0`             | :white_check_mark: | 2026-12-03 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `3.0.0`             | :white_check_mark: | 2026-12-03 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `3.0.0`             | :white_check_mark: | 2026-12-03 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.258`             | `k6.12.57-volumio`      | `3.0.0`             | :white_check_mark: | 2026-12-03 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `2.0.0`             | :white_check_mark: | 2026-12-02 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.258`             | `k6.12.75-v8+`          | `2.0.0`             | :white_check_mark: | 2026-12-02 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `2.0.0`             | :white_check_mark: | 2026-12-02 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `2.0.0`             | :white_check_mark: | 2026-12-02 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.258`             | `k6.12.57-volumio`      | `2.0.0`             | :white_check_mark: | 2026-12-02 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `1.2.0`             | :white_check_mark: | 2026-12-01 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.258`             | `k6.12.75-v8+`          | `1.2.0`             | :white_check_mark: | 2026-12-01 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `1.2.0`             | :white_check_mark: | 2026-12-01 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `1.2.0`             | :white_check_mark: | 2026-12-01 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.258`             | `k6.12.57-volumio`      | `1.2.0`             | :white_check_mark: | 2026-12-01 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `1.1.0`             | :white_check_mark: | 2026-11-30 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.258`             | `k6.12.75-v8+`          | `1.1.0`             | :white_check_mark: | 2026-11-30 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `1.1.0`             | :white_check_mark: | 2026-11-30 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `1.1.0`             | :white_check_mark: | 2026-11-30 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.258`             | `k6.12.57-volumio`      | `1.1.0`             | :white_check_mark: | 2026-11-30 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `1.0.2`             | :white_check_mark: | 2026-11-18 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.245`             | `k6.12.75-v8+`          | `1.0.2`             | :white_check_mark: | 2026-11-18 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `1.0.2`             | :white_check_mark: | 2026-11-18 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `1.0.2`             | :white_check_mark: | 2026-11-18 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.239`             | `k6.12.57-volumio`      | `1.0.2`             | :white_check_mark: | 2026-11-18 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `1.0.1`             | :white_check_mark: | 2026-11-15 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.245`             | `k6.12.75-v8+`          | `1.0.1`             | :white_check_mark: | 2026-11-15 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `1.0.1`             | :white_check_mark: | 2026-11-15 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `1.0.1`             | :white_check_mark: | 2026-11-15 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.239`             | `k6.12.57-volumio`      | `1.0.1`             | :white_check_mark: | 2026-11-15 | `pettarin` | VM in Proxmox VE     |
| ADI-2/4 Pro SE   | `aarch64`        | Raspberry Pi OS | `trixie 2026-10-06` | `k6.18.60+rpt-rpi-2712` | `1.0.0`             | :white_check_mark: | 2026-11-05 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `aarch64` (5)    | Volumio OS      | `4.239`             | `k6.12.75-v8+`          | `1.0.0`             | :white_check_mark: | 2026-11-05 | `pettarin` | Raspberry Pi 5       |
| ADI-2/4 Pro SE   | `armhf`   (5)    | Volumio OS      | `4.239`             | `k6.12.75-v7+`          | `1.0.0`             | :white_check_mark: | 2026-11-05 | `pettarin` | Raspberry Pi 3B+     |
| ADI-2/4 Pro SE   | `x86_64`         | Debian          | `testing`           | `k6.1.0-3-amd64`        | `1.0.0`             | :white_check_mark: | 2026-11-05 | `pettarin` | Lenovo ThinkPad X260 |
| ADI-2/4 Pro SE   | `x86_64`         | Volumio OS      | `4.239`             | `k6.12.57-volumio`      | `1.0.0`             | :white_check_mark: | 2026-11-05 | `pettarin` | VM in Proxmox VE     |

Notes

1. A :white_check_mark: under the `Working?` column means that
   the service compiles, installs, and is able to control
   the mute and volume state of the RME ADI-2 device.
2. The values in the `Architecture` column are output by
   `arch`, `uname -m` or `dpkg --print-architecture` commands.
   Note the synonyms: `aarch64 / arm64`, `x86_64 / amd64`.
3. The values in the `ALSA Version` column are output by
   `cat /proc/asound/version` (and often coincide with
   the version of the running kernel).
4. The values in the `Service Version` column are output by
   `alsa-rme-adi2-volume-control --version`.
5. On ARM CPUs, Volumio user space runs on 32-bit by design, even on 64-bit CPUs
   (while the kernel runs at 64-bit on 64-bit CPUs);
   therefore building the service on either a Raspberry Pi 3B+ (`armv7l`)
   or a Raspberry Pi 5 (`aarch64`) yields an `armhf` ELF executable,
   and the same executable built on the Pi 3B+ should work on the Pi 5.
