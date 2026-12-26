# Pip-Landmark

A small outdoor property guard that also switches a WiFi extender on and off. It watches for motion, sends alerts to your phone, and drops to Bluetooth only when its battery runs low.

**Want it all on one board, with a soil probe for the watering timer?** Use the [ESP32-S3 Mini version](#all-in-one-on-the-esp32-s3-mini).

There are two versions of the guard code that do the same main job:

| Folder | Board | Language |
|---|---|---|
| `pico-w` | Raspberry Pi Pico W | MicroPython |
| `Pip_Landmark_Uno` | Arduino Uno **R4 WiFi** (not a classic Uno) | Arduino C++ |

`extender/Pip_Extender` goes on a third board, a classic ESP32, which carries the WiFi for either version.

**Status: experimental.** Nothing here has been run on real hardware yet. The Pico W and extender code has been tested in simulations, and the extender sketch builds for a classic ESP32 (esp32 board package 4.0.0). The Uno sketch has not been compiled yet. The ESP32-S3 Mini sketch builds for the Waveshare ESP32-S3-Zero (esp32 board package 4.0.0), and its power cycle, alerts and option 4 radio reports were tested in a simulation.

## What it does

| Battery | Motion guard | WiFi extender | Alerts |
|---|---|---|---|
| 60% and up | On | On | Phone, over WiFi |
| 50-60% | On | Stays as it was | Stays as it was |
| Below 50% | On | Off | Bluetooth only |

An INA219 current sensor lights an LED when the solar panel is producing more than 20 mA. A button forces Bluetooth-only mode on or off.

## The WiFi extender

Each Pip-Landmark has its own ESP32, which the guard board switches on and off through a load switch. Put `Pip_Extender.ino` on all of them, with the same settings and a different `EXTENDER_NUMBER` on each.

Together they offer **one network name and password** and arrange themselves:

- Each extender joins your home WiFi if it hears it well, or the strongest other Pip-Landmark if it doesn't. A line of up to four can carry the WiFi outward.
- If one goes below 50% battery, it switches off and the others look for another way around it. That takes a minute or two, and only works if another extender or the router is in range.
- An extender with no way home stops sharing, so phones don't get stuck on it.
- After everything powers up, a line takes about a minute to join up.

**What to expect**

- It is built for reach, not speed. An ESP32 has one 2.4 GHz radio, so each extender in a line roughly halves the speed.
- Phones choose when to move between extenders. Calls and downloads can drop for a few seconds when they do.
- Devices on the outdoor network can use the internet and reach your home network, but home devices can't start a connection to them.
- Up to 8 devices can join each extender, counting other extenders.
- For the longest reach, use ESP32 boards with an outside antenna (such as the ESP32-WROOM-32U), mount them high, and keep each one in clear view of the next.

## All in one on the ESP32-S3 Mini

`esp32-s3-mini/Pip_Landmark_S3` puts everything on one Waveshare ESP32-S3 Mini (also sold as ESP32-S3-Zero), the same board as the watering timer:

- Reads a soil sensor and reports it to the [watering timer](https://github.com/teajayem420-source/claude-buddy-pip-ol-pal/tree/main/watering-timer) over WiFi.
- Extends the WiFi, with no second board.
- Sends phone alerts for dry soil and a low battery.
- Broadcasts battery, soil and solar readings over Bluetooth, in the same layout as the other versions.
- Lights an LED when the solar panel is producing, and has a button for Bluetooth only.

Choose one with the `OPTION` setting. The code is the same for all four.

| Option | What it is |
|---|---|
| 1 | Everything above, with no motion sensor |
| 2 | The same, plus a motion sensor and motion alerts |
| 3 | [A small soil probe](#option-3-small-soil-probe) built from three garden lights. No extender, Bluetooth, button or solar light |
| 4 | [The lowest power probe](#option-4-soil-powered-probe), for soil cells or plain AA batteries. Soil reports only |

The next sections are for options 1 and 2.

### What runs when

| Battery | What happens |
|---|---|
| 60% and up, or no battery fitted | Everything on, all the time. Soil report every minute |
| 50-60% | Stays as it was |
| 20-50% | Everything on for 10 minutes, then asleep for 20 |
| 10-20% | One quick soil report every 30 minutes. No extender |
| Below 10% | Asleep, to spare the battery |

- **Every Landmark switches at the same moments,** at 0 and 30 minutes past the hour, so a line of extenders still works. They take the time from the internet, with no clock board. Expect them to match within several seconds.
- Change `ON_MINUTES` and `OFF_MINUTES` for other times, the same on every board. Set `ALWAYS_CYCLE` to `true` to cycle even on a full battery.
- While they sleep, the outdoor WiFi is gone and phones on it disconnect.
- **Option 2 in the 20 minutes off:** motion wakes the board, which sends one alert and goes back to sleep. It then ignores motion for 5 minutes. Below 20% battery, motion isn't watched while it sleeps.
- **The button turns WiFi off completely,** so the timer gets no soil readings. After 50 minutes, its zone stops watering by moisture.
- The watering timer ignores readings over 50 minutes old. The normal gap is about 20 minutes, or 30 below 20% battery, so one missed turn can pause that zone's moisture watering for a short while.

### Power

**Soil power can't run options 1 and 2,** even for 10 minutes in 30. These are estimates, not measurements. Small zinc cells [measured by researchers](#option-4-soil-powered-probe) made even less, about 0.2 to 0.6 mW for six:

| | Average power | Compared with six soil pots (0.6 to 3 mW) |
|---|---|---|
| Everything on, all the time | about 600 mW | 200 to 1,000 times too much |
| 10 minutes on, 20 off | about 200 mW | 70 to 330 times too much |
| One quick report every 30 minutes | about 5 to 10 mW | about 2 to 17 times too much |

A solar panel and a battery close the gap. With about 4 hours of good sun a day, a 3 W panel should carry the 10 on, 20 off cycle, and a 10 W panel should keep everything on. A 3,000 mAh lithium cell should last about 2 days of cycling without sun. Go bigger for a shady spot or winter. The soil pots would add too little to be worth wiring in. [Option 4](#option-4-soil-powered-probe) is the one built for soil power.

### Parts and wiring, options 1 and 2

| Connect | To the ESP32-S3 Mini |
|---|---|
| Soil sensor AOUT, plus a 1 megohm resistor to GND | GPIO 1 |
| Soil sensor VCC | GPIO 4 (not 3V3, so it is off between readings) |
| Battery +, through a 100k / 100k divider, plus a 100 nF capacitor from the pin to GND | GPIO 2 |
| Solar LED, with a 330 ohm resistor | GPIO 6 |
| Button, other side to GND | GPIO 7 |
| INA219 SDA / SCL | GPIO 8 / GPIO 9 |
| INA219 VCC | 3V3 |
| All GND pins | GND |
| 5 V output of the solar charger board | 5V and GND |

Solar wiring: panel + → INA219 VIN+ → VIN- → charger +. The INA219, LED and button are optional: leave them off and the rest still works. With no battery, set `HAS_BATTERY` to `false`.

- Use a charger board with a **5 V output that stays on at low load**. Power bank boards (such as ones with an IP5306 chip) switch off after about half a minute when the board sleeps, and it would never wake up.
- Don't feed the lithium cell straight in for these options. The 5V pad takes 3.7 to 6 V, and a lithium cell drops below that before it is empty.
- Don't connect that 5 V supply and USB at the same time, unless you have checked that your charger board allows it.
- Keep metal and wiring away from the small antenna at the end of the board.
- Capacitive soil sensors draw a few milliamps, which GPIO 4 can supply. Don't run anything bigger from it.

### Extra for option 2: one motion sensor

| Sensor | Power | OUT |
|---|---|---|
| HC-SR501 | 5V and GND | GPIO 5 |
| AM312 (smaller) | 3V3 and GND | GPIO 5 |

- Both give a 3.3 V signal, which is safe for the board.
- On the HC-SR501, turn the time knob to its shortest setting.
- Keep the sensor a few centimetres or more from the board's antenna, because WiFi can set it off.
- It ignores motion for the first minute after power-on, while the sensor settles.

### Option 3: small soil probe

It wakes every 20 minutes, sends one soil reading and goes back to deep sleep. Set `OPTION` to 3.

- **It fits the timer's 50-minute limit.** Readings are 20 minutes apart, or 40 if one is missed. Two missed in a row pause that zone's moisture watering.
- It wakes at 5, 25 and 45 minutes past the hour. It must reach your home WiFi or an extender that is always on. If it can only reach Landmarks that are cycling, set `PROBE_MINUTES` to 30.
- It still sends phone alerts for dry soil and a low battery, if you set `ALERT_URL`.

**Standard build for each probe: the solar cells from three garden lights, and three AA NiMH rechargeables** of about 2,000 to 3,200 mAh. Leave the lights' own batteries, circuit boards and LEDs out. Set `BATTERY_TYPE` to `NIMH_3`.

- **The label must say NiMH and 1.2 V.** Never use 1.5 V lithium rechargeables here. A solar cell wired straight to one is a fire risk.
- Use three of the same make, size and age, and charge them fully in a normal charger first.
- Three AAA NiMH of 600 mAh or more also work, but they don't last as long without sun. Lights with coin cells are no use for the battery, though their solar cells may do.


![Wiring diagram for option 3 with three garden lights](esp32-s3-mini/option3-garden-lights.svg)

1. **One set per light:** solar cell + → 1N5817 diode → battery +, with the diode's stripe toward the battery. Solar cell − → the same battery's −.
2. **Join the batteries in a row:** battery 3 − to battery 2 +, and battery 2 − to battery 1 +. That makes about 3.6 V, or up to about 4.4 V while charging.
3. **Power the board:** battery 3 + → **5V**. Battery 1 − → GND. No boost board is needed.
4. **Capacitor:** 470 µF, 10 V, from 5V to GND, close to the board. Its − stripe goes to GND.
5. **Battery reading:** battery 3 + → 100k → GPIO 2 → 100k → GND, with a 100 nF capacitor from GPIO 2 to GND.
6. **Soil sensor:** VCC → GPIO 4, AOUT → GPIO 1, GND → GND, and a 1 megohm resistor from GPIO 1 to GND.

- **Take the batteries out before you plug in USB.** USB power goes straight to the 5V pad and would overcharge them.
- Keep the three solar cells' wires apart. Each cell sits at a different voltage, so joining them shorts a battery.
- **Why leave the light boards out?** They exist to run the LED at night. We found no figures for what they drain with the LED removed, and a coil with no LED to feed can make voltage spikes. One diode does the only part of their job you need.
- **Why no boost board?** The regulator on the S3 Mini needs at most 0.18 V of headroom at 300 mA, so it runs until the batteries are down to about 3.4 V. Waveshare lists 3.7 V as the lowest input, so the last part of the charge is outside its rating. If WiFi pulls the voltage too low, the board restarts, sleeps and tries again at the next turn.

**Check your parts first.** Cheap lights can be too small. For each light:

| What to check | How | Bare minimum | For winter too |
|---|---|---|---|
| Battery | Printed on it: NiMH, 1.2 V | 300 mAh | 2,000 mAh or more |
| Solar cell voltage | Multimeter on DC volts, full sun, nothing connected | 2.1 V | 2.1 V |
| Solar cell current | Multimeter on DC mA, straight across the cell, full sun | 20 mA | 70 mA |

- **Never mix batteries.** A flat one in a row gets charged backwards by the others, and the board can't see that.
- **Solar cell too small?** Put a second light's cell, with its own diode, across the same battery. Do the same for all three.
- As an example, one [measured 38 mm cell](https://derctuo.github.io/notes/garden-light-panel.html) gave 2.1 V and 20 mA in full sun, and 2.5 V with nothing connected.
- These have no charge controller, as in the lights themselves. Energizer advises no more than 1/40 of the capacity for constant charging, which is 80 mA for 3,200 mAh, 50 mA for 2,000 or 20 mA for 800. More than that wears the batteries out sooner.

**How long it lasts.** I estimate 15 to 45 mAh a day. The range is wide because we have no figure for what the board draws asleep: I allowed 0.2 to 1 mA. Measure yours with a multimeter in series with the batteries. Weak WiFi adds to it.

| Batteries | Lasts without sun |
|---|---|
| Three 3,200 mAh AA | 6 weeks to 4 months |
| Three 2,000 mAh AA | 1 to 3 months |
| Three 600 mAh AAA | 10 days to 1 month |
| Three 300 mAh, as in some lights | 5 days to 2 weeks |

To keep up, each cell needs to put in about 25 to 70 mAh a day. A 20 mA cell gives about 80 mAh on a day with 4 hours of full sun, but only about 20 mAh in dull winter weather. So small cells may not keep up in winter, but full 3,200 mAh AAs can cover much of it. Swap in a charged set when you get the low battery alert.

**Other batteries**

- **Best for winter: one protected lithium cell** (2,000 mAh, `BATTERY_TYPE` `LITHIUM`), with a proper charger that stops when full. Put the three solar cells in series → an [Adafruit bq24074 charger](https://learn.adafruit.com/adafruit-bq24074-universal-usb-dc-solar-charger-breakout) (5 to 10 V in) → its LOAD + to 5V. Measure the three first: they must stay under 10 V. Don't use a plain TP4056 board, because three cells can go above what it takes.
- **No solar: three alkaline AAs** in a holder to 5V and GND (`ALKALINE_3`). About 1 to 3 months, then replace them. **Never connect solar cells to alkalines.** They can leak or burst.

**Cold and heat:** neither NiMH nor lithium should be charged below 0°C, and nothing in these wirings stops that. Cover the solar cells in freezing weather. Keep the box out of direct sun.

### Option 4: soil-powered probe

It does the same job as option 3, on far less power. A small timer board cuts its power completely between reports. It then sends each reading straight to the watering timer by radio (ESP-NOW), without joining the WiFi. Set `OPTION` to 4.

**Can soil run it? Only just, by calculation, and nobody has built this one yet.** These are the numbers:

| | Amount |
|---|---|
| One report, estimated | 0.2 to 0.6 joules |
| One small zinc and graphite soil cell, [measured by researchers](https://patpannuto.com/pubs/josephson2020farmingelectrons.pdf) | About 0.03 mW outdoors, 0.05 to 0.1 mW in the lab |
| Six of those, after harvester losses | One report every 8 to 85 minutes |
| Cells for one report every 40 minutes, at worst | About 12 |

- **The timer's limit stays at 50 minutes.** Old readings must not start watering. If the cells fall behind, that zone's moisture watering pauses until the next report.
- **Dry soil makes less power.** Cells in the bed itself can fade just when it needs water. With no reading, moisture watering stays off, and the bed gets drier still. Put the cells in separate pots that you keep damp.
- **Twenty probes would need 120 to 240 soil cells.** For a whole garden, the battery build below is the practical one.

**Battery build: the same probe on three AAs, with no soil and no sun.** It should use about 1 to 4 mAh a day, so 3,200 mAh lasts a year or more. By then the batteries' own self-discharge matters more than the probe. Choose low self-discharge NiMH. Test this one first: it proves the radio and timer before you build any soil cells.

#### Wiring the battery build

You need an [Adafruit TPL5110 timer board](https://learn.adafruit.com/adafruit-tpl5110-power-timer-breakout) as well as the S3 Mini and the soil sensor. Set `BATTERY_TYPE` to `NIMH_3`, or `ALKALINE_3` for throwaway ones.

1. **Power in:** three AAs in a row → TPL5110 VDD and GND.
2. **Power out:** TPL5110 DRV → the S3 Mini's **5V**. GND → GND.
3. **Done signal:** TPL5110 DONE → GPIO 10.
4. **Capacitor:** 470 µF, 10 V, from TPL5110 VDD to GND. Its − stripe goes to GND.
5. **Battery reading:** the S3 Mini's 5V → 100k → GPIO 2 → 100k → GND, with a 100 nF capacitor from GPIO 2 to GND.
6. **Soil sensor:** VCC → GPIO 4, AOUT → GPIO 1, GND → GND, and a 1 megohm resistor from GPIO 1 to GND.
7. **Time between reports:** cut the small trace on the back of the TPL5110 board that connects its dial. Then fit a resistor from DELAY to GND: about 77.6k for 20 minutes, or 104.7k for 40.

#### Extra parts for soil power

Build this only once the battery build works. It replaces the three AAs. Set `BATTERY_TYPE` to `CAPACITOR`.

| Part | Job |
|---|---|
| 6 to 12 soil cells: zinc sheet and a graphite rod, not touching, in damp soil | Each gives under 1 V |
| BQ25570 harvester board | Collects from as little as 0.1 V once started |
| Two 2.7 V, 3 F or larger supercapacitors in a row | Stores enough for the WiFi radio's short bursts |
| Load switch that turns on with a high signal, such as a TPS22918 | Keeps the power off until there is enough stored |

- **Cells:** one per pot, with every pot separate from the ground and from the others. Join two pots in a row, graphite of one to zinc of the next, for more voltage. Then join the pairs side by side, + to + and − to −. Graphite is the + end. This only works in separate pots, because cells that share soil short each other out.
- **Harvester:** cells → its input, supercapacitors → its battery terminals. It must stop charging at 4.2 V, signal "battery OK" above about 3.7 V and drop it at about 3.4 V, and hold its input at 50% of the open voltage. Boards come set differently, and changing one can mean swapping tiny resistors. Check before you buy.
- **Load switch:** in from the supercapacitors, out to TPL5110 VDD, and its ON pin from the harvester's "battery OK". Without it, a flat probe can keep trying to start and never recover.
- **Supercapacitors:** use the round can type, not the 5.5 V coin type. Coin types usually can't supply the radio's bursts.
- **Fill the supercapacitors first,** from three AA NiMH for a few minutes, through a 10 ohm resistor. The harvester needs about 0.6 V to start from empty, and working soil cells may not reach that.
- Cut the LED trace on the TPL5110 board too. Adafruit measured 20 µA for the board, which would be a big share of what soil makes.
- **Keep zinc and copper out of soil that grows food.** The zinc is slowly used up and stays in the soil, up to about 1 gram a year for each cell.

#### Setting up option 4

It needs only `LANDMARK_NUMBER`, `PROBE_KEY` and `TIMER_RADIO`. No WiFi name or password goes on the board.

1. The timer needs the update that hears these probes. On its page, open a zone's settings. `TIMER_RADIO` is shown under **Moisture probe**.
2. **Disconnect the wire to the 5V pad before you plug in USB.** Otherwise USB pushes power back into the batteries or supercapacitors.
3. Upload, then press reset. On USB it reports every 5 seconds for 10 minutes. Choose it on the timer's page and calibrate it dry and wet.
4. Unplug USB, connect the 5V wire and press the button on the TPL5110 board.

- **It must reach the timer itself.** These reports don't pass through extenders.
- If your router changes channel, it finds the timer again on the second or third wake.
- If it keeps reporting every 5 seconds without USB, the DONE wire isn't working and it will run flat.
- It sends no phone alerts. Its battery level is on the timer's page.
- Reports are signed with `PROBE_KEY` and numbered, so they can't be faked or replayed while the timer is running. If you erase a board's flash, restart the timer.

#### What about burying a potato battery?

A zinc piece and a copper piece pushed into a potato make about 0.8 V. The energy comes from the zinc being used up. The potato, like damp soil, only sits between the metals.

- **Boil it first:** in [this study](https://tau.ac.il/~agolberg/pdf/2010_3.pdf), boiled potatoes gave up to about ten times the power of raw ones.
- **It won't last.** A buried potato rots, so expect to replace it. A plain soil pot only needs water and, in the end, new zinc.
- **Never eat a potato that has held the metals,** and keep them out of soil that grows food.
- **A fair test:** use two pots of the same soil, not touching the ground or each other. Put the same size zinc and copper, the same distance apart, in each. In one pot, push the metals into a boiled potato and bury it. Connect a 1,000 ohm resistor across each pair, and write down the voltage once a day for 4 weeks. Power in mW is volts × volts, so 0.3 V is 0.09 mW. The one with more power at the end wins, not the one that starts best.

### Printed case for options 3 and 4

`esp32-s3-mini/enclosure` has a [3D-printed case](esp32-s3-mini/enclosure/README.md): one box and stake for both, with a solar lid for option 3 and a plain lid for option 4. Measure your parts before you print.

### Mixing options in one garden

The timer keeps every Landmark in one list, so all four options work side by side. Give each its own number, from 1 to 40. Any board that extends WiFi, including `Pip_Extender`, must be 1 to 15. For now, each zone uses one Landmark.

### Setting it up

For options 1 to 3. Option 4 has [its own steps](#setting-up-option-4).

1. In the timer's `config.h`, set `PROBE_KEY` to 16 or more random letters and numbers, and upload it to the timer.
2. In `Pip_Landmark_S3.ino`, fill in your WiFi, the same `PROBE_KEY`, and the timer's number address. Reserve that address in your router so it doesn't change.
3. For phone alerts, set `ALERT_URL` to `https://ntfy.sh/` and a long, random topic, and subscribe to it in the ntfy app.
4. Give every board its own `LANDMARK_NUMBER`, as in [Mixing options](#mixing-options-in-one-garden). Boards running `Pip_Extender` count too.
5. In the Arduino IDE, choose Waveshare ESP32-S3-Zero and **Partition Scheme: Minimal SPIFFS**, upload, then press reset. For the next 10 minutes, it reports every 5 seconds. Option 3 has to be calibrated in that time.
6. On the timer's page, open the zone's settings, choose that Landmark as its moisture probe, and save. Then calibrate it dry and wet.
7. For the dry soil alert, copy the dry and wet readings from the timer's page into `SOIL_DRY_MV` and `SOIL_WET_MV`, and upload again.

**Before you trust it,** run one beside a wired probe for a few days. Connect the watering timer to your home WiFi, not to the outdoor network: the Landmarks can't reach it there.

## The shared 20-minute schedule on soil power

This part is for the Pico W only. On soil power, every Pip-Landmark wakes at the same moment, at 0, 20 and 40 minutes past the hour. Each one sends a Bluetooth burst for about 3 seconds, then switches fully off.

**The soil pots can't run the WiFi extender.** By estimate, six pots make 0.6 to 3 mW. Twenty minutes of extender would use at least 50 times what they make in a 40-minute on/off cycle. So the extenders run on solar, where they stay on together all the time instead of cycling. If your pots can't keep up with 20 minutes, set `WAKE_MINUTES` to 60 on every board.

A DS3231 clock keeps the time, using its own coin cell while the Pico W is off:

| Extra part, one per soil-powered Pico W | Connects to |
|---|---|
| DS3231 clock board with a coin cell | 3V3, GND, GP4 (SDA), GP5 (SCL) |
| P-channel logic-level MOSFET | Source to the soil 3.3 V output, drain to the switch's soil side |
| 1 megohm resistor | From the MOSFET gate to its source |
| Wire | From the clock's INT/SQW pin to the MOSFET gate |

- The clock board must **not** have its own pull-up resistor on INT/SQW, because that would hold the power on. Many cheap boards have one.
- Many cheap boards also try to charge the coin cell. Don't use a normal CR2032 in one that does.
- **Set the clock first.** Run the Pico W once on USB with your WiFi settings and a battery above 60%, until it prints "Clock set". It then corrects itself from the internet every day it has WiFi.
- **How closely they match:** within about a second or two after being set. The DS3231 is rated to drift up to 2 parts per million (3.5 in frost), or about 5 to 9 seconds a month. After six months on soil without WiFi, two boards could be up to about 2 minutes apart.

## Pins

| Part | Pico W | Uno R4 WiFi |
|---|---|---|
| INA219 SDA / SCL | GP4 / GP5 | SDA / SCL |
| DS3231 clock SDA / SCL (soil power only) | GP4 / GP5 | not used |
| Solar LED, with 330 ohm resistor | GP12 | D5 |
| Motion sensor (PIR) | GP16 (3.3 V max) | D2 |
| Mode button, other side to ground | GP14 | D3 |
| ESP32 load switch | GP13 | D4 |
| Battery, through a 100k / 100k divider | GP27 | A0 |
| Soil moisture sensor | GP26 | A1 |

Solar wiring: panel + → switch → INA219 VIN+ → VIN- → charger +.

## Setting it up

1. Fill in the settings at the top of the file: your WiFi name, your WiFi password, and a long, random alert topic.
2. Subscribe to the same topic in the [ntfy](https://ntfy.sh) app. Anyone who knows the topic can read the alerts.
3. **Pico W:** install MicroPython and its `requests` package, then copy `main.py` to the board.
4. **Uno R4 WiFi:** install the Arduino UNO R4 Boards package and the ArduinoBLE and Adafruit INA219 libraries, then upload the sketch.
5. **Extender ESP32:** install the esp32 by Espressif boards package, fill in the settings, choose ESP32 Dev Module, and upload.
6. Start on USB with just the motion sensor and LED before adding batteries or solar.

**Never upload your filled-in copies.** They hold your WiFi password and alert topic.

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
