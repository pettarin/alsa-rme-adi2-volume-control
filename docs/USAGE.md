# Usage

Run with `--help` to print the full usage message:

```bash
alsa-rme-adi2-volume-control --help

Usage: alsa-rme-adi2-volume-control [options]

Creates ALSA mute and volume controls for RME ADI-2 devices.

Options:
  -a, --add-db-metadata 0|1               Add dB metadata to the volume controls, so that mixers can display dB values (0=do not add, 1=add, default: 0)
  -b, --bound-device-volume 0|1           Bound the device volume to the min/max dB values (0=do not bound, 1=bound, default: 1)
  -c, --configuration-file-path PATH      Read the options from the configuration file in JSON format located at the given path
  -C, --card-number INTEGER               Use the ALSA card with the given number; if specified, overrides the card detected by --device-name; option --list-cards prints the detected ones
  -d, --device-name STRING                RME device name (case sensitive, default: 'autodetect'); option --list-device-names prints the supported ones
  -D, --device-id INTEGER                 RME device ID; if specified, overrides the device ID detected by --device-name; option --list-device-ids prints the supported ones
  -e, --enforce-alsa-volume 0|1           Enforce the exact ALSA volume on the device (0=do not enforce, 1=enforce; default: 1)
      --exit-codes                        Print the exit codes
  -h, --help                              Print this help
  -i, --initialize-state-from-device 0|1  Read the initial state and volume of each output from the device (0=do not read, 1=read, default: 1)
      --ignore-card-errors 0|1            Ignore the errors of the ALSA card in the monitor loop: they are logged, but the service keeps running (0=do not ignore, 1=ignore, default: 0)
      --ignore-midi-errors 0|1            Ignore the errors of the MIDI input in the monitor loop: they are logged, but the service keeps running (0=do not ignore, 1=ignore, default: 0)
      --license                           Print the license
  -k, --line12-switch 0|1                 Initial state for line output 1/2 (0=muted, 1=unmuted, default: 1)
  -K, --line12-volume INTEGER             Initial raw volume for line output 1/2 (in [0, 100], default: 50)
  -l, --line12-min-db DB                  Minimum dB value for line output 1/2, corresponding to 0% volume (in [-93.8, 6.0], default: -60.0 dB)
  -L, --line12-max-db DB                  Maximum dB value for line output 1/2, corresponding to 100% volume (in [-93.8, 6.0], default: -10.0 dB)
      --list-cards                        List all ALSA cards and exit
      --list-device-ids                   List all supported device IDs and exit
      --list-device-names                 List all supported device names and exit
      --list-midi-devices                 List all MIDI devices and exit
  -M, --midi-device STRING                Use the specified MIDI device: 'autodetect' (default) or 'hw:X[,Y[,Z]]'; option --list-midi-devices prints the detected ones
      --no-line12                         Do not install controls for line output 1/2
      --no-lock-card                      Do not lock the ALSA card, allowing more than one instance to run on it
      --no-phones34                       Do not install controls for phones output 3/4
      --no-uninstall-on-exit              Do not uninstall ALSA user-defined control elements when the program exits
  -o, --phones34-switch 0|1               Initial state for phones output 3/4 (0=muted, 1=unmuted, default: 1)
  -O, --phones34-volume INTEGER           Initial raw volume for phones output 3/4 (in [0, 100], default: 50)
  -p, --phones34-min-db DB                Minimum dB value for phones output 3/4, corresponding to 0% volume (in [-93.8, 6.0], default: -90.0 dB)
  -P, --phones34-max-db DB                Maximum dB value for phones output 3/4, corresponding to 100% volume (in [-93.8, 6.0], default: -40.0 dB)
  -s, --synchronize-state 0|1             Reflect the state and volume changes made on the device (knob or IR remote) in the ALSA controls (0=do not sync, 1=sync, default: 1)
      --uninstall                         Uninstall ALSA user-defined control elements and exit
  -v, --verbose                           Enable verbose output
  -V, --version                           Print the name and version of this program and exit

Examples:
  alsa-rme-adi2-volume-control --list-cards
  alsa-rme-adi2-volume-control --list-midi-devices
  alsa-rme-adi2-volume-control --uninstall
  alsa-rme-adi2-volume-control --verbose --device-name "ADI-2 DAC"
  alsa-rme-adi2-volume-control --card-number 1 --device-id 0x73 --line12-min-db -25.0 --line12-max-db 0.0 --initialize-state-from-device 0 --line12-volume 70 --line12-switch 1 --no-phones34
```

