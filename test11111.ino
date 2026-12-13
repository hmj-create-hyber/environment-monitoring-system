#include <DHT.h>

#define DHTPIN 4        // DHT11 数据脚接 GPIO4
#define DHTTYPE DHT11
#define LIGHT_PIN 5     // 光敏模块 AO 接 GPIO5

DHT dht(DHTPIN, DHTTYPE);

void setup() {
  Serial.begin(9600);
  dht.begin();
}

void loop() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  int light = analogRead(LIGHT_PIN);

  Serial.print("温度: ");
  Serial.print(t);
  Serial.print(" C  湿度: ");
  Serial.print(h);
  Serial.print(" %  光照: ");
  Serial.println(light);

  delay(2000);   // 每2秒打印一次
}
