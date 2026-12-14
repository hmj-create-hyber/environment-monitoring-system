#include <DHT.h>

#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define LIGHT_PIN 5
#define SOIL_PIN 6
#define SMOKE_PIN 7
#define PIR_PIN 8

void setup() {
  Serial.begin(9600);
  dht.begin();
  pinMode(PIR_PIN, INPUT);
}

void loop() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  int light  = analogRead(LIGHT_PIN);
  int soil   = analogRead(SOIL_PIN);
  int smoke  = analogRead(SMOKE_PIN);
  int pir    = digitalRead(PIR_PIN);

  Serial.println("===== 环境数据 =====");
  Serial.print("温度: ");   Serial.print(t); Serial.println(" C");
  Serial.print("湿度: ");   Serial.print(h); Serial.println(" %");
  Serial.print("光照: ");   Serial.println(light);
  Serial.print("土壤湿度: "); Serial.println(soil);
  Serial.print("烟雾值: ");  Serial.println(smoke);
  Serial.print("人体: ");   Serial.println(pir ? "检测到人" : "无人");
  Serial.println();

  delay(3000);   // 每3秒打印全部6路
}
