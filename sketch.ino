#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

// ==========================================
// 1. CONFIGURAÇÕES DE PINAGEM E HARDWARE
// ==========================================
#define DHTPIN 4
#define DHTTYPE DHT22
#define POTPIN 34
#define PIN_RED 25
#define PIN_GREEN 32
#define PIN_BLUE 33
#define RELAY_PIN 26
#define BUZZER_PIN 27

// Configurações base para o PWM (Novo Padrão ESP32 Core 3.x)
const int freq = 5000;
const int resolution = 8;

// ==========================================
// 2. CONFIGURAÇÕES DE REDE E ADAFRUIT IO
// ==========================================
const char* ssid = "Wokwi-GUEST";
const char* password = "";

// Substitua pelas suas credenciais do Adafruit IO
const char* mqtt_server = "io.adafruit.com";
const char* aio_username = "nago";
const char* aio_key = "aio_yAAC14PY67YFnp0iPkU4YHKSFXFP";

const char* feed_temp = "nago/feeds/temperatura";
const char* feed_umid = "nago/feeds/umidade";
const char* feed_co2 = "nago/feeds/co2";
const char* feed_estado = "nago/feeds/estado_ambiente";
const char* feed_exaustor = "nago/feeds/status_exaustor";

WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHTPIN, DHTTYPE);

// ==========================================
// 3. VARIÁVEIS GLOBAIS E TIMERS (MILLIS)
// ==========================================
unsigned long lastReadTime = 0;
unsigned long lastMqttTime = 0;
unsigned long lastReconnectAttempt = 0;
const long sensorInterval = 2000; 
const long mqttInterval = 5000;   

float temp = 0.0;
float umid = 0.0;
int co2_ppm = 400;
String estadoAtual = "NORMAL";

// ==========================================
// 4. INICIALIZAÇÃO DE REDE E RECONEXÃO
// ==========================================
void setup_wifi() {
  Serial.print("Conectando a ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi conectado! IP: ");
  Serial.println(WiFi.localIP());
}

boolean reconnect() {
  String clientId = "SmartIndoor-";
  clientId += String(random(0xffff), HEX);
  
  if (client.connect(clientId.c_str(), aio_username, aio_key)) {
    Serial.println("Conectado ao Adafruit IO!");
    return true;
  }
  Serial.print("Falha na conexao MQTT, rc=");
  Serial.print(client.state());
  Serial.println(" -> Mantendo processamento em Edge...");
  return false;
}

// ==========================================
// 5. MÓDULO DE AQUISIÇÃO (SENSORS)
// ==========================================
void readSensors() {
  temp = dht.readTemperature();
  umid = dht.readHumidity();
  
  int analogValue = analogRead(POTPIN);
  co2_ppm = map(analogValue, 0, 4095, 400, 2000);

  if (isnan(temp) || isnan(umid)) {
    Serial.println("Aviso: Falha na leitura do DHT22!");
  }
}

// ==========================================
// 6. MÓDULO DE ATUAÇÃO E LÓGICA DE ESTADOS
// ==========================================
void setColor(int r, int g, int b) {
  // Nova sintaxe Core 3.x: envia o PWM direto para o pino
  ledcWrite(PIN_RED, r);
  ledcWrite(PIN_GREEN, g);
  ledcWrite(PIN_BLUE, b);
}

void evaluateEnvironment() {
  if (co2_ppm > 1000 || temp > 30.0) {
    estadoAtual = "CRITICO";
    setColor(255, 0, 0);            
    digitalWrite(RELAY_PIN, HIGH);  
    digitalWrite(BUZZER_PIN, HIGH); 
    
  } else if ((co2_ppm >= 800 && co2_ppm <= 1000) || (temp >= 28.0 && temp <= 30.0)) {
    estadoAtual = "ATENCAO";
    setColor(255, 255, 0);          
    digitalWrite(RELAY_PIN, HIGH);  
    digitalWrite(BUZZER_PIN, LOW);  
    
  } else {
    estadoAtual = "NORMAL";
    setColor(0, 255, 0);            
    digitalWrite(RELAY_PIN, LOW);   
    digitalWrite(BUZZER_PIN, LOW);  
  }
}

// ==========================================
// 7. MÓDULO DE PUBLICAÇÃO (NUVEM)
// ==========================================
void publishData() {
  char tempStr[8];
  char umidStr[8];
  char co2Str[8];
  char atuadorStr[2];
  
  dtostrf(temp, 1, 2, tempStr);
  dtostrf(umid, 1, 2, umidStr);
  itoa(co2_ppm, co2Str, 10);
  itoa(digitalRead(RELAY_PIN), atuadorStr, 10);

  client.publish(feed_temp, tempStr);
  client.publish(feed_umid, umidStr);
  client.publish(feed_co2, co2Str);
  client.publish(feed_estado, estadoAtual.c_str());
  client.publish(feed_exaustor, atuadorStr);
  
  Serial.print("Telemetria enviada -> Temp: ");
  Serial.print(tempStr);
  Serial.print("C | CO2: ");
  Serial.print(co2Str);
  Serial.print("ppm | Estado: ");
  Serial.println(estadoAtual);
}

// ==========================================
// 8. SETUP GERAL
// ==========================================
void setup() {
  Serial.begin(115200);
  
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  
  // NOVA API DE PWM DO ESP32 (Core 3.x)
  ledcAttach(PIN_RED, freq, resolution);
  ledcAttach(PIN_GREEN, freq, resolution);
  ledcAttach(PIN_BLUE, freq, resolution);
  
  dht.begin();
  
  setup_wifi();
  client.setServer(mqtt_server, 1883);
}

// ==========================================
// 9. LOOP PRINCIPAL (ASSÍNCRONO)
// ==========================================
void loop() {
  unsigned long now = millis();

  if (!client.connected()) {
    if (now - lastReconnectAttempt > 5000) {
      lastReconnectAttempt = now;
      if (reconnect()) {
        lastReconnectAttempt = 0;
      }
    }
  } else {
    client.loop();
  }

  if (now - lastReadTime >= sensorInterval) {
    lastReadTime = now;
    readSensors();
    evaluateEnvironment();
  }

  if (client.connected() && (now - lastMqttTime >= mqttInterval)) {
    lastMqttTime = now;
    publishData();
  }
}