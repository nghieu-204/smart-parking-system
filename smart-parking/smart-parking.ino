#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <MFRC522.h>
#include <SPI.h>
#include <Keypad.h>
#include <ESP32Servo.h>
#include "time.h"
#include <ArduinoJson.h>
#include <FS.h>
#include <SPIFFS.h>

#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// ================= WIFI & FIREBASE =================
#define WIFI_SSID "8386"
#define WIFI_PASSWORD "68686868"
#define DATABASE_URL "https://smart-parking-system-5266f-default-rtdb.asia-southeast1.firebasedatabase.app/"
#define DATABASE_SECRET "jQqzPRSkEH9pSc03u1S49QGFt2QAwxS7KK0DBeJK"

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// ================= RFID =================
#define SS_PIN 5
#define RST_PIN 4
MFRC522 rfid(SS_PIN, RST_PIN);

// ================= LCD =================
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ================= KEYPAD =================
const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};
byte rowPins[ROWS] = {32, 33, 25, 26};
byte colPins[COLS] = {27, 14, 12, 13};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// ================= SERVO =================
Servo gateServo;
#define SERVO_PIN 2

// ================= CẤU HÌNH =================
String adminPassword = "";
int parkingFee = 5000;
int balanceLimit = 100000;
bool addMode = false;
bool deleteMode = false;

// ================= NTP =================
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 7 * 3600;
const int daylightOffset_sec = 0;

// ================= SPIFFS =================
#define OFFLINE_FILE "/offline_log.json"
#define CACHE_FILE "/cards_cache.json"

// ================== HELPER FUNCTIONS ==================
void showDefaultScreen() {
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Welcome");
  lcd.setCursor(0,1);
  lcd.print("Check Your Card");
}

String getTimeNow() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "Unknown";
  char buffer[30];
  strftime(buffer, 30, "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buffer);
}

// Lấy số dư cache từ cards_cache.json (SPIFFS)
int getCachedBalance(const String &uid) {
  if (!SPIFFS.exists(CACHE_FILE)) return 0;
  File f = SPIFFS.open(CACHE_FILE, "r");
  if (!f) return 0;
  // Dùng Dynamic kích thước lớn hơn vì file cache có thể hơi to
  StaticJsonDocument<8192> doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.println("⚠️ Failed parse cache file");
    return 0;
  }
  JsonObject cards = doc.as<JsonObject>();
  if (!cards.containsKey(uid)) return 0;
  JsonVariant v = cards[uid];
  if (!v.is<JsonObject>()) return 0;
  JsonObject card = v.as<JsonObject>();
  int b = card["balance"] | 0;
  return b;
}

// [MỚI] HÀM MỚI: Lấy status cuối cùng từ file offline_log.json
String getOfflineStatus(const String &uid) {
  if (!SPIFFS.exists(OFFLINE_FILE)) return "OUT"; // Nếu file log không có, coi như là OUT

  File file = SPIFFS.open(OFFLINE_FILE, "r");
  if (!file) return "OUT";

  StaticJsonDocument<4096> doc;
  if (deserializeJson(doc, file)) {
    file.close();
    return "OUT"; // Lỗi parse file, coi như là OUT
  }
  file.close();

  JsonArray logs = doc["logs"];
  String lastAction = "OUT"; // Mặc định là OUT

  if (!logs.isNull()) {
    // Duyệt qua file log để tìm hành động cuối cùng của UID này
    for (JsonObject entry : logs) {
      if (entry["uid"].as<String>() == uid) {
        lastAction = entry["action"].as<String>();
      }
    }
  }

  // Nếu hành động cuối là DEL, thì coi như thẻ không hợp lệ (giống OUT)
  if (lastAction == "DEL") return "OUT";
  // Nếu hành động cuối là ADD, thì trạng thái là OUT
  if (lastAction == "ADD") return "OUT";
  
  return lastAction; // Sẽ là "IN" hoặc "OUT"
}


