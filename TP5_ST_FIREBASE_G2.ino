//TP5_ST
//G2  FRACCARO RIVAS GUZMAN


#define ENABLE_USER_AUTH
#define ENABLE_DATABASE

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <FirebaseClient.h>
#include "time.h"

// --- WIFI Y FIREBASE ---
#define WIFI_SSID "MECA-IoT"
#define WIFI_PASSWORD "IoT$2025"
#define API_KEY "AIzaSyCIhwUwwUeEFq_AtQw95R0cvnW4yfqq2vk"
#define DATABASE_URL "https://fir-mirko-14b30-default-rtdb.firebaseio.com/"
#define USER_EMAIL "rivasvalen9807@gmail.com"
#define USER_PASSWORD "optimusprime"

// --- PINS ---
#define DHTPIN 23
#define DHTTYPE DHT11
#define PIN_BOTON1 34
#define PIN_BOTON2 35
#define PIN_LED 25

// --- ESTADOS ---
#define PANTALLA_1 0
#define PANTALLA_2 1
#define ESTADO_AUMENTAR_UMB 3
#define ESTADO_DISMINUIR_UMB 4
#define ESTADO_INTERMEDIO_P2_P1 10
#define ESTADO_INTERMEDIO_P1_P2 11

#define INTERVALO 1000

// --- OBJETOS ---
DHT dht(DHTPIN, DHTTYPE);
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// --- FIREBASE ---
UserAuth user_auth(API_KEY, USER_EMAIL, USER_PASSWORD);

FirebaseApp app;  // objeto que maneja toda la app de firebase

WiFiClientSecure ssl_client;

using AsyncClient = AsyncClientClass;
AsyncClient aClient(ssl_client);
RealtimeDatabase Database;
JsonWriter writer;
object_t jsonData, obj1, obj2;
String uid, databasePath;

// --- VARIABLES ---
int estadoActual = PANTALLA_1;
int umbralTemperatura = 23;
unsigned long tiempoUltimoCambio = 0;
unsigned long tiempoUltimoEnvio = 0;
int intervaloFirebase = 30000;

const char *ntpServer = "pool.ntp.org";
const long gmtOffset_sec = -10800;  // GMT-3 Argentina
const int daylightOffset_sec = 0;

// --- FUNCIONES ---
void mostrarPantallaTemp(float temperatura, int umbral);
void mostrarPantallaConfig();
void processData(AsyncResult &aResult);
unsigned long getTime();

// --- SETUP ---
void setup() {
  Serial.begin(115200);

  // Iniciar sensores y pantalla
  dht.begin();
  u8g2.begin();

  // Configurar pines
  pinMode(PIN_BOTON1, INPUT);
  pinMode(PIN_BOTON2, INPUT);
  pinMode(PIN_LED, OUTPUT);

  // Iniciar WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Conectando a WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(1000);
  }
  Serial.println("\nConectado!");

  // Tiempo NTP
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  // SSL
  ssl_client.setInsecure();
  ssl_client.setConnectionTimeout(1000);
  ssl_client.setHandshakeTimeout(5);

  // Firebase
  initializeApp(aClient, app, getAuth(user_auth), processData, "auth");
  app.getApp<RealtimeDatabase>(Database);
  Database.url(DATABASE_URL);
}

