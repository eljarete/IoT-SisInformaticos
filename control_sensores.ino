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

#include <cmath>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <SparkFunBME280.h>

#if defined(__has_include) && __has_include("config_local.h")
#include "config_local.h"
#endif

// ---------- Configuración ----------
// Valores por defecto si no existe config_local.h (o falta alguna clave)
#ifndef CFG_WIFI_SSID
#define CFG_WIFI_SSID   "PERLA"
#endif
#ifndef CFG_WIFI_PASS
#define CFG_WIFI_PASS   "C38242174"
#endif
#ifndef CFG_SERVER_HOST
#define CFG_SERVER_HOST "10.104.26.97"
#endif
#ifndef CFG_SERVER_PORT
#define CFG_SERVER_PORT 5000
#endif
#ifndef CFG_NODE_ID
#define CFG_NODE_ID     "esp32_sens_cocina_01"
#endif
#ifndef CFG_ZONA
#define CFG_ZONA        "cocina"
#endif

const char* WIFI_SSID   = CFG_WIFI_SSID;
const char* WIFI_PASS   = CFG_WIFI_PASS;
const char* SERVER_HOST = CFG_SERVER_HOST;   // IP de la PC con el servidor Flask
const int   SERVER_PORT = CFG_SERVER_PORT;   // puerto de Flask
const char* NODE_ID     = CFG_NODE_ID;
const char* ZONA        = CFG_ZONA;

// ---------- Pines ----------
const int PIN_LLAMA   = 27;  // HIGH = llama (comprobado con mechero)
const int PIN_IR      = 26;  // LOW  = objeto cerca
const int PIN_TCRT_AO = 35;  // analógico 0..4095, baja con más reflejo
const int PIN_PIR     = 25;  // HIGH = movimiento

// ---------- Tiempos ----------
const unsigned long ENVIO_MS          = 5000;   // envío periódico
const unsigned long HTTP_REINTENTO_MS = 15000;  // si el servidor Flask no responde, espaciar reintentos
const unsigned long LLAMA_CONFIRMAR_MS = 500;  // la llama tiene que verse sostenida este tiempo para dar alarma
const unsigned long LLAMA_HUECO_MS     = 300;  // huecos más cortos (parpadeo) no cortan el tramo de llama
const unsigned long LLAMA_RETENER_MS   = 2000; // sin ver llama este tiempo -> alarma despejada
const unsigned long IR_ESTABLE_MS   = 200;    // el TCRT5000 tiene que mantener el estado este tiempo (antirrebote)
const unsigned long PIR_CALENTAR_MS = 20000;  // el PIR da falsos positivos al arrancar
const unsigned long ESTADO_MS       = 1000;   // línea de estado por serie + lectura del BME280
const unsigned long WIFI_ESPERA_MS   = 5000;  // al arrancar, espera el WiFi como máximo esto y sigue
const unsigned long WIFI_REINTENTO_MS = 15000; // sin WiFi, se vuelve a intentar cada tanto (sin bloquear)
const unsigned long BME_REINTENTO_MS = 10000; // si el BME280 no responde, se reintenta este cada tanto
const int           BME_FALLOS_MAX   = 3;     // lecturas inválidas seguidas antes de reiniciarlo

BME280 bme;
bool bmeOk = false;
int  fallosBme = 0;
unsigned long ultimoReintentoBme = 0;
// Última lectura válida del BME280 (NAN = no hay dato válido; no se envía)
float temperatura = NAN, humedad = NAN, presion = NAN;

unsigned long ultimoEnvio = 0;
bool ultimoEnvioOk = true;
unsigned long ultimoIntentoWifi = 0;
unsigned long ultimoEstado = 0;
bool pirListo = false;
unsigned long ultimaLlama = 0;   // última lectura con llama
unsigned long llamaDesde  = 0;   // inicio del tramo actual con llama (0 = no hay tramo)
bool llama = false;              // alarma de llama confirmada
bool llamaAnt = false, irAnt = false, pirAnt = false;
bool irEstado = false;           // estado filtrado del TCRT5000 (true = objeto cerca)
bool irCrudoAnt = false;         // última lectura cruda
unsigned long irCambioMs = 0;    // cuándo cambió por última vez la lectura cruda

