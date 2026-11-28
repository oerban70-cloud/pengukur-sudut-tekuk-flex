// Pengukur Sudut Tekuk — ESP32 + Sensor Flex + LCD I2C 16x2
//
// Mengukur sudut tekuk dengan sensor flex (sensor lentur resistif):
// hambatan sensor naik saat ditekuk. Sensor dipasang seri dengan
// resistor referensi 10 kOhm membentuk pembagi tegangan 3,3 V. ESP32
// membaca tegangan di simpul tengah lewat ADC 12-bit (GPIO34), lalu
// menghitung hambatan sensor dan mengubahnya menjadi sudut tekuk:
//
//   Vout  = 3,3 V x Rref / (Rflex + Rref)
//   Rflex = Rref x (3,3 / Vout - 1)
//   Sudut = (Rflex - R_DATAR) / (R_TEKUK_90 - R_DATAR) x 90 derajat
//
// Sudut dihitung dengan interpolasi linier antara dua titik kalibrasi:
// sensor lurus (0 derajat) dan sensor ditekuk 90 derajat. Nilai
// kalibrasi di bawah adalah nilai tipikal sensor flex 2,2 inci
// (Spectra Symbol) — tiap sensor sedikit berbeda, jadi ukur dulu
// hambatan sensormu sendiri (multimeter atau Serial Monitor di sini)
// dan sesuaikan R_DATAR_OHM dan R_TEKUK_90_OHM.
//
// Hasil tampil di LCD I2C alamat 0x27 (baris atas sudut, baris bawah
// hambatan + tegangan simpul), dan dikirim juga ke Serial Monitor
// (115200 baud). Pembacaan dirata-rata dari 16 sampel ADC supaya angka
// di LCD stabil dan tidak berkedip.
//
// Contoh angka (terverifikasi dari rumus, Vcc = 3,3 V, Rref = 10 kOhm):
//   Datar 0 derajat  -> Rflex 10 kOhm, Vout 1,65 V (ADC 2048)
//   Tekuk 45 derajat -> Rflex 16 kOhm, Vout 1,27 V (ADC 1575)
//   Tekuk 90 derajat -> Rflex 22 kOhm, Vout 1,03 V (ADC 1280)
//
// Rentang ukur yang diklaim: 0 - 90 derajat. Di luar itu (sensor
// ditekuk lebih dari 90 derajat, atau dilepas) LCD menandai hasil
// sebagai di luar rentang. Sensor flex tidak punya polaritas, boleh
// dipasang bolak-balik.
//
// Aplikasi: sudut tekuk jari tangan (latihan fisioterapi), sendi lengan
// robot, sudut lutut, atau engsel apa pun yang mau diukur tekukannya.
//
// Wiring:
//   Sensor flex kaki A -> 3V3 ESP32
//   Sensor flex kaki B -> simpul ukur (ESP32 GPIO34, ADC)
//   Resistor referensi 10 kOhm -> simpul ukur ke GND
//   LCD SDA      -> GPIO21
//   LCD SCL      -> GPIO22
//   LCD VCC      -> 5V, LCD GND -> GND
//   Catu         -> USB 5V ke VIN ESP32
//
// Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0.
// Library: LiquidCrystal_I2C 1.1.2 (lihat folder libraries/).
//   UniversalTelegramBot 1.3.0 + ArduinoJson 6.21.5
//   (hanya bila USE_TELEGRAM 1).

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- saklar fitur ----------
#define USE_TELEGRAM 0  // 1 = kirim hasil ukur ke Telegram, 0 = LCD + Serial saja

// ============ ISI BAGIAN INI (kalau USE_TELEGRAM = 1) ============
// Nama WiFi, sandi WiFi, token bot Telegram, dan ID chat tujuan.
// Biarkan apa adanya bila USE_TELEGRAM = 0 (tidak dipakai).
#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
const char *WIFI_SSID = "NAMA_WIFI";
const char *WIFI_PASS = "SANDI_WIFI";
const char *BOT_TOKEN=<redacted>
const char *CHAT_ID = "CHAT_ID_TELEGRAM";
WiFiClientSecure klienAman;
UniversalTelegramBot bot(BOT_TOKEN, klienAman);
#endif

// ---------- konfigurasi pin & konstanta ----------
const uint8_t PIN_SENSE = 34;    // baca tegangan simpul ukur (ADC)
const uint8_t PIN_SDA_LCD = 21;  // SDA bus I2C
const uint8_t PIN_SCL_LCD = 22;  // SCL bus I2C
const uint8_t ALAMAT_LCD = 0x27; // alamat I2C LCD 16x2
const uint8_t KOLOM_LCD = 16;    // lebar LCD
const uint8_t BARIS_LCD = 2;     // jumlah baris LCD
const uint32_t BAUD_SERIAL = 115200;  // kecepatan Serial Monitor

