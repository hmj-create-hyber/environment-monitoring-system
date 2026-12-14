#define SOIL_PIN 6

void setup() {
  Serial.begin(9600);
}

void loop() {
  int soil = analogRead(SOIL_PIN);
  Serial.print("土壤湿度: ");
  Serial.println(soil);
  delay(2000);
}