// Inicia el BME280 probando las dos direcciones posibles
bool iniciarBme() {
  bme.setI2CAddress(0x76);
  if (bme.beginI2C()) return true;
  bme.setI2CAddress(0x77);
  return bme.beginI2C();
}

// Lee el BME280 una vez y deja el resultado en temperatura/humedad/presion.
// Si la lectura no es creíble (cable flojo, sensor reiniciado) no se usa; tras
// BME_FALLOS_MAX fallos seguidos se vuelve a inicializar cada BME_REINTENTO_MS.
void leerBme(unsigned long ahora) {
  temperatura = humedad = presion = NAN;

  if (!bmeOk) {
    if (ahora - ultimoReintentoBme < BME_REINTENTO_MS) return;
    ultimoReintentoBme = ahora;
    bmeOk = iniciarBme();
    if (!bmeOk) return;
    fallosBme = 0;
    Serial.println("[BME280] reconectado");
  }

  uint8_t id = bme.readRegister(BME280_CHIP_ID_REG);  // 0x60 = BME280, 0x58 = BMP280
  float t = bme.readTempC();
  float h = bme.readFloatHumidity();
  float p = bme.readFloatPressure() / 100.0f;          // Pa -> hPa

  bool valida = (id == 0x60 || id == 0x58)
             && t > -20 && t < 80
             && h >= 0  && h <= 100
             && p > 800 && p < 1100;                   // NAN da falso en todas las comparaciones
  if (valida) {
    temperatura = t;
    humedad     = h;
    presion     = p;
    fallosBme   = 0;
    return;
  }

  fallosBme++;
  Serial.printf("[BME280] lectura inválida (id=0x%02X T=%.1f H=%.1f P=%.1f)\n", id, t, h, p);
  if (fallosBme >= BME_FALLOS_MAX) {
    bmeOk = false;
    ultimoReintentoBme = ahora;
    Serial.printf("[BME280] sin respuesta válida, se reintenta cada %lu s\n", BME_REINTENTO_MS / 1000);
  }
}

bool enviar(bool llama, bool ir, bool pir) {
  String url = String("http://") + SERVER_HOST + ":" + SERVER_PORT + "/sensor_values"
             + "?id_nodo=" + NODE_ID + "&zona=" + ZONA;
  // Solo valores válidos del BME280 (leídos en leerBme)
  if (!std::isnan(temperatura)) url += "&temperatura_c=" + String(temperatura, 1);
  if (!std::isnan(humedad))     url += "&humedad_pct="   + String(humedad, 1);
  if (!std::isnan(presion))     url += "&presion_hpa="   + String(presion, 1);
  url += "&llama_detectada="      + String(llama)
       + "&reflectancia_raw="     + String(analogRead(PIN_TCRT_AO))
       + "&objeto_detectado="     + String(ir)
       + "&movimiento_detectado=" + String(pir);

  if (SERVER_HOST[0] == '\0') {
    Serial.println("[HTTP] SERVER_HOST vacío, no se envía");
    return false;
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WIFI] sin conexión, no se envía");
    return false;
  }

  HTTPClient http;
  http.setConnectTimeout(800);
  http.setTimeout(1000);
  http.begin(url);
  int code = http.GET();
  http.end();

  if (code > 0) Serial.printf("[HTTP] %d  %s\n", code, url.c_str());
  else          Serial.printf("[HTTP] error: %s  %s\n", http.errorToString(code).c_str(), url.c_str());
  return code > 0;
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nNodo de sensores iniciado");

  pinMode(PIN_LLAMA, INPUT_PULLDOWN);
  pinMode(PIN_IR,    INPUT_PULLUP);
  pinMode(PIN_PIR,   INPUT_PULLDOWN);

  // BME280 (si no está, leerBme lo reintenta cada BME_REINTENTO_MS)
  Wire.begin(21, 22);
  bmeOk = iniciarBme();
  Serial.println(bmeOk ? "BME280 OK" : "BME280 no encontrado");

  // WiFi: espera un rato corto; si no conecta, el programa sigue igual
  // (los sensores funcionan sin red) y loop() lo reintenta cada WIFI_REINTENTO_MS.
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  ultimoIntentoWifi = millis();
  Serial.print("Conectando a WiFi");
  while (WiFi.status() != WL_CONNECTED && millis() - ultimoIntentoWifi < WIFI_ESPERA_MS) {
    delay(250);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) Serial.printf("\nConectado, IP %s\n", WiFi.localIP().toString().c_str());
  else Serial.printf("\nSin WiFi por ahora, se sigue sin red (reintento cada %lu s)\n", WIFI_REINTENTO_MS / 1000);

  Serial.printf("PIR en calentamiento (%lu s)...\n", PIR_CALENTAR_MS / 1000);
}

