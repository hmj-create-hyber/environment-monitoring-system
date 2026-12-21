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
const char* mqtt_server = "broker.emqx.io";

WiFiClient espClient;
PubSubClient client(espClient);

unsigned long lastReport = 0;
unsigned long lastLcd    = 0;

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
    client.publish("gzy_envmon/temp",  String(t).c_str());
    client.publish("gzy_envmon/humi",  String(h).c_str());
    client.publish("gzy_envmon/light", String(light).c_str());
    client.publish("gzy_envmon/soil",  String(soil).c_str());
    client.publish("gzy_envmon/smoke", String(smoke).c_str());
    client.publish("gzy_envmon/pir",   String(pir).c_str());
    client.publish("gzy_envmon/rssi",  String(WiFi.RSSI()).c_str());
  }
}
