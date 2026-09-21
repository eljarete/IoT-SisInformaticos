
#include <WiFi.h>
#include <ESP32Servo.h>
Servo myservo; 
int posDegrees = 0; 
int servoPin = 4;
const char* ssid = "PC";
const char* password = "XXXX";

WiFiServer server(80);

void setup(){
  Serial.begin(230400);
  //--------Servo------------
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  myservo.setPeriodHertz(50);                 // 50 Hz estándar para servos
  myservo.attach(servoPin, 500, 2450);        // rango calibrado para el DF9GMS
  myservo.write(90);    // posición inicial centrada
  
  //--------Servo------------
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
           // client.println("Content-type:text/html");
            client.println("Content-type:text/html; charset=UTF-8");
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
          myservo.write(180);  
          Serial.println("------------");
          Serial.println("El Servo se movio a la posicion 180 grado");
          Serial.println("------------");
        }
        if (currentLine.endsWith("GET /M")) {
          myservo.write(90);  
          Serial.println("------------");
          Serial.println("El Servo se movio a la posicion 90 grado");
          Serial.println("------------");
        }
        if (currentLine.endsWith("GET /L")) {
          myservo.write(0);  
          Serial.println("------------");
          Serial.println("El Servo se movio a la posicion 0 grado");
          Serial.println("------------");
        }
      }
    }

    client.stop();
    Serial.println("Client Disconnected.");
  }
}

