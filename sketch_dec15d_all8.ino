#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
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
const char* mqtt_server = "broker.emqx.io";
WiFiClient espClient;
PubSubClient client(espClient);
unsigned long lastReport = 0;   // 上次上报时间（非阻塞定时用）
// ===== 连 WiFi（带自动重连）=====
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
// ===== 连 MQTT（带自动重连）=====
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
  // GPIO13 LED 亮度随温度变化
  int duty;
  if (t <= 25) {
    duty = 0;                                   // 25以下完全不亮
  } else if (t < 30) {
    duty = map((int)t, 25, 30, 0, 255);          // 25→30 逐渐变亮
  } else {
    duty = (millis() / 100) % 2 ? 255 : 0;       // 超过30：快闪
  }
  analogWrite(FAN_PIN, duty);
  // ===== 每 3 秒上报一次（非阻塞，不卡闪烁）=====
  if (millis() - lastReport >= 3000) {
    lastReport = millis();
    Serial.printf("T=%.1f H=%.1f Light=%d Soil=%d Smoke=%d PIR=%d duty=%d RSSI=%d\n", t, h, light, soil, smoke, pir, duty, WiFi.RSSI());
    client.publish("gzy_envmon/temp",  String(t).c_str());
    client.publish("gzy_envmon/humi",  String(h).c_str());
    client.publish("gzy_envmon/light", String(light).c_str());
    client.publish("gzy_envmon/soil",  String(soil).c_str());
    client.publish("gzy_envmon/smoke", String(smoke).c_str());
    client.publish("gzy_envmon/pir",   String(pir).c_str());
    client.publish("gzy_envmon/rssi",  String(WiFi.RSSI()).c_str());   // ★新增：真实 WiFi 信号强度
  }
}