// ================== OFFLINE CACHE ==================
// [SỬA] Bỏ tham số 'balance'
void saveOffline(String uid, String action, String time) {
  StaticJsonDocument<4096> doc;
  // đọc file hiện có (nếu có)
  File file = SPIFFS.open(OFFLINE_FILE, "r");
  if (file) {
    DeserializationError err = deserializeJson(doc, file);
    file.close();
    if (err) {
      // nếu lỗi parse thì clear doc
      doc.clear();
    }
  }

  if (!doc.containsKey("logs")) doc.createNestedArray("logs");
  JsonArray logs = doc["logs"];
  JsonObject entry = logs.createNestedObject();
  entry["uid"] = uid;
  entry["action"] = action;
  // [SỬA] Bỏ 'entry["balance"] = balance;'
  entry["time"] = time;

  file = SPIFFS.open(OFFLINE_FILE, "w");
  if (!file) {
    Serial.println("❌ Cannot open offline file for writing");
    return;
  }
  serializeJson(doc, file);
  file.close();

  // [SỬA] Cập nhật log
  Serial.printf("💾 Saved offline log: UID=%s | Action=%s | Time=%s\n",
          uid.c_str(), action.c_str(), time.c_str());
}

// ---------- Lưu danh sách thẻ từ Firebase về cache ----------
void updateCardCache() {
  if (!WiFi.isConnected()) return;
  if (!Firebase.RTDB.getJSON(&fbdo, "/cards")) return;

  File file = SPIFFS.open(CACHE_FILE, "w");
  if (!file) return;

  file.print(fbdo.jsonString());
  file.close();
  Serial.println("✅ Card cache updated from Firebase");
}

// ---------- Kiểm tra UID trong cache ----------
bool isCardInCache(String uid) {
  if (!SPIFFS.exists(CACHE_FILE)) return false;
  File file = SPIFFS.open(CACHE_FILE, "r");
  if (!file) return false;

  StaticJsonDocument<4096> doc;
  if (deserializeJson(doc, file)) {
    file.close();
    return false;
  }
  file.close();

  JsonObject cards = doc.as<JsonObject>();
  return cards.containsKey(uid);
}

// ---------- Đồng bộ dữ liệu offline và tính tiền [SỬA LOGIC] ----------
void syncOfflineData() {
  if (!WiFi.isConnected()) return;
  if (!SPIFFS.exists(OFFLINE_FILE)) return;

  File file = SPIFFS.open(OFFLINE_FILE, "r");
  if (!file) return;

  StaticJsonDocument<4096> doc;
  if (deserializeJson(doc, file)) {
    file.close();
    Serial.println("⚠️ Failed to parse offline log file");
    return;
  }
  file.close();

  JsonArray logs = doc["logs"];
  if (!logs.isNull()) {
    Serial.println("🔄 Syncing offline data...");
    for (JsonObject entry : logs) {
      String uid = entry["uid"].as<String>();
      String action = entry["action"].as<String>();
      String time = entry["time"].as<String>();
      // [SỬA] Bỏ 'offlineBalance'
      String path = "/cards/" + uid;

      if (action == "IN") {
        // ghi timeIn + status
        if (Firebase.RTDB.setString(&fbdo, path + "/timeIn", time))
          Firebase.RTDB.setString(&fbdo, path + "/status", "IN");
        Serial.printf("🟢 Synced IN: %s at %s\n", uid.c_str(), time.c_str());
      } 
      else if (action == "OUT") {
        // [SỬA] Logic tính tiền khi đồng bộ
        // Lấy balance hiện tại từ Firebase
        int currentBalance = 0;
        if (Firebase.RTDB.getInt(&fbdo, path + "/balance")) {
          currentBalance = fbdo.intData();
        } else {
          // nếu không lấy được từ Firebase (có thể là thẻ add offline)
          // lấy từ cache làm giá trị gốc
          currentBalance = getCachedBalance(uid);
        }

        // Tính số dư mới = Số dư hiện tại + Phí gửi xe
        int newBalance = currentBalance + parkingFee;

        // Cập nhật lại Firebase
        Firebase.RTDB.setString(&fbdo, path + "/timeOut", time);
        Firebase.RTDB.setInt(&fbdo, path + "/balance", newBalance);
        Firebase.RTDB.setString(&fbdo, path + "/status", "OUT");

        Serial.printf("💰 Synced OUT: %s | old_fb=%d | new_fb=%d | time=%s\n",
                  uid.c_str(), currentBalance, newBalance, time.c_str());
      } 
      else if (action == "ADD") {
        Firebase.RTDB.setInt(&fbdo, path + "/balance", 0);
        Firebase.RTDB.setString(&fbdo, path + "/status", "OUT");
        Firebase.RTDB.setString(&fbdo, path + "/name", "Unknown");
        Serial.printf("➕ Synced ADD: %s\n", uid.c_str());
      } 
      else if (action == "DEL") {
        Firebase.RTDB.deleteNode(&fbdo, path);
        Serial.printf("❌ Synced DELETE: %s\n", uid.c_str());
      }
    }
  }

  // Xóa file sau khi sync
  SPIFFS.remove(OFFLINE_FILE);
  updateCardCache();
  Serial.println("✅ Offline data synced and balance updated correctly");
}

