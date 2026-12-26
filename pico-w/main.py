# Pip-Landmark for Raspberry Pi Pico W (MicroPython)
# Battery OK:  motion guard + WiFi alerts + ESP32 extender + Bluetooth
# Battery low: motion guard over Bluetooth only

import struct
import time

import bluetooth
import network
import requests
from machine import ADC, I2C, Pin

# ---------- Your settings ----------
WIFI_NAME = "your-wifi-name"
WIFI_PASSWORD = "your-wifi-password"
# Anyone who knows the topic can read the alerts, so make it long and random.
ALERT_URL = "https://ntfy.sh/change-me-to-something-long-and-random"

LOW_PERCENT = 50      # below this: Bluetooth only
RESUME_PERCENT = 60   # back above this: WiFi and extender return
ALERT_GAP_S = 60      # shortest time between two phone alerts
MOTION_HOLD_S = 30    # how long Bluetooth keeps showing "motion"
PIR_WARMUP_S = 60     # motion sensors give false alarms at power-up
SOLAR_ON_MA = 20      # solar counts as "producing" above this

# Raw soil sensor readings: measure yours in dry air and in water.
SOIL_DRY = 52000
SOIL_WET = 22000

# ---------- Pins ----------
pir = Pin(16, Pin.IN, Pin.PULL_DOWN)        # motion sensor output (3.3 V max)
button = Pin(14, Pin.IN, Pin.PULL_UP)       # forces Bluetooth-only on or off
timer_done = Pin(15, Pin.OUT, value=0)      # TPL5110 DONE, through 10k
extender = Pin(13, Pin.OUT, value=0)        # ESP32 load switch
soil_adc = ADC(26)
battery_adc = ADC(27)                       # battery through 100k / 100k divider

solar_led = Pin(12, Pin.OUT, value=0)       # LED through a 330 ohm resistor
i2c = I2C(0, sda=Pin(4), scl=Pin(5), freq=100000)  # INA219 solar sensor

# Approximate resting voltage to percent for a 3.7 V lithium-ion cell
CURVE = ((3.00, 0), (3.45, 10), (3.60, 20), (3.68, 30), (3.74, 40),
         (3.80, 50), (3.87, 60), (3.95, 70), (4.03, 80), (4.10, 90),
         (4.20, 100))

ble = bluetooth.BLE()
wlan = network.WLAN(network.STA_IF)
motion_seen = False


def on_motion(pin):
    global motion_seen
    motion_seen = True


def average(adc, samples=32):
    return sum(adc.read_u16() for _ in range(samples)) / samples


def battery_percent():
    volts = average(battery_adc) * 3.3 / 65535 * 2
    if volts <= CURVE[0][0]:
        return 0
    for (v1, p1), (v2, p2) in zip(CURVE, CURVE[1:]):
        if volts <= v2:
            return int(p1 + (p2 - p1) * (volts - v1) / (v2 - v1))
    return 100


def soil_percent():
    value = (SOIL_DRY - average(soil_adc)) * 100 / (SOIL_DRY - SOIL_WET)
    return int(max(0, min(100, value)))


def solar_ma():
    # INA219 shunt register: 10 uV per step across 0.1 ohm = 0.1 mA per step
    try:
        raw = struct.unpack(">h", i2c.readfrom_mem(0x40, 0x01, 2))[0]
        return max(0, raw / 10)
    except OSError:
        print("Solar sensor not found")
        return 0


def advertise(battery, soil, motion, solar):
    name = b"Pip-Landmark"
    # 0xFFFF is the "testing" company ID. Then: battery %, soil %,
    # motion 0/1, solar current in steps of 10 mA
    data = struct.pack("<HBBBB", 0xFFFF, battery, soil,
                       1 if motion else 0, min(255, int(solar / 10)))
    payload = (b"\x02\x01\x06"
               + bytes([len(name) + 1, 0x09]) + name
               + bytes([len(data) + 1, 0xFF]) + data)
    ble.gap_advertise(500000, adv_data=payload, connectable=False)


def send_alert(text):
    try:
        reply = requests.post(ALERT_URL, data=text, timeout=10)
        ok = 200 <= reply.status_code < 300
        reply.close()
        return ok
    except Exception as error:
        print("Alert failed:", error)
        return False


def seconds_since(moment):
    return time.ticks_diff(time.ticks_ms(), moment) // 1000


ble.active(True)
advertise(battery_percent(), soil_percent(), False, solar_ma())
time.sleep(3)

# On soil power, the timer cuts the power here. On solar, we carry on.
timer_done.on()
time.sleep_ms(100)
timer_done.off()
time.sleep(1)

started = time.ticks_ms()
pir.irq(trigger=Pin.IRQ_RISING, handler=on_motion)

full_power = False
bluetooth_only = False
alert_waiting = False
last_motion = None
last_alert = None
last_connect = None
last_advert = None
button_was_down = False

while True:
    down = button.value() == 0
    if down and not button_was_down:
        bluetooth_only = not bluetooth_only
        print("Bluetooth only:", bluetooth_only)
    button_was_down = down

    if motion_seen:
        motion_seen = False
        if seconds_since(started) > PIR_WARMUP_S:
            last_motion = time.ticks_ms()
            alert_waiting = True
            last_advert = None          # update Bluetooth straight away
    if last_motion is not None and seconds_since(last_motion) > MOTION_HOLD_S:
        last_motion = None

    if last_advert is None or seconds_since(last_advert) >= 5:
        battery = battery_percent()
        soil = soil_percent()
        solar = solar_ma()
        solar_led.value(solar >= SOLAR_ON_MA)

        if bluetooth_only or battery < LOW_PERCENT:
            wanted = False
        elif battery >= RESUME_PERCENT:
            wanted = True
        else:
            wanted = full_power         # 50-60%: stay as we are

        if wanted != full_power:
            full_power = wanted
            extender.value(full_power)
            if full_power:
                wlan.active(True)
                last_connect = None
            else:
                wlan.disconnect()
                alert_waiting = False
            print("WiFi and extender:", "on" if full_power else "off")

        advertise(battery, soil, last_motion is not None, solar)
        last_advert = time.ticks_ms()
        print("Battery", battery, "% soil", soil, "% motion",
              last_motion is not None, "solar", solar, "mA")

    if full_power:
        if not wlan.isconnected():
            if last_connect is None or seconds_since(last_connect) >= 30:
                wlan.connect(WIFI_NAME, WIFI_PASSWORD)
                last_connect = time.ticks_ms()
        elif alert_waiting and (last_alert is None
                                or seconds_since(last_alert) >= ALERT_GAP_S):
            if send_alert("Pip-Landmark: motion detected"):
                alert_waiting = False
            last_alert = time.ticks_ms()

    time.sleep_ms(50)
