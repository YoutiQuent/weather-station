#include <WiFi.h>
#include <WebServer.h>

#include <Wire.h>

unsigned long delayTime;
unsigned long previousTime;
float temps = 0;
bool measurment = false;

const int sensorPin = 33;
bool readcontactStatu = true;
bool previousReadcontactStatu = true;

float highestTime = 0;
float lowestTime = 0;
float avarageTime = 0;
int numberMeasurment = 0;

//plusieur delays differents dans la loop
unsigned long previousMillis1 = 0;
unsigned long previousMillis2 = 0;

const long interval1 = 1;  // Task 1 every 0.05 seconds
const long interval2 = 500; // Task 2 every .5 seconds

// WLAN-Daten

const char* ssid = "DESKTOP-8P0LF6K 0871";
const char* password = "12345678";

/*
const char* ssid = "BARBAY2025";
const char* password = "Babwifi25";
*/
// Webserver auf Port 80
WebServer server(80);

// Variable to store the HTTP request
String header;

// HTML-Seite erzeugen
String createPage() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html>
  <head>
  <meta charset="UTF-8">
  <meta http-equiv="refresh" content="5">
  <title>Wetterstation</title>
    <style>
    body{
        font-family: Arial;
        text-align:center;
        margin-top:50px;
        display: flex;
        align-items: center;
        flex-direction: column;
    }
    .box{
        border:1px solid #ccc;
        display:inline-block;
        padding:20px;
        margin: 20px;
        border-radius:10px;
    }
    </style>
  </head>
  <body>
    <div class="box">
    <h1>ESP32 Wetterstation</h1>
    <p>Avarage temps: )rawliteral";

      html += String(avarageTime);

      html += R"rawliteral( secondes</p><p>Highest temps: )rawliteral";

      html += String(highestTime);

      html += R"rawliteral( secondes</p><p>Lowest temps: )rawliteral";

      html += String(lowestTime);

      html += R"rawliteral( secondes</p><p>Number measurment: )rawliteral";

      html += String(numberMeasurment);

      html += R"rawliteral( </p>
    </div>
    <div class="box">
      <h1>Handlungen</h1>
      <button onclick="fetch('/start')">Start measure</button>
      <button onclick="fetch('/stop')">Stop measure</button>
    </div>
  </body>
</html>
)rawliteral";

  return html;
}

// Webseite anzeigen
void handleRoot() {
  server.send(200, "text/html", createPage());
}

void start() {
  measurment = true;
  previousTime = millis();

  Serial.println("measurment beginns");

  server.send(200, "text/plain", "OK");
}

void takeMesure() {
  unsigned long currentMillis = millis();
  if(readcontactStatu && !previousReadcontactStatu){
    unsigned long soustraction;
    soustraction = currentMillis-previousTime;
    temps = (soustraction)/1000.0000000;
    Serial.print("soustraction: ");
    Serial.print(soustraction);
    Serial.print(", temps: ");
    Serial.println(temps);
    if(numberMeasurment != 0){
      avarageTime = (avarageTime*numberMeasurment+temps)/(numberMeasurment+1);
      if (temps < lowestTime){
        lowestTime = temps;
      }
      if (temps > highestTime){
        highestTime = temps;
      }
    } else {
      avarageTime = temps;
      highestTime = temps;
      lowestTime = temps;
    }
    numberMeasurment = numberMeasurment + 1;
    previousTime = currentMillis;
  }
}

void stop() {
  //temps = (millis()-previousTime)/1000;
  measurment = false;
  Serial.println("measurment ends");
  server.send(200, "text/plain", "OK");
}

void printValues() {
  Serial.print("temps = ");
  Serial.print(temps);
  Serial.println();
}

void setup() {
  Serial.begin(115200);

  pinMode(sensorPin, INPUT_PULLUP);

  bool status;

  Serial.println("-- Default Test --");
  delayTime = 500;

  Serial.println();

  WiFi.begin(ssid, password);

  Serial.print("Connexion");

  while (WiFi.status() != WL_CONNECTED) {
    delay(50);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("Verbunden!");
  Serial.print("IP-Adresse: ");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.on("/start", start);
  server.on("/stop", stop);

  server.begin();
}

void loop() {
  unsigned long currentMillis = millis();

  // Handle Task 1
  
  if (currentMillis - previousMillis1 >= interval1) {
    previousMillis1 = currentMillis;
    if (measurment){
      readcontactStatu = digitalRead(sensorPin);
      takeMesure();
      previousReadcontactStatu = readcontactStatu;
    }
  }
  
  // Handle Task 2
  if (currentMillis - previousMillis2 >= interval2) {
    previousMillis2 = currentMillis;
    // Do something every 500ms
    //Serial.println("Task 2 (500ms)");
    server.handleClient();
  }
}