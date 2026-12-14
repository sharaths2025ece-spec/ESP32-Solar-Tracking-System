# Build log

## Stage 1: Test each part alone
Checked the ESP32 with USB, then the I2C devices (INA219 at 0x40 and DS3231 at 0x68), the two LDR modules and the servo, one at a time.

## Stage 2: Tracking
Wrote the LDR comparison with a dead zone and a start-up calibration offset. The LDR modules read higher when darker, so the panel turns toward the side with the lower reading. A serial command (`f`) flips the direction if the mechanics are mounted the other way.

## Stage 3: Power
Problem: the ESP32 ran from the laptop's USB but not from the battery.
Cause: the LM2596 is a buck (step-down) converter, so it cannot make 5 V from a single cell of about 4 V.
Fix: use a two-cell pack in series (about 7.4 V) into the LM2596 and set its output to exactly 5.0 V before connecting the ESP32 and servo.

## Stage 4: Battery monitor
Added a 20 k / 10 k divider on GPIO32 so the sketch can park the panel below 6.8 V and resume above 7.2 V. A serial command (`B`) calibrates the reading against a multimeter.

## Stage 5: IoT
Added Wi-Fi and a ThingSpeak upload every 20 seconds, using a phone hotspot.
Problem: `'ledcAttach' was not declared in this scope`.
Cause: the installed ESP32 board package was version 2.x, which uses `ledcSetup` and `ledcAttachPin`.
Fix: switched the servo PWM calls to the 2.x functions.

## Next
Add photos and a dashboard screenshot, test the tracker in sunlight, and compare against a fixed panel.
