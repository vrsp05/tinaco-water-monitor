# Tinaco Water Monitor

## Overview

This ESP32-based water monitor was developed for **MATH 215, Unit 5:
Self-Directed Learning**. An HC-SR04 ultrasonic sensor measures the
distance to the water surface in a straight-walled glass jar. The firmware
uses cylindrical-coordinate equations to estimate water depth, volume,
fill percentage, mass, weight, and center-of-mass height.

The monitor displays measurements on a 20x4 I2C LCD and streams readings
over USB serial. A median filter reduces the effect of irregular sensor
echoes, while timeout handling reports sensor faults.

## Hardware & Wiring

### Setup

![Setup image 1: water monitor hardware](images/setup_image_1.jpeg)

![Setup image 2: water monitor hardware](images/setup_image_2.jpeg)

### Components

- ESP32 development board
- HC-SR04 ultrasonic distance sensor
- SunFounder 2004 20x4 I2C LCD
- Straight-walled glass jar, approximately 7.0 cm inner diameter
- Custom 3D-printed sensor cap, 62.6 mm inner diameter
- 1 kΩ and 2 kΩ resistors for the HC-SR04 echo voltage divider
- Jumper wires and a shared ground

The HC-SR04 `ECHO` pin outputs 5 V logic. The ESP32 uses 3.3 V logic, so
connect `ECHO` through a voltage divider: place a 1 kΩ resistor in series
from `ECHO` to GPIO 27, and connect a 2 kΩ resistor from GPIO 27 to ground.
Do not connect the 5 V echo signal directly to an ESP32 GPIO.

### Pin Connections

| Component | Pin | ESP32 connection |
|:--|:--|:--|
| HC-SR04 | `VCC` | 5 V |
| HC-SR04 | `GND` | `GND` |
| HC-SR04 | `TRIG` | GPIO 26 |
| HC-SR04 | `ECHO` | GPIO 27 through the voltage divider |
| I2C LCD | `VCC` | Supply voltage supported by the LCD module |
| I2C LCD | `GND` | `GND` |
| I2C LCD | `SDA` | GPIO 21 |
| I2C LCD | `SCL` | GPIO 22 |

Use a common ground for the ESP32, sensor, and LCD.

### Schematic

![Wiring schematic for the ESP32, HC-SR04, voltage divider, and I2C LCD](images/schematic.jpeg)

## The Multivariable Calculus Behind It

The tank is modeled as a cylinder with inner radius $R$ and water depth $h$.
The sensor is mounted above the water and measures the distance
$d_{\text{sensor}}$ from the sensor to the water surface.

### Water depth

$$
h = \operatorname{clamp}
\left(D_{\text{empty}} - d_{\text{sensor}},\,0,\,H_{\max}\right)
$$

Here, $D_{\text{empty}}$ is the sensor-to-bottom distance, and
$H_{\max}=D_{\text{empty}}-D_{\text{full}}$ is the calibrated usable height.
The clamp keeps the calculated water depth within the calibrated range.

### Volume

Using cylindrical coordinates, where $dV=r\,dz\,dr\,d\theta$:

$$
V(h)
= \int_0^{2\pi}\int_0^R\int_0^h r\,dz\,dr\,d\theta
= \pi R^2h
$$

With lengths in centimeters, the resulting volume is in cubic centimeters,
and $1\text{ cm}^3=1\text{ mL}$.

### Mass and weight

For water density $\rho_0=1.00\text{ g/cm}^3$:

$$
M(h)=\rho_0V(h)
$$

Converting mass to kilograms before multiplying by gravitational
acceleration gives weight in newtons:

$$
W(h)=\frac{M(h)}{1000}g,\qquad g=9.81\text{ m/s}^2
$$

### Center of mass and fill percentage

By symmetry, the horizontal center of mass is on the cylinder's central
axis. Its height above the bottom is:

$$
\bar{z}(h)
=\frac{1}{M(h)}
\int_0^{2\pi}\int_0^R\int_0^h \rho_0 z r\,dz\,dr\,d\theta
=\frac{h}{2}
$$

