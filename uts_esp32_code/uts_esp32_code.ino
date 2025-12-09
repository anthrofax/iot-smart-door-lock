/* Fill-in information from Blynk Device Info here */
#define BLYNK_TEMPLATE_ID "TMPL61xvfpIPa"
#define BLYNK_TEMPLATE_NAME "Quickstart Device"
#define BLYNK_AUTH_TOKEN "PBUUoJAHYgS6UdX1cx8-OWhQJVnaIwqp"

#include <WiFi.h>
#include <PubSubClient.h>
#include <SPI.h>
#include <MFRC522.h>
#include <ESP32Servo.h>
#include <BlynkSimpleEsp32.h>
#include <WebServer.h>
#include <LittleFS.h>
#include "esp_heap_caps.h"

#define MAX_IMAGE_SIZE 16000

// --- Konfigurasi WiFi ---
// const char *ssid = "Reriska01";
// const char *password = "r3r15k401";

const char *ssid = "anthrofax";
const char *password = "jakarta123";

// --- Konfigurasi MQTT ---
const char *mqtt_server = "broker.hivemq.com";  // Ganti dengan broker Anda
const int mqtt_port = 1883;                     // Ganti jika menggunakan port lain (misalnya 8883 untuk TLS)
String clientId = "esp32_lockwise_main";        // ID unik untuk ESP32 ini

// Topik MQTT
const char *topic_door_status_publish = "lockwise/door/status";      // Topik untuk publish status pintu
const char *topic_door_control_subscribe = "lockwise/door/control";  // Topik untuk subscribe perintah buka/kunci

WebServer server(8080);
char imageUrl[256] = "192.168.100.25/image.jpg";  // Ganti dengan IP ESP32 DevKit Anda
String local_IP;

char cameraLogMessageBuffer[200];  // Buffer untuk menyusun pesan log kamera

// --- Pin Definitions ---
#define RST_PIN 21
#define SS_PIN 5
#define SERVO_PIN 4
#define BUZZER_PIN 22
#define REED_SWITCH_PIN 14

// --- Inisialisasi komponen ---
WiFiClient espClient;  // Klien WiFi untuk MQTT

PubSubClient client(espClient);  // Klien MQTT
MFRC522 rfid(SS_PIN, RST_PIN);
Servo myServo;

// Daftar kartu yang diizinkan (UID 4-byte)
byte authorizedUID_4byte[][4] = {
  { 0xE2, 0xA2, 0xD5, 0x05 },  // Kartu 1
};

// Daftar kartu yang diizinkan (UID 7-byte)
byte authorizedUID_7byte[][7] = {
  { 0x04, 0x3B, 0x17, 0x42, 0xFD, 0x6E, 0x80 }  // Contoh kartu 7-byte
};


// --- Variabel Global ---
bool isLocked = true;
unsigned long unlockTime = 0;
const unsigned long lockDelay = 5000;  // Durasi pintu terbuka sebelum otomatis mengunci (ms)

// --- Task Handles ---
TaskHandle_t TaskRFID;
TaskHandle_t TaskReedSwitch;
TaskHandle_t TaskServo;
TaskHandle_t TaskMQTT;  // Ganti dari TaskBlynk dan TaskWebServer
TaskHandle_t TaskSerial;
TaskHandle_t TaskSerial2;
TaskHandle_t TaskBlynk;

// --- Fungsi-fungsi Prototipe ---
void unlockLock();
void lockLock();
void triggerBuzzer();
void publishDoorStatus();
void mqttCallback(char *topic, byte *payload, unsigned int length);
void mqttConnect();
void triggerCameraCapture();

// Di atas setup()
byte *buffer = (byte *)heap_caps_malloc(MAX_IMAGE_SIZE, MALLOC_CAP_SPIRAM);
int imageLength = 0;
bool receivingImage = false;

