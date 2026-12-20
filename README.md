# Smart Water Tank Monitor (ESP32 + HC-SR04)

An ESP32 sits above a water tank, measures how much water is left with an ultrasonic
sensor, shows it on a live web page, and sends a Telegram message when the tank runs low.

A weekend-sized IoT project: about ₹700 of parts, no cloud account, no paid service.

**Live dashboard (demo mode):** https://anshukumarshukla94-alt.github.io/water-tank-monitor/

The hosted page above runs on simulated data until it can reach a real ESP32 on your
network. The ESP32 also serves the same idea from its own IP — see
[Watching real data](#watching-real-data).

---

## What it does

- Measures water level as **0–100 %** of the tank, plus an approximate litre count.
- Takes the **median of 7 ultrasonic readings** so ripples and foam do not swing the number.
- Runs a small web server on the ESP32:
  - `GET /` — a built-in live page, works on any phone on the same WiFi.
  - `GET /api/level` — the current reading as JSON.
  - `GET /api/raw` — ten raw distance samples, used for calibration.
- **Low-level alert**: a Telegram message from a bot you own, plus an optional buzzer and LED.
- Alerts once when the level drops below the threshold, then repeats at a set interval, and
  clears itself when the tank is filled again (no message spam).

## Parts list

| # | Part | Qty | Approx price (India, 2026) | What it does |
|---|------|-----|---------------------------|--------------|
| 1 | ESP32 DevKit V1 (ESP32-WROOM-32, 30-pin) | 1 | ₹300–400 | The brain: WiFi, web server, sensor timing |
| 2 | HC-SR04 ultrasonic distance sensor | 1 | ₹80–120 | Sends a sound pulse down, times the echo, gives distance in cm |
| 3 | Resistor 1 kΩ | 1 | ₹2 | Top half of the voltage divider on the Echo pin |
| 4 | Resistor 2 kΩ | 1 | ₹2 | Bottom half of the divider (5 V → 3.3 V) |
| 5 | 5 V 1 A USB power adapter + micro-USB cable | 1 | ₹150 | Powers the board continuously |
| 6 | Jumper wires | ~10 | ₹60 | Connections |
| 7 | Small breadboard or perfboard | 1 | ₹60 | Holds the divider |
| 8 | *Optional:* active buzzer (3.3–5 V) | 1 | ₹25 | Local beep when the tank is low |
| 9 | *Optional:* LED + 220 Ω resistor | 1 | ₹5 | "Low" light you can see from the stairs |
| 10 | *Optional:* plastic box / tape for mounting | 1 | ₹50 | Keeps dust and condensation off the board |

Total without the optional parts: roughly ₹650–750.

## Wiring

The HC-SR04 runs on **5 V** and its Echo pin outputs 5 V. The ESP32's pins are **3.3 V only**,
so Echo goes through a divider. Skipping the divider is the fastest way to kill a GPIO.

| HC-SR04 / part | Connects to | Notes |
|---|---|---|
| VCC | ESP32 **VIN** (5 V from USB) | Not 3V3 — the sensor is unreliable at 3.3 V |
| GND | ESP32 **GND** | Common ground for everything |
| TRIG | **GPIO 5** | 3.3 V is enough to trigger it |
| ECHO | **GPIO 18** through the divider | Echo → 1 kΩ → junction → 2 kΩ → GND, junction → GPIO 18 |
| LED anode (+ 220 Ω) | **GPIO 4** | Optional; cathode to GND |
| Buzzer + | **GPIO 16** | Optional; active buzzer, − to GND |

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬── GPIO 18
                         │
                     [ 2 kΩ ]
                         │
                        GND
```

That gives 5 V × 2/(1+2) ≈ 3.3 V at the pin.

## Software setup

1. Install **Arduino IDE 2.x**.
2. **File → Preferences → Additional boards manager URLs**, add:
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. **Tools → Board → Boards Manager**, search `esp32`, install **esp32 by Espressif Systems**
   (3.x is fine). This also installs the WiFi, WebServer and HTTPClient libraries.
4. No other libraries are needed.
5. Open `firmware/water_tank_monitor/water_tank_monitor.ino`. Arduino IDE will also open
   `config.h` from the same folder as a second tab.
6. Edit `config.h` (see below), then **Tools → Board → ESP32 Dev Module**, pick the port, and
   Upload. If the upload hangs at `Connecting...`, hold the **BOOT** button on the board until
   it starts writing.
7. Open **Serial Monitor** at **115200 baud**. It prints the IP address it got, e.g.
   `192.168.1.42`. Open `http://192.168.1.42/` on your phone (same WiFi).

The sketch takes about **79 % of the default app partition** on an ESP32 DevKit (verified with
esp32 board package 4.0.0). It fits as it is. If you add libraries later and the upload fails
with "text section exceeds available space", set **Tools -> Partition Scheme -> Huge APP (3MB No
OTA/1MB SPIFFS)** and upload again.

## Configuration (`config.h`)

| Setting | What to put |
|---|---|
| `WIFI_SSID`, `WIFI_PASSWORD` | Your 2.4 GHz WiFi. The ESP32 cannot see 5 GHz networks. |
| `TELEGRAM_BOT_TOKEN`, `TELEGRAM_CHAT_ID` | Leave both empty to disable Telegram alerts. |
| `CAL_EMPTY_CM` | Sensor-to-water distance measured when the tank is (nearly) empty |
| `CAL_FULL_CM` | Sensor-to-water distance measured when the tank is full |
| `TANK_CAPACITY_LITERS` | Tank size in litres, only used for the litre estimate |
| `LOW_LEVEL_PERCENT` | Threshold that triggers the alert, default `20` |
| `ALERT_REPEAT_MINUTES` | How often to re-send the alert while still low, default `60` |
| `SENSOR_SAMPLES` | Readings per measurement, default `7` (median is used) |
| `READ_INTERVAL_MS` | How often to measure, default `2000` |
| `TRIG_PIN`, `ECHO_PIN`, `LED_PIN`, `BUZZER_PIN` | Change only if you rewired; set `BUZZER_PIN` to `-1` if you have no buzzer |

## Calibration (the part everyone gets wrong)

The sensor measures the **air gap** between itself and the water, not the water. Two numbers
turn that into a percentage.

1. Mount the sensor above the tank, pointing straight down, with nothing in the beam.
2. With the tank as empty as it gets, open `http://<esp32-ip>/api/raw`. It returns ten raw
   readings in cm. Wait for two or three responses, take the middle value. That is
   `CAL_EMPTY_CM` (for a 1 m tank this is often around 100–150).
3. Fill the tank to the level you want to call "full" (the overflow line). Read `/api/raw`
   again. That is `CAL_FULL_CM` (often 10–30).
4. Put both numbers in `config.h` and upload again.

Now `CAL_EMPTY_CM` maps to 0 % and `CAL_FULL_CM` maps to 100 %. If the numbers are swapped,
the level will read backwards (full when empty). `CAL_EMPTY_CM` must always be the **bigger**
number.

## Telegram alert setup

1. In Telegram, message **@BotFather** → `/newbot` → give it a name → copy the **token**
   (looks like `8123456789:AAF...`). Put it in `TELEGRAM_BOT_TOKEN`.
2. Open your new bot and press **Start** (a bot cannot message you until you start it).
3. Get your chat id: open
   `https://api.telegram.org/bot<YOUR_TOKEN>/getUpdates` in a browser and read
   `"chat":{"id":123456789}`. Put that number in `TELEGRAM_CHAT_ID`.
4. Upload, then test by setting `LOW_LEVEL_PERCENT` to `99` for one minute — you should get a
   message. Set it back afterwards.

The token is a password for your bot: do not commit a real one to a public repo.

## Watching real data

There are three ways, and which one works depends on where the page is loaded from:

| Where you open the page | Real readings? | Why |
|---|---|---|
| `http://<esp32-ip>/` (the ESP32's own page) | Yes | Same device, plain HTTP, no browser rules in the way |
| `index.html` opened from your computer (`file://` or a local server) | Yes — type the ESP32 IP in the box | Plain HTTP to plain HTTP |
| The hosted GitHub Pages link | **No, demo only** | Pages is HTTPS, and browsers block an HTTPS page from calling `http://192.168.x.x`. This is a mixed-content rule, not a bug |

The hosted page says so itself: it shows a DEMO badge and a note. That is intentional — the
link is a preview of the dashboard that works before you own any hardware. For real numbers on
your phone, use the ESP32's own page at `http://<esp32-ip>/`, or bookmark `watertank.local`
(mDNS, works on Android and most desktops; iOS is patchy).

The dashboard's "Connect to your ESP32" box remembers the IP in the browser, so a local copy
only needs it typed once.

## API

`GET /api/level`

```json
{
  "percent": 63.4,
  "distance_cm": 72.1,
  "water_cm": 66.5,
  "liters": 317.0,
  "capacity_liters": 500,
  "low": false,
  "low_threshold": 20,
  "rssi": -58,
  "uptime_s": 1234
}
```

`percent` is `-1` when the sensor returns nothing usable (bad wiring, or the beam is out of
range). All responses carry `Access-Control-Allow-Origin: *` so a locally opened dashboard can
read them.

## Real-world gotchas

- **Mount the sensor above the water, never in it.** Face it straight down at the water surface.
  Keep it at least 10 cm above the highest water level — the HC-SR04 cannot see closer than
  about 2–3 cm and reads garbage there.
- **Condensation is the number one failure.** A cold tank lid under a warm room fogs the sensor
  face and the reading jumps around or sticks. Mount the sensor on a bracket above a small hole
  in the lid rather than flush inside it, and keep the board in a box with the sensor poking out.
- **Beam width.** The HC-SR04 cone is roughly 15°. In a narrow tank it can bounce off the walls.
  Mount it in the centre, and if readings are odd, try a short piece of pipe around the sensor
  as a stilling tube.
- **Tank shape.** Percentage follows water *height*. A tapered or horizontal tank holds a
  non-linear amount per centimetre, so treat the litre number as an estimate.
- **Power.** Use a proper 5 V 1 A adapter. A laptop USB port browns out when WiFi transmits and
  the buzzer fires together, and the board reboots in a loop.
- **WiFi is 2.4 GHz only.** If your router shows one name for both bands, split them or connect
  to the 2.4 GHz one.
- **The IP can change** after a router reboot. Either reserve it in the router's DHCP table or
  use `watertank.local`.
- **HTTPS pages cannot talk to it.** That is why the hosted dashboard is demo-only. Do not chase
  it as a bug.
- **Telegram TLS is not verified** in this code (`client.setInsecure()`), because shipping and
  updating a root certificate is more than this project needs. Fine for a home reading; do not
  reuse this pattern for anything sensitive.
- **Do not commit real credentials.** `config.h` ships with placeholders. If you fork this and
  push, your WiFi password and bot token go public with it.

## Troubleshooting

| Symptom | Likely cause | Fix |
|---|---|---|
| Serial Monitor shows no IP | Wrong WiFi name/password, or a 5 GHz network | Recheck `config.h`; use a 2.4 GHz SSID |
| Upload stuck at `Connecting...` | Board not in flash mode | Hold **BOOT** while it starts writing |
| `/api/level` shows `percent: -1` | No echo: wiring, sensor not on 5 V, missing divider, out of range | Check VIN/GND, TRIG 5, ECHO 18, divider values |
| Level reads 0 % all the time | `CAL_EMPTY_CM` and `CAL_FULL_CM` swapped or equal | Bigger number is the empty one |
| Level jumps ±15 % | Ripples, foam, or condensation | It already takes a median; increase `SENSOR_SAMPLES`, add a stilling tube |
| Page loads but shows old values | Browser cache | Pull to refresh; the API sends `no-store` |
| Telegram never arrives | Bot not started, wrong chat id, empty token | Press Start in the bot chat, recheck `getUpdates` |
| Hosted page shows DEMO | Expected | It cannot reach `http://` from `https://` — use the ESP32's own page |

## Folder structure

```
water-tank-monitor/
├── README.md
├── index.html                      # dashboard page (this is what GitHub Pages serves)
└── firmware/
    └── water_tank_monitor/
        ├── water_tank_monitor.ino  # the sketch
        └── config.h                # WiFi, Telegram, tank and calibration settings
```

## How it works, in one paragraph

Every two seconds the ESP32 pulses TRIG, times how long ECHO stays high, and converts that to
centimetres (`µs / 58`). It takes seven of those, throws away out-of-range ones, and keeps the
median. The median distance becomes a percentage by linear interpolation between the two
calibrated distances, and the percentage becomes litres using the tank capacity. If the
percentage is below the threshold, the LED and buzzer turn on, and a Telegram message goes out;
the alert stays latched until the level climbs 5 points above the threshold, and repeats no more
often than `ALERT_REPEAT_MINUTES`. The web server hands the same numbers to any browser on the
network.

## License

MIT — see [LICENSE](LICENSE). Build it, change it, ship it.
