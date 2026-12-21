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
const char* password = "ifnf4684";        // 沿用你原来的密码，没动

// 默认用原来能连上的 broker.emqx.io，连续失败 3 次再切备用节点。
// 注意：两个节点数据不互通，ESP32 和网页必须连同一个（顺序也要一致）！
const char* mqttServers[] = {"broker.emqx.io", "broker-cn.emqx.io"};
const int   MQTT_SERVER_COUNT = 2;
int         mqttServerIdx = 0;
int         mqttFailCount = 0;

WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastReport = 0;
unsigned long lastLcd    = 0;
unsigned long lastMqttTry = 0;   // 上次尝试 MQTT 连接的时间（非阻塞节流）
unsigned long lastWifiCheck = 0; // 上次检查 WiFi 的时间

// 缓存上一屏内容：数值没变就不重写，消除 I2C 反复刷新造成的鬼影和抖动
String lastL1 = "", lastL2 = "";

// 把字符串补到固定宽度（不足补空格，超出截断），用于 LCD 定长覆盖
String pad(String s, int n) {
  while (s.length() < n) s += ' ';
  if (s.length() > n) s = s.substring(0, n);
  return s;
}

// 六路同屏，用竖线 | 把三路明确隔开，比空格更好认：
// 第一行 T=温度 H=湿度 L=光照 ／ 第二行 S=土壤 M=烟雾 P=人体红外
void lcdShow(float t, float h, int light, int soil, int smoke, int pir) {
  String l1 = pad("T" + String(t, 1) + "|H" + String(h, 0) + "|L" + String(light), 16);
  String l2 = pad("S" + String(soil) + "|M" + String(smoke) + "|P" + String(pir), 16);
  // 分行独立判断：内容不变的那一行完全不写，画面更稳定清晰
  if (l1 != lastL1) { lcd.setCursor(0, 0); lcd.print(l1); lastL1 = l1; }
  if (l2 != lastL2) { lcd.setCursor(0, 1); lcd.print(l2); lastL2 = l2; }
}

void setup_wifi() {
  Serial.print("Connecting WiFi: ");
  Serial.println(ssid);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);   // 底层自动重连，掉线后不用重启
  WiFi.persistent(false);        // 避免频繁写 Flash
  WiFi.begin(ssid, password);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected! IP: " + WiFi.localIP().toString() +
                   " RSSI=" + String(WiFi.RSSI()) + " dBm");
  } else {
    // 开机连不上不再死等，交给 loop() 里持续重试
    Serial.println("\nWiFi connect TIMEOUT - will keep retrying in loop()");
  }
}

// 非阻塞重连：原来 while+delay(5000) 会把整个 loop 卡死，传感器和 LCD 全部停摆
void reconnect() {
  if (millis() - lastMqttTry < 5000) return;   // 两次尝试至少间隔 5 秒
  lastMqttTry = millis();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("WiFi down ("); Serial.print(WiFi.status());
    Serial.println("), try WiFi.reconnect()...");
    WiFi.reconnect();
    return;
  }

  // Client ID 用 MAC 地址生成，避免固定 "ESP32S3_Client" 与旧连接互相踢下线
  String cid = "ESP32S3_" + WiFi.macAddress();
  cid.replace(":", "");

  Serial.print("Connecting MQTT (");
  Serial.print(mqttServers[mqttServerIdx]);
  Serial.print(")...");
  if (client.connect(cid.c_str())) {
    Serial.println(" connected!");
    mqttFailCount = 0;
  } else {
    mqttFailCount++;
    Serial.print(" failed, rc="); Serial.print(client.state());
    Serial.print(" fail="); Serial.print(mqttFailCount);
    Serial.println(" retry in 5s");
    if (mqttFailCount >= 3) {   // 连续失败就换节点，兼顾国内/海外网络
      mqttServerIdx = (mqttServerIdx + 1) % MQTT_SERVER_COUNT;
      mqttFailCount = 0;
      client.setServer(mqttServers[mqttServerIdx], 1883);
      Serial.print("switch broker -> "); Serial.println(mqttServers[mqttServerIdx]);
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

  // LCD 初始化（放在连 WiFi 之前，方便判断卡在哪一步）
  Wire.begin(14, 15);              // SDA=GPIO14, SCL=GPIO15
  Wire.beginTransmission(0x27);
  int i2cErr = Wire.endTransmission();
  if (i2cErr == 0) Serial.println("LCD I2C OK @0x27");
  else             Serial.println("LCD I2C NOT FOUND! try 0x3F");
  lcd.init();
  lcd.backlight();
  lcd.display();                   // 确保显示开启（防止被意外关掉导致"看不清"）
  lcd.noCursor();                  // 关掉光标下划线，避免遮挡字符
  lcd.noBlink();                   // 关掉闪烁光标

  // 开机先显示两屏字母图例，让看的人知道每个字母对应哪一路
  lcd.setCursor(0, 0); lcd.print("T:Temp H:Humi   ");
  lcd.setCursor(0, 1); lcd.print("L:Light S:Soil  ");
  delay(1500);
  lcd.setCursor(0, 0); lcd.print("M:Smoke P:PIR   ");
  lcd.setCursor(0, 1); lcd.print("6 Sensors OK    ");
  delay(1500);
  lcd.clear();
  lastL1 = ""; lastL2 = "";       // 清屏后重置缓存，保证第一帧一定写入

  setup_wifi();
  client.setServer(mqttServers[mqttServerIdx], 1883);
  client.setKeepAlive(120);   // 心跳 120 秒，容忍短时间网络抖动
  Serial.print("MQTT broker: "); Serial.println(mqttServers[mqttServerIdx]);
}

void loop() {
  // WiFi 掉线检测（原代码只在开机连一次，路由器重启/信号中断后永远连不回来）
  if (WiFi.status() != WL_CONNECTED && millis() - lastWifiCheck >= 2000) {
    lastWifiCheck = millis();
    Serial.print("WiFi lost, status="); Serial.print(WiFi.status());
    Serial.println(" -> reconnecting");
    WiFi.reconnect();
  }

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

  // LCD 六路同屏显示（非阻塞：1 秒判断一次，且只在数值变化时真正写入）
  if (millis() - lastLcd >= 1000) {
    lastLcd = millis();
    lcdShow(t, h, light, soil, smoke, pir);
  }

  // 每 3 秒上报一次（非阻塞，不卡快闪）
  if (millis() - lastReport >= 3000) {
    lastReport = millis();
    Serial.printf("T=%.1f H=%.1f Light=%d Soil=%d Smoke=%d PIR=%d duty=%d RSSI=%d\n",
                  t, h, light, soil, smoke, pir, duty, WiFi.RSSI());
    if (client.connected()) {
      bool ok = true;
      ok &= client.publish("gzy_envmon/temp",  String(t).c_str());
      ok &= client.publish("gzy_envmon/humi",  String(h).c_str());
      ok &= client.publish("gzy_envmon/light", String(light).c_str());
      ok &= client.publish("gzy_envmon/soil",  String(soil).c_str());
      ok &= client.publish("gzy_envmon/smoke", String(smoke).c_str());
      ok &= client.publish("gzy_envmon/pir",   String(pir).c_str());
      ok &= client.publish("gzy_envmon/rssi",  String(WiFi.RSSI()).c_str());
      if (!ok) {
        // 写入失败说明链路已经不健康，主动断开让下一轮重新连接，避免"假在线"
        Serial.println("publish failed -> force reconnect");
        client.disconnect();
      }
    } else {
      Serial.println("MQTT offline, skip publish");
    }
  }
}