## How To ...

> [!TIP]
> The examples below were obtained on a PC running GNU/Linux Debian testing,
> with the RME ADI-2/4 Pro SE connected to it via USB.
>
> The actual output of the commands might depend on the host machine
> and/or operating system, and on the available audio devices attached to it.

### Print The Version

```bash
alsa-rme-adi2-volume-control --version
alsa-rme-adi2-volume-control 4.0.0 (build 2026-12-10)
```

### Print The Exit Codes

```bash
alsa-rme-adi2-volume-control --exit-codes
Code    Description
0       Generic success code
1       Generic failure or unspecified error
2       Invalid or excess arguments
150     Cannot find ALSA card
151     Cannot open ALSA card
152     Cannot find MIDI device
153     Cannot open MIDI device
154     Cannot add controls to ALSA card
155     Generic error in monitor loop
158     ALSA control element removed
159     Another instance is already running on the ALSA card
160     Error during event wait
161     Error polling ALSA card events
162     Error polling MIDI events
163     ALSA card disconnected at startup
164     MIDI device disconnected at startup
165     ALSA card disconnected in monitor loop
166     MIDI device disconnected in monitor loop
```

### List All Supported Devices

```bash
alsa-rme-adi2-volume-control --list-device-ids
ID      RME Product Family
0x71    ADI-2 DAC
0x72    ADI-2 Pro
0x73    ADI-2/4 Pro
```

```bash
alsa-rme-adi2-volume-control --list-device-names
RME Product Family (Device Name)
- 'autodetect'
- 'ADI-2 DAC'
- 'ADI-2 Pro'
- 'ADI-2/4 Pro'
```

### List All ALSA Cards

```bash
alsa-rme-adi2-volume-control --list-cards
Index   ID      Name
0       hw:0    HDA Intel PCH
1       hw:1    ADI-2/4 Pro SE (52102163)
```

Similar information can be obtained with `aplay -l`:

```bash
aplay -l
**** List of PLAYBACK Hardware Devices ****
card 0: PCH [HDA Intel PCH], device 0: ALC293 Analog [ALC293 Analog]
  Subdevices: 0/1
  Subdevice #0: subdevice #0
card 0: PCH [HDA Intel PCH], device 3: HDMI 0 [LG Ultra HD]
  Subdevices: 1/1
  Subdevice #0: subdevice #0
card 0: PCH [HDA Intel PCH], device 7: HDMI 1 [HDMI 1]
  Subdevices: 1/1
  Subdevice #0: subdevice #0
card 0: PCH [HDA Intel PCH], device 8: HDMI 2 [HDMI 2]
  Subdevices: 1/1
  Subdevice #0: subdevice #0
card 1: SE52102163 [ADI-2/4 Pro SE (52102163)], device 0: USB Audio [USB Audio]
  Subdevices: 1/1
  Subdevice #0: subdevice #0
```

### List All MIDI Devices

```bash
alsa-rme-adi2-volume-control --list-midi-devices
MIDI Device     Card Name
hw:1,0,0        ADI-2/4 Pro SE (52102163)
```

Similar information can be obtained with `amidi -l`:

```bash
amidi -l
Dir Device    Name
IO  hw:1,0,0  ADI-2/4 Pro SE (52102163) Port
```

### Enable Verbose Logging

```bash
alsa-rme-adi2-volume-control --verbose
[DEBU] Find ALSA card number and device ID from device name 'autodetect'
[DEBU] Find ALSA card by name matching query 'ADI-2/4 Pro'
[DEBU] Discovered ALSA card number '0' with name 'HDA Intel PCH'
[DEBU] Discovered ALSA card number '1' with name 'ADI-2/4 Pro SE (52102163)'
[DEBU] ALSA card number '1' with name 'ADI-2/4 Pro SE (52102163)' matches the query 'ADI-2/4 Pro': returning it
[DEBU] Found ALSA card number '1' for device ID '0x73' (ADI-2/4 Pro)
[DEBU] ALSA card number '1' explicitly specified by the user or already determined
[INFO] Using device ID '0x73'
[INFO] Using ALSA card '1'
[DEBU] Opened ALSA card 'hw:1'
...
```

### Specify The RME ADI-2 Device Explicitly

When run without arguments,
the service attempts to autodetect the RME ADI-2 device
(default: `--device-name autodetect`)
by probing all ALSA cards and matching the card name
against the supported device names
(as printed by `--list-device-ids` or `--list-device-names`).

