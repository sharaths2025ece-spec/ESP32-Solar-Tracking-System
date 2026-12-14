# ThingSpeak setup

1. Create a free account at thingspeak.com.
2. Go to **Channels > My Channels > New Channel**.
3. Name it **ESP32 Solar Tracker Monitor** and enable six fields:

| Field | Name |
|---|---|
| 1 | Panel current (mA) |
| 2 | Battery voltage (V) |
| 3 | Servo angle |
| 4 | Left LDR |
| 5 | Right LDR |
| 6 | Balance error |

4. Save the channel and open the **API Keys** tab. Copy the **Write API Key**.
5. In the sketch, set `WIFI_SSID`, `WIFI_PASS` and `TS_API_KEY`. Use a 2.4 GHz network.
6. Upload the sketch and open the Serial Monitor at 115200 baud. You should see `ThingSpeak HTTP 200` about every 20 seconds.

## Chart titles and labels

| Field | Title | Y-axis label |
|---|---|---|
| 1 | Solar Panel Current | Current (mA) |
| 2 | Battery Voltage | Voltage (V) |
| 3 | Servo Angle (Panel Position) | Angle (degrees) |
| 4 | Left LDR Reading | Sensor value (higher = darker) |
| 5 | Right LDR Reading | Sensor value (higher = darker) |
| 6 | Light Balance Error | Left minus right (0 = centred) |

Set **Results** to 100 and **Average** to 5 minutes for smooth daily curves. Add gauges for battery voltage (6 to 8.4 V) and servo angle (10 to 170 degrees).

## HTTP codes

| Code | Meaning |
|---|---|
| 200 | Upload worked |
| 400 | Wrong API key |
| -1 | No internet on the Wi-Fi network |

Keep your Write API Key private. If it is ever exposed, use **Generate New Write API Key** in the channel.
