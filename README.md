# tinaco-water-monitor
ESP32 prototype smart water tank (tinaco) monitor built for MATH 215 Unit 5. Uses an ultrasonic distance sensor and multivariable calculus—triple integrals in cylindrical coordinates—to calculate real-time water volume, fill percentage, total water weight, and center of mass height as the tank fills and drains.

## Parts & Materials Status

### Already Have
* **Electronics**
  - [x] ESP32 board + USB data cable
  - [x] Ultrasonic sensor (HC-SR04 or JSN-SR04T)
  - [x] 1 kΩ and 2 kΩ resistors (or 10 kΩ and 20 kΩ) — voltage divider to step 5V ECHO down to 3.33V for ESP32 GPIO
  - [x] Breadboard and jumper wires
  - [x] I2C LCD or OLED display *(optional)*
* **Measurement & Validation Tools**
  - [x] Metric ruler or tape measure
  - [x] Measuring cup (mL) or kitchen scale

### Still Need
* **Tank & Mounting**
  - [ ] Straight-walled cylindrical plastic container (flat bottom, uniform radius)
  - [ ] 3D-printed sensor mount (centers and levels the ultrasonic sensor above the water)