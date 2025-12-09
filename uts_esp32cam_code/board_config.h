#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

//
// WARNING!!! PSRAM IC required for UXGA resolution and high JPEG quality
//            Ensure ESP32 Wrover Module or other board with PSRAM is selected
//            Partial images will be transmitted if image exceeds buffer size
//
//            You must select partition scheme from the board menu that has at least 3MB APP space.

// ===================
// Select camera model
// ===================
// #define CAMERA_MODEL_WROVER_KIT // Has PSRAM
// #define CAMERA_MODEL_ESP_EYE  // Has PSRAM
//#define CAMERA_MODEL_ESP32S3_EYE // Has PSRAM
//#define CAMERA_MODEL_M5STACK_PSRAM // Has PSRAM
//#define CAMERA_MODEL_M5STACK_V2_PSRAM // M5Camera version B Has PSRAM
//#define CAMERA_MODEL_M5STACK_WIDE // Has PSRAM
//#define CAMERA_MODEL_M5STACK_ESP32CAM // No PSRAM
//#define CAMERA_MODEL_M5STACK_UNITCAM // No PSRAM
//#define CAMERA_MODEL_M5STACK_CAMS3_UNIT  // Has PSRAM
#define CAMERA_MODEL_AI_THINKER  // Has PSRAM
//#define CAMERA_MODEL_TTGO_T_JOURNAL // No PSRAM
//#define CAMERA_MODEL_XIAO_ESP32S3 // Has PSRAM
// ** Espressif Internal Boards **
// #define CAMERA_MODEL_ESP32_CAM_BOARD
//#define CAMERA_MODEL_ESP32S2_CAM_BOARD
//#define CAMERA_MODEL_ESP32S3_CAM_LCD
//#define CAMERA_MODEL_DFRobot_FireBeetle2_ESP32S3 // Has PSRAM
//#define CAMERA_MODEL_DFRobot_Romeo_ESP32S3 // Has PSRAM
#include "camera_pins.h"

// Deklarasikan objek global sebagai extern
extern FirebaseData fbdo;
extern FirebaseAuth auth;
extern FirebaseConfig fbconfig;

#define API_KEY "AIzaSyBowXuGN9ALXqcQtif6CUQwtCIhJBlR4Kw"
#define DATABASE_URL "https://console.firebase.google.com/u/0/project/lockwise-e0652/storage/lockwise-e0652.firebasestorage.app/files"
#define STORAGE_BUCKET_ID "lockwise-e0652.firebasestorage.app"  // Bucket ID Firebase Storage
#define FIREBASE_CLIENT_EMAIL ""
#define USER_EMAIL "afridhoikhsan@gmail.com"
#define USER_PASSWORD "123123"
#define FIREBASE_PROJECT_ID "lockwise-e0652"

#define LED_BUILTIN 4

#endif  // BOARD_CONFIG_H
