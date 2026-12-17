#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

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

// LCD1602 I2C：SDA=GPIO14, SCL=GPIO15，地址 0x27
LiquidCrystal_I2C lcd(0x27, 16, 2);

const char* ssid = "gaozhiyin";
const char* password = "ifnf4684";        // 若改过热点密码，只改这一行
const char* mqtt_server = "broker.emqx.io";

WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastReport = 0;
unsigned long lastLcd    = 0;
unsigned long lastPage  = 0;
int page = 0;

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

void lcdShow(int p, float t, float h, int light, int soil, int smoke, int pir) {
  lcd.clear();
  if (p == 0) {
    lcd.setCursor(0, 0); lcd.print("Temp:");  lcd.print(t, 1); lcd.print(" C");
    lcd.setCursor(0, 1); lcd.print("Humi:");  lcd.print(h, 1); lcd.print(" %");
  } else if (p == 1) {
    lcd.setCursor(0, 0); lcd.print("Light:"); lcd.print(light);
    lcd.setCursor(0, 1); lcd.print("Soil:");  lcd.print(soil);
  } else {
    lcd.setCursor(0, 0); lcd.print("Smoke:"); lcd.print(smoke);
    lcd.setCursor(0, 1); lcd.print("PIR:");   lcd.print(pir ? "Detected" : "None");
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

  // LCD 初始化（放在连 WiFi 之前，方便判断卡在哪一步）
  Wire.begin(14, 15);              // SDA=GPIO14, SCL=GPIO15
  Wire.beginTransmission(0x27);
  int i2cErr = Wire.endTransmission();
  if (i2cErr == 0) Serial.println("LCD I2C OK @0x27");
  else             Serial.println("LCD I2C NOT FOUND! try 0x3F");
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("System Starting");
  lcd.setCursor(0, 1);
  lcd.print("LCD OK");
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

  // 声光报警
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

  // GPIO13 LED：25℃以下灭 / 25~30℃渐变 / >30℃快闪
  int duty;
  if (t <= 25)       duty = 0;
  else if (t < 30)   duty = map((int)t, 25, 30, 0, 255);
  else               duty = (millis() / 100) % 2 ? 255 : 0;
  analogWrite(FAN_PIN, duty);

  // LCD 三屏轮播（非阻塞：3 秒换屏，0.5 秒刷数值）
  if (millis() - lastPage >= 3000) {
    lastPage = millis();
    page = (page + 1) % 3;
    lcdShow(page, t, h, light, soil, smoke, pir);
    lastLcd = millis();
  }
  if (millis() - lastLcd >= 500) {
    lastLcd = millis();
    lcdShow(page, t, h, light, soil, smoke, pir);
  }

  // 每 3 秒上报一次（非阻塞，不卡快闪）
  if (millis() - lastReport >= 3000) {
    lastReport = millis();
    Serial.printf("T=%.1f H=%.1f Light=%d Soil=%d Smoke=%d PIR=%d duty=%d RSSI=%d\n",
                  t, h, light, soil, smoke, pir, duty, WiFi.RSSI());
    client.publish("gzy_envmon/temp",  String(t).c_str());
    client.publish("gzy_envmon/humi",  String(h).c_str());
    client.publish("gzy_envmon/light", String(light).c_str());
    client.publish("gzy_envmon/soil",  String(soil).c_str());
    client.publish("gzy_envmon/smoke", String(smoke).c_str());
    client.publish("gzy_envmon/pir",   String(pir).c_str());
    client.publish("gzy_envmon/rssi",  String(WiFi.RSSI()).c_str());
  }
}
