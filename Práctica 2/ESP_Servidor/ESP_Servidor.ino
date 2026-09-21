
#include <WiFi.h>

const char* ssid = "PERLA";
const char* password = "C38242174";

WiFiServer server(80);

void setup(){
  Serial.begin(230400);
  Serial.println();
  Serial.print("Connecting to network: ");
  Serial.println(ssid);
  WiFi.disconnect(true);   //disconnect form wifi to set new wifi connection
  WiFi.mode(WIFI_STA); //init wifi mode

  WiFi.begin(ssid, password); //connect to wifi
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println("IP address set: ");
  Serial.println(WiFi.localIP()); //print LAN IP
  server.begin();
}

void loop() {
  WiFiClient client = server.available();  

  if (client) {                             
    Serial.println("New Client.");          
    String currentLine = "";               
    while (client.connected()) {            
      if (client.available()) {             
        char c = client.read();             
                       
        if (c == '\n') {                    

          
          if (currentLine.length() == 0) {
           
            client.println("HTTP/1.1 200 OK");
            client.println("Content-type:text/html");
            client.println();

            client.print("Click <a href=\"/H\">Aquí</a> para mover el Servo a la posicion 180 grados<br>");
            client.print("Click <a href=\"/M\">Aquí</a> para mover el Servo a la posicion 90 grados<br>");
            client.print("Click <a href=\"/L\">Aquí</a> para mover el Servo a la posicion 0 grados<br>");

            client.println();

            break;
          } else {    
            currentLine = "";
          }
        } else if (c != '\r') {  
          currentLine += c;      
        }

        if (currentLine.endsWith("GET /H")) {
          Serial.println("------------");
          Serial.println("------------");
          Serial.println("Hello World");
          Serial.println("------------");
          Serial.println("------------");
        }
        if (currentLine.endsWith("GET /M")) {
          Serial.println("------------");
          Serial.println("------------");
          Serial.println("I am learning");
          Serial.println("------------");
          Serial.println("------------");
        }
        if (currentLine.endsWith("GET /L")) {
          Serial.println("------------");
          Serial.println("------------");
          Serial.println("Internet of Things");
          Serial.println("------------");
          Serial.println("------------");
        }
      }
    }

    client.stop();
    Serial.println("Client Disconnected.");
  }
}