# Changelog

All notable changes to this project will be documented in this file.

> [!NOTE]
> The format is based on
> [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
> and this project adheres to
> [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [4.0.0] - 2026-12-09

### Added

- Command line option `--ignore-card-errors`, to log the errors
  of the ALSA card in the monitor loop without terminating the service
- Command line option `--ignore-midi-errors`, to log the errors
  of the MIDI input in the monitor loop without terminating the service
- Exit code `160`, returned when waiting for events fails,
  whether they are events of the ALSA card or of the MIDI input
  (previously reported as exit code `156`)
- Exit code `161`, returned when the events of the ALSA card
  cannot be obtained
  (previously reported as exit code `156`)
- Exit code `162`, returned when the events of the MIDI input
  cannot be obtained while reading the state of the device
  (previously reported as exit code `156`)
- Exit code `163`, returned when the ALSA card is disconnected
  while the service is starting up
  (previously reported as exit code `154` or `155`)
- Exit code `164`, returned when the MIDI input reports that
  the device was disconnected while the service is starting up
  (previously reported as exit code `157`)
- Exit code `165`, returned when the ALSA card is disconnected
  while the monitor loop is running
  (previously reported as exit code `157`)
- Exit code `166`, returned when the MIDI input reports that
  the device was disconnected while the monitor loop is running
  (previously reported as exit code `157`)

### Removed

- Exit code `156` (Event poll error in monitor loop) is retired
  and no longer returned, replaced by exit codes `160`, `161`, and `162`
- Exit code `157` (ALSA card disconnected) is retired and no longer returned,
  replaced by exit codes `163`, `164`, `165`, and `166`


## [3.0.0] - 2026-12-03

### Added

- Uninstall script `uninstall.sh`
- Option `--use-alternate-repository` and `--version` to the install script
- Helper scripts `res/generate_all_packages.sh` and `res/generate_package.sh`
  (with `res/package_template/` as template)
- Packages to all existing GitHub releases
- Special architectures `volumio_amd64` and `volumio_armhf`
  for Volumio OS users

### Changed

- Improved CMake script
- The installer script fetches a released package and extracts the service
  executable from it
- The installer script no longer relies on the systemd unit and udev rule files
  and instead it writes them directly


## [2.0.0] - 2026-12-02

### Added

- Device to ALSA synchronization of state, enabled by default
  (hence achieving bidirectional ALSA<->device synchronization)
- Command line option `-b / --bound-device-volume`
- Command line option `-e / --enforce-alsa-volume`
- Command line option `-i / --initialize-state-from-device`
- Command line option `-s / --synchronize-state`

### Changed

- The initial mute and volume state is read from the device by default,
  with the explicit options `--line12-switch`, `--line12-volume`,
  `--phones34-switch`, `--phones34-volume` are only used as fallback

### Removed

- Unused symbols `INITIAL_VOLUME_VALUE_NOT_SET` and `INITIAL_SWITCH_VALUE_NOT_SET`


## [1.2.0] - 2026-12-01

### Added

- Exit code `158`, returned when one of the ALSA control elements
  is removed while the service is running
- Exit code `159`, returned when another instance is already running
  and controlling the same ALSA card
- Command line option `--no-lock-card`, to disable the lock on the ALSA card

### Changed

- The monitor loop runs in non-blocking mode

### Fixed

- Minor robustness issues


## [1.1.0] - 2026-11-30

### Added

- Command line option `-a / --add-db-metadata`

### Changed

- Better probing of MIDI devices through the appropriate ALSA functions
  `snd_ctl_rawmidi_next_device()` and `snd_rawmidi_info_get_subdevices_count()`
- Stronger validation of command line arguments
- Minor performance improvements

### Fixed

- Minor logging defects

### Removed

- Unused symbols `CARD_NAME_MAX_LENGTH` and `RME_SYSEX_COMMAND_GET`
  defined in headers


## [1.0.2] - 2026-11-18

### Changed

- Default value of `--phones34-min-db` option to `-90.0`
- Default value of `--phones34-max-db` option to `-40.0`
- Several cosmetic code improvements

### Fixed

- ADI-2 DAC devices were not autodetected
- Option `--card-number` was ignored when `--device-name` was specified
  and `--device-id` was not specified
- Some minor issues in error and cleanup execution paths, and logging


## [1.0.1] - 2026-11-15

### Added

- Build types `dbg`, `dbg_asan`, `dbg_tsan`, `dbg_ubsan`, and `rls`
- Option `--exit-codes` to print the exit codes

### Changed

- Install script `install.sh` to use the build type `rls`
- Service exit codes to be aligned to systemd/LSB semantics

### Fixed

- A potential heap-buffer-overflow in `strnstr()` own reimplementation
- A pedantic warning about potentially truncated `strncpy`-ed buffers


## [1.0.0] - 2026-11-05

### Added

- Initial release
