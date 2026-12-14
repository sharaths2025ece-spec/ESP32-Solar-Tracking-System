# Wiring

Each row is one wire: **from -> to**. The ESP32 sits on a 38-pin expansion board where every GPIO has three pins: **S** (signal, yellow), **V** (power, red) and **G** (ground, black). The voltage jumper on the board is set to **3.3 V**, so every red V pin is 3.3 V.

## Power

| From | To |
|---|---|
| Battery pack + (2 cells in series, about 7.4 V) | LM2596 IN+ |
| Battery pack - | LM2596 IN- |
| LM2596 OUT+ (set to **5.0 V** first) | ESP32 5 V input (the "5V" row, S pin) |
| LM2596 OUT+ | Servo red wire |
| LM2596 OUT+ | Capacitor long leg (+) |
| LM2596 OUT- | Expansion board G pin, servo brown/black wire, capacitor striped leg (-) |

Set the LM2596 to exactly 5.0 V with a multimeter, with nothing connected to its output, before connecting the ESP32 and servo.

Do not connect USB and the battery 5 V supply to the ESP32 at the same time.

## I2C devices (INA219 and DS3231)

| From | To |
|---|---|
| INA219 VCC and DS3231 VCC | 3.3 V (red V pin) |
| INA219 GND and DS3231 GND | G pin |
| INA219 SDA and DS3231 SDA | GPIO21 (P21, S pin) |
| INA219 SCL and DS3231 SCL | GPIO22 (P22, S pin) |

Both modules share the same two data wires. Expected I2C addresses: INA219 0x40, DS3231 0x68.

## LDR sensor modules (4-pin)

| From | To |
|---|---|
| Left module VCC | 3.3 V (P34, V pin) |
| Left module GND | P34, G pin |
| Left module AO | GPIO34 (P34, S pin) |
| Right module VCC | 3.3 V (P35, V pin) |
| Right module GND | P35, G pin |
| Right module AO | GPIO35 (P35, S pin) |
| Both modules DO | Not connected |

Mount the two modules on the panel face with a small divider wall between them.

## Servo (MG995)

| Servo wire | To |
|---|---|
| Signal (orange/yellow) | GPIO18 (P18, S pin) |
| Red | LM2596 OUT+ (5 V) |
| Brown/black | Common ground |

## Battery voltage divider

| From | To |
|---|---|
| Battery pack + (LM2596 IN+) | 20 k resistor |
| 20 k resistor | GPIO32 and one end of the 10 k resistor |
| 10 k resistor other end | GND |

The divider scales about 8.4 V down to about 2.8 V, which is safe for the ESP32 pin. Calibrate the reading with the `B` serial command.

## Common ground

The ESP32, LM2596, servo, capacitor, INA219, DS3231, LDR modules and the divider must all share one ground.
