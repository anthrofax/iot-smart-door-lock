#include "credentials.h"
#include "esp_camera.h"
#include <WiFi.h>
#include <SPIFFS.h>
#include <Firebase_ESP_Client.h>
#include <TokenHelper.h>
#include <BlynkSimpleEsp32.h>

// ===========================
// Select camera model in board_config.h
// ===========================
#include "board_config.h"

// ===========================
// Enter your WiFi credentials
// ===========================
// const char *WIFI_SSID = "Reriska01";
// const char *WIFI_PASSWORD = "r3r15k401";

const char *WIFI_SSID = "anthrofax";
const char *WIFI_PASSWORD = "jakarta123";

// Definisikan objek global di sini
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig fbconfig;

void startCameraServer();
void setupLedFlash();
void takePhoto();
void takePhotoAndSendViaSerial2();

// ===========================
// Fungsi untuk menginisialisasi WiFi
// ===========================
void initWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  WiFi.setSleep(false);  // Nonaktifkan sleep WiFi untuk stabilitas
  Serial.print("WiFi connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.println("WiFi connected");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
}

// == == == == == == == == == == == == == =
// Fungsi untuk menginisialisasi Kamera
// ===========================
void initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.frame_size = FRAMESIZE_UXGA;
  config.pixel_format = PIXFORMAT_JPEG;  // for streaming
  //config.pixel_format = PIXFORMAT_RGB565; // for face detection/recognition
  config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.jpeg_quality = 12;
  config.fb_count = 1;

  // if PSRAM IC present, init with UXGA resolution and higher JPEG quality
  //                      for larger pre-allocated frame buffer.
  if (config.pixel_format == PIXFORMAT_JPEG) {
    if (psramFound()) {
      config.jpeg_quality = 10;
      config.fb_count = 2;
      config.grab_mode = CAMERA_GRAB_LATEST;
    } else {
      // Limit the frame size when PSRAM is not available
      config.frame_size = FRAMESIZE_SVGA;
      config.fb_location = CAMERA_FB_IN_DRAM;
    }
  } else {
    // Best option for face detection/recognition
    config.frame_size = FRAMESIZE_240X240;
#if CONFIG_IDF_TARGET_ESP32S3
    config.fb_count = 2;
#endif
  }

#if defined(CAMERA_MODEL_ESP_EYE)
  pinMode(13, INPUT_PULLUP);
  pinMode(14, INPUT_PULLUP);
#endif

  // Initialize SPIFFS
  if (!SPIFFS.begin(true)) {
    Serial.println("SPIFFS Mount Failed");
    return;
  }
  Serial.println("SPIFFS Mounted Successfully");

  // camera init
  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed with error 0x%x", err);
    return;
  }

  sensor_t *s = esp_camera_sensor_get();
  // initial sensors are flipped vertically and colors are a bit saturated
  if (s->id.PID == OV3660_PID) {
    s->set_vflip(s, 1);        // flip it back
    s->set_brightness(s, 1);   // up the brightness just a bit
    s->set_saturation(s, -2);  // lower the saturation
  }
  // drop down frame size for higher initial frame rate
  if (config.pixel_format == PIXFORMAT_JPEG) {
    s->set_framesize(s, FRAMESIZE_QVGA);
  }

#if defined(CAMERA_MODEL_M5STACK_WIDE) || defined(CAMERA_MODEL_M5STACK_ESP32CAM)
  s->set_vflip(s, 1);
  s->set_hmirror(s, 1);
#endif

#if defined(CAMERA_MODEL_ESP32S3_EYE)
  s->set_vflip(s, 1);
#endif
}

// Definisikan pin PIR dan PHOTO (jika masih digunakan untuk trigger manual)
#define PIR_PIN 13
#define PHOTO 12

void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);
  Serial.println();

  initCamera();
  initWiFi();
  
  // Inisialisasi Serial2 untuk komunikasi dengan ESP32 utama
  // Gunakan GPIO 2 (RX) dan GPIO 15 (TX) karena GPIO 16/17 digunakan untuk PSRAM
  // Catatan: GPIO 2 adalah boot pin, tapi setelah boot bisa digunakan untuk Serial2
  Serial2.begin(9600, SERIAL_8N1, 2, 15);
  Serial.println("Serial2 initialized for ESP32 main board communication (RX=2, TX=15)");

  pinMode(LED_BUILTIN, OUTPUT);


// Setup LED FLash if LED pin is defined in camera_pins.h
#if defined(LED_GPIO_NUM)
  setupLedFlash();
