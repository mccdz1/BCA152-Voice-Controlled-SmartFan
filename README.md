# BCA152 Project 3 · Voice-Controlled Smart Fan

One ESP32 selects **Stop, Low, Normal or High**. Use the four buttons locally or send a percentage through Alexa and Sinric Pro. Start with the software simulator. Later, use three LEDs to show which speed the controller selects.

[Printable parts list, pinouts and wiring diagrams (PDF)](docs/wiring.pdf) · [VS Code workspace](Project%203%20-%20Smart%20Fan.code-workspace) · [GPIO definitions](include/fan_pins.h)

> **Low-voltage demo only.** Leave all relay contacts (COM, NO, NC) empty. Keep mains wiring and AC fans off the breadboard. The software delay cannot detect a stuck relay or make a motor circuit safe.

## Try it without hardware

1. Open `Project 3 - Smart Fan.code-workspace` in VS Code.
2. Choose **Terminal → Run Task → Project 3 - Simulate fan (no board)**.
3. Enter `low`, `50`, `high` and `off`, pressing Return after each. Expect K1, K2, K3, then all off. Type `q` to quit.
4. Run **Project 3 - Run controller tests** to check the speed ranges, button handling, Stop, switching delay and timer rollover.

The simulator and tests share [the controller](include/fan_control.h) with the ESP32. They need a POSIX shell and a C++11 compiler, available with the macOS Command Line Tools. They run locally without a board or account.

```sh
sh tools/run.sh simulate
sh tools/run.sh test
```

## Choose one board

The default **wroom** build uses a 4 MB ESP32-WROOM-32 DevKit with GPIO16 and GPIO17 available. It has enough pins for the entire project. The **s3** build supports an ESP32-S3-DevKitC-1 N16R8. Both use the same three outputs.

| Button | Requested level | Result | WROOM GPIO | S3 GPIO | Other switch terminal |
| --- | --- | --- | ---: | ---: | --- |
| Stop | 0% | All off | 32 | 4 | GND |
| Low | 1–33% | K1 at 33% | 33 | 5 | GND |
| Normal | 34–66% | K2 at 66% | 25 | 6 | GND |
| High | 67–100% | K3 at 100% | 26 | 7 | GND |

| Output | GPIO on either board | First test | Later relay test |
| --- | ---: | --- | --- |
| K1 Low | 16 | LED 1 | Q1 → IN1 |
| K2 Normal | 17 | LED 2 | Q2 → IN2 |
| K3 High | 21 | LED 3 | Q3 → IN3 |

Use the printed GPIO labels. WROOM **VN is GPIO39**, an input. Leave VN and VIN unused. The WROOM wiring assumes GPIO16 and GPIO17 are free, which excludes WROVER boards that reserve them for PSRAM. See Espressif's [ESP32-DevKitC guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html) and [S3-DevKitC-1 guide](https://docs.espressif.com/projects/esp-idf/en/v4.4.3/esp32s3/hw-reference/esp32s3/user-guide-devkitc-1.html).

## Parts and first assembly

| Stage | Materials |
| --- | --- |
| Base | 1 development board from the table, 1 USB data cable, 1 full-size 830-point breadboard, 4 normally open momentary buttons, about 30 male-to-male and male-to-female jumpers |
| LED check | 3 LEDs and 3 × 330 Ω resistors, one per LED |
| Relay check in place of LEDs | 1 four-channel, 5 V, active-low optocoupled relay module that releases with an open input, 1 regulated 5 V 1 A supply with breakout, 3 × 2N3904 NPN transistors, 3 × 680 Ω and 3 × 10 kΩ resistors. Use ¼ W resistors. |
| Optional voice control | 2.4 GHz Wi-Fi, Sinric Pro account, Alexa app or Echo. The phone or Echo handles speech. |

**Disconnect power before changing wires.** Place each button across the breadboard gap. Use two contacts that connect only when pressed. Wire one to the button GPIO and one to GND. The firmware enables internal pull-ups.

**LED check.** Leave the relay module disconnected. Wire each output GPIO through its own 330 Ω resistor to an LED anode (+). Connect each cathode (−) to GND. Power the ESP32 over USB. Verify all LEDs start off and each speed lights only its own LED. Stop or pressing two buttons together should extinguish all LEDs. Release all buttons before trying again. The controller waits 250 ms with all outputs off between different speeds.

**Relay check.** With both supplies off, replace each LED circuit with the driver on page 2 of the PDF. Wire the GPIO through 680 Ω to the transistor base. Add 10 kΩ from base to ground. The emitter goes to shared GND and the collector goes to the matching IN pin. For the [onsemi TO-92 2N3904](https://www.onsemi.com/pdf/datasheet/2n3904-d.pdf), pin 1 is emitter, 2 base and 3 collector. Check the orientation of the actual part.

Power the ESP32 via USB. Feed external regulated +5 V to relay VCC only. Join supply negative, relay GND and ESP32 GND. Leave the positive rails separate and keep 5 V off every GPIO. Use a VCC/JD-VCC jumper only when the module supports single-supply operation. The transistor pulls the corresponding relay input LOW when its GPIO is HIGH. Leave IN4 unused. Check the [relay module schematic](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/5773/TS0011%20DATASHEET.pdf) against the actual board before use.

With all contacts empty, verify that startup and Stop leave every relay released. Check that each speed activates only its matching channel. Disconnect power if any other channel activates.

## Compile in VS Code

Install the PlatformIO IDE extension. Use **Terminal → Run Build Task** for WROOM, or **Terminal → Run Task → Project 3 - Build S3** for the S3. These tasks only build. In a PlatformIO shell, run the command for your board.

```sh
pio run -e wroom
pio run -e s3
```

When ready for hardware, select the matching environment in PlatformIO before uploading. The serial monitor uses 115200 baud. It reports commanded speed and output selection every five seconds and on changes. It cannot sense physical relay movement.

**Existing S3 builds.** The old `esp32-s3-devkitc-1` environment retains the original active-low GPIO16/17/18 outputs and GPIO15 enable. Disconnect the original relay harness before changing firmware. Use only `wroom` or `s3` for the LED and transistor circuits above. Their output polarity differs from the original.

## Add voice control later

1. Verify local buttons and LEDs first. The blank settings template keeps Wi-Fi off.
2. In Sinric Pro, set up **Smart Fan** with Power and Power Level support. The firmware uses [SinricProFan](https://github.com/sinricpro/esp8266-esp32-sdk/blob/master/src/SinricProFan.h).
3. Copy `include/secrets.example.h` to `include/secrets.h`. Fill in all five values locally with fresh Wi-Fi and Sinric Pro settings. Git ignores the private file. Keep the template blank.
4. Rebuild and upload the correct profile. Check for the Sinric Pro connection message in the serial monitor. Link the Sinric Pro skill in Alexa and discover Smart Fan.
5. Try “Alexa, set Smart Fan to 50 percent.” Only K2 should activate. Then say “Alexa, turn off Smart Fan.” All channels should release.

The simulator checks control logic. Physical outputs, network connectivity and voice commands require separate testing.

Based on the BCA152 Chapter 12 ESP32 smart fan exercise from Packt Publishing.
