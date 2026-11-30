# terraLink

A small bridge that lets **terraDial** (and terraForge) drive an **AxiDraw**, **NextDraw** or other EBB-based pen plotter.

An ESP32-S3 plugs into the plotter's USB port, joins your Wi-Fi, and answers on the network the way a FluidNC controller does. terraDial connects to it as it would to a terraPen. Nothing changes on the dial except the machine host name.

```
terraDial / terraForge  --Wi-Fi-->  terraLink (ESP32-S3)  --USB-->  AxiDraw / NextDraw
```

> **Status: 0.1.0, not yet run on a real plotter.** The motion planning, G-code handling and FluidNC emulation pass their tests against a simulated EBB, and the firmware builds. The USB link and everything physical are untested. See [First run on hardware](#first-run-on-hardware).

## What you need

- An **ESP32-S3 dev board with two USB ports** (for example an ESP32-S3-DevKitC-1). One port, marked UART or COM, is for flashing and logs. The other, the S3's native USB, goes to the plotter.
- A cable from that native port to the plotter's USB socket.
- **5 V on the native port.** A dev board does not normally power its USB socket, and the plotter's board expects to see 5 V from its host. Many boards have solder pads to bridge for this (often marked USB-OTG); otherwise use a powered OTG cable. Check your board's schematic.

## Flash it

With PlatformIO, on the UART/COM port:

```
pio run -t upload
```

Or flash the ready-made image in `dist/` at address 0:

```
esptool.py --chip esp32s3 write_flash 0x0 dist/terralink-0.1.0-esp32s3-factory.bin
```

Later updates can go over Wi-Fi from the setup page (use the `-ota.bin` file).

## Set it up

1. Power the bridge. With no Wi-Fi saved it starts a hotspot called `terraLink-XXXX`. Join it and open `http://192.168.4.1/`.
2. Pick the plotter model (this sets the travel) and the pen-lift servo type: standard, or the brushless upgrade.
3. Enter your Wi-Fi name and password and save. The bridge restarts and is then at `http://terralink.local/`.
4. In terraDial, set the machine host to `terralink`.

terraDial can also join the bridge's hotspot directly, with no router. The hotspot has no password in this version.

Status light (boards with an RGB LED): red = no plotter on USB, amber = plotter has no motor power, green = ready, blue = ready in hotspot mode, white = moving.

## How it differs from a terraPen

| | What happens |
|---|---|
| **Home** | These plotters have no limit switches. Home is wherever the carriage sits when the motors switch on. Push the carriage to its home corner by hand, then press Home or make any move. **Home** on the dial lifts the pen and returns there. |
| **Motors off** | `$MD` or `M18` frees the carriage (there is a button on the setup page). The next move makes wherever it now sits the new home. |
| **Z** | Z is the pen. `Z0` is down, `Z5` is up, and values between give a height between. terraDial's default pen commands (`G0Z5`, `G0Z0`) work as they are. |
| **Edges** | Nothing stops the carriage at the end of travel, so every move is clipped to the travel set on the setup page. A drawing bigger than the bed is drawn squashed against the edge, not stopped. |
| **Pause** | A feed hold slows to a stop, then lifts the pen so it doesn't bleed. Resume puts it back down. |
| **Stop** | A soft reset stops at once, lifts the pen, and keeps the position. |
| **Jobs** | Files are stored in the bridge's flash (about 1.4 MB). Upload from terraForge, or anything that speaks FluidNC's `/upload`. |
| **Speed** | The setup page sets the limits (defaults: 60 mm/s pen down, 180 mm/s pen up). Feed rates in the G-code apply below those. |

G-code understood: `G0 G1 G2 G3` (arcs by I and J), `G4`, `G10 L2/L20`, `G20 G21`, `G28`, `G53`, `G90 G91`, `G92`, `M3`/`M4` (pen down), `M5` (pen up), `M0`, `M18`/`M84`. Other codes are ignored without error.

## First run on hardware

Nothing here has touched a real plotter yet. In order, check:

1. **USB.** Watch the serial log on the UART port. Plugging in the plotter should print `[usb] device 04D8:FD92` and then `Plotter connected: EBBv13_and_above …`. If no device appears, it is almost certainly the 5 V supply on the native port.
2. **Pen.** On connecting, the pen should rise. Try the test buttons on the setup page. If up and down are the wrong way round or the wrong height, change the heights; if nothing moves on a brushless plotter, check the servo type.
3. **Direction.** Jog X+ and Y+ a little from the home corner. Both should move away from home. If either drives into the frame, stop: the axis mapping needs changing in `Machine::sendMove`.
4. **Motor power.** Unplug the plotter's power supply: the dial should show an alarm saying the plotter has no motor power. This relies on the EBB's `QC` voltage query and the threshold the plotter's own software uses; neither has been checked against a real board.
5. **A real plot**, starting slow.

Other things not yet confirmed: NextDraw travel sizes (enter them by hand), USB IDs of EBB clones such as iDraw (anything presenting a standard USB serial port is accepted), and whether an idle EBB switches its motors off by itself after a while, which would lose home.

## Working on it

- `lib/core/` is the machine itself in plain C++: `planner` (speed profile), `machine` (G-code, FluidNC emulation, job runner), `ebb` (the plotter's serial protocol). No Arduino code.
- `test/host/` runs the core on a desktop against a simulated EBB with a virtual clock: `sh test/host/run.sh` (needs g++). It checks positions to the step, speed and acceleration limits, the EBB's 25 kHz step-rate limit, pen sequencing, hold, stop, jog cancel, stored jobs and unplugging.
- `src/` is the ESP32-S3 side: `usb_ebb` (USB host serial), `main` (Wi-Fi, HTTP, WebSocket, files), `settings`, `page.h` (setup page).

The build uses pioarduino's espressif32 platform (Arduino-ESP32 3.x), because the USB host API needs IDF 5.