void setup() {
  Serial.begin(9600);
  Serial2.begin(9600, SERIAL_8N1, 16, 17);  // Jika Anda tidak menggunakan komunikasi serial ke ESP32-CAM, baris ini bisa dihapus

  // Inisialisasi SPI dan i
  SPI.begin();
  rfid.PCD_Init();

  // Inisialisasi servo
  myServo.attach(SERVO_PIN);
  myServo.write(0);  // Awalnya terkunci

  // Inisialisasi pin
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(REED_SWITCH_PIN, INPUT_PULLUP);

  // Inisialisasi WiFi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Connected to WiFi. IP address: ");
  Serial.print(WiFi.localIP());
  local_IP = WiFi.localIP().toString();
  Serial.println(F("' to connect"));

  if (!LittleFS.begin(true)) {
    Serial.println("Gagal memulai LittleFS");
  } else {
    Serial.println("LittleFS dimulai");
  }

  server.on("/image.jpg", []() {
    File file = LittleFS.open("/image.jpg", "r");
    if (file) {
      server.streamFile(file, "image/jpeg");
      file.close();
    } else {
      server.send(404, "text/plain", "File not found");
    }
  });

  server.begin();
  Serial.println("HTTP Server berjalan di http://" + WiFi.localIP().toString());

  // Inisialisasi Blynk
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, password);
  unsigned long startTime = millis();
  while (Blynk.connect() == false) {
    if (millis() - startTime > 10000) {
      Serial.println("Gagal terhubung ke Blynk. Restarting...");
      ESP.restart();
    }
  }
  Serial.println("Terhubung ke Blynk!");

  // Konfigurasi MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);  // Set fungsi callback untuk pesan masuk

  // Buat tasks
  xTaskCreatePinnedToCore(TaskRFIDCode, "TaskRFID", 4096, NULL, 1, &TaskRFID, 0);
  xTaskCreatePinnedToCore(TaskReedSwitchCode, "TaskReedSwitch", 4096, NULL, 1, &TaskReedSwitch, 0);
  // xTaskCreatePinnedToCore(TaskServoCode, "TaskServo", 4096, NULL, 1, &TaskServo, 0); //auto lock
  xTaskCreatePinnedToCore(TaskMQTTCode, "TaskMQTT", 4096, NULL, 1, &TaskMQTT, 1);  // Task MQTT di Core 1
  xTaskCreatePinnedToCore(TaskSerialCode, "TaskSerial", 4096, NULL, 1, &TaskSerial, 1);
  xTaskCreatePinnedToCore(TaskSerial2Code, "TaskSerial2", 4096, NULL, 1, &TaskSerial2, 1);
  xTaskCreatePinnedToCore(TaskBlynkCode, "TaskBlynk", 4096, NULL, 1, &TaskBlynk, 1);

  Serial.println("Setup selesai.");
}

void loop() {
  // Loop utama kosong karena semua logika di handle oleh tasks
  delay(1000);  // Delay kecil untuk mencegah watchdog reset jika loop tidak kosong sepenuhnya
}