// ---------- Nhập mật khẩu admin ----------
bool checkAdminPassword() {
  lcd.clear();
  lcd.print("Enter Admin PIN");
  lcd.setCursor(0, 1);
  String input = "";
  unsigned long start = millis();
  while (true) {
    char key = keypad.getKey();
    if (key) {
      if (key >= '0' && key <= '9' && input.length() < 16) {
        input += key; lcd.print("*");
      } else if (key == 'D' || key == 'B') {
        showDefaultScreen(); return false;
      } else if (key == 'A' && input.length() > 0) {
        if (input == adminPassword) {
          lcd.clear(); lcd.print("Access Granted");
          delay(900); return true;
        } else {
          lcd.clear(); lcd.print("Wrong Password");
          delay(900); showDefaultScreen(); return false;
        }
      }
    }
    if (millis() - start > 20000) { showDefaultScreen(); return false; }
  }
}

// ================== SETUP ==================
void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.backlight();

  if (!SPIFFS.begin(true)) Serial.println("SPIFFS mount failed!");
  showDefaultScreen();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 15) {
    delay(500); retry++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    config.database_url = DATABASE_URL;
    config.signer.tokens.legacy_token = DATABASE_SECRET;
    Firebase.begin(&config, &auth);
    Firebase.reconnectWiFi(true);

    if (Firebase.RTDB.getString(&fbdo, "/settings/adminPIN"))
      adminPassword = fbdo.stringData();
    if (Firebase.RTDB.getInt(&fbdo, "/settings/limit"))
      balanceLimit = fbdo.intData();
    if (Firebase.RTDB.getInt(&fbdo, "/settings/pricePerUse"))
      parkingFee = fbdo.intData();

    updateCardCache();
    // Nếu có file offline, đồng bộ ngay
    syncOfflineData();
  } else {
    Serial.println("⚠️ Running offline mode - using local cache");
  }

  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  SPI.begin(); rfid.PCD_Init();
  gateServo.attach(SERVO_PIN); gateServo.write(0);
}

