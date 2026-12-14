#define SMOKE_PIN 7   // MQ-2 AO 接 GPIO7

void setup() {
  Serial.begin(9600);
}

void loop() {
  int smoke = analogRead(SMOKE_PIN);
  Serial.print("烟雾值: ");
  Serial.println(smoke);
  delay(2000);
}