void loop() {
  unsigned long ahora = millis();

  // WiFi: si no hay conexión, reintentar cada tanto. WiFi.begin() no bloquea.
  if (WiFi.status() != WL_CONNECTED && ahora - ultimoIntentoWifi >= WIFI_REINTENTO_MS) {
    ultimoIntentoWifi = ahora;
    Serial.println("[WIFI] reintentando conexión...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }

  // Llama: el comparador del KY-026 parpadea con la llama.
  // - Un "tramo" de llama sigue vivo mientras los huecos sean < LLAMA_HUECO_MS.
  // - La alarma se da si el tramo dura LLAMA_CONFIRMAR_MS (un pulso suelto no alcanza).
  // - Se despeja tras LLAMA_RETENER_MS sin ver llama.
  if (digitalRead(PIN_LLAMA) == HIGH) {
    if (llamaDesde == 0 || ahora - ultimaLlama > LLAMA_HUECO_MS) llamaDesde = ahora;  // tramo nuevo
    ultimaLlama = ahora;
  }
  bool tramoVivo = (llamaDesde != 0) && (ahora - ultimaLlama <= LLAMA_HUECO_MS);
  if (!llama && tramoVivo && ahora - llamaDesde >= LLAMA_CONFIRMAR_MS) llama = true;
  if (llama && ahora - ultimaLlama >= LLAMA_RETENER_MS)                llama = false;

  // TCRT5000: con un objeto en el borde del alcance la salida rebota muchas veces
  // por segundo; el estado solo cambia si la lectura se mantiene IR_ESTABLE_MS.
  bool irCrudo = digitalRead(PIN_IR) == LOW;
  if (irCrudo != irCrudoAnt) {
    irCrudoAnt = irCrudo;
    irCambioMs = ahora;
  }
  if (irCrudo != irEstado && ahora - irCambioMs >= IR_ESTABLE_MS) irEstado = irCrudo;
  bool ir = irEstado;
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
    leerBme(ahora);  // una sola lectura por segundo, la usan el log y el envío
    Serial.printf("{\"tiempo_activo_ms\":%lu,\"temperatura_c\":%.1f,\"humedad_pct\":%.1f,\"presion_hpa\":%.1f,"
                  "\"llama_detectada\":%d,\"reflectancia_raw\":%d,\"objeto_detectado\":%d,"
                  "\"movimiento_detectado\":%d,\"pir_listo\":%d,\"wifi_conectado\":%d}\n",
                  ahora, temperatura, humedad, presion, llama, analogRead(PIN_TCRT_AO), ir, pir, pirListo,
                  WiFi.status() == WL_CONNECTED);
  }

  bool cambio = (llama != llamaAnt) || (ir != irAnt) || (pir != pirAnt);
  unsigned long intervaloEnvio = ultimoEnvioOk ? ENVIO_MS : HTTP_REINTENTO_MS;
  if (cambio || ahora - ultimoEnvio >= intervaloEnvio) {
    ultimoEnvioOk = enviar(llama, ir, pir);
    ultimoEnvio = millis();
    llamaAnt = llama;
    irAnt    = ir;
    pirAnt   = pir;
  }

  delay(50);  // también sirve de antirrebote
}
