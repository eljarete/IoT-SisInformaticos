#include <WiFi.h>

void setup() {
  Serial.begin(230400);
  WiFi.mode(WIFI_MODE_STA);
 
  IPAddress ip = WiFi.localIP();
}

void loop() {
  Serial.print("Mac Address: ");
  Serial.println(WiFi.macAddress());
}

