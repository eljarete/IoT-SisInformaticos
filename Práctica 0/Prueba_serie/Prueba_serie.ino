int incomingByte;
void setup() {
  Serial.begin(230400);
}

void loop() {
  if (Serial.available() > 0)
  {
    incomingByte = Serial.read();
    Serial.print("Value: ");
    Serial.println(incomingByte, DEC);
  }
}