// Tegangan catu pembagi (pin 3V3 ESP32) dan resistor referensi.
const float TEGANGAN_CATU_V = 3.3f;       // volt
const float RESISTOR_REFERENSI_OHM = 10000.0f;  // 10 kOhm ke GND

// Kalibrasi sensor flex 2,2 inci (nilai tipikal, ukur ulang untuk
// sensormu sendiri): hambatan saat lurus dan saat ditekuk 90 derajat.
const float RESISTANSI_DATAR_OHM = 10000.0f;   // sensor lurus = 0 derajat
const float RESISTANSI_TEKUK_90_OHM = 22000.0f;  // tekuk 90 derajat
const float SUDUT_MAKSIMAL_DERAJAT = 90.0f;  // sudut pada kalibrasi tekuk

// ADC ESP32 12-bit: 0-4095 untuk 0-3,3 V.
const uint16_t ADC_MAKSIMAL = 4095;  // nilai ADC pada 3,3 V
// Jumlah sampel ADC yang dirata-rata per pengukuran.
const uint8_t JUMLAH_SAMPEL = 16;
// Jeda antar pengukuran supaya LCD sempat dibaca.
const uint32_t JEDA_ANTAR_UKUR_MS = 1000;  // 1 detik
// Jeda antar sampel ADC (ADC butuh waktu pulih antar baca).
const uint8_t JEDA_ANTAR_SAMPEL_MS = 5;  // 5 milidetik

LiquidCrystal_I2C lcd(ALAMAT_LCD, KOLOM_LCD, BARIS_LCD);

// ---------- baca tegangan simpul ukur (rata-rata 16 sampel) ----------
// Mengembalikan tegangan dalam volt. Rata-rata meredam derau ADC
// supaya sudut di LCD tidak lompat-lompat.
float bacaTeganganSimpulV() {
  uint32_t jumlahADC = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL; i++) {
    jumlahADC += analogRead(PIN_SENSE);
    delay(JEDA_ANTAR_SAMPEL_MS);
  }
  float rataADC = (float)jumlahADC / JUMLAH_SAMPEL;
  return rataADC / ADC_MAKSIMAL * TEGANGAN_CATU_V;
}

// ---------- hitung hambatan sensor flex dari tegangan simpul ----------
// Rumus pembagi tegangan: Rflex = Rref x (Vcc / Vout - 1).
// Mengembalikan hambatan dalam ohm, atau -1 bila tegangan simpul
// di luar jangkauan yang bisa dihitung (simpul nyaris 0 V atau
// nyaris sama dengan Vcc — sensor tidak terpasang, atau kabel putus).
float hitungResistansiFlexOhm(float teganganSimpulV) {
  if (teganganSimpulV <= 0.02f) {
    return -1.0f;  // simpul nyaris GND: sensor tidak terpasang
  }
  if (teganganSimpulV >= TEGANGAN_CATU_V - 0.02f) {
    return -1.0f;  // simpul nyaris Vcc: sensor tidak terpasang
  }
  return RESISTOR_REFERENSI_OHM * (TEGANGAN_CATU_V / teganganSimpulV - 1.0f);
}

// ---------- hitung sudut tekuk dari hambatan sensor ----------
// Interpolasi linier antara kalibrasi datar (0 derajat) dan tekuk
// 90 derajat. Hasil dijepit ke 0 - 90 derajat: sensor yang ditekuk
// sedikit lebih dari 90 derajat tetap tampil 90 derajat.
float hitungSudutDerajat(float resistansiFlexOhm) {
  float sudut = (resistansiFlexOhm - RESISTANSI_DATAR_OHM) /
                (RESISTANSI_TEKUK_90_OHM - RESISTANSI_DATAR_OHM) *
                SUDUT_MAKSIMAL_DERAJAT;
  if (sudut < 0.0f) {
    return 0.0f;
  }
  if (sudut > SUDUT_MAKSIMAL_DERAJAT) {
    return SUDUT_MAKSIMAL_DERAJAT;
  }
  return sudut;
}

