/*************************************************************
  Vibration Inference + Blynk Dashboard
  ESP32 DevKit V1 + MPU6050

  Membaca getaran dari MPU6050, menjalankan model Edge Impulse
  (Classification + Anomaly Detection K-means) langsung di ESP32,
  lalu mengirim hasilnya ke dashboard Blynk.

  Basis: contoh Blynk.Edgent (Edgent_ESP32) yang menyediakan:
  - Blynk.Inject  : provisioning kredensial WiFi lewat app Blynk
  - Blynk.Air     : update firmware OTA
  - Indikasi status lewat LED & reset lewat tombol
 *************************************************************/

/* Isi dari Blynk Template kamu (Blynk.Console > Templates) */
// #define BLYNK_TEMPLATE_ID     "TMPLxxxxxxxxx"
// #define BLYNK_TEMPLATE_NAME   "Vibration Monitor"
#define BLYNK_TEMPLATE_ID "TMPL64JkLhjCg"
#define BLYNK_TEMPLATE_NAME "ESP32 DEMO AIOT"

#define BLYNK_FIRMWARE_VERSION  "0.1.0"

#define BLYNK_PRINT Serial
//#define BLYNK_DEBUG

#define APP_DEBUG

// Board: ESP32 DevKit V1
#define USE_ESP32_DEV_MODULE

#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Wire.h>
#include <DemoVibration_inferencing.h>
#include "BlynkEdgent.h"

/* ====== Virtual pin dashboard Blynk ====== */
#define VPIN_GERAKAN   V0   // string : gerakan terdeteksi
#define VPIN_CONF      V1   // %      : confidence pemenang
#define VPIN_ANOMALY   V2   // float  : anomaly score
#define VPIN_STATUS    V3   // string : NORMAL / ANOMALI
#define VPIN_CLASS_0   V4   // %      : nilai label ke-0 (V4..V7 utk tiap label)

/* ====== Parameter ====== */
#define ANOMALY_THRESHOLD  0.3f   // ambang anomali
#define BAR_WIDTH          20     // lebar bar ASCII di serial

Adafruit_MPU6050 mpu;

// Buffer fitur: RAW_SAMPLE_COUNT sampel x 3 axis (accX, accY, accZ)
static float features[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static size_t feature_ix = 0;            // posisi pengisian buffer
static unsigned long last_sample_ms = 0;

// Cetak satu baris ke serial: label + bar ASCII + persentase
static void printBar(const char *label, float value) {
  int filled = (int)(value * BAR_WIDTH + 0.5f);
  Serial.print("  ");
  Serial.print(label);
  for (int i = strlen(label); i < 12; i++) {
    Serial.print(' ');
  }
  Serial.print('|');
  for (int i = 0; i < BAR_WIDTH; i++) {
    Serial.print(i < filled ? '#' : '.');
  }
  Serial.print("| ");
  Serial.print(value * 100.0f, 1);
  Serial.println('%');
}

// Jalankan classifier pada 1 window penuh, cetak ke serial, kirim ke Blynk
static void runInference() {
  signal_t signal;
  numpy::signal_from_buffer(features, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal);

  ei_impulse_result_t result = { 0 };
  EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
  if (err != EI_IMPULSE_OK) {
    Serial.print("run_classifier gagal: ");
    Serial.println(err);
    return;
  }

  // Cari label pemenang
  size_t top = 0;
  for (size_t i = 1; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    if (result.classification[i].value > result.classification[top].value) {
      top = i;
    }
  }

  bool anomali = false;
#if EI_CLASSIFIER_HAS_ANOMALY
  anomali = result.anomaly > ANOMALY_THRESHOLD;
#endif

  // ---- Tampilkan ke serial ----
  Serial.println();
  Serial.println("========== HASIL DETEKSI ==========");
  for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    printBar(result.classification[i].label, result.classification[i].value);
  }
  Serial.println("  -----------------------------------");
  Serial.print("  >> Gerakan : ");
  Serial.print(result.classification[top].label);
  Serial.print(" (");
  Serial.print(result.classification[top].value * 100.0f, 1);
  Serial.println("%)");
#if EI_CLASSIFIER_HAS_ANOMALY
  Serial.print("  >> Status  : ");
  Serial.print(anomali ? "ANOMALI" : "NORMAL");
  Serial.print("  (anomaly ");
  Serial.print(result.anomaly, 2);
  Serial.println(")");
#endif
  Serial.println("===================================");

  // ---- Kirim ke dashboard Blynk (hanya jika terhubung) ----
  if (Blynk.connected()) {
    Blynk.virtualWrite(VPIN_GERAKAN, result.classification[top].label);
    Blynk.virtualWrite(VPIN_CONF, result.classification[top].value * 100.0f);
    Blynk.virtualWrite(VPIN_STATUS, anomali ? "ANOMALI" : "NORMAL");
#if EI_CLASSIFIER_HAS_ANOMALY
    Blynk.virtualWrite(VPIN_ANOMALY, result.anomaly);
#endif
    // Nilai tiap label ke V4, V5, V6, ... sesuai urutan label model
    for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
      Blynk.virtualWrite(VPIN_CLASS_0 + i, result.classification[i].value * 100.0f);
    }
  }
}

// Ambil 1 sampel tiap EI_CLASSIFIER_INTERVAL_MS (non-blocking),
// klasifikasi saat buffer penuh. Non-blocking agar koneksi Blynk tetap jalan.
static void sampleAndInfer() {
  if (millis() - last_sample_ms < EI_CLASSIFIER_INTERVAL_MS) {
    return;
  }
  last_sample_ms = millis();

  sensors_event_t accel, gyro, temp;
  mpu.getEvent(&accel, &gyro, &temp);

  // satuan m/s^2, sama seperti saat pengumpulan data
  features[feature_ix++] = accel.acceleration.x;
  features[feature_ix++] = accel.acceleration.y;
  features[feature_ix++] = accel.acceleration.z;

  if (feature_ix >= EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
    runInference();
    feature_ix = 0;
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);

  Wire.begin();  // ESP32 default: SDA=GPIO21, SCL=GPIO22

  if (!mpu.begin()) {
    Serial.println("MPU6050 tidak terdeteksi, cek wiring!");
    while (1) {
      delay(1000);
    }
  }
  mpu.setAccelerometerRange(MPU6050_RANGE_2_G);
  mpu.setFilterBandwidth(MPU6050_BAND_44_HZ);

  BlynkEdgent.begin();
}

void loop() {
  BlynkEdgent.run();   // jaga koneksi Blynk + provisioning + OTA
  sampleAndInfer();    // baca sensor & inferensi (non-blocking)
}
