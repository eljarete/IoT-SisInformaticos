/*
  ESP32-C6 + BME280 + Servo (3 pines)
  -----------------------------------
  - Lee TODOS los datos del BME280: temperatura, humedad, presión y altitud estimada.
  - Mueve un servo a un ángulo en grados (0-180) que puedes fijar a mano
    o mapear automáticamente a partir de una lectura del sensor (ej. temperatura).
  - Pensado para simular en Wokwi (placa "ESP32-C6-DevKitC-1") y para hardware real.

  Librerías requeridas (Gestor de Librerías del IDE):
    - Adafruit BME280 Library
    - Adafruit Unified Sensor
    - ESP32Servo
*/

#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <ESP32Servo.h>

// ---------- CONFIGURACIÓN DE PINES ----------
#define SDA_PIN 6
#define SCL_PIN 7
#define SERVO_PIN 4

// Dirección I2C típica del BME280: 0x76 o 0x77 (depende del módulo)
#define BME280_ADDRESS 0x76

// Presión a nivel del mar de tu zona (para calcular altitud). Ajusta si quieres más precisión.
#define SEALEVELPRESSURE_HPA (1013.25)

// ---------- OBJETOS ----------
Adafruit_BME280 bme;
Servo miServo;

// ---------- VARIABLES DE CONTROL ----------
unsigned long ultimaLectura = 0;
const unsigned long INTERVALO_LECTURA = 2000; // ms entre lecturas

// Si quieres que el servo se mueva automáticamente según la temperatura, pon esto en true.
// Si lo dejas en false, el servo se mueve con los valores que le mandes por Serial (ver loop()).
bool modoAutomatico = true;

// Rango de temperatura que quieres mapear a 0-180 grados (ajústalo a tu entorno)
float tempMin = 15.0; // °C -> 0 grados
float tempMax = 35.0; // °C -> 180 grados

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Iniciando ESP32-C6 + BME280 + Servo ===");

  // --- Inicializar I2C con pines personalizados ---
  Wire.begin(SDA_PIN, SCL_PIN);

  // --- Inicializar BME280 ---
  bool ok = bme.begin(BME280_ADDRESS, &Wire);
  if (!ok) {
    Serial.println("No se encontró el BME280 en 0x76, probando 0x77...");
    ok = bme.begin(0x77, &Wire);
  }
  if (!ok) {
    Serial.println("ERROR: No se detecta el sensor BME280. Revisa el cableado.");
    while (1) delay(1000);
  }
  Serial.println("BME280 detectado correctamente.");

  // --- Inicializar Servo ---
  // ESP32Servo necesita configurar la frecuencia PWM (50Hz típico para servos)
  ESP32PWM::allocateTimer(0);
  miServo.setPeriodHertz(50);
  miServo.attach(SERVO_PIN, 500, 2400); // pulso mínimo/máximo en microsegundos (ajusta según tu servo)

  moverServoGrados(90); // posición inicial centrada
  Serial.println("Servo inicializado en 90 grados.");

  Serial.println("=== Listo. Empezando lecturas ===\n");
}

void loop() {
  // --- Lectura periódica del sensor ---
  if (millis() - ultimaLectura >= INTERVALO_LECTURA) {
    ultimaLectura = millis();
    leerYMostrarBME280();

    if (modoAutomatico) {
      float temp = bme.readTemperature();
      int angulo = mapFloat(temp, tempMin, tempMax, 0, 180);
      angulo = constrain(angulo, 0, 180);
      moverServoGrados(angulo);
      Serial.print("Servo movido automáticamente a: ");
      Serial.print(angulo);
      Serial.println(" grados (según temperatura)");
    }
  }

  // --- Control manual opcional por Monitor Serie ---
  // Escribe un número de 0 a 180 y Enter para mover el servo manualmente.
  // Escribe "auto" para volver al modo automático.
  if (Serial.available() > 0) {
    String entrada = Serial.readStringUntil('\n');
    entrada.trim();

    if (entrada.equalsIgnoreCase("auto")) {
      modoAutomatico = true;
      Serial.println(">> Modo automático activado (servo sigue la temperatura)");
    } else if (entrada.length() > 0) {
      int grados = entrada.toInt();
      if (grados >= 0 && grados <= 180) {
        modoAutomatico = false;
        moverServoGrados(grados);
        Serial.print(">> Servo movido manualmente a: ");
        Serial.print(grados);
        Serial.println(" grados");
      } else {
        Serial.println(">> Valor inválido. Escribe un número entre 0 y 180, o 'auto'.");
      }
    }
  }
}

// ---------- FUNCIONES AUXILIARES ----------

void leerYMostrarBME280() {
  float temperatura = bme.readTemperature();          // °C
  float humedad = bme.readHumidity();                 // %
  float presionPa = bme.readPressure();                // Pa
  float presionHpa = presionPa / 100.0F;               // hPa
  float altitud = bme.readAltitude(SEALEVELPRESSURE_HPA); // metros

  Serial.println("---- Datos BME280 ----");
  Serial.print("Temperatura: ");
  Serial.print(temperatura);
  Serial.println(" °C");

  Serial.print("Humedad: ");
  Serial.print(humedad);
  Serial.println(" %");

  Serial.print("Presión: ");
  Serial.print(presionHpa);
  Serial.println(" hPa");

  Serial.print("Altitud estimada: ");
  Serial.print(altitud);
  Serial.println(" m");
  Serial.println("-----------------------");
}

// Mueve el servo a un ángulo específico en grados (0-180)
void moverServoGrados(int grados) {
  grados = constrain(grados, 0, 180);
  miServo.write(grados);
}

// Función de mapeo con floats (map() de Arduino solo trabaja con enteros)
long mapFloat(float x, float in_min, float in_max, long out_min, long out_max) {
  if (in_max == in_min) return out_min;
  return (long)((x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min);
}