The service uses the first (i.e., the lowest number) ALSA card
that matches one of the supported RME ADI-2 devices,
along with the corresponding MIDI device and RME device ID.
This approach should work for most users,
in particular those with only one RME ADI-2 device attached.

However, if the autodetection fails (please file a defect!)
or multiple RME ADI-2 devices are connected to the host machine,
the following options can be used
to bypass the autodetection of the RME ADI-2 device and
to specify an ALSA card/MIDI device/RME device ID explicitly:

- `--card-number`,
- `--device-id`,
- `--device-name` (with a value different than `autodetect`),
- `--midi-device`.

Examples:

```bash
# use the first ADI-2 Pro found, autodetecting the card number and MIDI device
alsa-rme-adi2-volume-control --device-name "ADI-2 Pro"

# use the ADI-2/4 Pro connected as ALSA card #1, autodetecting the MIDI device
alsa-rme-adi2-volume-control --card-number 1 --device-name "ADI-2/4 Pro"

# use the ADI-2 DAC (0x71) connected as ALSA card #5, using MIDI device hw:5,0,1
alsa-rme-adi2-volume-control --card-number 5 --device-id 0x71 --midi-device hw:5,0,1

```
> [!NOTE]
> If both `--card-number` and `--device-id` are specified,
> they are used without checking that the ALSA card name
> actually matches the RME device ID.
>
> This is an intentional choice, to allow overcoming
> any potential bug in the autodetection logic.
>
> If both `--card-number` and `--device-name` are specified,
> the ALSA card name must actually match the provided device name,
> otherwise an error will terminate the execution immediately.

### Control Only One Output

By default, controls for both outputs
(`Line Output 1/2` and `Phones Output 3/4`)
will be created.

To prevent controlling either output:

```bash
# control only Phones Output 3/4
alsa-rme-adi2-volume-control --no-line12

# control only Line Output 1/2
alsa-rme-adi2-volume-control --no-phones34
```

The service will exit immediately with an error
if both `--no-line12` and `--no-phones34` options
are specified.

### Limit The Min And Max Volume Levels

The minimum and maximum volume level, in dB, on the RME ADI-2 device
can be set independently for each of the two outputs,
with the following options:

| Short Option | Long Option         | Output            | Range (dB)     | Default Value (dB) | Notes                       |
|--------------|---------------------|-------------------|----------------|--------------------|-----------------------------|
| `-l`         | `--line12-min-db`   | Line Output 1/2   | `[-93.8, 6.0]` | `-60.0`            | Corresponds to volume `0`   |
| `-L`         | `--line12-max-db`   | Line Output 1/2   | `[-93.8, 6.0]` | `-10.0`            | Corresponds to volume `100` |
| `-p`         | `--phones34-min-db` | Phones Output 3/4 | `[-93.8, 6.0]` | `-90.0`            | Corresponds to volume `0`   |
| `-P`         | `--phones34-max-db` | Phones Output 3/4 | `[-93.8, 6.0]` | `-40.0`            | Corresponds to volume `100` |

Examples:

```bash
# set the min and max levels for Line Output 1/2 to -20.0 dB and 0.0 dB, respectively
alsa-rme-adi2-volume-control --line12-min-db -20.0 --line12-max-db 0.0

# set the min and max levels for Phones Output 3/4 to -50.0 dB and -30.0 dB, respectively
alsa-rme-adi2-volume-control --phones34-min-db -50.0 --phones34-max-db -30.0

# both the above
alsa-rme-adi2-volume-control --line12-min-db -20.0 --line12-max-db 0.0 --phones34-min-db -50.0 --phones34-max-db -30.0
```

The service will exit immediately with an error
if the provided values are invalid
(e.g., out of range, or min greater than max).

### Set The Initial State And Volume

The initial state (muted or unmuted) and volume
can be set independently for each of the two ALSA controls,
with the following options:

| Short Option | Long Option         | Output            | Allowed Values               | Default Value |
|--------------|---------------------|-------------------|------------------------------|---------------|
| `-k`         | `--line12-switch`   | Line Output 1/2   | `0` (muted) or `1` (unmuted) | `1`           |
| `-K`         | `--line12-volume`   | Line Output 1/2   | `[0, 100]`                   | `50`          |
| `-o`         | `--phones34-switch` | Phones Output 3/4 | `0` (muted) or `1` (unmuted) | `1`           |
| `-O`         | `--phones34-volume` | Phones Output 3/4 | `[0, 100]`                   | `50`          |

