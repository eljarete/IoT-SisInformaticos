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
  myservo.write(90);    // posición inicial centrada
}
void loop() {
  while (Serial.available() > 0)
  {
    incomingByte = Serial.read();
    if (isdigit(incomingByte) || incomingByte == '-')
    {
      total += (char)incomingByte;
    }
    if (incomingByte == '\n') 
    {
      number = total.toInt();
      int anguloCorregido = checkLimits(0, 180, (int)number);
      myservo.write(anguloCorregido);
      Serial.print("Valor recibido: ");
      Serial.print(number);
      Serial.print(" -> Angulo aplicado: ");
      Serial.println(anguloCorregido);
      total = "";
    }
  }
}
// ---------- FUNCIONES ----------
int checkLimits(int min_val, int max_val, int value) {
  if (value <= min_val)
    return min_val;
  if (value >= max_val)
    return max_val;
  return value;
}

void probarLimites(int valorPrueba) {
  int resultado = checkLimits(0, 180, valorPrueba);
  Serial.print("Probando ");
  Serial.print(valorPrueba);
  Serial.print(" -> checkLimits devuelve: ");
  Serial.println(resultado);
}