// --- Task untuk RFID ---
void TaskRFIDCode(void *pvParameters) {
  for (;;) {
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
      bool isAuthorized = false;
      if (rfid.uid.size == 4) {
        for (int i = 0; i < sizeof(authorizedUID_4byte) / sizeof(authorizedUID_4byte[0]); i++) {
          if (memcmp(rfid.uid.uidByte, authorizedUID_4byte[i], 4) == 0) {
            isAuthorized = true;
            break;
          }
        }
      } else if (rfid.uid.size == 7) {
        for (int i = 0; i < sizeof(authorizedUID_7byte) / sizeof(authorizedUID_7byte[0]); i++) {
          if (memcmp(rfid.uid.uidByte, authorizedUID_7byte[i], 7) == 0) {
            isAuthorized = true;
            break;
          }
        }
      }

      if (isAuthorized) {
        Serial.println("RFID: Akses Diterima. Pintu Terbuka.");
        testServo();  // Fungsi ini sekarang akan memicu publish status
        // Blynk.virtualWrite(V1, "UNLOCKED"); // Hapus
      } else {
        Serial.println("RFID: Akses Ditolak.");
        triggerBuzzer();
        // Blynk.virtualWrite(V1, "LOCKED"); // Hapus
      }

      rfid.PICC_HaltA();
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// --- Task untuk Reed Switch ---
void TaskReedSwitchCode(void *pvParameters) {
  static bool lastReedState = digitalRead(REED_SWITCH_PIN);  // Gunakan static untuk menyimpan nilai sebelumnya
  for (;;) {
    int reedState = digitalRead(REED_SWITCH_PIN);
    // Reed Switch LOW = Tertutup/Terkunci, HIGH = Terbuka/Tidak Terkunci
    bool currentIsLocked = (reedState == LOW);

    if (currentIsLocked != lastReedState) {  // Jika status berubah
      lastReedState = currentIsLocked;
      isLocked = currentIsLocked;  // Update variabel global isLocked
      publishDoorStatus();         // Publish status baru ke MQTT
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// --- Task untuk Servo (Auto-lock) ---
// void TaskServoCode(void *pvParameters) {
//   for (;;) {
//     if (!isLocked && millis() - unlockTime >= lockDelay) {
//       Serial.println("Auto-lock triggered.");
//       lockLock();  // Fungsi ini sekarang akan memicu publish status
//       // Blynk.virtualWrite(V1, "LOCKED"); // Hapus
//     }
//     vTaskDelay(pdMS_TO_TICKS(100));
//   }
// }

// --- Task untuk MQTT ---
void TaskMQTTCode(void *pvParameters) {
  for (;;) {
    mqttConnect();  // Pastikan tetap terhubung
    if (client.connected()) {
      client.loop();  // Proses pesan masuk dan kirim pesan pending
    }
    vTaskDelay(pdMS_TO_TICKS(10));  // Delay kecil untuk task
  }
}

// --- Task untuk Serial (Opsional, bisa dihapus jika tidak digunakan) ---
// /*
void TaskSerialCode(void *pvParameters) {
  for (;;) {
    if (Serial.available()) {
      String command = Serial.readStringUntil('\n');
      command.trim();
      if (command == "BUZZER_TEST") {
        testBuzzer();
      } else if (command == "SERVO_TEST") {
        testServo();
      } else if (command == "CAMERA_CAPTURE") {
        Serial.println("Serial Monitor: Trigger kamera...");
        triggerCameraCapture();
      } else if (command == "PIR_TRIGGER") {
        Serial.println("Gerakan terdeteksi! Mengambil gambar...");
        Serial2.println("CAPTURE");

        delay(1000);  // Tunggu gambar dari ESP32-CAM
        if (Serial2.available() > 0) {
          byte *buffer = (byte *)malloc(MAX_IMAGE_SIZE);  // Alokasi memori dinamis
          if (buffer != NULL) {
            int len = 0;
            unsigned long startMillis = millis();

            while (Serial2.available() && len < MAX_IMAGE_SIZE && (millis() - startMillis) < 5000) {
              buffer[len++] = Serial2.read();
            }

            if (len > 0) {
              Serial.printf("Gambar diterima (%d bytes)\n", len);
              saveImage(buffer, len);  // Simpan ke LittleFS
              Serial.println("Image URL: " + String(imageUrl));
              Blynk.virtualWrite(V1, imageUrl);
            }
            free(buffer);  // Lepaskan memori setelah selesai
          } else {
            Serial.println("Gagal alokasi buffer untuk gambar.");
          }
        }
      } else {
        Serial.println("Command tidak dikenal. Gunakan: BUZZER_TEST, SERVO_TEST, CAMERA_CAPTURE, atau PIR_TRIGGER");
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void TaskSerial2Code(void *pvParameters) {
  for (;;) {
    if (Serial2.available()) {
      String command = Serial2.readStringUntil('\n');
      command.trim();
      // Serial.println("Received from CAM: " + command);

      if (command == "flash on") {
        Serial.println("Gerakan terdeteksi! Mengambil gambar...");
        Serial2.println("CAPTURE");
      }

      if (Serial2.available() > 0) {
        byte *buffer = (byte *)malloc(MAX_IMAGE_SIZE);  // Alokasi memori dinamis
        if (buffer != NULL) {
          int len = 0;
          unsigned long startMillis = millis();

          while (Serial2.available() && len < MAX_IMAGE_SIZE && (millis() - startMillis) < 5000) {
            buffer[len++] = Serial2.read();
          }

          if (len > 0) {
            Serial.printf("Gambar diterima (%d bytes)\n", len);
            saveImage(buffer, len);  // Simpan ke LittleFS
            Serial.println("Image URL: " + String(imageUrl));
            Blynk.virtualWrite(V1, imageUrl);
          }
          free(buffer);  // Lepaskan memori setelah selesai
        } else {
          Serial.println("Gagal alokasi buffer untuk gambar.");
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// --- Fungsi untuk membuka kunci ---
void unlockLock() {
  myServo.write(120);  // Gerakkan servo ke posisi terbuka
  isLocked = false;
  unlockTime = millis();  // Catat waktu pembukaan
  Serial.println("Servo: Kunci terbuka.");
  publishDoorStatus();  // Publish status ke MQTT
}

void publishCameraLog() {
  // Siapkan payload JSON
  // Contoh format: {"timestamp": "YYYY-MM-DDTHH:MM:SS.mmmZ", "event": "motion_detected"}
  // Kita bisa gunakan millis() atau setup NTP untuk waktu yang akurat jika diperlukan

  unsigned long currentTime = millis();
  snprintf(cameraLogMessageBuffer, sizeof(cameraLogMessageBuffer),
           "{\"timestamp\":\"%lu\",\"event\":\"motion_detected\"}", currentTime);
  String status = isLocked ? "locked" : "unlocked";

  if (client.connected()) {
    boolean result = client.publish("lockwise/camera/log", status.c_str(), false);  // Biasanya tidak perlu retained untuk log
    if (result) {
      Serial.println("MQTT: Log kamera dipublish -> ");
      Serial.println(cameraLogMessageBuffer);  // Tampilkan payload untuk debugging
    } else {
      Serial.println("MQTT: Gagal publish log kamera.");
    }
  } else {
    Serial.println("MQTT: Tidak terhubung, tidak bisa publish log kamera.");
  }
}

// --- Fungsi untuk mengunci kembali ---
void lockLock() {
  myServo.write(0);  // Gerakkan servo ke posisi terkunci
  isLocked = true;
  Serial.println("Servo: Kunci terkunci kembali.");
  publishDoorStatus();  // Publish status ke MQTT
}

// --- Fungsi untuk memicu buzzer ---
void triggerBuzzer() {
  digitalWrite(BUZZER_PIN, HIGH);
  delay(500);
  digitalWrite(BUZZER_PIN, LOW);
}

// --- Fungsi untuk publish status pintu ke MQTT ---
void publishDoorStatus() {
  String status = isLocked ? "locked" : "unlocked";

  if (client.connected()) {
    boolean result = client.publish(topic_door_status_publish, status.c_str(), true);  // Gunakan retained message (true) jika perlu
    if (result) {
      Serial.println("MQTT: Status pintu dipublish -> " + status);
    } else {
      Serial.println("MQTT: Gagal publish status pintu.");
    }
  } else {
    Serial.println("MQTT: Tidak terhubung, tidak bisa publish status pintu.");
  }
}

void testBuzzer() {
  Serial.println("Testing buzzer...");
  digitalWrite(BUZZER_PIN, HIGH);
  delay(1000);  // Buzzer nyala 1 detik
  digitalWrite(BUZZER_PIN, LOW);
  Serial.println("Buzzer test completed.");
}

// Tambahkan fungsi test servo
void testServo() {
  Serial.println("Trigger servo...");
  myServo.write(120);  // Buka
  delay(1000);
  myServo.write(0);  // Kunci
  delay(1000);
  Serial.println("Servo test completed.");
}

void saveImage(const byte *data, int len) {
  File file = LittleFS.open("/image.jpg", FILE_WRITE);
  if (file) {
    file.write(data, len);
    file.close();
    // Update URL
    // sprintf(imageUrl, "http://%s/image.jpg", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("Gagal menyimpan gambar.");
  }
}

// --- Fungsi untuk trigger kamera melalui Serial Monitor ---
void triggerCameraCapture() {
  Serial.println("Mengirim command CAPTURE ke ESP32-CAM...");
  Serial2.println("CAPTURE");
  Serial2.flush();  // Pastikan command terkirim
  
  // Tunggu response dari ESP32-CAM (minimal 4 bytes untuk ukuran gambar)
  // Beri waktu untuk ESP32-CAM memproses command dan mengambil gambar
  delay(500);
  
  unsigned long startWait = millis();
  while (Serial2.available() < 4 && (millis() - startWait) < 5000) {
    delay(10);
  }
  
  if (Serial2.available() >= 4) {
    // Baca ukuran gambar (4 bytes)
    uint32_t imageSize = 0;
    Serial2.readBytes((uint8_t*)&imageSize, 4);
    
    Serial.printf("Ukuran gambar yang akan diterima: %d bytes\n", imageSize);
    
    // Pastikan ukuran gambar tidak melebihi MAX_IMAGE_SIZE
    if (imageSize > MAX_IMAGE_SIZE) {
      Serial.printf("Error: Ukuran gambar (%d bytes) melebihi MAX_IMAGE_SIZE (%d bytes)\n", imageSize, MAX_IMAGE_SIZE);
      // Buang data yang tersisa
      while (Serial2.available() > 0) {
        Serial2.read();
      }
      return;
    }
    
    // Alokasi buffer sesuai ukuran gambar
    byte *buffer = (byte *)malloc(imageSize);
    if (buffer != NULL) {
      int len = 0;
      unsigned long startMillis = millis();
      
      // Baca data gambar dari Serial2 dengan timeout 10 detik
      while (len < imageSize && (millis() - startMillis) < 10000) {
        if (Serial2.available() > 0) {
          buffer[len++] = Serial2.read();
        } else {
          delay(10);  // Delay kecil jika belum ada data
        }
      }
      
      if (len == imageSize) {
        Serial.printf("Gambar diterima dari ESP32-CAM (%d bytes)\n", len);
        saveImage(buffer, len);
        sprintf(imageUrl, "http://%s:8080/image.jpg", WiFi.localIP().toString().c_str());
        Serial.println("Image URL: " + String(imageUrl));
        Blynk.virtualWrite(V1, imageUrl);
        publishCameraLog();
      } else {
        Serial.printf("Error: Hanya menerima %d dari %d bytes\n", len, imageSize);
      }
      
      free(buffer);
    } else {
      Serial.println("Gagal alokasi buffer untuk gambar.");
    }
  } else {
    Serial.println("Tidak ada response dari ESP32-CAM. Pastikan ESP32-CAM terhubung dan siap.");
  }
}

// --- Fungsi Callback MQTT untuk menerima pesan ---
void mqttCallback(char *topic, byte *payload, unsigned int length) {
  Serial.print("MQTT: Pesan diterima dari topik [");
  Serial.print(topic);
  Serial.print("] ");
  // Konversi payload ke string
  String message = "";
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  Serial.println(message);

  // Proses pesan berdasarkan topik dan isi pesan
  if (strcmp(topic, topic_door_control_subscribe) == 0) {
    if (message == "unlock") {
      Serial.println("MQTT: Perintah buka pintu diterima.");
      unlockLock();
    } else if (message == "lock") {
      Serial.println("MQTT: Perintah kunci pintu diterima.");
      lockLock();
    } else {
      Serial.println("MQTT: Perintah tidak dikenal: " + message);
    }
  }
  // Tambahkan else if untuk topik lain jika diperlukan
}

// --- Fungsi untuk menghubungkan ke MQTT Broker ---
void mqttConnect() {
  if (!client.connected()) {
    Serial.print("MQTT: Connecting to broker...");
    // Gunakan nama pengguna/kata sandi jika broker membutuhkan
    if (client.connect(clientId.c_str())) {
      Serial.println(" Connected!");
      // Subscribe ke topik kontrol pintu setelah terhubung
      if (client.subscribe(topic_door_control_subscribe)) {
        Serial.println("MQTT: Subscribed to " + String(topic_door_control_subscribe));
      } else {
        Serial.println("MQTT: Failed to subscribe to " + String(topic_door_control_subscribe));
      }
      // Publish status awal saat terhubung
      publishDoorStatus();
    } else {
      Serial.print(" Failed, rc=");
      Serial.print(client.state());
      Serial.println(" Retrying in 5 seconds...");
      delay(5000);
    }
  }
}

void TaskBlynkCode(void *pvParameters) {
  for (;;) {
    Blynk.run();
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// Fungsi untuk kontrol servo dari Blynk
BLYNK_WRITE(V0) {
  int buttonState = param.asInt();
  if (buttonState == 1) {
    unlockLock();
  } else {
    lockLock();
  }
}

BLYNK_WRITE(V2) {
  int buttonState = param.asInt();
  if (buttonState == 1) {
    Serial.println("Trigger kamera via Blynk V2...");
    Serial2.println("CAPTURE");

    delay(1000);  // Tunggu gambar dari ESP32-CAM

    if (Serial2.available() > 0) {
      byte *buffer = (byte *)malloc(MAX_IMAGE_SIZE);  // Alokasi memori dinamis
      if (buffer != NULL) {
        int len = 0;
        unsigned long startMillis = millis();

        while (Serial2.available() && len < MAX_IMAGE_SIZE && (millis() - startMillis) < 5000) {
          buffer[len++] = Serial2.read();
        }

        if (len > 0) {
          Serial.printf("Gambar diterima (%d bytes)\n", len);
          saveImage(buffer, len);  // Simpan ke LittleFS
          Serial.println("Image URL: " + String(imageUrl));
          Blynk.virtualWrite(V1, imageUrl);
        }
        free(buffer);  // Lepaskan memori setelah selesai
      } else {
        Serial.println("Gagal alokasi buffer untuk gambar.");
      }
    }
  }
}