Examples:

```bash
# mute Line Output 1/2 with initial raw volume 30%
alsa-rme-adi2-volume-control --initialize-state-from-device 0 --line12-switch 0 --line12-volume 30

# unmute Phones Output 3/4 with initial raw volume 70%
alsa-rme-adi2-volume-control --initialize-state-from-device 0 --phones34-switch 1 --phones34-volume 70

# both the above
alsa-rme-adi2-volume-control --initialize-state-from-device 0 --line12-switch 0 --line12-volume 30 --phones34-switch 1 --phones34-volume 70
```

The service will exit immediately with an error
if the provided values are invalid
(e.g., out of range or not `0` or `1`).

> [!IMPORTANT]
> By default, the initial state and volume are read from the device
> (see the next section), and these four options are only used as fallbacks,
> for the values that the device does not report.
>
> To send them to the device when the service starts,
> specify `--initialize-state-from-device 0` too, as in the examples above.

### Read The Initial State And Volume From The Device

By default, when the service starts it reads
the current state and volume from the RME ADI-2 device:

```bash
alsa-rme-adi2-volume-control
[INFO] Using device ID '0x73'
[INFO] Using ALSA card '1'
[INFO] Using MIDI device 'hw:1,0,0'
[INFO] Reading the initial state from the device
[INFO] GET volume 65 == -27.5 dB on line12
[INFO] GET mute off on line12
[INFO] GET volume 50 == -65.0 dB on phones34
[INFO] GET mute off on phones34
...
```

The service asks the device for its settings and
it creates the ALSA controls with the state and volume that the device reports.
The ALSA volume is the value in `[0, 100]` nearest to the volume of the device,
according to the configured minimum and maximum dB levels.

To send to the device the initial state and volume
described in the previous section instead,
overwriting whatever was set on the device,
specify the option `-i 0` / `--initialize-state-from-device 0`:

```bash
alsa-rme-adi2-volume-control --initialize-state-from-device 0 --line12-volume 30
```

#### Notes

- A value that the device does not report within 2 seconds
  falls back to the corresponding option
  (`--line12-switch`, `--line12-volume`, `--phones34-switch`, or `--phones34-volume`),
  which is then sent to the device, and a message is logged.
- The volume of the device is left where it is,
  unless it is outside the configured minimum and maximum dB levels,
  or it falls between two ALSA values: by default,
  in those cases the volume shown by the ALSA control is sent to the device
  (see the sections on `--bound-device-volume`
  and `--enforce-alsa-volume` below).

### Reflect Device Changes In The ALSA Controls

By default, the changes of state and volume made on the RME ADI-2 device
(e.g., with its volume knob or its IR remote)
are reflected in the ALSA controls while the service is running:

```bash
alsa-rme-adi2-volume-control
...
[INFO] Monitoring the device for mute and volume changes

# turn the volume knob of the device, with Line Output 1/2 active
[INFO] GET volume 51 == -34.5 dB on line12
[INFO] GET volume 52 == -34.0 dB on line12

# mute and unmute on the device
[INFO] GET mute on on line12
[INFO] GET mute off on line12
```

To make the synchronization one-way only, from ALSA to the device,
specify the option `-s 0` / `--synchronize-state 0`:
the changes made on the device are then ignored.

```bash
alsa-rme-adi2-volume-control --synchronize-state 0
```

#### Notes

- By default, the minimum and maximum dB levels also limit
  the knob of the device, and a volume set on the device
  is rounded to the nearest ALSA value
  (see the sections on `--bound-device-volume`
  and `--enforce-alsa-volume` below).
- If the device switches its active output by itself
  (e.g., when headphones are plugged in or unplugged),
  nothing changes in the ALSA controls;
  from then on, the volume knob of the device changes
  the ALSA control of the output that became active.
- If both an ALSA control and the device control
  are changed at the very same time,
  the ALSA control might show the value reported by the device
  until the next change on either side.

> [!WARNING]
> Unless both `--initialize-state-from-device 0` and `--synchronize-state 0`
> are specified, the service reads from the MIDI device,
> but the MIDI input of the device can only be used by one program at a time.
>
> If another program is using it (e.g., `amidi --dump`,
> a MIDI sequencer client subscribed to the port, or a second instance
> of the service run with `--no-lock-card`),
> the service terminates with exit code `153`.

### Bound The Device Volume

