---
name: Flash FM-1
description: Build and flash Willware to a connected M-VAVE FM-1 over USB-MIDI with tools/flash.sh, including dependency bootstrap, device check, and recovery from an interrupted update.
---

# Flash FM-1

Use this whenever the device is plugged in and the user says to flash, install,
or update the FM-1. One command does the whole job:

```sh
tools/flash.sh
```

It builds the latest `build/felucca.fwsc`, checks that exactly one FM-1 answers,
flashes it, and verifies the identity after the restart.

## Common forms

```sh
tools/flash.sh --info          # identity + MIDI port, no build, no flash
tools/flash.sh --no-build      # flash the existing package (fast iteration)
tools/flash.sh --dry-run       # build + device check, print the command, no write
tools/flash.sh --port Felucca  # pick a MIDI port by name substring
tools/flash.sh --force         # pass --force for a package without the loader marker
```

## What the script handles

- Creates `build/.flash-venv` and installs `mido` + `python-rtmidi` on the
  first run (needs network; a compiler may be needed on very new Pythons).
- Warns if `fm1-live` is running and may be holding the `Felucca` MIDI port.
- Prints the package and device identity before writing, then the installer's
  progress and `done: the FM-1 runs FM-1_XXX`.
- Returns the installer's exit code: `3` no device, `4` connection lost,
  `5` timeout, `6` wrong model or identity after the write.

## Troubleshooting

| Symptom | Fix |
| --- | --- |
| `no FM-1 found` | Close `fm1-live`, check the USB cable, try `--port Felucca`. |
| Two ports named Felucca | Close the emulator; pass a more specific `--port`. |
| `could not install mido` | Check network, then `python3 -m pip install mido python-rtmidi` in a venv. |
| Install was interrupted | Re-run `tools/flash.sh --no-build`; the installer finishes update mode. |
| Device will not boot | Recovery needs FM-1-transporter; do not keep retrying blindly. |
| Identity mismatch | The package is for another model/version; check `build/felucca.fwsc`. |

## Notes

- The script rebuilds with `./build.sh` by default. `--no-build` is only for
  flashing a package that is already known current.
- The device reboots into the new firmware; `--info` should then show the same
  identity as the package (`FM-1_900` for the current default build).
- Flashing is a hardware action. It does not commit or push anything; commit the
  source changes separately.
