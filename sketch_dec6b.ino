#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x3F, 16, 2);   // 0x27 是常见地址

void setup() {
  Wire.begin(14, 15);      // SDA=GPIO14, SCL=GPIO15
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Hello World!");
  lcd.setCursor(0, 1);
  lcd.print("LCD OK");
}

void loop() {}