A volume set on the device (e.g., with its knob or IR remote)
might fall outside the configured minimum and maximum dB levels.
By default, the volume of the device is kept within those levels:
whenever the volume read from the device is below the minimum
or above the maximum dB level, that level is sent back to the device.

```bash
# the device volume cannot exceed -10.0 dB on Line Output 1/2, not even using its knob
alsa-rme-adi2-volume-control
...
# turn the volume knob of the device up to -9.5 dB
[INFO] GET volume 100 == -9.5 dB on line12
[INFO] The volume -9.5 dB of line12 on the device is outside [-60.0, -10.0] dB: the ALSA control shows 100
[INFO] SET volume 100 == -10.0 dB on line12
```

To leave the device exactly where it is instead,
with the ALSA control showing its minimum or maximum value,
specify the option `-b 0` / `--bound-device-volume 0`:

```bash
alsa-rme-adi2-volume-control --bound-device-volume 0
```

Note:

- the option has no effect if both `--initialize-state-from-device 0`
  and `--synchronize-state 0` are specified;
- the option only concerns the volumes outside the configured dB levels:
  those within them are covered by `--enforce-alsa-volume`
  (see the next section).

### Enforce The Exact ALSA Volume

The volume of the RME ADI-2 device has a resolution of 0.1 dB,
while the ALSA volume can only take the values in `[0, 100]`:
a volume set on the device might fall between two ALSA values.
By default, the device is made to use the exact value shown by ALSA:
whenever the volume read from the device is within the configured
minimum and maximum dB levels, but it does not correspond exactly
to an ALSA value, the volume of the ALSA value is sent back to the device.

```bash
# with a 60 dB range, two consecutive ALSA values are 0.6 dB apart
alsa-rme-adi2-volume-control --line12-min-db -60.0 --line12-max-db 0.0
...
# turn the volume knob of the device to -30.5 dB
[INFO] GET volume 49 == -30.5 dB on line12
[INFO] SET volume 49 == -30.6 dB on line12
```

To leave the device exactly where it is instead,
with the ALSA control showing the nearest value,
specify the option `-e 0` / `--enforce-alsa-volume 0`:

```bash
alsa-rme-adi2-volume-control --enforce-alsa-volume 0
```

Note:

- the option has no effect if both `--initialize-state-from-device 0`
  and `--synchronize-state 0` are specified;
- the option only concerns the volumes within the configured dB levels:
  those outside them are covered by `--bound-device-volume`
  (see the previous section);
- the default behavior suits best volume ranges of at most 50 dB
  (like the default ones), where two consecutive ALSA values are
  at most 0.5 dB apart, which is the step of the volume knob of the device.
  With a wider range, a single step of the knob might be rounded back
  to the value it started from: in that case,
  consider specifying `--enforce-alsa-volume 0`.

### Register Absolute Minimum And Maximum Volume Levels

By default, the absolute (dB) minimum and maximum volume levels
are not registered, so that mixers (e.g., `alsamixer`) show
the volume value on a linear scale (e.g., a value of `50`
corresponds to exactly the middle value, in dB, between
the configured minimum and maximum dB levels):

```bash
amixer
Simple mixer control 'Line Output 1/2',0
  Capabilities: pvolume pvolume-joined pswitch pswitch-joined
  Playback channels: Mono
  Limits: Playback 0 - 100
  Mono: Playback 50 [50%] [on]
Simple mixer control 'Phones Output 3/4',0
  Capabilities: pvolume pvolume-joined pswitch pswitch-joined
  Playback channels: Mono
  Limits: Playback 0 - 100
  Mono: Playback 50 [50%] [on]
```

It is possible to change this behavior by specifying the option
`--add-db-metadata 1` on the command line:

```bash
alsa-rme-adi2-volume-control --add-db-metadata 1
```

Some mixers like `alsamixer` will graphically show
value `50` as `28%` on a `0-100%` scale,
but it will still correspond to the volume level
exactly at the mid point of the allowed volume range
(`-35.0 dB` for Line Output 1/2 and
`-65.0 dB` for Phones Output 3/4), as shown by `amixer`:

```bash
amixer
Simple mixer control 'Line Output 1/2',0
  Capabilities: pvolume pvolume-joined pswitch pswitch-joined
  Playback channels: Mono
  Limits: Playback 0 - 100
  Mono: Playback 50 [50%] [-35.00dB] [on]
Simple mixer control 'Phones Output 3/4',0
  Capabilities: pvolume pvolume-joined pswitch pswitch-joined
  Playback channels: Mono
  Limits: Playback 0 - 100
  Mono: Playback 50 [50%] [-65.00dB] [on]
```

