# SpacePuck

A minimal 3Dconnexion space-mouse plugin for the **Unreal Editor on Linux**.

It reads the puck's HID reports directly through [HIDAPI](https://github.com/libusb/hidapi) (hidraw
backend, statically linked) and drives the focused level viewport camera. No 3DxWare, no spacenavd,
no libspnav, no other Unreal plugins.

## Why this exists

On Linux the space-mouse situation is bleak:

- **3Dconnexion's official Unreal plugin** (`TDxUnrealEditor` / `3DxUnreal` on Fab) supports Windows
  64-bit and macOS only, ships a `TDxWareSdk(Mac/Win)` third-party blob, and lists engines 5.4–5.7.
- **3Dconnexion's Linux driver** is 3DxWare 10 **v1.8.0 from 2014** — X11 and Motif based, unusable
  on a modern Wayland session.
- [`microdee/OpenUnrealSpaceMouse`](https://github.com/microdee/OpenUnrealSpaceMouse) *does* support
  Linux, but depends on [MCRO](https://github.com/microdee/mcro), which targets up to UE 5.8 and does
  not compile against 5.9.

So this exists: a few hundred lines of C++ that talk to the device and move the viewport camera.

## Requirements

- Unreal Engine **5.9** (developed against 5.9.0-preview-2; the APIs used are stable since ~5.1, so
  older 5.x should work too — untested)
- Linux
- `build-essential` + `cmake` for the HIDAPI build step

## Install

1. Clone into your project's `Plugins/` folder:

   ```bash
   git clone https://github.com/HannuBKV/spacepuck Plugins/SpacePuck
   ```

2. Build HIDAPI (produces `ThirdParty/Hidapi/lib/Linux/libhidapi-hidraw.a`):

   ```bash
   cd Plugins/SpacePuck/ThirdParty/Hidapi && ./build_hidapi.sh
   ```

3. **Blueprint-only projects:** UnrealBuildTool refuses to build plugins for a project with no target
   rules (`Couldn't find target rules file for target '<Project>Editor'`). Drop two module-free
   target files into `<Project>/Source/` — they do **not** turn the project into a C++ project:

   ```csharp
   // Source/<Project>.Target.cs
   using UnrealBuildTool;
   using System.Collections.Generic;

   public class <Project>Target : TargetRules
   {
       public <Project>Target(TargetInfo Target) : base(Target)
       {
           Type = TargetType.Game;   // TargetType.Editor in <Project>Editor.Target.cs
           DefaultBuildSettings = BuildSettingsVersion.Latest;
           IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
           ExtraModuleNames.AddRange(new string[] { });
       }
   }
   ```

4. Build the editor target:

   ```bash
   E=~/path/to/UnrealEngine
   "$E/Build/BatchFiles/Linux/Build.sh" <Project>Editor Linux Development \
     -project="$PWD/<Project>.uproject" -WaitMutex -NoHotReloadFromIDE
   ```

5. Enable the plugin (`Edit → Plugins → SpacePuck`, or add it to the `.uproject`'s `Plugins` array)
   and restart the editor.

6. Grant access to the device's hidraw node — without this the plugin loads but cannot read the puck:

   ```bash
   sudo tee /etc/udev/rules.d/90-3dconnexion.rules >/dev/null <<'EOF'
   KERNEL=="hidraw*", ATTRS{idVendor}=="256f", ATTRS{idProduct}=="c635", MODE="0666"
   EOF
   sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=hidraw
   ```

   Add the other `256f` product IDs if you own several 3Dconnexion devices.

## Using it

Click into a perspective viewport, then move the cap:

| Cap motion | Camera |
|---|---|
| push forward / pull back | forward / back |
| press down / lift up | down / up |
| push left / right | left / right |
| twist like a dial | turn left / right (yaw) |
| tilt forward / back | look down / up (pitch) |
| left side button | step the speed ladder down (slower) |
| right side button | step the speed ladder up (faster) |

Everything is configurable in **Edit → Editor Preferences → Plugins → Space Mouse**, applied live on
the next tick and saved per project:

| Setting | Meaning |
|---|---|
| Enabled | master switch |
| Translation Speed | cm/s at full deflection (default 1200) |
| Rotation Speed | deg/s at full deflection (default 90) |
| Deadzone | fraction of travel ignored around rest (default 0.03) |
| Response Curve | 1 = linear, higher = finer near the centre (default 2) |
| Act When Editor Unfocused | off = only drive the viewport while the editor is the active window |
| Invert Translation X / Y / Z | direction of each translation axis |
| Enable / Invert Yaw, Pitch, Roll | rotation axes; roll is off by default |
| Enable Speed Buttons | let the puck's side buttons cycle the speed ladder |
| Speed Steps | multiplier ladder the buttons walk through (default `0.25, 0.5, 1, 2, 4`) |

The speed ladder steps in both directions and wraps, so holding `0.25x` and pressing "slower"
once lands on `4x`. A multiplier applies to both translation and rotation speed, is shown as an
editor toast on each press, and resets to `1x` when the editor restarts. Holding a button does not
repeat — presses are edge-triggered.

The defaults (`invertT=(0,1,1)`, yaw and pitch non-inverted, roll off) were calibrated on a SpaceMouse
Compact against [spacenavd](https://github.com/FreeSpacenav/spacenavd)'s device table, which flags that
product (`256f:c635`) as `DF_SWAPYZ | DF_INVYZ`. Expect to tick a box or two on other models.

Rotations are pitch-clamped to ±89.9°, and the camera is only driven while the editor window is
active (switchable). Puck buttons are read but not bound.

## Device support

Verified on the **SpaceMouse Compact** (`256f:c635`); its report descriptor decodes as:

| report ID | contents |
|---|---|
| 1 | X, Y, Z — 3 × int16 LE, logical range ±350 |
| 2 | Rx, Ry, Rz — 3 × int16 LE, ±350 |
| 3 | 2 buttons in the low bits of byte 1 |

The plugin enumerates vendor `256F` and picks the interface whose usage page is `0x01` and usage is
`0x08` (multi-axis controller), ignoring vendor-specific config interfaces. It reconnects
automatically, so replugging needs no editor restart.

**Not supported:** devices that pack translation and rotation into a *single* report (SpaceMouse
Pro/Enterprise families), and Windows/macOS. Both are porting work rather than unknown territory.

## Related projects and credits

Standing on other people's work — none of it bundled, all of it worth a look:

- **[FreeSpacenav/spacenavd](https://github.com/FreeSpacenav/spacenavd)** — the free user-space
  driver for 6-DOF devices on Linux, and the source of the axis-convention knowledge used here: its
  device table flags the SpaceMouse Compact as `DF_SWAPYZ | DF_INVYZ`. If you want your space mouse
  to work in Blender, FreeCAD, Godot *and* Unreal, install spacenavd as well and run this plugin
  alongside it — they use different interfaces (evdev vs hidraw) and coexist fine.
  Its client library is [libspnav](https://github.com/FreeSpacenav/libspnav).
- **[libusb/hidapi](https://github.com/libusb/hidapi)** — the HID layer this plugin links statically
  (`build_hidapi.sh` pins a commit). BSD 3-clause.
- **[microdee/OpenUnrealSpaceMouse](https://github.com/microdee/OpenUnrealSpaceMouse)** — the other
  community answer to this problem, and far more featureful: Blueprint/Material graph navigation,
  object dragging, button bindings, ortho and PiE support. If you are on UE ≤ 5.8, try it first;
  this plugin exists because its [MCRO](https://github.com/microdee/mcro) dependency does not build
  against 5.9.
- **[3Dconnexion drivers](https://3dconnexion.com/drivers/)** — the official software. On Windows and
  macOS it is the right answer (the `3DxUnreal` plugin on Fab works there); the Linux build is
  v1.8.0 from 2014, which is the whole reason this repo exists.

## Probing the device without Unreal

`Tools/hidprobe.cpp` is a small CLI linking the same HIDAPI build; it prints live axis values and
separates the three failure modes (no device: exit 2, device present but unreadable: exit 3,
working read):

```bash
cd Tools
g++ -O2 -std=c++17 -I../ThirdParty/Hidapi/include hidprobe.cpp \
    ../ThirdParty/Hidapi/lib/Linux/libhidapi-hidraw.a -o hidprobe
./hidprobe 15
```

A stationary puck sends **no** reports at all — 0 reports while resting is normal, not a fault.

## License

MIT — see `LICENSE`. HIDAPI is BSD 3-clause, see `ThirdParty/Hidapi/LICENSE-bsd.txt`.
