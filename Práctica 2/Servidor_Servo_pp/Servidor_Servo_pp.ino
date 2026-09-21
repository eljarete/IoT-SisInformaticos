#include <WiFi.h>
#include <ESP32Servo.h>

const char* ssid = "UC3M-IoT";       // pon aqui tu red real
const char* password = "xxxxxxxxxxxxxxxx"; // pon aqui tu contraseña real

WiFiServer server(80);

Servo myservo;
int servoPin = 4;

void setup()
{
  Serial.begin(230400);
  Serial.println();
  Serial.print("Connecting to network: ");
  Serial.println(ssid);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_STA);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("WiFi connected");
  Serial.println("IP address set: ");
  Serial.println(WiFi.localIP());

  server.begin();

  // --- Inicializar Servo ---
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  myservo.setPeriodHertz(50);
  myservo.attach(servoPin, 500, 2800); // rango calibrado para el DF9GMS
  myservo.write(90);                   // posicion inicial centrada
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

            client.print("Click <a href=\"/L\">here</a> to move servo to 0 degrees<br>");
            client.print("Click <a href=\"/M\">here</a> to move servo to 90 degrees<br>");
            client.print("Click <a href=\"/H\">here</a> to move servo to 180 degrees<br>");

            client.println();
            break;
          } else {
            currentLine = "";
          }
        } else if (c != '\r') {
          currentLine += c;
        }

        // Check to see if the client request was "GET /L" or "GET /M" or "GET /H":
        if (currentLine.endsWith("GET /L")) {
          moverServoValidado(0);
        }
        if (currentLine.endsWith("GET /M")) {
          moverServoValidado(90);
        }
        if (currentLine.endsWith("GET /H")) {
          moverServoValidado(180);
        }
      }
    }
    client.stop();
    Serial.println("Client Disconnected.");
  }
}

// ---------- FUNCIONES ----------

// Check limit values (recorta el valor al rango 0-180)
int checkLimits(int min_val, int max_val, int value) {
  if (value <= min_val)
    return min_val;
  if (value >= max_val)
    return max_val;
  return value;
}

// Aplica checkLimits antes de mover el servo, e informa por Serial
void moverServoValidado(int grados) {
  int anguloCorregido = checkLimits(0, 180, grados);
  myservo.write(anguloCorregido);

  Serial.println("------------");
  Serial.println("------------");
  Serial.print("Servo movido a: ");
  Serial.print(anguloCorregido);
  Serial.println(" grados");
  Serial.println("------------");
  Serial.println("------------");
}