### Ignore The Errors In The Monitor Loop

> [!WARNING]
> These options are meant for troubleshooting.
>
> If they are specified with value `1` (`true`),
> the service keeps running even if the device is disconnected.
> If run through a systemd service, this will prevent any restart
> of the latter, thus preventing it to function correctly
> if the device is reconnected at a later point in time.

By default, an error of the ALSA card or of the MIDI input
terminates the service with one of the exit codes listed above,
so that systemd can start it again.

To keep the service running instead, specify the options
`--ignore-card-errors 1` (errors of the ALSA card) and/or
`--ignore-midi-errors 1` (errors of the MIDI input):

```bash
alsa-rme-adi2-volume-control --ignore-card-errors 1 --ignore-midi-errors 1
...
[ERRO] The MIDI device was disconnected in the monitor loop (MIDI poll events: 0x0018)
[ERRO] Ignoring MIDI error '-10' (--ignore-midi-errors 1)
```

#### Notes

- The error is still logged, marked as ignored.
- After an ignored error, the service waits one second before trying again:
  if the error persists (e.g., the device was really disconnected
  or powered off), the two lines above are logged once per second,
  until the service is stopped.
- Only the errors that occur inside the monitor loop are ignored:
  those that occur while the service is starting up are always fatal.
- The removal of one of the ALSA control elements (exit code `158`)
  and a failure while waiting for events (exit code `160`) are always fatal.
- Option `--ignore-midi-errors` has no effect if `--synchronize-state 0`
  is specified, since the MIDI input is not read in the monitor loop.

### Use A Configuration File

Instead of specifying the options on the command line,
they can be read from a configuration file in JSON format,
whose path (absolute, or relative to the current working directory)
is specified with the option `-c` / `--configuration-file-path`:

```bash
alsa-rme-adi2-volume-control --configuration-file-path /path/to/my.json
```

The file
[res/configuration/example.json](../res/configuration/example.json)
lists all the keys that can be set, with their default values.

A configuration file can contain only a subset of all the supported keys,
for example:

```json
{
    "device": {
        "device_name": "ADI-2/4 Pro",
        "device_id": null
    },
    "alsa_controls": {
        "line12_min_db": -50.0,
        "line12_max_db": 0.0,
        "no_phones34": true
    },
    "sync": {
        "synchronize_state": false
    },
    "misc": {
        "verbose": true
    }
}
```

For the keys not present in the configuration file
the built-in default values will apply.

The syntax of the file is:

- each key is the long name of the corresponding option,
  without the leading `--` and with `-` replaced by `_`
  (e.g., `card_number` corresponds to `--card-number`);
- an option that takes `0` or `1` on the command line
  (e.g., `--synchronize-state`, `--line12-switch`)
  takes boolean `false` or `true` in the configuration file;
- an option that takes no value on the command line
  (e.g., `--no-line12`, `--verbose`) is specified
  by setting the value of the corresponding key to boolean `true`
  (setting it to `false` is the same as omitting the key);
- any other option takes a number (e.g., `50`, `-60.0`)
  or a string (e.g., `"hw:5,0,0"`, `"0x73"`),
  whose text is the value accepted on the command line;
- a key set to `null` is the same as omitting the key:
  the option keeps its default value.

If additional options are specified when `--configuration-file-path`
is provided, their values are applied on top of the values
read from the configuration file
(i.e., command line options have higher priority than the configuration file):

```bash
# use -40.0 dB as the minimum for line output 1/2,
# no matter the contents of config.json
alsa-rme-adi2-volume-control --configuration-file-path config.json --line12-min-db -40.0
```

#### Notes

- Options that make the program print something and exit
  (e.g., `--exit-codes`, `--list-cards`, `--version`, etc.)
  cannot appear in a configuration file.
- An option that takes no value cannot be undone from the command line:
  for instance, if the file contains `"no_phones34": true`,
  no command line option creates the controls for phones output 3/4.
- JSON has no hexadecimal numbers: a device ID is either
  a decimal number (e.g., `115`) or a string (e.g., `"0x73"`).
- If the file cannot be read, it is not valid JSON,
  or it contains an unknown key or an invalid value,
  the program reports the error and terminates with exit code `2`.
- The configuration file size cannot be bigger than 65536 bytes.