// --- LOOP ---
void loop() {


  app.loop();

  float temperatura = dht.readTemperature();
  unsigned long tempTime = getTime();

  int estadoBoton1 = digitalRead(PIN_BOTON1);
  int estadoBoton2 = digitalRead(PIN_BOTON2);
  unsigned long ahora = millis();

  if (temperatura > umbralTemperatura)
    digitalWrite(PIN_LED, HIGH);
  else
    digitalWrite(PIN_LED, LOW);

  if (app.ready()) {
    if (ahora - tiempoUltimoEnvio >= intervaloFirebase) {
      tiempoUltimoEnvio = ahora;

      unsigned long timestamp = getTime();
      uid = app.getUid().c_str();
      String parentPath = "/datos/" + uid + "/" + String(timestamp);

      writer.create(obj1, "/temperatura", temperatura);
      writer.create(obj2, "/timestamp", tempTime);
      writer.join(jsonData, 2, obj1, obj2);
      Serial.println(String(timestamp));

      Database.set<object_t>(aClient, parentPath, jsonData, processData, "enviar_datos");
    }
  }

  // MÁQUINA DE ESTADOS
  switch (estadoActual) {
    case PANTALLA_1:
      if (ahora - tiempoUltimoCambio > INTERVALO) {
        tiempoUltimoCambio = ahora;
        mostrarPantallaTemp(temperatura, umbralTemperatura);
      }
      if (estadoBoton1 == LOW && estadoBoton2 == LOW) {
        estadoActual = ESTADO_INTERMEDIO_P1_P2;
      }
      break;

    case PANTALLA_2:
      if (ahora - tiempoUltimoCambio > INTERVALO) {
        tiempoUltimoCambio = ahora;
        mostrarPantallaConfig();

      }
      
      if (estadoBoton1 == LOW && estadoBoton2 == HIGH) {
        estadoActual = ESTADO_AUMENTAR_UMB;
      }
      if (estadoBoton2 == LOW && estadoBoton1 == HIGH) {
        estadoActual = ESTADO_DISMINUIR_UMB;
      }
      if (estadoBoton1 == LOW && estadoBoton2 == LOW) {
        estadoActual = ESTADO_INTERMEDIO_P2_P1;
      }
      break;

    case ESTADO_INTERMEDIO_P1_P2:
      if (estadoBoton1 == HIGH && estadoBoton2 == HIGH) {
        estadoActual = PANTALLA_2;
      }
      break;

    case ESTADO_AUMENTAR_UMB:
      if (estadoBoton1 == HIGH && estadoBoton2 == HIGH) {
        intervaloFirebase += 30000;
        estadoActual = PANTALLA_2;
      }
      if (estadoBoton1 == LOW && estadoBoton2 == LOW) {
        estadoActual = ESTADO_INTERMEDIO_P2_P1;
      }
      break;

    case ESTADO_DISMINUIR_UMB:
      if (estadoBoton1 == HIGH && estadoBoton2 == HIGH) {
        intervaloFirebase -= 30000;
        if (intervaloFirebase <= 0)
          intervaloFirebase = 30000;
        estadoActual = PANTALLA_2;
      }
      if (estadoBoton1 == LOW && estadoBoton2 == LOW) {
        estadoActual = ESTADO_INTERMEDIO_P2_P1;
      }

      break;

    case ESTADO_INTERMEDIO_P2_P1:
      if (estadoBoton1 == HIGH && estadoBoton2 == HIGH) {
        estadoActual = PANTALLA_1;
      }
      break;
  }
}

// --- FUNCIONES AUXILIARES ---
void mostrarPantallaTemp(float temperatura, int umbral) {
  char tempStr[8];
  char umbStr[8];
  sprintf(tempStr, "%.1f", temperatura);
  sprintf(umbStr, "%d", umbral);

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_helvB10_tf);
  u8g2.drawStr(10, 10, "Temperatura:");
  u8g2.drawStr(10, 30, tempStr);
  u8g2.drawStr(10, 50, "Umbral:");
  u8g2.drawStr(10, 65, umbStr);
  u8g2.sendBuffer();
}

void mostrarPantallaConfig() {
  char buffer[8];
  sprintf(buffer, "%d", intervaloFirebase / 1000);
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_helvB10_tf);
  u8g2.drawStr(5, 20, "Intervalo (s):");
  u8g2.drawStr(5, 45, buffer);
  u8g2.sendBuffer();
}

unsigned long getTime() {
  time_t now;
  struct tm timeinfo;
  time(&now);
  return now;
}

void processData(AsyncResult &aResult) {
  if (!aResult.isResult())
    return;

  if (aResult.isEvent())
    Firebase.printf("Event task: %s, msg: %s, code: %d\n", aResult.uid().c_str(), aResult.eventLog().message().c_str(), aResult.eventLog().code());

  if (aResult.isDebug())
    Firebase.printf("Debug task: %s, msg: %s\n", aResult.uid().c_str(), aResult.debug().c_str());

  if (aResult.isError())
    Firebase.printf("Error task: %s, msg: %s, code: %d\n", aResult.uid().c_str(), aResult.error().message().c_str(), aResult.error().code());

  if (aResult.available())
    Firebase.printf("task: %s, payload: %s\n", aResult.uid().c_str(), aResult.c_str());
}
