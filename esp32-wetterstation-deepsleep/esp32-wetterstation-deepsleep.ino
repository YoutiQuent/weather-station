/*
  Deep Sleep with External Wake Up
  =====================================
  This code displays how to use deep sleep with
  an external trigger as a wake up source and how
  to store data in RTC memory to use it over reboots

  This code is under Public Domain License.

  Hardware Connections
  ======================
  Push Button to GPIO 33 pulled down with a 10K Ohm
  resistor

  NOTE:
  ======
  Only RTC IO can be used as a source for external wake
  source. They are pins: 0,2,4,12-15,25-27,32-39.

  Author:
  Pranav Cherukupalli <cherukupallip@gmail.com>
*/
#include "driver/rtc_io.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>
#include <time.h>

#define BUTTON_PIN_BITMASK(GPIO) (1ULL << GPIO)  // 2 ^ GPIO_NUMBER in hex

#define uS_TO_S_FACTOR 1000000ULL /* Conversion factor for micro seconds to seconds */
#define TIME_TO_SLEEP  10        /* Time ESP32 will go to sleep (in seconds) */

// Define bitmask for multiple GPIOs
//uint64_t bitmask = BUTTON_PIN_BITMASK(WAKEUP_GPIO_4) | BUTTON_PIN_BITMASK(rainSensorPin);

RTC_DATA_ATTR int bootCount = 0;

// WLAN-Daten
const char* ssid = "nom_du_resau";
const char* password = "mot_de_passe";
const char* SERVER_URL = "http://IP_du_raspberry:3000/api/measurements";

//Wind direction
const int reedSwitchPin_N = 13;
const int reedSwitchPin_NE = 12; 
const int reedSwitchPin_E = 14; 
const int reedSwitchPin_SE = 27; 
const int reedSwitchPin_S = 26; 
const int reedSwitchPin_SW = 25; 
const int reedSwitchPin_W = 33; 
const int reedSwitchPin_NW = 32; 
int direction_vent = 1;

//Rain
RTC_DATA_ATTR unsigned long lastTimeRainmeasure = 0;
RTC_DATA_ATTR int differenceTimeRainMeasure;
RTC_DATA_ATTR int renversement;
#define rainSensorPin GPIO_NUM_15
#define USE_EXT0_WAKEUP          1
int previousRainSensorStatus;
int rainSensorStatus;

Adafruit_BME280 bme;

//Gérer le temps
// Fuseau horaire suisse : UTC+1 en hiver, UTC+2 en été
const char* timezone = "CET-1CEST,M3.5.0/2,M10.5.0/3";
const unsigned long INTERVAL = 300000UL;
// Serveurs NTP
const char* ntpServer1 = "pool.ntp.org";
const char* ntpServer2 = "time.google.com";

/*
Method to print the GPIO that triggered the wakeup
*/
void print_GPIO_wake_up(){
  uint64_t GPIO_reason = esp_sleep_get_ext1_wakeup_status();
  Serial.print("GPIO that triggered the wake up: GPIO ");
  Serial.println((log(GPIO_reason))/log(2), 0);
}

/*
  Method to print the reason by which ESP32 has been awaken from sleep
*/
bool wakedupByRain = false;
void print_wakeup_reason() {
  esp_sleep_wakeup_cause_t wakeup_reason;

  wakeup_reason = esp_sleep_get_wakeup_cause();

  switch (wakeup_reason) {
    case ESP_SLEEP_WAKEUP_EXT0:     
      Serial.println("Wakeup caused by external signal using RTC_IO");
      wakedupByRain = true;
      break;
    case ESP_SLEEP_WAKEUP_EXT1:
      Serial.println("Wakeup caused by external signal using RTC_CNTL");
      wakedupByRain = true;
      break;
    case ESP_SLEEP_WAKEUP_TIMER:
      Serial.println("Wakeup caused by timer");
      wakedupByRain = false;
      delay(100);
      break;
    case ESP_SLEEP_WAKEUP_TOUCHPAD:
      Serial.println("Wakeup caused by touchpad");
      break;
    case ESP_SLEEP_WAKEUP_ULP:
      Serial.println("Wakeup caused by ULP program");
      break;
    default:
      Serial.printf("Wakeup was not caused by deep sleep: %d\n", wakeup_reason);
      wakedupByRain = false;
      delay(100);
      break;
  }
}

