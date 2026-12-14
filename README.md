# ESP32 Single-Axis Solar Tracker with IoT Monitoring

A single-axis solar tracker built around an ESP32. Two LDR light-sensor modules tell the controller which side of the panel is darker, a servo turns the panel toward the light, and live data (panel current, battery voltage, servo angle, light levels) is uploaded to a ThingSpeak dashboard over Wi-Fi.

<!-- After you add your photos to the images/ folder, remove the comment markers around these lines:
![Finished project](images/project.jpg)
![ThingSpeak dashboard](images/dashboard.png)
-->

## Features

- **LDR-based tracking:** compares the left and right LDR modules and moves the panel 1 degree at a time toward the brighter side
- **Dead zone and calibration:** ignores small differences, and calibrates the left/right offset at start-up in even light
- **Slow, low-current servo moves:** 30 ms per degree to avoid current spikes on the supply
- **Dark hold:** stops moving when both sensors read very dark
- **Battery monitor:** reads the pack voltage through a divider, parks the panel flat below 6.8 V and resumes above 7.2 V
- **Panel current:** reads the INA219 shunt register (approximate current, see limitations)
- **Real-time clock:** DS3231 time printed in the log
- **IoT upload:** sends six values to ThingSpeak every 20 seconds
- **Saved settings:** turning direction and battery calibration survive a restart
- **Serial commands** for calibration, direction flip, park, resume, clock set and battery calibration

## Hardware

| Part | Notes |
|---|---|
| ESP32 38-pin WROOM-32 dev board | On a 38-pin expansion board (S / V / G pin rows) |
| MG995 servo | Turns the panel, powered from the 5 V rail |
| 2 x LDR sensor modules (4-pin) | Analog output (AO) used, DO left unconnected |
| INA219 module | Current sensing over I2C |
| DS3231 RTC module | Real-time clock over I2C |
| LM2596 buck converter | Steps the battery pack down to 5.0 V |
| 2-cell battery pack (about 7.4 V) | Two holders in series |
| Solar panel | Mounted on the servo-driven axle |
| Capacitor (470 to 1000 uF, 16 V) | Across the 5 V rail near the servo |
| Resistors | 20 k and 10 k for the battery voltage divider |

## Wiring summary

| From | To |
|---|---|
| Left LDR module AO | GPIO34 |
| Right LDR module AO | GPIO35 |
| Servo signal | GPIO18 |
| INA219 and DS3231 SDA | GPIO21 |
| INA219 and DS3231 SCL | GPIO22 |
| Battery pack + | 20 k, then GPIO32, then 10 k to GND |
| LM2596 OUT (set to 5.0 V) | ESP32 5 V input, servo power, capacitor |
| All grounds | Joined together |

The expansion board's voltage jumper is set to 3.3 V, so the red V pins supply the LDR modules, INA219 and DS3231 at 3.3 V.

Full pin-by-pin wiring: [docs/wiring.md](docs/wiring.md)

## Software setup

1. Install **Arduino IDE 1.8.19**.
2. Add this URL in **File > Preferences > Additional Boards Manager URLs**:
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. Install **esp32 by Espressif Systems**, version **2.0.x**, in the Boards Manager. The sketch uses the 2.x PWM calls (`ledcSetup` and `ledcAttachPin`).
4. Select **Tools > Board > ESP32 Dev Module**.
5. No extra libraries are needed. The sketch uses only `Wire`, `Preferences`, `WiFi` and `HTTPClient`, which come with the ESP32 package.
6. Open `code/solar_tracker_full_iot/solar_tracker_full_iot.ino` and edit these three lines:
   ```cpp
   const char* WIFI_SSID  = "YourWiFiName";
   const char* WIFI_PASS  = "YourWiFiPassword";
   const char* TS_API_KEY = "YOUR_WRITE_API_KEY";
   ```
   Use a **2.4 GHz** network (a phone hotspot works). Never commit your real password or key.
7. Upload with the USB cable (hold **BOOT** if it shows "Connecting..."), then open the Serial Monitor at **115200 baud**.

## How it works

1. At start-up the sketch measures the left minus right difference in even light and stores it as an offset.
2. In the loop it reads both LDR modules (16 samples averaged). These modules read **higher when darker**.
3. It computes `error = (left - right) - offset`.
4. If the error is beyond the dead zone (300), the servo moves 1 degree to turn the panel toward the brighter side (the side with the lower reading). Otherwise it holds.
5. If both sensors read above the dark level, or the battery is low, it holds or parks at 90 degrees.
6. Every 20 seconds it uploads the readings to ThingSpeak.

## ThingSpeak dashboard

Create a channel with six fields in this order:

| Field | Name |
|---|---|
| 1 | Panel current (mA) |
| 2 | Battery voltage (V) |
| 3 | Servo angle |
| 4 | Left LDR |
| 5 | Right LDR |
| 6 | Balance error |

Setup steps: [docs/thingspeak-setup.md](docs/thingspeak-setup.md)

## Serial commands

Type a letter and press Enter in the Serial Monitor (115200 baud).

| Command | Action |
|---|---|
| `c` | Re-calibrate the left/right offset (do it in even light) |
| `f` | Flip the turning direction if the panel turns away from the light (saved) |
| `p` | Park the panel at 90 degrees and pause tracking |
| `t` | Resume tracking |
| `SYYYYMMDDhhmmss` | Set the DS3231 clock, for example `S20261209194322` |
| `B7.62` | Calibrate the battery reading to a multimeter value (saved) |

## Results

Add your own measurements here, for example:

- Photos or a short video of the panel following a torch or the sun
- A screenshot of the ThingSpeak dashboard
- A tracked-versus-fixed power comparison, if you test one

## Troubleshooting and lessons learned

- **ESP32 works on USB but not on battery:** a buck converter (LM2596) can only step voltage down, so a single 3.7 V cell cannot produce 5 V. A two-cell pack (about 7.4 V) feeding the LM2596, set to 5.0 V, fixed it.
- **Set the converter to 5.0 V before connecting the ESP32 or servo.** Adjustable modules often ship with a higher output.
- **`'ledcAttach' was not declared`:** the ESP32 board package is version 2.x. Use `ledcSetup` and `ledcAttachPin`, as in this sketch, or upgrade the package and the code together.
- **Never connect USB and the battery supply to the ESP32 at the same time.**
- **Power the LDR modules from 3.3 V only,** so their analog output stays within the ESP32's input range.

See the full story in [docs/build-log.md](docs/build-log.md).

## Limitations and future work

- The INA219 current is read from the raw shunt register, so it is approximate, not calibrated.
- The panel moves 1 degree per loop pass, and a ThingSpeak upload can pause it briefly.
- Ideas: remote control from a phone (MQTT or Blynk), alerts when power drops, offline data buffering, OTA updates, and a fixed-panel comparison to measure the real gain.

## License

MIT, see [LICENSE](LICENSE).