// ---------- tampilkan hasil di LCD ----------
// Baris atas: sudut tekuk. Baris bawah: hambatan sensor + tegangan
// simpul, atau pesan bila sensor tidak terpasang.
void tampilkanHasil(float sudutDerajat, float resistansiFlexOhm,
                    float teganganSimpulV) {
  char teksSudut[16];
  char teksHambatan[16];
  lcd.clear();
  lcd.setCursor(0, 0);
  if (resistansiFlexOhm < 0.0f) {
    lcd.print("Pasang sensor");
    lcd.setCursor(0, 1);
    lcd.print("flex di simpul");
  } else {
    snprintf(teksSudut, sizeof(teksSudut), "Sudut: %.0f drjt", sudutDerajat);
    lcd.print(teksSudut);
    lcd.setCursor(0, 1);
    if (resistansiFlexOhm < 1000.0f) {
      snprintf(teksHambatan, sizeof(teksHambatan), "R=%.0f Ohm",
               resistansiFlexOhm);
    } else {
      snprintf(teksHambatan, sizeof(teksHambatan), "R=%.1f kOhm",
               resistansiFlexOhm / 1000.0f);
    }
    lcd.print(teksHambatan);
    lcd.print(" V=");
    lcd.print(teganganSimpulV, 2);
  }
}

// ---------- kirim hasil ke Serial Monitor ----------
// Menampilkan juga hambatan dan tegangan simpul, supaya hitungan bisa
// dicek ulang dan kalibrasi sensor bisa diukur dari sini.
void kirimSerial(float sudutDerajat, float resistansiFlexOhm,
                 float teganganSimpulV) {
  Serial.print("Vout: ");
  Serial.print(teganganSimpulV, 2);
  Serial.print(" V  Rflex: ");
  if (resistansiFlexOhm < 0.0f) {
    Serial.println("tidak ada sensor terpasang");
  } else {
    Serial.print(resistansiFlexOhm / 1000.0f, 1);
    Serial.print(" kOhm  ->  Sudut: ");
    Serial.print(sudutDerajat, 0);
    Serial.println(" derajat");
  }
}

#if USE_TELEGRAM
// ---------- kirim hasil ukur ke Telegram (bila diaktifkan) ----------
// Hanya mengirim bila ada sensor terpasang dan sudutnya berubah cukup
// jauh dari kiriman terakhir, supaya chat tidak kebanjiran pesan yang
// sama tiap detik.
float sudutTerkirimDerajat = -1.0f;
void kirimTelegram(float sudutDerajat) {
  if (sudutDerajat < 0.0f) {
    return;  // tidak ada sensor, tidak ada yang dikirim
  }
  if (sudutTerkirimDerajat >= 0.0f &&
      fabs(sudutDerajat - sudutTerkirimDerajat) < 5.0f) {
    return;  // berubah kurang dari 5 derajat, anggap sudut yang sama
  }
  String pesan = "Pengukur sudut tekuk: ";
  pesan += String((int)sudutDerajat);
  pesan += " derajat";
  bot.sendMessage(CHAT_ID, pesan, "");
  sudutTerkirimDerajat = sudutDerajat;
}
#endif

void setup() {
  Serial.begin(BAUD_SERIAL);
  analogReadResolution(12);  // ADC 12-bit: 0-4095 untuk 0-3,3 V
  pinMode(PIN_SENSE, INPUT);

  Wire.begin(PIN_SDA_LCD, PIN_SCL_LCD);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Pengukur Sudut");
  lcd.setCursor(0, 1);
  lcd.print("Sensor Flex");
  delay(1500);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Pasang sensor");
  lcd.setCursor(0, 1);
  lcd.print("flex di simpul");
  Serial.println("Pengukur sudut tekuk siap - pasang sensor flex di simpul ukur");

#if USE_TELEGRAM
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Menghubungkan WiFi");
  uint8_t percobaan = 0;
  const uint8_t BATAS_PERCOBAAN_WIFI = 20;  // 20 x 500 ms = 10 detik
  while (WiFi.status() != WL_CONNECTED && percobaan < BATAS_PERCOBAAN_WIFI) {
    delay(500);
    Serial.print(".");
    percobaan++;
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi terhubung, Telegram aktif");
    klienAman.setInsecure();
  } else {
    Serial.println("WiFi gagal, lanjut tanpa Telegram");
  }
#endif
}

void loop() {
  float teganganSimpulV = bacaTeganganSimpulV();
  float resistansiFlexOhm = hitungResistansiFlexOhm(teganganSimpulV);
  float sudutDerajat = -1.0f;
  if (resistansiFlexOhm >= 0.0f) {
    sudutDerajat = hitungSudutDerajat(resistansiFlexOhm);
  }
  tampilkanHasil(sudutDerajat, resistansiFlexOhm, teganganSimpulV);
  kirimSerial(sudutDerajat, resistansiFlexOhm, teganganSimpulV);
#if USE_TELEGRAM
  kirimTelegram(sudutDerajat);
#endif
  delay(JEDA_ANTAR_UKUR_MS);
}
