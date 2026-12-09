# Development

> [!TIP]
> This document is intended for expert users and developers only.
>
> Regular users should take advantage of the automated installation
> described in the
> [main README](../README.md)
> file of the project.


## Project Structure

```
.
├── docs                                            <- documentation
│   ├── CHANGELOG.md                                <- releases and their changes
│   ├── CODE_OF_CONDUCT.md                          <- ground rules of the project spaces
│   ├── CONTRIBUTING.md                             <- how to report issues and contribute code
│   ├── DEVELOPMENT.md                              <- this file
│   ├── ROADMAP.md                                  <- planned work, broken down by future milestone
│   └── SECURITY.md                                 <- supported versions and how to report a vulnerability
├── imgs                                            <- images for the main README file
...
├── install.sh                                      <- install script
├── LICENSE                                         <- full text of the license for this project
├── README.md                                       <- main README file
├── res                                             <- additional resources for this project
...
├── src                                            <- source files
│   ├── alsa                                       <- source files for the executable
│   │   ├── bin                                    <- the compiled executable will be written here
│   │   │   └── .keep
│   │   ├── CMakeLists.txt                         <- CMake project
│   │   ├── inc
│   │   │   ├── alsa-rme-adi2-volume-control.h     <- main C header file
│   │   │   └── rme-adi2.h                         <- C header containing RME ADI-2 specific declarations
│   │   └── src
│   │       └── alsa-rme-adi2-volume-control.c     <- main C source file
│   ├── systemd
│   │   ├── 99-alsa-rme-adi2-volume-control.preset <- systemd preset file
│   │   └── alsa-rme-adi2-volume-control.service   <- systemd service unit file
│   └── udev
│       └── 99-alsa-rme-adi2-volume-control.rules  <- udev rules definition file
└── VERSION                                         <- current version of this project
```

The main contents of this repository are:

- in the `src/alsa/` directory: the C source files
  for the executable `alsa-rme-adi2-volume-control`,
  along with the CMake project to compile them;
- in the `src/systemd/` directory: the `systemd` service unit file
  to run the service in background
  on modern Debian-based Linux distributions;
- in the `src/udev/` directory:  a `udev` rules definition file
  that restarts the `systemd` service whenever
  an RME ADI-2 device is connected,
  thus handling the case where a device is turned off and on again,
  or physically disconnected and connected again;
- `install.sh` a Bash script to automate installing and uninstalling
  the required files on a modern Debian-based Linux distribution.


## Branching And Versioning Policy

### Branch `main`

- Branch `main` is protected, and it represents the sources of the latest stable release.
- Only the maintainer is allowed to push there directly,
  usually merging the `devel` branch when preparing a new release.
- Published releases are from commit tagged `vX.Y.Z`.

### Branch `devel`

- Branch `devel` is protected, and it accumulates fixes and features for the next release.
- The maintainer is allowed to push there directly,
  usually merging feature or fix branches.
- Other contributors should open pull requests
  (see the [CONTRIBUTING](CONTRIBUTING.md) document)
  against the `devel` branch, which will be reviewed and, if appropriate, merged.

### Other Branches

- Fix branches should be named `fix/gh_#123_short_description`
  where `#123` is the ID of the GitHub issue being fixed.
- Feature branches should be named `feature/gh_#456_short_description`
  where `#456` is the ID of the GitHub issue describing the requested feature.
- In both cases, it is mandatory to have a GitHub issue
  describing the issue being fixed or the new feature being added.
- No need to squash commits on a fix or feature branch,
  just try to have meaningful commit messages if you have more than one commit.
  Usually it is preferable referencing the GitHub issue
  (`Fixes #123 ...` or `Implement #456 ...`) in the commit message.

### Versioning

- This project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).


## Contributing

See the
[CONTRIBUTING](CONTRIBUTING.md)
document.


## Manual Installation

### Compile, Test, And Install The Service Program

#### Requirements

