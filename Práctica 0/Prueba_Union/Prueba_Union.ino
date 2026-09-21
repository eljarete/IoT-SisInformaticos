
int incomingByte;
String total = "";
long number;

void setup() {
   Serial.begin(230400);

}

void loop() {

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
      Serial.print("Value: ");
      Serial.println(number);
      // clear the string for new input
      total = "";
    }
  }
}
