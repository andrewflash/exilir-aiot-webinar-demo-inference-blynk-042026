# Deteksi Anomali dari Getaran - Bagian 2: Inference + Dashboard Blynk

Demo deteksi anomali getaran menggunakan platform **Edge Impulse**, board **ESP32 DevKit V1**, dan sensor **MPU6050**, dengan hasil inferensi dikirim ke **dashboard Blynk** agar mudah dipantau pengguna.

> **Project ini pengembangan dari [bagian 2 (Inference App)](https://github.com/andrewflash/exilir-aiot-webinar-demo-inference-042026).**
> Sama-sama menjalankan model Edge Impulse di ESP32, tapi hasilnya **tidak hanya di serial** — juga dikirim ke **Blynk IoT** lewat **Blynk.Edgent** (provisioning WiFi via app + OTA). Pengumpulan data ada di [bagian 1 (Data Collector)](https://github.com/andrewflash/exilir-aiot-webinar-demo-collect-042026).

## Cara Kerja

1. MPU6050 membaca percepatan sumbu X, Y, Z pada **100 Hz** (satuan **m/s²**).
2. ESP32 mengumpulkan **1 window = 200 sampel × 3 axis** (2 detik data) secara **non-blocking** — agar koneksi Blynk tetap hidup.
3. Model Edge Impulse dijalankan di ESP32:
   - **Classification** — jenis gerakan: diam, maju-mundur, naik-turun, kanan-kiri.
   - **Anomaly Detection (K-means)** — *anomaly score*; skor tinggi = getaran di luar pola normal.
4. Hasil ditampilkan di **serial** (bar + persentase) **dan dikirim ke dashboard Blynk** (virtual pin V0–V7).

## Kebutuhan

- Board ESP32 DevKit V1
- Sensor MPU6050 (modul GY-521)
- Kabel jumper
- [PlatformIO](https://platformio.org/) (VS Code)
- Akun [Blynk IoT](https://blynk.cloud/) + app **Blynk IoT** (Android/iOS)

Library:

- **Edge Impulse Arduino library** hasil deployment — di [lib/DemoVibration_inferencing](lib/DemoVibration_inferencing)
- `Adafruit MPU6050` ^2.2.9, `Adafruit Unified Sensor` ^1.1.15 (via `lib_deps`)
- `Blynk` ^1.3.5 (via `lib_deps`)

> **Blynk.Edgent** bukan bagian library, melainkan contoh multi-file. Ke-9 file header-nya (`BlynkEdgent.h`, `Settings.h`, dll) **sudah disalin ke `src/`** — itu memang cara memakai Edgent di PlatformIO (setara "tab" di Arduino IDE).

## Diagram Wiring

MPU6050 memakai antarmuka **I2C**.

![Diagram Wiring ESP32 DevKit V1 dan MPU6050](img/wiring.png)

```
   ESP32 DevKit V1              MPU6050 (GY-521)
   +--------------+             +--------------+
   |         3V3  |------------>| VCC          |
   |         GND  |------------>| GND          |
   |    GPIO21    |------------>| SDA          |
   |    GPIO22    |------------>| SCL          |
   +--------------+             +--------------+
```

| ESP32   | MPU6050 |
|---------|---------|
| 3V3     | VCC     |
| GND     | GND     |
| GPIO21  | SDA     |
| GPIO22  | SCL     |

> Catatan: gunakan **3V3**, bukan 5V.

## Setup Blynk

### 1. Buat Template & Datastream

Di [Blynk.Console](https://blynk.cloud/) → **Developer Zone → Templates → Create**. Catat **Template ID** dan **Template Name**, lalu buat **Datastream** (tab *Datastreams*) sesuai tabel virtual pin:

| Pin | Nama        | Tipe    | Min–Max | Satuan | Kegunaan                         |
|-----|-------------|---------|---------|--------|----------------------------------|
| V0  | Gerakan     | String  | –       | –      | Label gerakan terdeteksi         |
| V1  | Confidence  | Double  | 0–100   | %      | Keyakinan label pemenang         |
| V2  | Anomaly     | Double  | 0–1     | –      | Anomaly score                    |
| V3  | Status      | String  | –       | –      | `NORMAL` / `ANOMALI`             |
| V4  | diam        | Double  | 0–100   | %      | Probabilitas label ke-0          |
| V5  | kanan-kiri  | Double  | 0–100   | %      | Probabilitas label ke-1          |
| V6  | maju-mundur | Double  | 0–100   | %      | Probabilitas label ke-2          |
| V7  | naik-turun  | Double  | 0–100   | %      | Probabilitas label ke-3          |

> **Penting:** V4–V7 mengikuti **urutan label pada model** — pada model ini `{ diam, kanan-kiri, maju-mundur, naik-turun }` (lihat `ei_classifier_inferencing_categories` di library). Kode mengirim `result.classification[i]` ke `V4+i`. Kalau model di-retrain dan urutan label berubah, sesuaikan nama datastream V4–V7.

### 2. Saran Layout Dashboard

Contoh dashboard yang sudah jadi:

![Contoh dashboard Blynk](img/blynk-dashboard.png)

Tata widget di **Web Dashboard** / **Mobile** kira-kira begini:

```
+---------------------------------------------------------------+
|  GERAKAN TERDETEKSI (V0)        |   STATUS (V3)               |
|     "maju-mundur"               |   [ NORMAL / ANOMALI ]      |
|     Label besar                 |   LED / Label (merah=anom)  |
+---------------------------------+-----------------------------+
|  Confidence (V1)                |   Anomaly Score (V2)        |
|     Radial Gauge 0–100 %        |   Gauge / Level 0–1         |
+---------------------------------+-----------------------------+
|  Probabilitas per Label (V4–V7)                              |
|     diam       |#         |   maju-mundur |########## |       |
|     kanan-kiri |#         |   naik-turun  |#          |       |
|     4x Gauge / Bar, atau 1x Chart 4 seri                     |
+---------------------------------------------------------------+
|  Tren Anomaly (V2)  ->  SuperChart (time series)             |
+---------------------------------------------------------------+
```

Pemetaan widget yang disarankan:

| Widget                 | Datastream | Catatan                                   |
|------------------------|------------|-------------------------------------------|
| **Label**              | V0         | teks besar gerakan                        |
| **LED** atau **Label** | V3         | beri warna merah saat `ANOMALI`           |
| **Radial Gauge**       | V1         | 0–100 %                                    |
| **Gauge / Level**      | V2         | 0–1, beri warna merah di atas 0.3         |
| **4× Gauge/Bar**       | V4–V7      | probabilitas tiap label                   |
| **SuperChart**         | V2 (+V1)   | tren anomaly / confidence dari waktu ke waktu |

## Cara Pakai

### 1. Isi Template ID

Edit bagian atas [src/main.cpp](src/main.cpp) dengan data template Blynk-mu:

```cpp
#define BLYNK_TEMPLATE_ID     "TMPLxxxxxxxxx"
#define BLYNK_TEMPLATE_NAME   "Vibration Monitor"
```

> Dengan Edgent, **tidak perlu** menulis Auth Token maupun SSID/password WiFi di kode — semua lewat provisioning app.

### 2. Upload Firmware

```bash
pio run --target upload
```

> Firmware ini besar (Blynk SSL + Edge Impulse), jadi memakai skema partisi `min_spiffs.csv` (2 slot OTA ~1.9 MB) — sudah diset di [platformio.ini](platformio.ini).

### 3. Provisioning WiFi (Blynk.Edgent)

1. Buka app **Blynk IoT** → **Add Device** → **Connect to WiFi**.
2. App akan menemukan device (ESP32 memancarkan WiFi AP `Blynk ...`).
3. Pilih WiFi rumah/kantor dan masukkan password.
4. Device tersambung ke Blynk Cloud dan token diisi otomatis.

Pantau prosesnya di serial monitor:

```bash
pio device monitor
```

### 4. Pantau Dashboard

Setelah tersambung, buka dashboard (web/mobile). Tiap ~2 detik data terbaru dikirim ke V0–V7. Nilai yang tampil di dashboard sama dengan hasil deteksi di serial monitor berikut:

**Kondisi diam** (status NORMAL):

![Hasil deteksi kondisi diam di serial monitor](img/result-diam.png)

**Kondisi anomali** (anomaly score di atas ambang, status ANOMALI):

![Hasil deteksi kondisi anomali di serial monitor](img/result-anomali.png)

> Ambang anomali (`ANOMALY_THRESHOLD`, default `0.3`) bisa diubah di [src/main.cpp](src/main.cpp).

## Struktur Project

```
VIBRATION_INFERENCE_BLYNK_APP/
├── platformio.ini                    # Board, serial, partisi, lib_deps (+ Blynk)
├── src/
│   ├── main.cpp                      # Inferensi MPU6050 + kirim ke Blynk
│   ├── BlynkEdgent.h                 # File Blynk.Edgent (disalin dari contoh)
│   ├── Settings.h                    #   konfigurasi board & advanced
│   ├── BlynkState.h                  #   state machine Edgent
│   ├── ConfigMode.h / ConfigStore.h  #   provisioning & penyimpanan kredensial
│   ├── Indicator.h / ResetButton.h   #   LED status & tombol reset
│   ├── OTA.h / Console.h             #   OTA (Blynk.Air) & konsol
├── lib/
│   └── DemoVibration_inferencing/    # Library inference dari Edge Impulse
├── img/
│   ├── wiring.png
│   ├── ei-impulse.png
│   ├── blynk-dashboard.png           # Contoh dashboard Blynk
│   ├── result-diam.png
│   └── result-anomali.png
└── README.md
```
