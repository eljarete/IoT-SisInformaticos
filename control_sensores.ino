/*
  Placa: ESP32 Dev Module / DOIT ESP32 DEVKIT V1

  Conexiones (todo a 3V3, NO a 5V):
    KY-026 (llama)   DO  -> GPIO27
    TCRT5000         D0  -> GPIO26    A0  -> GPIO35
    HC-SR602 (PIR)   OUT -> GPIO25
    BME280 (I2C)     SDA -> GPIO21    SCL -> GPIO22

  Librería: SparkFun BME280

  Envía cada 5 s, y en el momento en que cambia llama, ir o pir:
    GET http://SERVER_HOST:5000/sensor_values?id_nodo=..&zona=..&temperatura_c=..&humedad_pct=..
        &presion_hpa=..&llama_detectada=..&reflectancia_raw=..&objeto_detectado=..&movimiento_detectado=..
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <SparkFunBME280.h>

// ---------- Configuración ----------
const char* WIFI_SSID   = "PERLA";
const char* WIFI_PASS   = "C38242174";
const char* SERVER_HOST = "10.104.26.97";   // IP de la PC con el servidor Flask
const int   SERVER_PORT = 5000;              // puerto de Flask
const char* NODE_ID     = "esp32_sens_cocina_01";
const char* ZONA        = "cocina";

// ---------- Pines ----------
const int PIN_LLAMA   = 27;  // HIGH = llama (comprobado con mechero)
const int PIN_IR      = 26;  // LOW  = objeto cerca
const int PIN_TCRT_AO = 35;  // analógico 0..4095, baja con más reflejo
const int PIN_PIR     = 25;  // HIGH = movimiento

// ---------- Tiempos ----------
const unsigned long ENVIO_MS        = 5000;   // envío periódico
const unsigned long LLAMA_RETENER_MS = 2000;  // la llama parpadea: se mantiene "1" este tiempo
const unsigned long PIR_CALENTAR_MS = 20000;  // el PIR da falsos positivos al arrancar
const unsigned long ESTADO_MS       = 1000;   // línea de estado por serie

BME280 bme;
bool bmeOk = false;

unsigned long ultimoEnvio = 0;
unsigned long ultimoEstado = 0;
bool pirListo = false;
unsigned long ultimaLlama = 0;
bool llamaAnt = false, irAnt = false, pirAnt = false;

void enviar(bool llama, bool ir, bool pir) {
  String url = String("http://") + SERVER_HOST + ":" + SERVER_PORT + "/sensor_values"
             + "?id_nodo=" + NODE_ID + "&zona=" + ZONA;
  if (bmeOk) {
    url += "&temperatura_c=" + String(bme.readTempC(), 1);
    url += "&humedad_pct="   + String(bme.readFloatHumidity(), 1);
    url += "&presion_hpa="   + String(bme.readFloatPressure() / 100.0, 1);  // Pa -> hPa
  }
  url += "&llama_detectada="      + String(llama)
       + "&reflectancia_raw="     + String(analogRead(PIN_TCRT_AO))
       + "&objeto_detectado="     + String(ir)
       + "&movimiento_detectado=" + String(pir);

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WIFI] sin conexión, no se envía");
    return;
  }

  HTTPClient http;
  http.setTimeout(2000);
  http.begin(url);
  int code = http.GET();
  http.end();

  if (code > 0) Serial.printf("[HTTP] %d  %s\n", code, url.c_str());
  else          Serial.printf("[HTTP] error: %s  %s\n", http.errorToString(code).c_str(), url.c_str());
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nNodo de sensores iniciado");

  pinMode(PIN_LLAMA, INPUT_PULLDOWN);
  pinMode(PIN_IR,    INPUT_PULLUP);
  pinMode(PIN_PIR,   INPUT_PULLDOWN);

  // BME280: prueba las dos direcciones posibles
  Wire.begin(21, 22);
  bme.setI2CAddress(0x76);
  bmeOk = bme.beginI2C();
  if (!bmeOk) {
    bme.setI2CAddress(0x77);
    bmeOk = bme.beginI2C();
  }
  Serial.println(bmeOk ? "BME280 OK" : "BME280 no encontrado");

  // WiFi: espera hasta 15 s; si se corta después, el ESP32 reconecta solo
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Conectando a WiFi");
  for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) Serial.printf("\nConectado, IP %s\n", WiFi.localIP().toString().c_str());
  else                               Serial.println("\nNo se pudo conectar (sigue intentando en segundo plano)");

  Serial.printf("PIR en calentamiento (%lu s)...\n", PIR_CALENTAR_MS / 1000);
}

void loop() {
  unsigned long ahora = millis();

  // Llama: el sensor parpadea, así que se considera "llama" si se vio en los últimos 2 s
  if (digitalRead(PIN_LLAMA) == HIGH) ultimaLlama = ahora;
  bool llama = (ultimaLlama != 0) && (ahora - ultimaLlama < LLAMA_RETENER_MS);

  bool ir  = digitalRead(PIN_IR) == LOW;
  bool pir = (ahora > PIR_CALENTAR_MS) && digitalRead(PIN_PIR) == HIGH;

  // --- Logs de estado: eventos cuando algo cambia ---
  if (!pirListo && ahora > PIR_CALENTAR_MS) {
    pirListo = true;
    Serial.println("PIR listo");
  }
  if (llama != llamaAnt) Serial.println(llama ? "[EVENTO] Llama: ALARMA" : "[EVENTO] Llama: despejado");
  if (ir    != irAnt)    Serial.println(ir    ? "[EVENTO] IR reflectivo: detectado" : "[EVENTO] IR reflectivo: libre");
  if (pir   != pirAnt)   Serial.println(pir   ? "[EVENTO] PIR: movimiento" : "[EVENTO] PIR: sin movimiento");

  // --- Línea de estado cada segundo ---
  if (ahora - ultimoEstado >= ESTADO_MS) {
    ultimoEstado = ahora;
    float t = bmeOk ? bme.readTempC()                  : NAN;
    float h = bmeOk ? bme.readFloatHumidity()          : NAN;
    float p = bmeOk ? bme.readFloatPressure() / 100.0f : NAN;
    Serial.printf("{\"tiempo_activo_ms\":%lu,\"temperatura_c\":%.1f,\"humedad_pct\":%.1f,\"presion_hpa\":%.1f,"
                  "\"llama_detectada\":%d,\"reflectancia_raw\":%d,\"objeto_detectado\":%d,"
                  "\"movimiento_detectado\":%d,\"pir_listo\":%d,\"wifi_conectado\":%d}\n",
                  ahora, t, h, p, llama, analogRead(PIN_TCRT_AO), ir, pir, pirListo,
                  WiFi.status() == WL_CONNECTED);
  }

  bool cambio = (llama != llamaAnt) || (ir != irAnt) || (pir != pirAnt);
  if (cambio || ahora - ultimoEnvio >= ENVIO_MS) {
    enviar(llama, ir, pir);
    ultimoEnvio = ahora;
    llamaAnt = llama;
    irAnt    = ir;
    pirAnt   = pir;
  }

  delay(50);  // también sirve de antirrebote
}