- [ALSA](https://www.alsa-project.org/wiki/Main_Page)
- [cJSON](https://github.com/DaveGamble/cJSON)
- [CMake](https://cmake.org/)
- [GNU C Compiler (GCC)](https://www.gnu.org/software/gcc/)
- [GNU Make](https://www.gnu.org/software/make/)
- [pkg-config](https://www.freedesktop.org/wiki/Software/pkg-config/)

On `deb`-based Linux distributions (e.g., Debian, RaspiOS, Ubuntu)
the above requirements can be installed with the following command:

```bash
sudo apt install gcc cmake make libasound2-dev libcjson-dev pkg-config
```

> [!WARNING]
> Running the above command requires `sudo` privileges.

#### Compile

```bash
cd src/alsa
cmake -DCMAKE_BUILD_TYPE=dbg .
make
```

The following build types are available:

- `dbg`: debug;
- `dbg_asan`: debug with address sanitizer;
- `dbg_tsan`: debug with thread sanitizer;
- `dbg_ubsan`: debug with undefined behavior sanitizer;
- `rls`: release (default, if no build type is specified).

The executable is written to
`src/alsa/bin/alsa-rme-adi2-volume-control`.

Compiler warnings are treated as errors
in the debug build types (`dbg*`),
but not in the release build type (`rls`),
so that a newer compiler emitting a new warning
does not break the build for regular users.
This default behavior can be overridden,
for any build type, with
`-DCMAKE_COMPILE_WARNING_AS_ERROR=ON` or
`-DCMAKE_COMPILE_WARNING_AS_ERROR=OFF`:

```bash
cmake -DCMAKE_BUILD_TYPE=rls -DCMAKE_COMPILE_WARNING_AS_ERROR=ON .
make
```

> [!NOTE]
> Not all sanitizers are available on all platforms:
> for example, there is no thread sanitizer on 32-bit ARM (`armhf`).
> When a sanitized build type is selected, CMake checks
> that a program can be linked with the corresponding sanitizer,
> and it stops with an error if that is not the case.
> The actual error reported by the compiler or by the linker
> can be found in the `CMakeFiles/CMakeConfigureLog.yaml` file.

Besides the default one, the following `make` targets are available:

- `make clean`: remove the compiled executable;
- `make clean-cache`: remove the CMake cache (`CMakeCache.txt`),
  keeping the `Makefile` and the compiled executable:
  the `make` targets keep working with the current configuration,
  while the next `cmake` command starts from the default values
  (e.g., build type `rls`) instead of those previously specified
  with `-D...`;
- `make clean-all`: remove the compiled executable
  and all the files generated by CMake, including the `Makefile`;
- `make status`: run `git status --ignored .` in the `src/alsa/` directory,
  showing, among others, the files generated by the build
  (only available if `git` is installed).

> [!NOTE]
> The `make` command never runs CMake by itself:
> run the `cmake` command again to change the build type,
> or after modifying the `CMakeLists.txt` file.

> [!WARNING]
> Target `make clean-all` removes the `Makefile` itself,
> so any subsequent `make ...` command will fail!
> Running `cmake` again writes the `Makefile` back.

#### Test

To test the `alsa-rme-adi2-volume-control` executable,
run it in foreground:

```bash
./bin/alsa-rme-adi2-volume-control
[INFO] Using device ID '0x73'
[INFO] Using ALSA card '1'
[INFO] Using MIDI device 'hw:1,0,0'
[INFO] Start control loop for device ID '0x73' on MIDI device 'hw:1,0,0' of ALSA card number '1'
[INFO] SET mute off on line12
[INFO] SET volume 50 == -35.0 dB on line12
[INFO] SET mute off on phones34
[INFO] SET volume 50 == -35.0 dB on phones34
[INFO] Monitoring ALSA user-defined control elements 'Line Output 1/2 Volume' and 'Line Output 1/2 Switch' for changes
[INFO] Monitoring ALSA user-defined control elements 'Phones Output 3/4 Volume' and 'Phones Output 3/4 Switch' for changes
...
```

and, on a different shell, run `alsamixer`,
select the card (hit `F6`) corresponding your RME ADI-2 device
and start making changes to the user-defined control elements.

You should observe in the service log messages similar to the following ones,
and the volume of the selected output change on your RME ADI-2 device.

```bash
./bin/alsa-rme-adi2-volume-control
...
# mute "Line Output 1/2" in alsamixer
[INFO] SET mute on on line12

# unmute "Line Output 1/2" in alsamixer
[INFO] SET mute off on line12
[INFO] SET volume 50 == -35.0 dB on line12

# set "Line Output 1/2" to 90% in alsamixer
[INFO] SET mute off on line12
[INFO] SET volume 90 == -15.0 dB on line12

# set "Phones Output 3/4" to 70% in alsamixer
[INFO] SET mute off on phones34
[INFO] SET volume 70 == -25.0 dB on phones34

# mute "Phones Output 3/4" in alsamixer
[INFO] SET mute on on phones34

# unmute "Phones Output 3/4" in alsamixer
[INFO] SET mute off on phones34
[INFO] SET volume 70 == -25.0 dB on phones34
```

To terminate the service, simply hit `CTRL+C` on the console running it
or use the `pkill`/`kill` command with the `SIGTERM` signal:

```bash
./bin/alsa-rme-adi2-volume-control
...

# hit CTRL+C
^C
[INFO] Control loop exited with return code '0'
```

For details on all the available command line options, see the
[USAGE](USAGE.md)
document.

#### Install

> [!WARNING]
> Installing the executable, that is, copying it to `/usr/local/bin/`,
> requires `sudo` privileges.

```bash
sudo make install
```

By default the executable is installed in `/usr/local/bin/`.
To change it, specify a different installation prefix
(default: `/usr/local`) when running `cmake`;
for example, to install the executable in `/usr/bin/`:

```bash
cmake -DCMAKE_BUILD_TYPE=rls -DCMAKE_INSTALL_PREFIX=/usr .
```

> [!NOTE]
> The `systemd` service unit file expects the executable
> to be located in `/usr/local/bin/`
> (i.e., the default destination directory).

### Install The `systemd` Service

> [!WARNING]
> Installing the `systemd` service requires `sudo` privileges.

```bash
# copy the new systemd service manifest to /lib/systemd/system/
sudo cp src/systemd/alsa-rme-adi2-volume-control.service /lib/systemd/system/

# reload the systemd daemon
sudo systemctl daemon-reload

# enable and (re)start the service
sudo systemctl enable alsa-rme-adi2-volume-control
sudo systemctl restart alsa-rme-adi2-volume-control
```

### Install The `udev` Rules

> [!WARNING]
> Installing the `udev` rules requires `sudo` privileges.

```bash
# copy the new udev rules definition file to /etc/udev/rules.d/
sudo cp src/udev/99-alsa-rme-adi2-volume-control.rules /etc/udev/rules.d/

# reload and trigger rules
sudo udevadm control --reload-rules
sudo udevadm trigger
```

## How The `alsa-rme-adi2-volume-control` Executable Works

This section explains how the `alsa-rme-adi2-volume-control` executable works.

First, the command line arguments are parsed,
and if any unknown option or invalid values are provided,
the execution terminates with an error (non-zero) exit code.

If one of the following options is provided,
the corresponding action is performed,
and the execution terminates with the success (zero) exit code:

- `--exit-codes`,
- `--help`,
- `--license`,
- `--list-cards`,
- `--list-device-ids`,
- `--list-device-names`,
- `--list-midi-devices`, or
- `--version`.

Then, the program determines
the actual RME device ID and ALSA card number to be used:
if the user provided them with options
`--device-name / --device-id` and `--card-number`,
the provided values will be used.
If the user provided only `--device-name` but not `--card-number`,
or `--device-name` is `autodetect` (default),
then the program will use the device
corresponding to the ALSA card with lowest number
whose name matches the provided `--device-name`
(and, if `--device-name` is `autodetect` (default),
then the know RME ADI-2 device names will be attempted in this order:
first `ADI-2/4 Pro`, then `ADI-2 Pro`, and finally `ADI-2 DAC`).
If no ALSA card can be found matching the provided RME device
or ALSA card number (e.g., no RME ADI-2 device connected,
or wrong command line arguments have been provided),
the execution terminates with an error.

A lock on the ALSA card is acquired at this point,
to ensure that no other instance of the program is running
and controlling the same ALSA card,
unless the `--no-lock-card` option was specified.
If the lock cannot be acquired, the execution terminates
with an error.

Then, any ALSA user-defined control elements from a prior execution
are removed from the determined ALSA card.

If the `--uninstall` option is provided, the execution terminates
with the success (zero) exit code.
Otherwise, the program tries to open the MIDI device associated
with the selected ALSA card: either the one explicitly provided by the user
with the `--midi-device` option, or,
if `--midi-device` is `autodetect` (default),
it will open the first (lowest-index) available MIDI device with name
`hw:N,x,y`, `hw:N,x`, or `hw:N`
where `N` is the ALSA card number.

If no such MIDI device can be opened
(e.g., because the device is already controlled by another process,
or wrong command line arguments have been provided),
the execution terminates with an error.

> [!NOTE]
> Running the `alsa-rme-adi2-volume-control` program
> without arguments implies the autodetection of all three:
> RME device ID, ALSA card number, and MIDI device,
> which should work for most users, chiefly those
> with only one RME ADI-2 device connected.
>
> For a more detailed discussion and usage examples of the options
> to override this autodetection mechanism, please refer to the
> [Usage](USAGE.md) document.

Unless both `--initialize-state-from-device 0` and `--synchronize-state 0`
are specified, the MIDI device is opened a second time, for reading only.
The MIDI input can only be used by one program at a time:
if it is in use, the execution terminates with an error.
Once it has received a valid message, the RME ADI-2 device
keeps sending its status and the changes of its parameters,
even when no program is reading them:
whatever it queued before the MIDI input was opened is stale,
and it is discarded.

Unless `--initialize-state-from-device 0` is specified,
the program requests all the settings of the device at this point,
and it waits, for at most 2 seconds, until the device has reported
the volume and the mute state of each controlled output.
If the program receives a `SIGTERM` or `SIGINT` signal during this wait,
it terminates without sending anything to the device.
If `--synchronize-state 0` is specified,
the MIDI input is closed once the initial state has been read.

If the ALSA card and MIDI device have been successfully opened,
the program registers ALSA user-defined control elements,
two for each of the controlled outputs:

- a boolean switch, for muting/unmuting the output;
- an integer value with range `[0, 100]` representing the volume
  of the output.

The controlled outputs are two:

- `Line Output 1/2`, and
- `Phones Output 3/4`,

unless one of `--no-line12` or `--no-phones34` options were specified
(in that case, the mentioned output is not controlled, meaning
the corresponding ALSA user-defined control elements are not registered).

Specifically, the names (IDs) of the control elements are
(see the main C header `alsa-rme-adi2-volume-control.h`):

- `Line Output 1/2 Playback Switch`,
- `Line Output 1/2 Playback Volume`,
- `Phones Output 3/4 Playback Switch`, and
- `Phones Output 3/4 Playback Volume`,

resulting in the "unified" (mute/unmute + volume value)
controls `Line Output 1/2` and `Phones Output 3/4` in `alsamixer`.

Finally, a monitor loop is started.
The loop watches any ALSA event, and it consumes those events
related to the registered ALSA user-defined control elements.
One such event can be
 "Line Output 1/2 Playback Switch (new) value is 1"
or
"Phones Output 3/4 Playback Volume (new) value is 70".

The program logic translates each of the relevant ALSA events
into the appropriate MIDI SysEx call, which is sent
to the RME ADI-2 device, thus achieving hardware-based
control of mute and volume state.
RME documents the MIDI protocol to control their ADI-2 devices
in a document titled
["ADI-2 Series Remote MIDI protocol (for developers)"](https://www.rme-audio.de/downloads/adi2remote_midi_protocol.zip)
that can be freely downloaded from
[RME Downloads page](https://rme-audio.de/downloads.html)
by selecting "ADI-2/4 Pro SE" (or another ADI-2 device) -> "Windows" -> "Compatible Software".
A copy of the 2023-10-01 version of that document
can be found in the
[res/ directory](../res/).

Unless `--synchronize-state 0` is specified, the monitor loop also watches
the MIDI input, for the opposite direction.
The RME ADI-2 device sends a MIDI SysEx message whenever
one of its parameters is changed on the device itself
(e.g., with the volume knob or the IR remote), while it does not
send back the parameters set via MIDI.
The bytes read from the MIDI input are assembled into MIDI SysEx messages,
from which the volume and the mute state of the two outputs are extracted;
any other message (e.g., the status message sent every second) is ignored.
The values reported are then compared with those of the ALSA
user-defined control elements, which are updated if they differ.
The ALSA event caused by this update is recognized as such,
and it is not sent back to the device.
In each iteration of the loop the messages of the device
are processed before the ALSA events.

A volume read from the device is not sent back to it, unless:

- the volume is outside the minimum and maximum dB levels of the output
  (this can be disabled with `--bound-device-volume 0`); or
- the volume is inside those levels, but it does not correspond exactly
  to a value in `[0, 100]` of the ALSA volume control
  (this can be disabled with `--enforce-alsa-volume 0`).

Note that the two options are independent.
If both are `1` (the default), the device volume (in dB) is guaranteed
to be exactly identical to the ALSA volume (in `[0, 100]`).

The monitor loop terminates whenever the RME ADI-2 device
is disconnected or the program receives a `SIGTERM` interrupt
(or it is killed).
With `--ignore-card-errors 1` and/or `--ignore-midi-errors 1`,
an error of the ALSA card and/or of the MIDI input
(including the disconnection of the device) is logged
but it does not terminate the monitor loop,
which waits one second and then goes on.
Clean-up logic uninstalls the ALSA user-defined control elements,
unless the `--no-uninstall-on-exit` option was specified.

Note that the ALSA volume values are always between `0` and `100`.
They are translated to the corresponding dB level on the RME ADI-2 device
by linear interpolation between the values specified by options:

- `--line12-min-db` (default: `-60.0` dB) and
- `--line12-max-db` (default: `-10.0` dB) for `Line Output 1/2`, and
- `--phones34-min-db` (default: `-60.0` dB) and
- `--phones34-max-db` (default: `-10.0` dB) for `Phones Output 3/4`.

The initial mute/unmute state and volume value can be set using options:

- `--line12-switch` (default: `1 == unmuted`),
- `--line12-volume` (default: `50` == 50%),
- `--phones34-switch` (default: `1 == unmuted`),
- `--phones34-volume` (default: `50` == 50%).

Unless `--initialize-state-from-device 0` is specified,
the initial mute/unmute state and volume value are those
reported by the RME ADI-2 device, and the four options above
are only used for the values that the device did not report.

Please refer to the
[Usage](USAGE.md)
document for a more detailed discussion and examples of these options.

> [!NOTE]
> By default, the synchronization of the state is two-way:
> if the user changes the mute or volume state on the RME ADI-2 device
> (e.g., using the volume knob or the IR remote),
> the ALSA controls are updated accordingly.
>
> It can be made one-way only, from ALSA to the physical RME ADI-2 device,
> with the options `--initialize-state-from-device 0`
> and `--synchronize-state 0`, as described above.