// Connexion au serveur NTP pour recuperer l'heure
bool getTime() {

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.print("Connexion au Wi-Fi");

  int attempts = 0;

  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nConnexion Wi-Fi impossible !");
    return false;
  }

  Serial.println("\nWi-Fi connecté.");

  // Synchronisation NTP
  configTzTime(timezone, ntpServer1, ntpServer2);

  struct tm timeinfo;

  attempts = 0;

  while (!getLocalTime(&timeinfo, 1000) && attempts < 20) {
    Serial.println("Attente synchronisation NTP...");
    attempts++;
  }

  if (attempts >= 20) {
    Serial.println("Echec synchronisation NTP !");
    return false;
  }

  Serial.println(&timeinfo, "Heure actuelle : %d/%m/%Y %H:%M:%S");

  return true;
}

//Calculer le temps de la sieste
uint64_t calculateSleepTime() {

  //secondes deepuis le 1er janvier 1970
  time_t now;
  time(&now);

  // Calcul en secondes jusqu'à la prochaine dizaine de minutes pleine
  uint64_t remaining = 600 - (now % 600);

  Serial.printf("Prochain réveil dans %llu secondes.\n", remaining);

  return remaining;
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  Serial.print("Connexion au Wi-Fi");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  unsigned long start = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - start < 20000UL) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Wi-Fi connecte. Adresse ESP32 : ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Wi-Fi indisponible. Nouvel essai plus tard.");
  }
}
//mesure de la vitesse du vent
unsigned long delayTime;
unsigned long previousTime;
float temps = 0;
bool measurment = false;

const int windSpeedPin = 19;
bool readcontactStatu = true;
bool previousReadcontactStatu = true;

float highestTime = 0;
float lowestTime = 0;
float avarageTime = 0;
int numberMeasurment = 0;

void startWindspeedMeasurment() {
  measurment = true;
  previousTime = millis();

  Serial.println("measurment beginns");
}

void measureWindSpeed() {
  unsigned long currentMillis = millis();
  readcontactStatu = digitalRead(windSpeedPin);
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
  previousReadcontactStatu = readcontactStatu;
}

void updateRainStatistics() {
  unsigned long now = time(NULL);
  
  if(now>lastTimeRainmeasure){
    differenceTimeRainMeasure = now-lastTimeRainmeasure;
  }
  Serial.print("Valeur de l'intervalle de la pluie: ");
  Serial.println(differenceTimeRainMeasure);
  lastTimeRainmeasure = time(NULL);
}

void startSleeping(){
  //calculer le temps dans lequel on se reveil
  if (!getTime()) {
    // En cas d'échec, réessayer dans 5 minutes
    Serial.println("Nouvelle tentative dans 5 minutes.");

    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);

    esp_sleep_enable_timer_wakeup(300ULL * 1000000ULL);
    esp_deep_sleep_start();
  }
  struct tm timeinfo;

  if (getLocalTime(&timeinfo)) {
    Serial.println(&timeinfo, "%H:%M:%S");
  }

  // Préparation du Deep Sleep

  uint64_t sleepSeconds = calculateSleepTime();

  // Désactiver le Wi-Fi pour économiser l'énergie
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  Serial.println("Entrée en Deep Sleep...");

  esp_sleep_enable_timer_wakeup(
    sleepSeconds * 1000000ULL
  );
  //falling asleep
  // enable pull-down resistors and disable pull-up resistors
  /*
  esp_sleep_enable_timer_wakeup(TIME_TO_SLEEP * uS_TO_S_FACTOR);
  Serial.println("Setup ESP32 to sleep for every " + String(TIME_TO_SLEEP) + " Seconds");
  */

  //Code pour le wake up avec le reedcontact
  rtc_gpio_deinit(rainSensorPin);
  // Reed ferme = LOW ; reed ouvert = HIGH
  pinMode((int)rainSensorPin, INPUT_PULLUP);
  // Laisser le contact se stabiliser
  delay(30);
  int etat = digitalRead((int)rainSensorPin);
  Serial.print("Etat actuel du reed : ");
  Serial.println(etat == HIGH ? "OUVERT" : "FERME");
  // Configurer le GPIO pour le Deep Sleep.
  // Le pull-up RTC maintient HIGH lorsque le reed est ouvert.
  rtc_gpio_init(rainSensorPin);
  rtc_gpio_set_direction(
      rainSensorPin, RTC_GPIO_MODE_INPUT_ONLY
  );
  rtc_gpio_pullup_en(rainSensorPin);
  rtc_gpio_pulldown_dis(rainSensorPin);
  // Attendre l'etat oppose a l'etat actuel.
  int niveauReveil = (etat == HIGH) ? 0 : 1;
  Serial.print("Prochain niveau de reveil : ");
  Serial.println(niveauReveil == HIGH ? "HIGH" : "LOW");
  esp_sleep_enable_ext0_wakeup(
      rainSensorPin, niveauReveil
  );

  //Go to sleep now
  Serial.println("Going to sleep now");
  esp_deep_sleep_start();
  Serial.println("This will never be printed");
}

