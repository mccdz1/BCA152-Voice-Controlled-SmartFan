# Lab 3 · Voice-Controlled Smart Fan

Four buttons select Stop, Low, Normal or High on an ESP32-S3. Alexa can change the same setting through AWS Lambda and the fan’s AWS IoT Core shadow. The relay LEDs show which speed the board selected.

## Run the local version

Open [the VS Code workspace](Lab%203%20-%20Voice%20Controlled%20Smart%20Fan.code-workspace) with PlatformIO. Choose **Build Lab 3 (buttons only)** or use the PlatformIO terminal.

```sh
pio run
sh tests/run.sh
```

The first build downloads the ESP-IDF components. The checks use a C compiler and Python 3.11 or later on macOS or Linux. They run without a board or cloud account.

For a bench test, use the board’s USB-to-UART port and a 115200 baud monitor. The default `lab3_s3` build needs no credentials. The separate `lab3_s3_aws` build uses the [AWS and Alexa setup](aws/README.md).

## Breadboard

Use one ESP32-S3 DevKitC-1, four normally open push buttons, a 3.3 V to 5 V logic interface with output enable, a compatible active-low relay module with at least three channels, a suitable low-voltage supply, a breadboard and jumpers.

This project keeps the group’s S3 pin numbers. They differ from the ESP32 example in the handout. Each button connects its GPIO to GND when pressed. The inputs use internal pull-ups.

| Setting | Button GPIO | Relay path through the interface | Alexa request | Reported level |
| --- | --- | --- | --- | --- |
| Stop | 4 | All off | 0 | 0 |
| Low | 5 | GPIO 16 → IN1 | 1–33 | 33 |
| Normal | 6 | GPIO 17 → IN2 | 34–66 | 66 |
| High | 7 | GPIO 18 → IN3 | 67–100 | 100 |

GPIO 15 controls the interface’s active-high OE. Use a pull-down on OE and keep the relay inputs inactive while the interface is disabled. Check the [level converter](https://www.ti.com/product/TXS0108E) and relay board specifications for compatible input current and voltage. Use a common logic ground for a non-isolated interface. Keep 5 V off the ESP32 GPIOs.

**Use the relay indicators only.** Disconnect power before wiring and leave all relay load terminals empty. The firmware starts with all three outputs off and waits 250 ms before energizing a speed. Stop cancels the wait. Pressing two speed buttons together leaves the speed unchanged until release.

## Lab demo

1. Press High. Only K3 should light. Check for `reported.powerlevel` of 100 in the classic shadow.
2. Press Stop. All three indicators should turn off and the shadow should read 0.
3. In the Alexa simulator, say “Set Smart Fan to 50.” Only K2 should light. The desired and reported values should settle at 66.
4. Press Low, then ask for the fan’s state. The reported level should be 33.

Steps involving the shadow or simulator need the AWS build and linked accounts. A reported level records the board’s output selection. This prototype has no motor speed sensor.

Based on the BCA152 Lab 3 handout, *A Voice-Controlled Smart Fan*, pp. 407–438, and its [chapter reference](https://github.com/PacktPublishing/Internet-of-Things-with-ESP32/tree/main/ch12).
