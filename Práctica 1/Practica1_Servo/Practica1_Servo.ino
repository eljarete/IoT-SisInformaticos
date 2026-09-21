#include <ESP32Servo.h>
Servo myservo; 
int posDegrees = 0; 
int servoPin = 4;

void setup() {
  Serial.begin(230400);

  // Allow allocation of all timers
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  myservo.setPeriodHertz(50);    // standard 50 hz servo
  myservo.attach(servoPin, 500, 2450); // attaches the servo on pin 4 to the servo object
  // using default min/max of 1000us and 2000us
  // different servos may require different min/max settings
  // for an accurate 0 to 180 sweep
}

void loop() {
  for (posDegrees = 0; posDegrees <= 180; posDegrees += 1) { 
    myservo.write(posDegrees); 
    Serial.println(posDegrees); 
    delay(100);                      
  }
  for (posDegrees = 180; posDegrees >= 0; posDegrees -= 1) { 
    myservo.write(posDegrees); 
    Serial.println(posDegrees); 
    delay(100);                         
  }


}