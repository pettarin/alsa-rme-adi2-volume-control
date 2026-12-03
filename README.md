# alsa-rme-adi2-volume-control

A background service providing ALSA controls
to change the mute and volume state
of an RME ADI-2 device via its MIDI interface.

> [!NOTE]
> The source code of the Volumio plugin
> that installs the `alsa-rme-adi2-volume-control` service
> on a running Volumio device can be found in the
> [Volumio (Bookworm) Plugins](https://github.com/volumio/volumio-plugins-sources-bookworm)
> repository.
> Consult the documentation there for the details
> on how to install and operate the plugin.

> [!WARNING]
> The Volumio plugin is not publicly available yet,
> but it can be installed from source files, available on
> [this feature branch](https://github.com/pettarin/volumio-plugins-sources-bookworm/tree/feat/add_alsa_rme_adi2_volume_control/alsa_rme_adi2_volume_control).
>
> TODO remove this warning box once the plugin is available on the main branch.


## Overview

This repository contains the source code of `alsa-rme-adi2-volume-control`,
a C program designed to be executed as a background service
on a modern Linux machine with
[ALSA](https://www.alsa-project.org/),
exposing user-defined control elements to change the mute and volume state
of an [RME](https://rme-audio.de/home.html) ADI-2 device
connected to the running machine via USB,
via its MIDI interface.

The main purpose of `alsa-rme-adi2-volume-control`
consists in exposing such ALSA user-defined control elements
to client applications (e.g.,
[MPD](https://www.musicpd.org/),
[MOC](https://moc.daper.net/),
[moOde](https://moodeaudio.org/),
[Volumio](https://volumio.com/),
etc.) allowing the end user to change the mute and volume state
directly from the client application while
leveraging the excellent hardware-based volume controls
of the RME ADI-2 device itself,
instead of using software-based transformations
which might impact the quality of the reproduced audio stream.

> [!NOTE]
> Up to version `1.2.0`,
> the synchronization of the state was one-way only,
> from ALSA to the physical RME ADI-2 device.
>
> Starting with version `2.0.0`,
> in addition to the `ALSA->device` direction as before,
> also the opposite `device->ALSA` direction is supported,
> and in fact it is enabled by default:
> the service starts from the mute and volume state
> of the physical RME ADI-2 device, and
> if the user changes it on the RME ADI-2 device
> (e.g., using the volume knob or the IR remote),
> the ALSA controls are updated accordingly.
>
> The synchronization can be made one-way only
> from ALSA to the physical RME ADI-2 device
> (i.e., as in version `1.2.0`), with the options
> `--initialize-state-from-device 0` and `--synchronize-state 0`
> described in the [USAGE](docs/USAGE.md) document.

A detailed explanation of how the service executable works
can be found in the last section of the
[DEVELOPMENT](docs/DEVELOPMENT.md)
document.

### Screenshots

Service running in foreground,
with `alsamixer` showing the registered ALSA controls:

![Service running in foreground](imgs/screenshot_service_running.png)

Service after its termination,
with `alsamixer` no longer showing the registered ALSA controls:

![Service after its termination](imgs/screenshot_service_exited.png)

### Supported RME ADI-2 Devices

The following families of RME ADI-2 devices are supported:

- [ADI-2 DAC](https://rme-audio.de/adi-2-dac.html) (device ID: `0x71`)
- [ADI-2 Pro](https://rme-audio.de/converter/adi-2-pro-ex.html) (device ID: `0x72`)
- [ADI-2/4 Pro](https://rme-audio.de/converter/adi-2-4-pro-ex.html) (device ID: `0x73`)

All device "variants" of each family should be supported
(e.g., `ADI-2 Pro AE`, `ADI-2 Pro FS`, `ADI-2 Pro FS BE`, and `ADI-2 Pro EX`
are all `ADI-2 Pro`),
since they share the same RME device ID
and the same MIDI interface for setting mute/volume parameters.

> [!WARNING]
> The author owns an RME ADI-2/4 Pro SE device, and the service
> has been extensively tested with it on different platforms.
> Given the design of the RME ADI-2 MIDI protocol,
> other RME ADI-2 devices should work out-of-the-box,
> but keep in mind that they have not been tested directly by the author.
>
> Refer to the
> [Tested Hardware/Software Configurations](docs/TESTED_CONFIGURATIONS.md)
> document for details.


## Installation

> [!TIP]
> Expert users and developers might want to consult the
> [DEVELOPMENT](docs/DEVELOPMENT.md)
> documentation if they prefer recompiling the program from sources
> and/or manually installing the service.

> [!WARNING]
> Installing the service as described below requires `sudo` privileges.

To install the service from the latest released package:

```bash
# inspect the downloaded install.sh script before running it with sudo!
curl -s -O "https://www.albertopettarin.it/alsa-rme-adi2-volume-control/repo/alsa-rme-adi2-volume-control/install.sh"
sudo bash install.sh
```

To install the service from a local clone of this Git repository,
compiling the service executable locally:

```bash
git clone https://github.com/pettarin/alsa-rme-adi2-volume-control.git
cd alsa-rme-adi2-volume-control
sudo bash install.sh --from-source
```

Either of the two install commands above performs the following actions:

- it uninstalls a previous installation of the service, if present
  (can be skipped with `--no-uninstall-first`);
- it installs the run dependencies
  (can be skipped with `--no-install-run-dependencies`);
- it downloads (default) or compiles (`--from-source`) the service executable;
- it installs the service executable into `/usr/local/bin/`;
- it installs the `systemd` service and start it
  (can be skipped with `--no-install-systemd`);
- it installs the `udev` rules allowing hot plugging RME ADI-2 devices
  (can be skipped with `--no-install-udev`).

> [!NOTE]
> When downloading a released package,
> the latter will be selected depending on the architecture
> of the machine as detected by the `arch` command.
> This value can be overridden with option `--architecture`,
> for example on a Raspberry Pi 5 with Volumio 4,
> `arch` returns `aarch64` but in fact you should use
> the ARM 32-bit package by specifying `--architecture arm`.
> In fact, Volumio users might want to use the special architecture
> identifiers `volumio_amd64` (PC) or `volumio_armhf` (Raspberry Pi).

> [!TIP]
> By default, the `systemd` service just runs the
> `alsa-rme-adi2-volume-control` program with no arguments:
> this behavior should be fine for most users.
>
> However, it is also possible to pass additional run arguments
> to the installation script with the `--run-arguments` option,
> for example
> `--run-arguments "--verbose --line12-min-db -40.0 --line12-max-db -20.0"`.
>
> The complete usage documentation of the service executable
> `alsa-rme-adi2-volume-control` can be found in the
> [USAGE](docs/USAGE.md) file.

To uninstall a previous installation of the service
(without trying to install it again),
run the `uninstall.sh` script, available in a local clone
of this Git repository and in the released packages:

```bash
sudo bash uninstall.sh
```

The `uninstall.sh` script just runs the `install.sh` script,
which must be located in the same directory, with the `--uninstall` option.
Hence, if only the `install.sh` script has been downloaded,
the following command is equivalent:

```bash
sudo bash install.sh --uninstall
```

### Test

The following commands are useful to check whether
the installation of `alsa-rme-adi2-volume-control` was successful:

```bash
# check that the service executable has been installed
alsa-rme-adi2-volume-control --version
alsa-rme-adi2-volume-control --list-cards

# check the status of the systemd service
# (it should say: "enabled" and "active (running)"
systemctl status alsa-rme-adi2-volume-control

# watch the systemd service log
journalctl -n 100 -f -u alsa-rme-adi2-volume-control

# select the appropriate ALSA card: it is possible to mute/unmute
# and to change the volume of the RME ADI-2 device.
alsamixer
```

## Releases And Changelog

The list of releases and their changes is contained
in the
[CHANGELOG](docs/CHANGELOG.md)
document.


## License

This project is licensed under
the GNU General Public License v3.0 (GPLv3).

See the
[LICENSE](LICENSE)
file for details.


## Authors

- Alberto Pettarin ([Web](https://www.albertopettarin.it))

The approach of this project was inspired by
[rme-adi2-pro-volume](https://github.com/JendaT/rme-adi2-pro-volume)
by
[Jenda Třešňák (JendaT)](https://github.com/JendaT),
although eventually the Python service was dropped,
and the code of the C service was rewritten from scratch.


## Legal Disclaimers

RME is a registered trademark of RME Intelligent Audio Solutions,
a company registered in Germany (VAT ID: DE813455918).

Please refer to the
[RME Imprint](https://rme-audio.de/imprint.html).

This project and its authors are not affiliated
nor endorsed by RME.

