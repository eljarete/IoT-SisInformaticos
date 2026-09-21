/*
  Practica - Control de Servo por Puerto Serie con validación de límites
  ------------------------------------------------------------------------
  - Función que comprueba si un ángulo está dentro del rango válido (0-180).
  - Pruebas automáticas al iniciar con valores altos y negativos.
  - Control del servo enviando números por el Monitor Serie (Enter para confirmar).

  Rango de pulso calibrado para el micro servo DF9GMS: 500-2800 us
*/

#include <ESP32Servo.h>

Servo myservo;              // objeto para controlar el servo
int servoPin = 4;

// Variables para la lectura por puerto serie (acumulación de dígitos)
int incomingByte;
String total = "";
long number;

void setup() {
  Serial.begin(230400);

  // Allow allocation of all timers
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  myservo.setPeriodHertz(50);                 // 50 Hz estándar para servos
  myservo.attach(servoPin, 500, 2450);        // rango calibrado para el DF9GMS

  Serial.println("=== Prueba de la funcion de limites ===");
  probarLimites(90);    // valor normal, dentro de rango
  probarLimites(0);     // límite inferior exacto
  probarLimites(180);   // límite superior exacto
  probarLimites(-25);   // valor negativo, fuera de rango
  probarLimites(250);   // valor muy alto, fuera de rango
  Serial.println("=== Fin de pruebas. Envia un numero (0-180) por el Monitor Serie ===");

  myservo.write(90);    // posición inicial centrada
}

void loop() {

  // wait till receive data (only one byte)
  while (Serial.available() > 0)
  {
    // read the incoming Byte
    incomingByte = Serial.read();

    // add to string only if it is digit or if it is negative sign
    if (isdigit(incomingByte) || incomingByte == '-')
    {
      total += (char)incomingByte;
    }

    // end receiving with \n
    if (incomingByte == '\n') // significado \n --> pulsar tecla intro en PC
    {
      number = total.toInt();
      moverServoValidado((int)number);
      // clear the string for new input
      total = "";
    }
  }
}

// ---------- FUNCIONES ----------

bool anguloValido(int grados) {
  if (grados < 0 || grados > 180) {
    return false;
  }
  return true;
}

void moverServoValidado(int grados) {
  if (anguloValido(grados)) {
    myservo.write(grados);
    Serial.print("Servo movido a: ");
    Serial.print(grados);
    Serial.println(" grados");
  } else {
    Serial.print("ERROR: ");
    Serial.print(grados);
    Serial.println(" esta fuera de rango (0-180). El servo NO se movio.");
  }
}

void probarLimites(int grados) {
  Serial.print("Probando ");
  Serial.print(grados);
  Serial.print(" grados -> ");
  if (anguloValido(grados)) {
    Serial.println("VALIDO");
  } else {
    Serial.println("FUERA DE RANGO");
  }
}