The displayed fill percentage scales the water depth to the calibrated
usable height:

$$
\text{Fill}\%=\frac{h}{H_{\max}}\times100\%
$$

### Calibration values

The current values in the main firmware are:

| Constant | Value | Meaning |
|:--|--:|:--|
| `R_INNER_CM` | 3.50 cm | Effective inner radius |
| `D_EMPTY_CM` | 11.10 cm | Sensor-to-bottom distance when empty |
| `D_FULL_CM` | 3.30 cm | Sensor-to-water distance at the full mark |
| `H_MAX_CM` | 7.80 cm | Usable calibrated height |

The ideal cylindrical capacity at the full mark is approximately
$\pi(3.50)^2(7.80)=300.18$ mL.

### Math documentation

The four detailed project documents are available in [`data/`](data/):

1. [Coordinate Setup & Volume $V(h)$](data/Math%20Documentation%20%28Part%201%20of%204%29%20-%20Coordinate%20Setup%20%26%20Volume%20V%28h%29.pdf)
2. [Mass & Weight](data/Math%20Documentation%20%28Part%202%20of%204%29%20-%20Mass%20%26%20Weight.pdf)
3. [Center of Mass Height $\bar{z}(h)$](data/Math%20Documentation%20%28Part%203%20of%204%29%20-%20Center%20of%20Mass%20Height%20z%CC%84%28h%29.pdf)
4. [Ready-to-Use Equations Reference](data/Math%20Documentation%20%28Part%204%20of%204%29%20-%20Ready-to-Use%20Equations%20Reference.pdf)

## Firmware Files

- [`tinaco_water_monitor.ino`](firmware/tinaco_water_monitor/tinaco_water_monitor.ino) — Main program. Filters sensor readings, calculates tank measurements, updates the LCD, and streams CSV-formatted readings over Serial at 115200 baud.
- [`LCD_test.ino`](firmware/LCD_test/LCD_test.ino) — Checks LCD and I2C communication.
- [`sensor_test.ino`](firmware/sensor_test/sensor_test.ino) — Checks HC-SR04 distance readings and prints them over Serial.

## Validation Results

Pour-test validation was performed in 50 mL increments from 0 to 300 mL
using a straight-walled glass jar (~7.0 cm ID) and a custom 3D-printed
slip-fit sensor cap (62.6 mm ID). The complete
[pour-test validation workbook](data/Pour-Test%20Validation%20%28MATH%20215%20Unit%205%29.xlsx)
is included in [`data/`](data/).

| Trial | $V_{\text{actual}}$ (mL) | $d_{\text{sensor}}$ (cm) | $h_{\text{calc}}$ (cm) | $V_{\text{calc}}$ (mL) | Fill (%) | Vol Error (mL) | % Error |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 0 | 0 | 10.20 | 0.90 | 34.64 | 11.54 | +34.64 | — |
| 1 | 50 | 9.50 | 1.60 | 61.58 | 20.51 | +11.58 | 23.15% |
| 2 | 100 | 8.60 | 2.50 | 96.21 | 32.05 | -3.79 | 3.79% |
| 3 | 150 | 7.20 | 3.90 | 150.09 | 50.00 | +0.09 | 0.06% |
| 4 | 200 | 5.90 | 5.20 | 200.12 | 66.67 | +0.12 | 0.06% |
| 5 | 250 | 4.70 | 6.40 | 246.30 | 82.05 | -3.70 | 1.48% |
| 6 | 300 | 3.30 | 7.80 | 300.18 | 100.00 | +0.18 | 0.06% |

- **Mean signed volume error (Trials 1–6):** +0.75 mL
- **Mean absolute percent error (Trials 1–6):** 4.77%
- **Straight-wall accuracy (150–300 mL):** 0.06% to 1.48% error
- **Low-volume behavior:** The positive offset at 0–50 mL is caused by the jar's curved glass base, which the cylindrical model does not represent.

## License

This project is distributed under the [MIT License](LICENSE).
