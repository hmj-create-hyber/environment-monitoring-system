#define PIR_PIN 8   // 人体红外 S 接 GPIO8

void setup() {
  Serial.begin(9600);
  pinMode(PIR_PIN, INPUT);
}

void loop() {
  int pir = digitalRead(PIR_PIN);
  Serial.print("人体红外: ");
  Serial.println(pir ? "检测到人" : "无人");
  delay(1000);
}
