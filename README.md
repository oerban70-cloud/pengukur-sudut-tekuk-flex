# Pengukur Sudut Tekuk — ESP32 + Sensor Flex + LCD I2C

Jari menekuk berapa derajat? Alat ini tahu angkanya! Sensor flex (sensor
lentur resistif) berubah hambatannya saat ditekuk, dan alat kecil ini
mengubah perubahan itu menjadi sudut tekuk 0–90 derajat yang tampil di
LCD 16x2. Cocok buat mengukur sudut tekuk jari tangan (latihan
fisioterapi), sendi lengan robot, sudut lutut, atau engsel apa pun yang
mau diukur tekukannya — tanpa busur derajat, tanpa kira-kira dari mata.

Video penjelasan (60 detik):
https://www.youtube.com/shorts/tWWaRzG56Gs

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat, membaca ADC dan menghitung sudut |
| Sensor flex 2,2 inci | Hambatan 10 kOhm datar, 22 kOhm tekuk 90 derajat |
| LCD 16x2 I2C (0x27) | Tampil sudut tekuk + hambatan sensor |
| Resistor referensi 10 kOhm | Pembagi tegangan, ke GND |
| Adaptor USB 5V 2A | Catu daya |

## Wiring

| Dari | Ke |
|---|---|
| Sensor flex kaki A | 3V3 ESP32 |
| Sensor flex kaki B | Simpul ukur (ESP32 GPIO34, ADC) |
| Resistor referensi 10 kOhm | Simpul ukur ke GND |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | 5V |
| LCD GND | GND |
| Adaptor USB 5V | ESP32 VIN |
| Semua GND | Digabung |

Skema lengkap: [schematic.png](schematic.png)

## Cara kerja

Sensor flex (di atas) dan resistor referensi 10 kOhm (di bawah, ke GND)
membagi tegangan 3,3 V. Makin besar tekukannya, makin besar hambatan
sensor, makin kecil tegangan di simpul tengah. ESP32 membaca tegangan itu
lewat ADC 12-bit, menghitung hambatan sensor, lalu mengubahnya menjadi
sudut dengan interpolasi linier antara dua titik kalibrasi (lurus = 0
derajat, tekuk 90 derajat). Pembacaan dirata-rata dari 16 sampel ADC
supaya angka di LCD stabil.

```
Vout  = 3,3 V x 10k / (Rflex + 10k)
Rflex = 10k x (3,3 / Vout - 1)
Sudut = (Rflex - 10k) / 12k x 90 derajat
```

Contoh angka: datar 0 derajat menghasilkan Vout 1,65 V (ADC 2048); tekuk
45 derajat menghasilkan 1,27 V (ADC 1575); tekuk 90 derajat menghasilkan
1,03 V (ADC 1280). Hasil tampil di LCD dan dikirim juga ke Serial Monitor
(115200 baud), lengkap dengan hambatan dan tegangan simpulnya supaya
hitungan bisa dicek ulang.

## Kalibrasi

Nilai kalibrasi di sketch adalah nilai tipikal sensor flex 2,2 inci
(Spectra Symbol) — tiap sensor sedikit berbeda. Untuk hasil paling akurat,
ukur dulu hambatan sensormu sendiri: pasang sensor, buka Serial Monitor,
catat hambatan saat sensor lurus dan saat ditekuk 90 derajat, lalu ubah
`RESISTANSI_DATAR_OHM` dan `RESISTANSI_TEKUK_90_OHM` di sketch.

## Batas ukur

| Hal | Nilai |
|---|---|
| Rentang | 0 - 90 derajat |
| Sensor | Flex 2,2 inci (10 kOhm datar, 22 kOhm tekuk 90 derajat) |
| Pin baca | GPIO34 (ADC 12-bit) |
| Rata-rata sampel | 16 sampel ADC |

Sensor yang ditekuk sedikit lebih dari 90 derajat tetap tampil 90
derajat (hasil dijepit). Sensor flex tidak punya polaritas, boleh dipasang
bolak-balik.

## Konfigurasi di sketch

| Konstanta | Nilai bawaan | Arti |
|---|---|---|
| `PIN_SENSE` | 34 | Baca tegangan simpul ukur (ADC) |
| `PIN_SDA_LCD` | 21 | SDA bus I2C |
| `PIN_SCL_LCD` | 22 | SCL bus I2C |
| `ALAMAT_LCD` | 0x27 | Alamat I2C LCD 16x2 |
| `TEGANGAN_CATU_V` | 3.3 | Tegangan catu pembagi (volt) |
| `RESISTOR_REFERENSI_OHM` | 10000 | Resistor referensi (ohm) |
| `RESISTANSI_DATAR_OHM` | 10000 | Hambatan sensor saat lurus (ohm) |
| `RESISTANSI_TEKUK_90_OHM` | 22000 | Hambatan sensor saat tekuk 90 derajat (ohm) |
| `JUMLAH_SAMPEL` | 16 | Sampel ADC yang dirata-rata |
| `JEDA_ANTAR_UKUR_MS` | 1000 | Jeda antar pengukuran |
| `USE_TELEGRAM` | 0 | 1 = kirim hasil ke Telegram |
| `BAUD_SERIAL` | 115200 | Kecepatan Serial Monitor |

## Compile (terverifikasi)

- Board: ESP32 DevKit (esp32:esp32:esp32), ESP32 core 4.0.0, arduino-cli 1.6.0
- Sketch: 325.101 byte (24%) dari 1.310.720 byte flash
- RAM: 24.704 byte (7%) dari 327.680 byte
- Library: LiquidCrystal_I2C 1.1.2 (lihat folder `libraries/`)