#endif

  // Konfigurasi Firebase
  fbconfig.api_key = API_KEY;
  fbconfig.database_url = DATABASE_URL;

  /* Assign the user sign in credentials */
  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;

  fbconfig.token_status_callback = tokenStatusCallback;  // see addons/TokenHelper.h

  // Autentikasi anonim (opsional)
  Firebase.reconnectNetwork(true);
  Firebase.begin(&fbconfig, &auth);

  startCameraServer();

  Serial.print("Camera Ready! Use 'http://");
  Serial.print(WiFi.localIP());
  Serial.println("' to connect");

  // Inisialisasi Blynk
  Blynk.begin(BLYNK_AUTH_TOKEN, WIFI_SSID, WIFI_PASSWORD);
  unsigned long startTime = millis();
  while (Blynk.connect() == false) {
    if (millis() - startTime > 10000) {
      Serial.println("Gagal terhubung ke Blynk. Restarting...");
      ESP.restart();
    }
  }
  Serial.println("Terhubung ke Blynk!");
}

void loop() {
  Blynk.run();  // Jalankan loop Blynk

  // Baca status PIR
  int pirState = digitalRead(PIR_PIN);

  Serial.println(pirState);

  if (pirState == HIGH) {
    Serial.println("PIR_TRIGGER - Motion detected!");
    takePhoto();  // Ambil foto saat PIR aktif
    delay(3000);  // Delay untuk mencegah trigger berulang-ulang saat objek tetap di depan sensor
  }

  // Trigger manual via pin PHOTO (jika masih digunakan)
  if (digitalRead(PHOTO) == HIGH) {
    Serial.println("PHOTO pin HIGH - Manual trigger");
    takePhoto();
    delay(1000);  // Delay agar tidak terpicu berkali-kali
  }

  // Trigger via Serial Monitor UART
  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    command.trim();

    if (command == "CAPTURE") {
      Serial.println("Serial Monitor: Command CAPTURE diterima");
      takePhoto();
      Serial.println("Serial Monitor: Foto berhasil diambil");
    } else if (command.length() > 0) {
      Serial.print("Serial Monitor: Command tidak dikenal: ");
      Serial.println(command);
      Serial.println("Gunakan command: CAPTURE");
    }
  }

  // Trigger via Serial2 dari ESP32 utama
  if (Serial2.available()) {
    String command = Serial2.readStringUntil('\n');
    command.trim();

    if (command == "CAPTURE") {
      Serial.println("Serial2: Command CAPTURE diterima dari ESP32 utama");
      takePhotoAndSendViaSerial2();
      Serial.println("Serial2: Foto berhasil diambil dan dikirim");
    } else if (command.length() > 0) {
      Serial.print("Serial2: Command tidak dikenal: ");
      Serial.println(command);
    }
  }

  delay(100);  // Delay kecil untuk mengurangi beban CPU
}

// Handler Blynk untuk Virtual Pin V2 (misalnya tombol manual)
BLYNK_WRITE(V2) {
  int buttonState = param.asInt();
  if (buttonState == 1) {
    Serial.println("Trigger kamera via Blynk V2...");
    takePhoto();  // Panggil takePhoto saat tombol di Blynk ditekan
  }
}

// Wrapper function untuk mengirim URL ke Blynk dari app_httpd.cpp
void sendBlynkURL(const char* url) {
  Blynk.virtualWrite(V1, url);
  Blynk.setProperty(V1, "urls", 0, url);
}

// Fungsi untuk mengambil foto dan mengirimnya melalui Serial2 ke ESP32 utama
void takePhotoAndSendViaSerial2() {
  Serial.println("Taking photo for Serial2 transmission...");
  
  // Nyalakan flash sebelum capture
#if defined(LED_GPIO_NUM)
  analogWrite(LED_BUILTIN, 256);
  Serial.println("flash on");
  delay(150);
#endif

  // Ambil gambar dari kamera
  camera_fb_t *fb = esp_camera_fb_get();
  
  // Matikan flash setelah capture
#if defined(LED_GPIO_NUM)
  analogWrite(LED_BUILTIN, 0);
  Serial.println("flash off");
#endif

  if (!fb) {
    Serial.println("Camera capture failed");
    return;
  }

  Serial.printf("Image captured: %d bytes\n", fb->len);

  // Kirim gambar melalui Serial2
  // Kirim ukuran gambar terlebih dahulu (4 bytes)
  uint32_t imageSize = fb->len;
  Serial2.write((uint8_t*)&imageSize, 4);
  Serial2.flush();  // Pastikan ukuran gambar terkirim terlebih dahulu
  
  // Kirim data gambar dalam chunk untuk menghindari buffer overflow
  const size_t chunkSize = 1024;
  size_t sent = 0;
  
  while (sent < fb->len) {
    size_t toSend = min(chunkSize, fb->len - sent);
    size_t written = Serial2.write(fb->buf + sent, toSend);
    
    if (written == 0) {
      Serial.println("Error: Serial2 write failed");
      break;
    }
    
    sent += written;
    delay(10);  // Delay kecil untuk memastikan data terkirim
  }
  
  Serial2.flush();  // Pastikan semua data terkirim sebelum melanjutkan

  Serial.printf("Image sent via Serial2: %d bytes\n", sent);
  
  // Kembalikan frame buffer ke kamera
  esp_camera_fb_return(fb);
}