// ================== LOOP ==================
void loop() {
  // tự động sync khi có mạng (mỗi vòng loop sẽ gọi, syncOfflineData đã kiểm tra WiFi)
  syncOfflineData();

  char key = keypad.getKey();
  if (key) {
    if (key == '*') {
      if (checkAdminPassword()) {
        addMode = true; deleteMode = false;
        lcd.clear(); lcd.print("Add Mode");
        lcd.setCursor(0,1); lcd.print("Tap Card Now");
      }
    } else if (key == '#') {
      if (checkAdminPassword()) {
        deleteMode = true; addMode = false;
        lcd.clear(); lcd.print("Delete Mode");
        lcd.setCursor(0,1); lcd.print("Tap Card Now");
      }
    } else if (key == 'B') {
      addMode = false; deleteMode = false; showDefaultScreen();
    }
  }

  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    String s = String(rfid.uid.uidByte[i], HEX);
    if (s.length() == 1) uid += "0"; uid += s;
  }
  uid.toUpperCase();
  Serial.println("Card UID: " + uid);
  String path = "/cards/" + uid;

  bool gotStatus = false;
  String status = "";

  if (WiFi.isConnected()) {
    if (Firebase.RTDB.getString(&fbdo, path + "/status")) {
      status = fbdo.stringData();
      gotStatus = true;
    }
  } else {
    // [SỬA] Logic kiểm tra status offline
    if (isCardInCache(uid)) {
      gotStatus = true;
      // Lấy status từ file log offline
      status = getOfflineStatus(uid); 
    }
  }

  // ADD mode
  if (addMode) {
    if (isCardInCache(uid)) {
      lcd.clear(); lcd.print("Card Already");
      lcd.setCursor(0,1); lcd.print("Exists");
      delay(1200); addMode = false; showDefaultScreen();
      rfid.PICC_HaltA(); rfid.PCD_StopCrypto1(); rfid.PCD_Init(); delay(300); return;
    }
    if (WiFi.isConnected()) Firebase.RTDB.setInt(&fbdo, path + "/balance", 0);
    else saveOffline(uid, "ADD", getTimeNow()); // [SỬA] Bỏ balance
    lcd.clear(); lcd.print("Card Added");
    lcd.setCursor(0,1); lcd.print("Successfully");
    delay(1200); addMode = false; showDefaultScreen();
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1(); rfid.PCD_Init(); delay(300); return;
  }

  // DELETE mode
  if (deleteMode) {
    if (WiFi.isConnected()) Firebase.RTDB.deleteNode(&fbdo, path);
    else saveOffline(uid, "DEL", getTimeNow()); // [SỬA] Bỏ balance
    lcd.clear(); lcd.print("Card Deleted");
    lcd.setCursor(0,1); lcd.print("Successfully");
    delay(1200); deleteMode = false; showDefaultScreen();
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1(); rfid.PCD_Init(); delay(300); return;
  }

  if (!gotStatus) {
    lcd.clear(); lcd.print("Invalid Card");
    lcd.setCursor(0,1); lcd.print("Please Register");
    delay(1200); showDefaultScreen();
    rfid.PICC_HaltA(); rfid.PCD_StopCrypto1(); rfid.PCD_Init(); delay(300); return;
  }

  // IN/OUT handle
  if (status == "OUT") {
    String now = getTimeNow();
    if (WiFi.isConnected()) {
      Firebase.RTDB.setString(&fbdo, path + "/timeIn", now);
      Firebase.RTDB.setString(&fbdo, path + "/status", "IN");
    } else {
      // offline -> save IN action
      saveOffline(uid, "IN", now); // [SỬA] Bỏ balance
    }

    lcd.clear(); lcd.print("Access Granted");
    lcd.setCursor(0,1); lcd.print("Entry Recorded");
    gateServo.write(90); delay(3000); gateServo.write(0);
    delay(800); showDefaultScreen();
  } 
  else if (status == "IN") {
    String now = getTimeNow();
    int finalBalance = 0; // Dùng để kiểm tra limit

    if (WiFi.isConnected()) {
      // ONLINE: Lấy balance, cộng tiền, và cập nhật
      int balance = 0;
      if (Firebase.RTDB.getInt(&fbdo, path + "/balance")) {
        balance = fbdo.intData();
      }
      balance += parkingFee; // Tính tiền
      finalBalance = balance; // Cập nhật finalBalance

      Firebase.RTDB.setString(&fbdo, path + "/timeOut", now);
      Firebase.RTDB.setInt(&fbdo, path + "/balance", balance);
      Firebase.RTDB.setString(&fbdo, path + "/status", "OUT");
    } else {
      // OFFLINE: Chỉ lưu sự kiện OUT, không tính tiền
      saveOffline(uid, "OUT", now); // [SỬA] Bỏ balance
      
      // Ước lượng balance để cảnh báo
      finalBalance = getCachedBalance(uid) + parkingFee;
    }

    lcd.clear(); lcd.print("Access Granted");
    lcd.setCursor(0,1); lcd.print("Exit Recorded");
    gateServo.write(90); delay(3000); gateServo.write(0);
    delay(800);
    
    // [SỬA] Kiểm tra limit bằng 'finalBalance'
    if (finalBalance >= balanceLimit) {
      lcd.clear(); lcd.print("Limit Reached");
      lcd.setCursor(0,1); lcd.print("Please Pay");
      delay(1200);
    }
    showDefaultScreen();
  }

  rfid.PICC_HaltA(); rfid.PCD_StopCrypto1(); rfid.PCD_Init(); delay(300);
}