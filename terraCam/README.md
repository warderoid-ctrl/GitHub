# terraCam

A plot-watching camera for terraPen (and any plotter terraForge drives), on the
**DFRobot ESP32-S3 AI Camera (DFR1154)**: OV3660, 160° lens, 940 nm IR light.

It joins your Wi-Fi and serves a live MJPEG stream that terraForge shows in its
Camera panel. Up to four viewers can watch at once (terraForge, the setup page,
a phone): one task reads the camera and every viewer gets the newest frame.

| Address | What |
|---|---|
| `http://terracam.local/` | Setup page with a live preview, IR switch and settings |
| `http://terracam.local:81/stream` | MJPEG live view: the address to give terraForge |
| `http://terracam.local/snapshot` | One JPEG (also at `/capture`) |
| `http://terracam.local/status` | JSON: resolution, IP, Wi-Fi strength, viewers |
| `POST /ir?on=1` / `?on=0` | IR light on or off (no value toggles it) |
| `GET /timelapses` | JSON: every timelapse on the card, card space, what's recording |
| `GET /timelapses/frame?id=0007&n=12` | One timelapse frame (`n=0` is the last) |
| `GET :81/timelapses/download?id=0007&from=1` | All frames from `from` on, as one multipart stream |
| `POST /timelapses/delete?id=0007` | Delete one (not the one recording) |
| `POST /timelapse/start?job=name`, `POST /timelapse/stop` | Record by hand |
| `GET /dial.jpg?size=240&rot=0` | A small square picture for terraDial; add `id=0007&n=12` for a timelapse frame |

## Two cameras: nib and bed

Flash both boards with the same firmware, then give each its own name on the
setup page, for example `terracam-nib` and `terracam-bed`. In terraForge, add
both under **Machine settings → Cameras**:

- Nib: `http://terracam-nib.local:81/stream`
- Bed: `http://terracam-bed.local:81/stream`

Use **Rotate** and **Mirror** there to match how each one is mounted.

## Timelapses

Put a microSD card (FAT32) in the slot before powering up. The camera then
watches the plotter (set its address on the setup page, `terrapen.local` by
default) and records every job it runs from SD, whoever starts it:

- a frame every *n* seconds (5 by default) while the job runs, none while it's
  paused (feed hold), and a last frame about 1.5 s after it ends;
- each recording goes in `/timelapse/0007/` as `00001.jpg`, `00002.jpg`... with
  an `info.json` (job name, start time, duration, frame count);
- a recording stops when the job ends, on an alarm, if the plotter is
  unreachable for two minutes, or when the card has under 50 MB left.

It knows a job is running from the `SD:` field in FluidNC's status reports,
which FluidNC only sends while a file runs from its SD card. It only listens:
the only thing it sends the plotter is status queries. It connects the way
terraDial does (`?independent_session=1`), so it doesn't knock terraDial or
terraForge off.

At SVGA a frame is around 40–70 KB, so a two-hour plot at 5 s is about 1,440
frames, or 60–100 MB.

View them in terraForge (Camera → Timelapses) or on the setup page.

## Flashing

PlatformIO, same platform as terraLink (pioarduino, Arduino-ESP32 3.x):

```
pio run -t upload
pio device monitor
```

Plug the board in by its USB-C. If it doesn't show up as a port, hold **BOOT**,
tap **RST**, let go of BOOT, and upload again.

Ready-made images are in `dist/` (built with pioarduino 55.3.x):

- `terracam-0.2.0-factory.bin`: everything in one file, write at `0x0`, e.g.
  `esptool.py --chip esp32s3 write_flash 0x0 dist/terracam-0.2.0-factory.bin`,
  or with the browser at https://espressif.github.io/esptool-js/
- `terracam-0.2.0-app.bin`: the app only, at `0x10000`

## First run

1. Power it up. With no Wi-Fi saved it opens a hotspot named `terraCam-XXXX`.
2. Join that hotspot and open `http://192.168.4.1/`.
3. Enter your Wi-Fi name and password, and a name such as `terracam-nib`. Save:
   it restarts and joins your network.
4. Open `http://terracam-nib.local/` and check the picture. Set **Flip
   vertically** / **Mirror** if it's upside down or back to front.
5. Add it to terraForge.

The on-board LED blinks while joining Wi-Fi and stays lit while anyone is
watching. The serial console (115200) prints the address it got.

## Picture settings

- **Resolution**: SVGA (800×600) is the default and plenty for watching; XGA or
  HD for sharper promo footage. Higher sizes cost frame rate.
- **JPEG quality**: 10–14 is a good balance. Lower numbers are sharper but larger.
- **Max frames per second**: 10 by default. terraForge shows at most 15.
- **IR light**: for night-time plots, or to light the nib. The OV3660 sees
  940 nm, so the picture turns monochrome-ish under IR.

## Mounting notes

- **On the nib**: it rides the carriage, so keep the cable light (power by
  USB-C or VIN 3.7–15 V through the drag chain). The 160° lens close to the
  paper gives a dramatic close-up with some fisheye.
- **Front-left corner of the bed**: high and angled down sees the whole sheet
  growing. Expect some perspective. A later terraForge step could correct it
  and draw the toolpath over the picture.

## Not yet proven on hardware

- Picture orientation of the DFR1154 out of the box (vflip defaults on).
- SD card pins (SCK 12, MISO 13, MOSI 11, CS 10, from DFRobot's examples) and write speed.
- The `SD:` job field on your FluidNC version (terraDial relies on the same field).
- Colours of `/dial.jpg` (decode and re-encode in RGB565; if red and blue are swapped, say so).
- Frame rate at each resolution over your Wi-Fi.
- Four viewers at once at high resolution (memory is in PSRAM, so it should be fine).

Pin map is from DFRobot's own DFR1154 examples.
