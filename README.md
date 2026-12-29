# ESPHome for KLAFS Sauna Controllers

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
![ESPHome 2026.9+](https://img.shields.io/badge/ESPHome-2026.9%2B-00b2ff.svg)
![Platform ESP32](https://img.shields.io/badge/platform-ESP32-555555.svg)
![KNX BAOS V2](https://img.shields.io/badge/protocol-KNX%20BAOS%20V2-555555.svg)
![Status experimental](https://img.shields.io/badge/status-experimental-d4a017.svg)

Native ESPHome integration for KLAFS **series 21** sauna controllers. The optional KLAFS KNX module is
a board that plugs into a socket on the controller's main board. In this project an
adapter board and an ESP32 together replace it: the board plugs into the socket and isolates the data
lines, the ESP32 does the module's job and exposes the sauna to Home Assistant through the ESPHome API.
No KNX bus, no ETS, no cloud account.

The project is designed for the ESPHome Device Builder add-on: the device configuration pulls
the sauna package and the component from this repository at build time.

> **Status: experimental, not yet tested on a real controller.** The protocol core is tested against
> the published protocol and a simulated controller. The pinout of the module socket and the
> controller's start-up sequence are still unknown, see [Open points](#open-points).

![System overview](docs/overview.svg)

## Features

- Climate (thermostat) entity: start, stop, target temperature, programs as presets
  (Sauna, Sanarium, InfraPlus, Steam Bath)
- Cabin temperature, remaining time, ready and drying state
- Cabin light with brightness, operating time, fan
- Door, door check, start permission, fault and error code
- Start interlock: a start command is only sent while the controller grants start permission
- Supervised serial link: a lost connection is noticed without sending a command
- Encrypted API, encrypted OTA updates, captive-portal fallback

## Supported devices

KLAFS series 21 controllers with a socket for the KNX module. The manual names:

| Controller | Bathing types |
|---|---|
| 21029, 21029 T | Sauna |
| 21033, 21033 T, 21040 T | Sauna, Sanarium |
| 21052 T | Steam bath |

InfraPlus is available where the option is installed. Set `programs` accordingly, see
[Configuration](#configuration).

Protocol: KNX BAOS binary protocol V2 in FT1.2 frames, 19200 baud, 8 data bits, even parity,
1 stop bit. The original module carries a Weinzierl **KNX BAOS Module 830**; this project implements
the module's side of the link.

## Safety

> **Warning:** The controller housing contains **mains voltage**. Isolate the installation and secure
> it against being switched on again before opening it. Have the work inside the housing done by a
> qualified electrician. KLAFS does not allow unauthorised modifications: expect to lose the warranty
> and check your insurance. Work at your own risk.

- Never connect a grounded device (PC, USB) to the open controller without the isolator.
- Remote start is only permitted with the **door contact switch** (terminals X3 on the 21033, X16 on the
  21040 T). Check the cabin for flammable
  objects before every start.

Built into the component, not configurable:

- A start command is sent only while the controller reports start permission (datapoint 3 = 1).
- Commands are never stored: without a link they are rejected, not delivered later.
- Datapoint 32 (switch the door check off) is blocked.
- Temperature control and all protective functions stay in the KLAFS controller.

## Repository layout

| Path | Description |
|---|---|
| `example.yaml` | Device configuration for the ESPHome add-on (board, Wi-Fi, API, OTA, package include) |
| `klafs-sauna.yaml` | ESPHome package: UART, entities and climate |
| `components/klafs_baos/` | External component: BAOS module emulation, entity platforms and climate entity |
| `secrets.yaml.example` | Secrets expected by `example.yaml` |
| `sniffer.yaml` | Listen-only recorder for use with an original module |
| `docs/` | Wiring diagram and system overview |
| `tests/` | Protocol tests, run with `tests/run.sh` (g++ and Python only) |
| `LICENSE` | MIT license |

## Hardware

- ESP32 DevKit (`esp32dev`, WROOM module), mounted outside the housing
- USB power supply for the ESP32
- Adapter board that plugs into the module socket (e.g. perfboard), with
  - an angled 2 × 10 pin header as on the original module (measure the pitch)
  - a digital isolator with two channels in **opposite** directions, both sides usable at 3.3 V and 5 V
    (e.g. ISO7721 or ADuM1201)
  - a terminal for the cable to the ESP32
- Four-wire cable from the adapter board to the ESP32

The isolator also does the level shifting: its controller side runs on the socket's own supply. This
matches the BAOS 830, whose serial side is isolated and supplied by the host with 3.3 to 5 V.

### The module socket

The original module consists of a carrier board with the Weinzierl BAOS 830 on top. It sits inside the
controller housing (210xx) or the power unit (21040 T), see pages 6 and 7 of the manual:

- The 2 × 10 pin header is the only connection of the module.
- The KNX bus is connected to terminals on the controller (X3 on the 21033, X22 on the 21040 T), so some
  of the header pins probably carry the bus. Leave these terminals empty.
- The module draws 5 to 30 mA. The socket is not made to supply an ESP32.

### Identify the socket signals

The manual shows the header, but does not give its pinout. **Do not plug anything in before VCC, GND, TX and RX are known.**

- **With an original module (recommended):** module removed, no voltage. Use a continuity tester to
  follow *Host interface GND, VCC, UART TX, UART RX* of the BAOS 830 (pin assignment in Weinzierl's
  data sheet) to the 20-pin header. Module TX = controller RX and vice versa. There are further parts
  on the carrier board, so a line may not be connected directly.
- **Without a module:** an electrician can find GND and the 3.3/5 V supply. The controller's TX line
  idles high and may send `10 40 40 16` after power-up.

Also check whether other header pins are used, e.g. to detect that a module is present.

### Wiring

![Wiring diagram](docs/wiring.svg)

| From | To | Note |
|---|---|---|
| Socket **VCC** (3.3 or 5 V) | Isolator **VDD1** | supplies only side 1 of the isolator |
| Socket **GND** | Isolator **GND1** | |
| Socket **TX** | Isolator **IN** (side 1) | data from the controller |
| Socket **RX** | Isolator **OUT** (side 1) | data to the controller |
| ESP32 **3V3** | Isolator **VDD2** | |
| ESP32 **GND** | Isolator **GND2** | never connect GND1 and GND2 |
| ESP32 **GPIO16** (RX2) | Isolator **OUT** (side 2) | substitution `rx_pin` |
| ESP32 **GPIO17** (TX2) | Isolator **IN** (side 2) | substitution `tx_pin` |
| USB power supply | ESP32 **USB** | never power the ESP32 from the socket |

- `IN` and `OUT` describe the signal direction. The pin labels on the breakout board may differ, check
  its data sheet.
- Place 100 nF at each supply pin of the isolator, unless the breakout board already has them.
- Nothing received: swap TX and RX, then check that side 1 of the isolator has a supply voltage.

### Record an original module (optional)

If you have an original module, record it before you replace it. The log answers most of the
[open points](#open-points).

1. Leave the module plugged in and connect both data lines through the isolator to GPIO16
   (controller TX) and GPIO27 (module TX). For this step both isolator channels must point towards the
   ESP32 (e.g. ISO7720, ADuM1200).
2. Flash `sniffer.yaml`. The ESP32 only listens.
3. Record a complete controller start plus a few operations and keep the log.

## Installation

Requirements: ESPHome Device Builder add-on 2026.9 or newer.

1. In the add-on open **Secrets** and add the entries from `secrets.yaml.example`:
   `wifi_ssid`, `wifi_password`, `ap_password` and `api_encryption_key` (32 random bytes,
   base64; the key the add-on generates for a new device can be reused).
2. Click **New device**, choose a name (e.g. `klafs-sauna`) and **ESP32**, then **Skip**
   the installation.
3. Open the device with **Edit**, replace the content with [`example.yaml`](example.yaml) and
   adjust `name`, `friendly_name`, `programs` and, if needed, the pin substitutions. Save.
4. Click **Install**. For the first flash connect the ESP32 over USB, **not yet wired to the
   controller**, and choose **Plug into this computer** (or **Manual download** and flash with
   [ESPHome Web](https://web.esphome.io)). Later updates go **Wirelessly**.
5. Home Assistant discovers the device through the ESPHome integration. Enter the API key
   when adding it.
6. Wire the ESP32 as shown above and watch the log. `Controller link established` means the
   controller is talking to the ESP32.
7. Check the display: the controller shows the KNX symbol when it has recognised the module.
8. Test the light first, then the thermostat while you are standing next to the cabin.

The add-on downloads the package and the component from GitHub and caches them for one day
(`refresh: 1d`). **Clean Build Files** does not touch this cache. To pick up a new version sooner,
use the long form with a shorter refresh interval:

```yaml
external_components:
  - source: github://King007t/esphome-klafs-sauna@main
    components: [klafs_baos]
    refresh: always

packages:
  klafs:
    url: https://github.com/King007t/esphome-klafs-sauna
    file: klafs-sauna.yaml
    ref: main
    refresh: always
```

<details>
<summary>Alternative: ESPHome CLI</summary>

Clone the repository, create `secrets.yaml` from `secrets.yaml.example` (replace the API key
placeholder with a generated key) and run:

```bash
esphome run example.yaml
```

To use the local copies of the package and the component instead of GitHub, replace the
`external_components` source with `type: local, path: components` and the package line with
`!include klafs-sauna.yaml`.
</details>

## Configuration

The device configuration (`example.yaml`) owns board, network and credentials. Everything else
comes from the package and can be adjusted by overriding substitutions or merging into the
package blocks:

| Setting | Where | Default |
|---|---|---|
| `name`, `friendly_name` | `substitutions` in the device configuration | `klafs-sauna`, `KLAFS Sauna` |
| `tx_pin`, `rx_pin` | `substitutions` in the device configuration | `GPIO17`, `GPIO16` |
| `programs` | `substitutions` in the device configuration | `Sauna` |
| `server_items` | add a `klafs_baos:` block with `id: klafs`, see the end of `example.yaml` | placeholders |

Further options:

- **Programs:** list the ones your controller has; they appear as climate presets. Possible values are
  `Sauna`, `Sanarium`, `InfraPlus` and `Steam Bath`:

  ```yaml
  substitutions:
    programs: "Sauna, Sanarium"
  ```
- **Target temperature range:** the package default is 40–100 °C. To narrow it, override the climate
  entity in the device configuration:

  ```yaml
  climate:
    - id: !extend klafs_climate
      min_temperature: 60
      max_temperature: 90
  ```

  The same `!extend` mechanism overrides any other key of a package entity, e.g. `name`, `icon`,
  `step` or `disabled_by_default`.
- **More datapoints:** the platforms `binary_sensor`, `sensor`, `switch` and `number` accept the
  datapoints of the manual, except 32, 303 and 304. Example, the Sanarium humidity:

  ```yaml
  number:
    - platform: klafs_baos
      name: Humidity
      datapoint: 116
      state_datapoint: 117
      min_value: 0
      max_value: 100
      step: 10
      unit_of_measurement: "%"
  ```
- **Logging:** `example.yaml` logs every frame on the serial link (`VERBOSE`), which helps during the
  first tests. Set the level to `DEBUG` once everything works; datapoint values are still logged.

## Entities

| Entity | Type | Datapoint (command / status) | Note |
|---|---|---|---|
| Sauna | climate | 102, 104, 14 / 2, 4, 5, 15, 16, 103, 105 | thermostat with presets; datapoints of further programs, see below |
| Running | binary_sensor | 2 | bathing program or drying is running |
| Start Permission | binary_sensor | 3 | start allowed by the controller |
| Ready | binary_sensor | 4 | cabin is ready for bathing |
| Drying | binary_sensor | 5 | drying after the bathing program |
| Door Check | binary_sensor | 33 | on after the check was passed; not on 21052 T |
| Door | binary_sensor (door) | 34 | always `Open` in standby |
| Fault | binary_sensor (problem) | 31 | on for any fault or warning |
| Error Code | sensor, diagnostic | 31 | number, 0 = no fault |
| Temperature | sensor °C | 16 | unknown in standby |
| Remaining Time | sensor min | 13 | |
| Firmware Power Unit | sensor, diagnostic | 301 | |
| Firmware Control Panel | sensor, diagnostic | 302 | |
| Cabin Light | switch | 21 / 23 | |
| Cabin Light Brightness | number % | 24 / 25 | 0–100, step 10 |
| Operating Time | number min | 11 / 12 | 5–360, step 5; the controller's own limit applies |
| Fan | switch | 41 / 42 | disabled by default |
| Fan Level | number % | 43 / 44 | 0–100, step 10, disabled by default |
| GreenSauna | switch | 35 / 36 | disabled by default |
| Light 1 | switch | 201 / 203 | disabled by default |
| Controller Link | binary_sensor (connectivity), diagnostic | | state of the serial link |
| Restart | button, diagnostic | | restarts the ESP32 |

Entity names are prefixed with `friendly_name` in Home Assistant (e.g. `KLAFS Sauna Cabin Light`).

Switches and numbers always show the status reported by the controller, not the command. Entities
marked as disabled exist only on some installations; enable them in the entity settings if your
controller has the function.

### Climate entity

The climate entity is the intended control and is part of `components/klafs_baos`.

- Current temperature: datapoint 16. Target temperature: datapoint 15, written through datapoint 14
  in whole degrees within the configured range.
- HVAC modes: `heat` starts the selected program, `off` stops it. Without start permission a start is
  rejected with a warning in the log.
- Presets: the configured `programs`. Selecting a preset while the cabin is off selects the program;
  while the cabin is running it switches to that program.
- Action: `heating` until the controller reports ready, then `idle`; `drying` during the drying phase;
  `off` otherwise.
- After a command the requested mode is shown until the controller confirms it. Without a confirmation
  the real state returns after 15 seconds.

Suggested Home Assistant thermostat card features: `climate-hvac-modes` and
`climate-preset-modes`.

### Link supervision

After about 30 seconds of silence the ESP32 sends a "bus connected" indication, which the controller has
to acknowledge. Without an acknowledgement `Controller Link` turns off and the sensors become unknown.
If the controller has switched indications off and polls instead, it counts as lost after 60 seconds of
silence.

While the link is down, the thermostat, switches and numbers keep the last known state: showing "off"
for a cabin that may still be heating would be wrong. Check `Controller Link` before you rely on them.
After a reconnect a start is refused until the controller has granted start permission again.

## Datapoint reference

All datapoints of KLAFS manual 50701509 (06.21), chapter 6. *Command* datapoints are sent to the
controller, *status* datapoints are reported by it. "Bars" are the ten steps on the control panel,
transmitted as 0–100 %.

| Command | Status | Content | Values |
|---|---|---|---|
| 1 | 2 | Start with the last bathing type and parameters / running | 1 = bathing program or drying, 0 = standby |
| | 3 | Start permission | 1 = start allowed; depends on the system settings and the door check |
| | 4 / 5 | Ready for bathing / drying | 1 = active; remaining drying time in 13 |
| 11 | 12 | Operating time | 5–1080 min, upper limit depends on the controller |
| | 13 | Remaining operating time | min |
| 14 | 15 | Target temperature | °C, step 1, range depends on the bathing type |
| | 16 | Cabin temperature | °C, step 1, invalid in standby |
| 21 / 22 / 24 | 23 / 25 | Cabin light on/off / dimming / brightness | brightness in bars |
| | 31 | Fault and warning messages | 0–99, 0 = no fault |
| 32 | 33 | Door check (ASC) | command blocked by this component; status 1 = check passed |
| | 34 | Door contact | 1 = closed, 0 = open or no contact; always 0 in standby |
| 35 / 37 | 36 / 38 | GreenSauna / PUR | 0 off, 1 on |
| 41 / 43 | 42 / 44 | Fan or electric flap on/off / fan level | level in bars; not on 21052 T |
| 51 / 53 | 52 / 54 | Fragrance pump on/off / level | level in bars; Sanarium and steam bath only |
| 61 / 63 / 65 | 62 / 64 / 66 | Music on/off / volume / title | volume in bars, title 1–10; 21033 and 21040 T |
| | 101 / 111 / 121 / 131 | Sauna / Sanarium / InfraPlus / steam bath available | 1 = available |
| 102 / 112 / 122 / 132 | 103 / 113 / 123 / 133 | Select the bathing type | ends another active one; required before parameters are changed |
| 104 / 114 / 124 / 134 | 105 / 115 / 125 / 135 | Start the bathing type | 1 = start, 0 = stop the cabin, whatever is running |
| 116 | 117 / 118 | Sanarium humidity: target / actual | bars; actual is relative to the target, not a measured humidity |
| 126 | 127 | InfraPlus intensity | 1–3 |
| 128 | 129 / 130 | InfraPlus session time / remaining | 5–30 min |
| 201 / 202 / 204 | 203 / 205 | Light 1 on/off / dimming / brightness | brightness in bars |
| 206 / 208 | 207 / 209 | Light 1 lift light / color change | color change 1–6 |
| 211 / 213 / 215 | 212 / 214 / 216 | Light 1 red / green / blue | 0–100 % |
| 221–235 | 223–236 | Light 2 | same layout as light 1 |
| 251 / 253 / 255 | 252 / 254 / 256 | 230 V outputs: reading light / starry sky / Aquaviva | 0 off, 1 on |
| | 301 / 302 | Firmware power unit / control panel | |
| 303 / 304 | | Set time / date | not supported by this component |

Lights and 230 V outputs depend on the settings in the controller's service menu (items 46, 47, 51
and 52).

## Open points

| Point | What to do |
|---|---|
| Pinout and voltage of the socket | [Identify the socket signals](#identify-the-socket-signals) |
| Does the controller check the module's identity (server items 1–8)? | The values are placeholders. Record the originals and set `server_items`, see `example.yaml` |
| Does it need a presence pin? | If the KNX symbol does not appear, compare the pins of an original module |
| Does the controller acknowledge the idle probe (`F0 C2`, server item 10)? | Watch `Controller Link` for a few minutes in standby. If it drops every 30 s, keep the log |
| Requests spanning more data than fits one frame | The response is cut to what fits; the protocol document does not define this |
| Switch to 115200 baud | Implemented as documented, untested on hardware |
| Meaning of fault codes 1–99 | Not in the manual, therefore shown as a number |

Logs from a real controller or an original module are welcome as a GitHub issue.

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Nothing received | TX/RX swapped, isolator side 1 not powered, wrong pins, controller sends only after a restart |
| `<< invalid` in the log | Baud rate, parity or level problem |
| `?? unsupported service` or `not an ObjectServer request` | The controller uses a function that is missing here; keep the log |
| `controller has not granted start permission` | Door check not completed: open and close the door as described in the KLAFS manual |
| `no link to the controller` | Command rejected because the serial link is down; check `Controller Link` and the wiring |
| `Controller did not confirm the requested mode` | The controller ignored the command; check its display and keep the log |
| Temperature unknown, door always open | Normal in standby (display backlight off) |
| Values appear slowly after a start | Normal: for the first 60 seconds the controller sends at most one message per second, then five every two seconds |
| Build still uses an old version of this repository | The cached copy is refreshed once a day; set `refresh: always` (see Installation) to force an update. **Clean Build Files** does not refresh the cache |

## License

This project is released under the [MIT License](LICENSE). Not affiliated with KLAFS or Weinzierl.

## Credits

- [KNX BAOS Binary Protocol](https://www.siblik.com/fileadmin/mam/medias/docus/80/WZ_5208_Beschreibung_GB_13072017.pdf), Weinzierl Engineering: services, server items and FT1.2 framing
- [KNX BAOS Module 830 data sheet](https://weinzierl.de/images/download/development/830/weinzierl_830_knx_baos_module_datasheet_en.pdf): host interface and pin assignment
- KLAFS KNX module installation manual 50701509 (06.21): module, socket, terminals, datapoints and notes on remote start
- [ESPHome external components](https://esphome.io/components/external_components/)
