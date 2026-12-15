#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);   // 地址用你刚才验证过能显示的 0x27

#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define LIGHT_PIN 5
#define SOIL_PIN 6
#define SMOKE_PIN 7
#define PIR_PIN 8
#define BUZZER_PIN 9
#define LED_R 10
#define LED_Y 11
#define LED_G 12
#define FAN_PIN 13

const char* ssid = "gaozhiyin";
const char* password = "ifnf4684";
const char* mqtt_server = "10.105.184.109";

WiFiClient espClient;
PubSubClient client(espClient);
int page = 0;   // 当前显示第几屏

void setup_wifi() {
  Serial.print("Connecting WiFi: ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected! IP: " + WiFi.localIP().toString());
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting MQTT...");
    if (client.connect("ESP32S3_Client")) {
      Serial.println(" MQTT connected!");
    } else {
      Serial.print(" failed, retry in 5s (rc=");
      Serial.print(client.state());
      Serial.println(")");
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(9600);
  dht.begin();
  pinMode(PIR_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_R, OUTPUT);
  pinMode(LED_Y, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);

  Wire.begin(14, 15);     // SDA=GPIO14, SCL=GPIO15 —— 和你刚测通的一样
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("System Starting");
  delay(1000);
  lcd.clear();

  setup_wifi();
  client.setServer(mqtt_server, 1883);
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  float h = dht.readHumidity();
  float t = dht.readTemperature();
  int light = analogRead(LIGHT_PIN);
  int soil  = analogRead(SOIL_PIN);
  int smoke = analogRead(SMOKE_PIN);
  int pir   = digitalRead(PIR_PIN);

  // 板块A：声光报警
  if (t > 30.0) {
    digitalWrite(LED_R, HIGH); digitalWrite(LED_Y, LOW);  digitalWrite(LED_G, LOW);
    digitalWrite(BUZZER_PIN, HIGH);
  } else if (t > 25.0) {
    digitalWrite(LED_R, LOW);  digitalWrite(LED_Y, HIGH); digitalWrite(LED_G, LOW);
    digitalWrite(BUZZER_PIN, LOW);
  } else {
    digitalWrite(LED_R, LOW);  digitalWrite(LED_Y, LOW);  digitalWrite(LED_G, HIGH);
    digitalWrite(BUZZER_PIN, LOW);
  }

  // 板块B：自动执行 —— 温度>30自动开"风扇"(LED)
  if (t > 30.0) digitalWrite(FAN_PIN, HIGH);
  else          digitalWrite(FAN_PIN, LOW);

  // 板块C：LCD 三屏轮播显示 6 路数据
  lcd.clear();
  if (page == 0) {
    lcd.setCursor(0, 0); lcd.print("Temp:");  lcd.print(t, 1); lcd.print(" C");
    lcd.setCursor(0, 1); lcd.print("Humi:");  lcd.print(h, 1); lcd.print(" %");
    page = 1;
  } else if (page == 1) {
    lcd.setCursor(0, 0); lcd.print("Light:"); lcd.print(light);
    lcd.setCursor(0, 1); lcd.print("Soil:");  lcd.print(soil);
    page = 2;
  } else {
    lcd.setCursor(0, 0); lcd.print("Smoke:"); lcd.print(smoke);
    lcd.setCursor(0, 1); lcd.print("PIR:");   lcd.print(pir ? "Detected" : "None");
    page = 0;
  }

  Serial.printf("T=%.1f H=%.1f Light=%d Soil=%d Smoke=%d PIR=%d\n", t, h, light, soil, smoke, pir);

  client.publish("sensor/temp",  String(t).c_str());
  client.publish("sensor/humi",  String(h).c_str());
  client.publish("sensor/light", String(light).c_str());
  client.publish("sensor/soil",  String(soil).c_str());
  client.publish("sensor/smoke", String(smoke).c_str());
  client.publish("sensor/pir",   String(pir).c_str());

  delay(3000);   // 每3秒换一屏
}
