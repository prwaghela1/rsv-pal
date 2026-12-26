# RSV-Pal

A handheld reader that shows text one word at a time at one fixed point, so your eyes don't have to scan crowded lines. It is meant for people who find normal reading tiring.

![RSV-Pal showing a story](images/reading.gif)

**Mechatronics course project (ME 522), team of 4.** Stevens Institute of Technology, fall 2026.

## What it does

- Shows words at 100 to 600 words per minute, with one red letter where your eye should rest
- Menus for a library, settings and resuming a book, all worked with one knob
- Saves your reading position, even with the power off
- Dims the colors to match the light in the room
- Tilts the screen with a small servo

## What I did

I wrote all of the firmware and connected the screen, knob, light sensor and servo. My teammates designed the case and did the rest of the project.

![Prototype](images/prototype.jpg)

## Problems I fixed

| Problem | Cause | Fix |
| --- | --- | --- |
| Screen flickered and showed broken text | The PWM signal that dimmed the backlight | Left the backlight fully on and dimmed the colors in software |
| Knob counted some steps twice | Noisy encoder signal | Rewrote the decoder as a state machine |
| Servo jittered | Noisy readings from the tilt knob | Median filter |

## Hardware

Arduino UNO R4 WiFi, ST7735S color screen, KY-040 rotary encoder, light sensor, potentiometer, 9 g servo, small buzzer and 4 AA batteries.

![Wiring diagram](images/wiring.png)

## How the software works

<img src="images/software.png" width="640" alt="Software flowchart">

## Build it

1. Install the `Adafruit GFX` and `Adafruit ST7735` libraries in the Arduino IDE.
2. Open `RSV_Pal/RSV_Pal.ino`.
3. Select **Arduino UNO R4 WiFi** and upload.