// ---------- Lecture et envoi ----------
void sendMeasurement(float wind_speed, float rainfall, int wind_direction) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Pas de Wi-Fi : mesure non envoyee.");
    return;
  }
  //calcule de la vitesse du vent
  float wind_speedConvertion;
  const float exponent = -0.947;
  const float factor = 6.8781;
  if(wind_speed != 0){
    wind_speedConvertion = pow(wind_speed, exponent)*factor;
  }else{
    wind_speedConvertion = wind_speed;
  }
  

  //calcule des précipitations
  float rainfallCovertion;
  const float capacity = 3910;
  const float surface = 2863;
  if (rainfall !=0){
    rainfallCovertion = (capacity*3600)/(surface*rainfall);
  }else{
    rainfallCovertion = rainfall;
  }

  //calcul de la quantité de pluie
  float rainfallquantity;
  if (renversement !=0){
    rainfallquantity = (renversement*capacity)/surface;
  }else{
    rainfallquantity = 0;
  }

  float temperature = bme.readTemperature();
  float humidity = bme.readHumidity();

  // Le BME280 donne la pression en Pa : division par 100
  // pour obtenir des hPa.
  float pressure = bme.readPressure() / 100.0F;

  if (!isfinite(temperature) ||
      !isfinite(humidity) ||
      !isfinite(pressure)) {
    Serial.println("Erreur de lecture du BME280.");
    return;
  }

  // Construire le JSON
  char json[160];

  snprintf(
    json,
    sizeof(json),
    "{\"temperature\":%.2f,\"humidity\":%.2f,\"pressure\":%.2f,\"wind_speed\":%.2f,\"wind_direction\":%i,\"rainfall_intensity\":%.2f,\"rainfall\":%.2f}",
    temperature,
    humidity,
    pressure,
    wind_speedConvertion,
    wind_direction,
    rainfallCovertion,
    rainfallquantity
  );

  Serial.print("Mesures : ");
  Serial.println(json);

  Serial.println("Tentative d'envoie au serveur...");
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);

  if (!http.begin(SERVER_URL)) {
    Serial.println("Impossible d'initialiser HTTP.");
    return;
  }

  http.addHeader("Content-Type", "application/json");

  int httpCode = http.POST(
    reinterpret_cast<uint8_t*>(json),
    strlen(json)
  );

  if (httpCode > 0) {
    Serial.print("Reponse du serveur : ");
    Serial.println(httpCode);

    Serial.println(http.getString());
  } else {
    Serial.print("Echec de l'envoi : ");
    Serial.println(HTTPClient::errorToString(httpCode));
  }

  http.end();
  
}

void checkForRainSensorChanges(){
  rainSensorStatus = digitalRead(rainSensorPin);
  if(previousRainSensorStatus != rainSensorStatus){
    Serial.print(previousRainSensorStatus);
    Serial.println(rainSensorStatus);
    updateRainStatistics();
    renversement = renversement + 1;
    Serial.print("Reversements : ");
    Serial.println(renversement);
    Serial.println("De l'eau a coule");
    previousRainSensorStatus = rainSensorStatus;
  }
}

