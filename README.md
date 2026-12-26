# Pip-Landmark

A small outdoor property guard that also switches a WiFi extender on and off. It watches for motion, sends alerts to your phone, and drops to Bluetooth only when its battery runs low.

There are two versions of the code that do the same main job:

| Folder | Board | Language |
|---|---|---|
| `pico-w` | Raspberry Pi Pico W | MicroPython |
| `Pip_Landmark_Uno` | Arduino Uno **R4 WiFi** (not a classic Uno) | Arduino C++ |

**Status: experimental.** Neither version has been run on real hardware yet, and the Uno sketch has not been compiled yet.

## What it does

| Battery | Motion guard | WiFi extender | Alerts |
|---|---|---|---|
| 60% and up | On | On | Phone, over WiFi |
| 50-60% | On | Stays as it was | Stays as it was |
| Below 50% | On | Off | Bluetooth only |

An INA219 current sensor lights an LED when the solar panel is producing more than 20 mA. A button forces Bluetooth-only mode on or off.

## The WiFi extender

The extender is a separate ESP32 board that this code only powers up and down through a load switch. The ESP32 firmware is **not included**. One option is the open-source [esp32_nat_router](https://github.com/martin-ger/esp32_nat_router), which has its own license.

## Pins

| Part | Pico W | Uno R4 WiFi |
|---|---|---|
| INA219 SDA / SCL | GP4 / GP5 | SDA / SCL |
| Solar LED, with 330 ohm resistor | GP12 | D5 |
| Motion sensor (PIR) | GP16 (3.3 V max) | D2 |
| Mode button, other side to ground | GP14 | D3 |
| ESP32 load switch | GP13 | D4 |
| Battery, through a 100k / 100k divider | GP27 | A0 |
| Soil moisture sensor | GP26 | A1 |
| TPL5110 timer DONE, through 10k (soil power only) | GP15 | not used |

Solar wiring: panel + → switch → INA219 VIN+ → VIN- → charger +.

## Setting it up

1. Fill in the settings at the top of the file: your WiFi name, your WiFi password, and a long, random alert topic.
2. Subscribe to the same topic in the [ntfy](https://ntfy.sh) app. Anyone who knows the topic can read the alerts.
3. **Pico W:** install MicroPython and its `requests` package, then copy `main.py` to the board.
4. **Uno R4 WiFi:** install the Arduino UNO R4 Boards package and the ArduinoBLE and Adafruit INA219 libraries, then upload the sketch.
5. Start on USB with just the motion sensor and LED before adding batteries or solar.

**Never upload your filled-in copy.** It holds your WiFi password and alert topic.

## Known problems

- **Pico W motion detection stops after about 6 days of non-stop running.** The board's millisecond counter wraps around, so the warm-up check starts ignoring motion for about 6 days at a time. Restarting the board clears it for another 6 days. Not fixed yet.
- Guarding needs solar power. On soil power, the Pico W is off between short Bluetooth bursts and will miss motion.
- The battery percentage is an estimate for a 3.7 V lithium-ion cell. Other battery types will read wrong.

## Safety

Use a protected lithium-ion pack with a matching charger, fit a fuse on the battery's + wire, keep the electronics in a weatherproof box, and don't charge below 0°C.

## Other Pip projects

- [Pip speaker](https://github.com/teajayem420-source/pip-speaker): small ESP32 boards in your speakers that estimate where nearby Bluetooth gadgets are.
- [Pip](https://github.com/teajayem420-source/claude-buddy-pip-ol-pal): the Pip buddy himself.

Each project works on its own.

## License

Pip-Landmark is licensed under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/) (CC BY 4.0). You can share and change it, including commercially, as long as you credit "Pip-Landmark", link back to this project and say what you changed. See `LICENSE`.

The libraries and firmware mentioned above are not part of this repository and keep their own licenses.
