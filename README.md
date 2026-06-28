# KamariDHT Library
**DHT22 via Input Capture Timer untuk STM32F446RE**  
*by KamariTech — v1.0.0*

---

## Deskripsi

KamariDHT membaca sensor DHT22 menggunakan **Input Capture Timer hardware** — bukan software polling. Ini memastikan timing presisi tidak terpengaruh interrupt lain yang berjalan bersamaan, cocok untuk project kompleks dengan FreeRTOS.

---

## Mengapa Input Capture, Bukan Polling?

| | Software Polling | Input Capture (library ini) |
|---|---|---|
| CPU saat baca | Blocking ~5ms | Bebas |
| Terganggu interrupt lain | ✅ Ya, data bisa corrupt | ❌ Tidak, hardware yang tangkap |
| FreeRTOS safe | ⚠️ Perlu critical section | ✅ Langsung aman |
| Akurasi | Medium | Tinggi |

---

## Wiring

```
DHT22       STM32F446RE
─────       ───────────
VCC  →      3.3V
GND  →      GND
DATA →      Pin sesuai pilihan timer (lihat tabel)
            + Resistor pull-up 4.7kΩ ke VCC (WAJIB!)
```

> ⚠️ Pull-up resistor **wajib** dipasang. Tanpa pull-up, sinyal tidak terbaca.

---

## Pemilihan Timer & Channel

Library ini **tidak mengunci timer tertentu**. User bebas memilih timer dan channel yang tersedia di project masing-masing, lalu inject saat `KamariDHT_Init()`.

### Tabel Pin Valid untuk Input Capture STM32F446RE

| Timer | Channel | Pin | AF | Catatan |
|-------|---------|-----|----|---------|
| TIM2 | CH1 | PA0 | AF1 | Shared dgn TIM5 CH1 |
| TIM2 | CH2 | PB3 | AF1 | |
| TIM2 | CH3 | PB10 | AF1 | ⚠️ Dipakai KamariSD SCK |
| TIM3 | CH1 | PA6 | AF2 | ✅ **Rekomendasi default** |
| TIM3 | CH2 | PA7 | AF2 | |
| TIM4 | CH1 | PB6 | AF2 | |
| TIM4 | CH2 | PB7 | AF2 | |
| TIM5 | CH1 | PA0 | AF2 | Shared dgn TIM2 CH1 |

### Cara Menghitung Prescaler

```
APB1 Timer Clock = 90 MHz  (STM32F446RE @ 180MHz SYSCLK, APB1 prescaler /4 = 45MHz x2 = 90MHz timer clock)
Target           = 1 µs per tick
Prescaler        = (90,000,000 / 1,000,000) - 1 = 89
```

---

## Struktur File

```
KamariDHT/
├── KamariDHT_Config.h  ← konfigurasi perilaku library
├── KamariDHT.h         ← API + tabel pin + panduan wiring
├── KamariDHT.c         ← implementasi + ISR handler
└── main_example.c      ← 5 contoh siap pakai
```

---

## Konfigurasi Library

Edit `KamariDHT_Config.h`:

```c
// Aktifkan jika project pakai FreeRTOS
// #define KAMARI_DHT_USE_RTOS

// Threshold decode bit (µs) — ubah jika baca tidak akurat
#define KAMARI_DHT_BIT_THRESHOLD_US     50

// Timeout response DHT22 (µs)
#define KAMARI_DHT_TIMEOUT_US           1000

// Minimum interval antar pembacaan (ms)
#define KAMARI_DHT_MIN_INTERVAL_MS      2000
```

---

## Setup CubeMX (.ioc)

### Step 1 — Konfigurasi Timer
```
Timers → [pilih timer] → [pilih channel]:
  Mode         : Input Capture direct mode
  Prescaler    : 89
  Counter Mode : Up
  Period       : 65535
  Auto-Reload  : Disable
```
Pin DATA akan otomatis ter-set sebagai AF yang benar.

### Step 2 — Aktifkan NVIC
```
NVIC → [nama timer] global interrupt → Enable ✅
```

### Step 3 (Opsional, FreeRTOS)
```
Middleware → FREERTOS → aktifkan
KamariDHT_Config.h → uncomment #define KAMARI_DHT_USE_RTOS
```

---

## Setup stm32f4xx_it.c

Tambahkan callback ini agar ISR timer terhubung ke library:

```c
#include "KamariDHT.h"
extern KamariDHT_t dht;

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
    KamariDHT_CaptureCallback(&dht, htim);
}
```

> Ini **wajib** ditambahkan, tanpa ini Input Capture tidak bekerja.

---

## API Reference

```c
// Init — inject timer & pin saat init
KamariDHT_Status_t KamariDHT_Init(KamariDHT_t *dht,
                                    TIM_HandleTypeDef *htim,
                                    uint32_t channel,
                                    GPIO_TypeDef *port,
                                    uint16_t pin);

// Baca sensor (blocking maks ~10ms)
KamariDHT_Status_t KamariDHT_Read(KamariDHT_t *dht,
                                    KamariDHT_Data_t *data);

// Ambil data terakhir tanpa baca ulang sensor
KamariDHT_Status_t KamariDHT_GetLastData(KamariDHT_t *dht,
                                           KamariDHT_Data_t *data);

// Cek status init
bool KamariDHT_IsReady(KamariDHT_t *dht);

// Debug string
const char* KamariDHT_StatusStr(KamariDHT_Status_t status);

// Callback — taruh di HAL_TIM_IC_CaptureCallback
void KamariDHT_CaptureCallback(KamariDHT_t *dht,
                                 TIM_HandleTypeDef *htim);
```

### Status Code

| Status | Keterangan | Solusi |
|--------|------------|--------|
| `KAMARI_DHT_OK` | Berhasil | — |
| `KAMARI_DHT_ERR_TIMEOUT` | DHT22 tidak response | Cek wiring & pull-up resistor |
| `KAMARI_DHT_ERR_CRC` | Data corrupt | Coba lagi, cek noise |
| `KAMARI_DHT_ERR_TOO_FAST` | Baca terlalu cepat | Tunggu minimal 2 detik |
| `KAMARI_DHT_ERR_NOT_READY` | Belum di-init | Panggil KamariDHT_Init() |

---

## Contoh Cepat

```c
#include "KamariDHT.h"

KamariDHT_t dht;

int main(void) {
    // ... MX_xxx_Init() ...

    // Init: TIM3 CH1, pin PA6
    KamariDHT_Init(&dht, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);

    KamariDHT_Data_t data;
    while (1) {
        if (KamariDHT_Read(&dht, &data) == KAMARI_DHT_OK) {
            // data.temperature → suhu °C
            // data.humidity    → kelembaban %RH
        }
        HAL_Delay(2000);
    }
}

// Di stm32f4xx_it.c:
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
    KamariDHT_CaptureCallback(&dht, htim);
}
```

Lihat `main_example.c` untuk 5 contoh lengkap termasuk FreeRTOS dan kombinasi dengan KamariSD.

---

*KamariTech — github.com/juanbernardo151515*
