#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ================= НАСТРОЙКИ ПОДКЛЮЧЕНИЙ =================
#define OLED_DC    21
#define OLED_CS    22
#define OLED_RESET 19
#define DHTPIN 5
#define DHTTYPE DHT11


// ================= НАСТРОЙКИ Wi-Fi И MQTT =================

// ================= ИНТЕРВАЛЫ ВРЕМЕНИ (мс) =================
unsigned long lastPublish = 0;
unsigned long lastDisplayUpdate = 0;
const long publishInterval = 60000;     // публикация раз в 60 секунд
const long displayInterval = 60000;      // обновление дисплея раз в 60 секунд (можно уменьшить)

// ================= ГЛОБАЛЬНЫЕ ОБЪЕКТЫ =================
WiFiClient espClient;
PubSubClient client(espClient);
Adafruit_SSD1306 display(128, 64, &SPI, OLED_DC, OLED_RESET, OLED_CS);
DHT dht(DHTPIN, DHTTYPE);

#ifndef LED_BUILTIN
#define LED_BUILTIN 2
#endif

// ================= ПОСЛЕДНИЕ УСПЕШНЫЕ ЗНАЧЕНИЯ =================
float last_h = NAN;
float last_t = NAN;

// ================= НАСТРОЙКА Wi-Fi =================
void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("Connecting to Wi-Fi: ");
  Serial.println(ssid);

  WiFi.begin(ssid, wifi_password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.println("Wi-Fi connected!");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
}

// ================= ОБРАБОТКА ВХОДЯЩИХ MQTT СООБЩЕНИЙ =================
void callback(char* topic, byte* message, unsigned int length) {
  Serial.print("New command on topic: ");
  Serial.println(topic);

  String messageTemp;
  for (int i = 0; i < length; i++) {
    messageTemp += (char)message[i];
  }
  Serial.println("Content: " + messageTemp);

  if (String(topic) == topic_subscribe) {
    if (messageTemp == "ON") {
      Serial.println("LED on");
      digitalWrite(LED_BUILTIN, HIGH);
    } else if (messageTemp == "OFF") {
      Serial.println("LED off");
      digitalWrite(LED_BUILTIN, LOW);
    }
  }
}

// ================= ПЕРЕПОДКЛЮЧЕНИЕ К MQTT =================
void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting to MQTT broker...");
    if (client.connect("ESP32Client", mqtt_user, mqtt_password)) {
      Serial.println("Connected!");
      client.subscribe(topic_subscribe);
      Serial.print("Subscribed to topic: ");
      Serial.println(topic_subscribe);
    } else {
      Serial.print("Failed, rc=");
      Serial.print(client.state());
      Serial.println(" retry in 5 seconds");
      delay(5000);
    }
  }
}

// ================= ИНИЦИАЛИЗАЦИЯ =================
void setup() {
  Serial.begin(115200);
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);   // убедимся, что светодиод выключен

  dht.begin();

  // Инициализация дисплея
  if (!display.begin()) {
    Serial.println(F("SSD1306 not found"));
    for (;;); // зависаем, если дисплей не работает
  }
  // Сразу выключаем дисплей для экономии энергии
  display.ssd1306_command(SSD1306_DISPLAYOFF);

  // Кратковременно покажем приветствие при старте
  display.ssd1306_command(SSD1306_DISPLAYON);
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("SPI OLED OK...");
  display.println("DHT OK...");
  display.display();
  delay(2000);
  display.ssd1306_command(SSD1306_DISPLAYOFF);

  // Подключение к Wi-Fi
  setup_wifi();

  // Энергосберегающие настройки Wi-Fi и CPU
  WiFi.setSleep(true);
  setCpuFrequencyMhz(80);

  // Настройка MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

// ================= ОСНОВНОЙ ЦИКЛ =================
void loop() {
  // Поддержка MQTT соединения
  if (!client.connected()) {
    reconnect();
  }
  client.loop();

  unsigned long now = millis();

  // 1. Публикация данных по расписанию
  if (now - lastPublish >= publishInterval) {
    lastPublish = now;


    float h = dht.readHumidity();
    float t = dht.readTemperature();

    if (!isnan(h) && !isnan(t)) {
      last_h = h;
      last_t = t;

      StaticJsonDocument<200> doc;
      doc["device"] = "esp32_1";
      doc["temperature"] = t;
      doc["humidity"] = h;

      String payload;
      serializeJson(doc, payload);

      if (client.publish(topic_publish, payload.c_str())) {
        Serial.println("Data published: " + payload);
      } else {
        Serial.println("Publish error");
      }
    } else {
      Serial.println("DHT read error");
    }
  }

  // 2. Обновление дисплея по расписанию
  if (now - lastDisplayUpdate >= displayInterval) {
    lastDisplayUpdate = now;

    // Включаем дисплей
    display.ssd1306_command(SSD1306_DISPLAYON);

    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("Humidity:");
    if (!isnan(last_h)) {
      display.print(last_h);
      display.println(" %");
    } else {
      display.println("No data");
    }
    display.println("Temperature:");
    if (!isnan(last_t)) {
      display.print(last_t);
      display.println(" C");
    } else {
      display.println("No data");
    }
    display.display();

    // Даём время прочитать информацию (можно регулировать)
    delay(2000);

    // Выключаем дисплей для экономии
    display.ssd1306_command(SSD1306_DISPLAYOFF);
  }

  // Небольшая задержка для снижения нагрузки на CPU
  delay(10);
}
