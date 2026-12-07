#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// SunFounder 2004 I2C modules usually use 0x27 (try 0x3F if blank)
LiquidCrystal_I2C lcd(0x27, 20, 4);

void setup() {
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("Tinaco Monitor Ready");
  lcd.setCursor(0, 1);
  lcd.print("ESP32 + 20x4 I2C LCD");
}

void loop() {}