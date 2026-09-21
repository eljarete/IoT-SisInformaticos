#include <WiFi.h>

const char* ssid = "PERLA";
const char* password = "C38242174";

void setup(){
  int i = 0;
  Serial.begin(230400);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.println("Connecting to WiFi..");
  }
  Serial.println("Connected to the WiFi network");
}

void loop(){

}