void updateWindDirection(){
  pinMode(reedSwitchPin_N, INPUT_PULLUP);
  pinMode(reedSwitchPin_NE, INPUT_PULLUP);
  pinMode(reedSwitchPin_E, INPUT_PULLUP);
  pinMode(reedSwitchPin_SE, INPUT_PULLUP);
  pinMode(reedSwitchPin_S, INPUT_PULLUP);
  pinMode(reedSwitchPin_SW, INPUT_PULLUP);
  pinMode(reedSwitchPin_W, INPUT_PULLUP);
  pinMode(reedSwitchPin_NW, INPUT_PULLUP);
  int switchState_N = 0; 
  int switchState_NE = 0; 
  int switchState_E = 0; 
  int switchState_SE = 0; 
  int switchState_S = 0; 
  int switchState_SW = 0; 
  int switchState_W = 0; 
  int switchState_NW = 0; 
  switchState_N = digitalRead(reedSwitchPin_N);
  switchState_NE = digitalRead(reedSwitchPin_NE);
  switchState_E = digitalRead(reedSwitchPin_E);
  switchState_SE = digitalRead(reedSwitchPin_SE);
  switchState_S = digitalRead(reedSwitchPin_S);
  switchState_SW = digitalRead(reedSwitchPin_SW);
  switchState_W = digitalRead(reedSwitchPin_W);
  switchState_NW = digitalRead(reedSwitchPin_NW);
  if(switchState_N == LOW){
    Serial.println("Direction N");
    direction_vent = 1;
    
  }else if (switchState_NE == LOW) {
    Serial.println("Direction NE");
    direction_vent = 2;
    
  }else if (switchState_E == LOW) {
    Serial.println("Direction E");
    direction_vent = 3;
    
  }else if (switchState_SE == LOW) {
    Serial.println("Direction SE");
    direction_vent = 4;
    
  }else if (switchState_S == LOW) {
    Serial.println("Direction S");
    direction_vent = 5;
    
  }else if (switchState_SW == LOW) {
    Serial.println("Direction SW");
    direction_vent =6;
    
  }else if (switchState_W == LOW) {
    Serial.println("Direction W");
    direction_vent = 7;
    
  }else if (switchState_NW == LOW) {
    Serial.println("Direction NW");
    direction_vent = 8;
  }else{
    Serial.println("Erreur lors de la lecture de la direction du vent");
  }
}
void setup() {
  Serial.begin(115200);
  //Increment boot number and print it every reboot
  ++bootCount;
  Serial.println("Boot number: " + String(bootCount));
  pinMode(rainSensorPin, INPUT_PULLUP);
  previousRainSensorStatus = digitalRead(rainSensorPin);

  //Print the wakeup reason for ESP32
  print_wakeup_reason();
  //si wakeup_reason == ext1
  if(wakedupByRain){
    Serial.println("Wakeup ext1");
    updateRainStatistics();
    renversement = renversement + 1;
    delay(100);
  }else{
    Serial.println("Wakeup normal");
    delay(100);
    Wire.begin();

  //vitesse du vent
  pinMode(windSpeedPin, INPUT_PULLUP);

  int i = 0;
  Serial.println("Boucle du vent...");
  while (i<10000){
    i+=1;
    measureWindSpeed();
    checkForRainSensorChanges();
    delay(1);
  }
  

  //BME280
  if (!bme.begin(0x76)) {
    if (!bme.begin(0x77)) {
      Serial.println("BME280 introuvable !");
      /*
      while (true) {
        delay(1000);
      }
      */
    }
  }

  Serial.println("BME280 detecte.");
  updateWindDirection();

  connectWiFi();

  sendMeasurement(avarageTime, differenceTimeRainMeasure, direction_vent);
  delay(1000);
  //remettre les variables a 0
  renversement = 0;
  }
  startSleeping();
}

void loop() {
  //This is not going to be called
}