# ESPHome for KLAFS Sauna Controllers (Series 21)

An ESP32 takes the place of the KLAFS KNX module and exposes the sauna to Home Assistant through
the ESPHome API. No KNX bus, no ETS, no cloud.

> **Status: experimental, not yet tested on a real controller.** The protocol core is tested against
> the published protocol and a simulated controller. The pinout of the module socket and the
> controller's start-up sequence are still unknown, see [Open points](#open-points).

## How it works

The KLAFS KNX module carries a Weinzierl **KNX BAOS Module 830**. The controller talks to it over a
serial line (19200 baud, 8E1, FT1.2 frames, BAOS binary protocol V2). This project implements the
module's side of that protocol; the datapoints are those of KLAFS manual 50701509, chapter 6.

## Supported devices

According to the manual the module fits the series 21 controllers, among them 21029 (T), 21033 (T),
21040 T and 21052 T. Which functions exist depends on the controller.

## Safety

- The housing contains **mains voltage**. Isolate the installation and secure it against being
  switched on again. Have the work inside the housing done by a qualified electrician.
- Never measure or connect a grounded device (PC, USB) to the open controller without the isolator.
- Remote start is only permitted with the **door contact switch**. Check the cabin for flammable
  objects before every start.
- KLAFS does not allow unauthorised modifications. Expect to lose warranty; check your insurance.

Built into the component, not configurable:

- A start command is sent only while the controller reports start permission (datapoint 3 = 1).
- Commands are never stored: without a link they are rejected, not delivered later.
- Datapoint 32 (switch the door check off) is blocked.
- Temperature control and all protective functions stay in the KLAFS controller.

If the link is lost, the thermostat keeps the last known mode. Check `Controller Link` before you
rely on it. A lost link is noticed after about 30 seconds of silence, also without a command: the ESP32
then sends a "bus connected" indication, which the controller has to acknowledge. If the controller
has switched indications off and polls instead, it counts as lost after 60 seconds of silence.

## Repository layout

| Path | Description |
|---|---|
| `example.yaml` | Device configuration (board, Wi-Fi, API, OTA, package include) |
| `klafs-sauna.yaml` | ESPHome package: UART, entities, thermostat |
| `components/klafs_baos/` | External component: BAOS module emulation and entity platforms |
| `sniffer.yaml` | Listen-only recorder for use with an original module |
| `docs/wiring.svg` | Wiring diagram |
| `tests/run.sh` | Protocol tests (g++ and Python only) |

## Hardware

- ESP32 DevKit (`esp32dev`) with its own USB power supply, mounted outside the housing
- Digital isolator, two channels in opposite directions, both sides usable at 3.3 V and 5 V
  (e.g. ISO7721 or ADuM1201 on a breakout board)
- Pin header matching the socket (20 pins in the manual's drawing; measure the pitch)

The isolator also does the level shifting: its controller side runs on the socket's own supply. This
matches the BAOS 830, whose serial side is isolated and supplied by the host with 3.3 to 5 V.

![Wiring](docs/wiring.svg)

## Installation

### Step 1: identify the socket signals

The manual does not give the pinout. Do not plug anything in before VCC, GND, TX and RX are known.

- **With an original module (recommended):** module removed, no voltage. Use a continuity tester to
  follow *Host interface GND, VCC, UART TX, UART RX* of the BAOS 830 (pin assignment in Weinzierl's
  data sheet) to the 20-pin header. Module TX = controller RX and vice versa. There are further parts
  on the carrier board, so a line may not be connected directly.
- **Without a module:** an electrician can find GND and the 3.3/5 V supply. The controller's TX line
  idles high and may send `10 40 40 16` after power-up.

Also check whether other header pins are used, e.g. to detect that a module is present.

### Step 2: record an original module (if available)

Connect both signals through the isolator to GPIO16 and GPIO27 and flash `sniffer.yaml`. For this
step both isolator channels must point towards the ESP32 (e.g. ISO7720, ADuM1200). Record a complete
controller start plus a few operations and keep the log.

### Step 3: connect and flash

1. Create a new ESP32 device in ESPHome and replace its YAML with [`example.yaml`](example.yaml). The
   package and the component are pulled from GitHub.
2. Add the entries from `secrets.yaml.example` to your secrets.
3. Wire as shown above and flash. ESPHome 2026.9 or newer is required.
4. Watch the log. `Controller link established` means the controller is talking to the ESP32.
5. Test light first, then the thermostat while you are standing next to the cabin.

## Entities

| Entity | Type | Datapoint (command / status) |
|---|---|---|
| Sauna | climate | 102, 104, 14 / 2, 4, 5, 15, 16, 103, 105 |
| Running, Start Permission, Ready, Drying | binary_sensor | 2, 3, 4, 5 |
| Door Check, Door | binary_sensor | 33, 34 |
| Fault, Error Code | binary_sensor, sensor | 31 |
| Temperature, Remaining Time | sensor | 16, 13 |
| Firmware Power Unit / Control Panel | sensor | 301 / 302 |
| Cabin Light, Cabin Light Brightness | switch, number | 21, 24 / 23, 25 |
| Operating Time | number | 11 / 12 |
| Fan, Fan Level, GreenSauna, Light 1 | disabled by default | 41, 43, 35, 201 / 42, 44, 36, 203 |
| Controller Link | binary_sensor | serial link |

In standby the controller reports no temperature and always "door open" (manual, note 1).

**Programs:** add the ones your controller has; they appear as presets. Selecting a preset while the
cabin is running switches the program.

```yaml
substitutions:
  programs: "Sauna, Sanarium"
```

**More datapoints:** the platforms `binary_sensor`, `sensor`, `switch` and `number` accept any
datapoint of the manual, e.g. the Sanarium humidity:

```yaml
number:
  - platform: klafs_baos
    name: Humidity
    datapoint: 116
    state_datapoint: 117
    min_value: 0
    max_value: 100
    step: 10
```

## Open points

| Point | What to do |
|---|---|
| Pinout and voltage of the socket | Step 1 |
| Does the controller check the module's identity (server items 1-8)? | The values are placeholders. Record the originals and set `server_items`, see `example.yaml` |
| Does it need a presence pin? | If the KNX symbol does not appear, compare the pins of an original module |
| Requests spanning more data than fits one frame | The response is cut to what fits; the protocol document does not define this |
| Switch to 115200 baud | Implemented as documented, untested on hardware |
| Does the controller acknowledge the idle probe (`F0 C2`, server item 10)? | Watch `Controller Link` for a few minutes in standby. If it drops every 30 s, keep the log |
| Meaning of error codes 1-99 | Not in the manual, therefore shown as a number |

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Nothing received | TX/RX swapped, isolator side not powered, wrong pins, controller sends only after a restart |
| `<< invalid` in the log | Baud rate, parity or level problem |
| `?? unsupported service` or `not an ObjectServer request` | The controller uses a function that is missing here; keep the log |
| `start permission` warning | Door check not completed: open and close the door as described in the KLAFS manual |

## Credits

- Structure modelled on [King007t/esphome-fairland-heatpump](https://github.com/King007t/esphome-fairland-heatpump)
- [KNX BAOS Binary Protocol](https://www.siblik.com/fileadmin/mam/medias/docus/80/WZ_5208_Beschreibung_GB_13072017.pdf), Weinzierl Engineering
- [KNX BAOS Module 830 data sheet](https://weinzierl.de/images/download/development/830/weinzierl_830_knx_baos_module_datasheet_en.pdf)
- KLAFS manual 50701509 (06.21)

Not affiliated with KLAFS or Weinzierl. License: [MIT](LICENSE).
