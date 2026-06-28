/**
 * @file    main_example.c
 * @brief   Contoh implementasi KamariDHT — semua kombinasi
 * @author  KamariTech
 *
 * ============================================================
 *  DAFTAR CONTOH:
 *
 *  Kombinasi 1 — TIM3 CH1 → PA6, Bare-metal
 *  Kombinasi 2 — TIM2 CH2 → PB3, Bare-metal
 *  Kombinasi 3 — TIM3 CH1 → PA6, FreeRTOS
 *  Kombinasi 4 — DHT22 + KamariSD (logging CSV ke SD Card)
 *  Kombinasi 5 — 2 sensor DHT22 sekaligus (TIM3 + TIM4)
 *
 *  Cara pakai:
 *  1. Pilih kombinasi yang sesuai project kamu
 *  2. Ikuti langkah konfigurasi CubeMX di atas setiap kombinasi
 *  3. Copy code ke main.c atau task FreeRTOS kamu
 *  4. Sesuaikan nama htim, port, pin jika berbeda
 * ============================================================
 */

#include "main.h"
#include "KamariDHT.h"
#include <stdio.h>
#include <string.h>

/* Handle dari CubeMX — sesuaikan dengan yang kamu aktifkan */
extern TIM_HandleTypeDef htim2;
extern TIM_HandleTypeDef htim3;
extern TIM_HandleTypeDef htim4;
extern UART_HandleTypeDef huart2;

/* Helper print via USART2 */
static void log_print(const char *msg) {
    HAL_UART_Transmit(&huart2, (uint8_t*)msg, strlen(msg), 100);
}
static void log_println(const char *msg) {
    log_print(msg);
    log_print("\r\n");
}

/* ============================================================
 * KOMBINASI 1: TIM3 CH1 → PA6, Bare-metal
 * ============================================================
 *
 * LANGKAH CUBEMX (.ioc):
 *   1. Timers → TIM3
 *        Channel 1    : Input Capture direct mode
 *        Prescaler    : 89
 *        Counter Mode : Up
 *        Period       : 65535
 *        Auto-Reload  : Disable
 *      → PA6 otomatis ter-set sebagai TIM3_CH1 (AF2)
 *
 *   2. NVIC → TIM3 global interrupt → Enable ✅
 *
 * WIRING:
 *   DHT22 DATA → PA6 + resistor pull-up 4.7kΩ ke 3.3V
 *
 * ============================================================ */
void Example_1_BareMetal_TIM3_CH1_PA6(void) {

    KamariDHT_t dht;

    /* Init: inject timer & pin */
    KamariDHT_Init(&dht, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);
    log_println("DHT22 siap (TIM3 CH1, PA6)");

    KamariDHT_Data_t data;
    char buf[64];

    while (1) {
        KamariDHT_Status_t status = KamariDHT_Read(&dht, &data);

        if (status == KAMARI_DHT_OK) {
            snprintf(buf, sizeof(buf),
                     "Suhu: %.1f C | Kelembaban: %.1f %%",
                     data.temperature, data.humidity);
            log_println(buf);
        } else {
            log_println(KamariDHT_StatusStr(status));
        }

        HAL_Delay(2000);  /* DHT22 min interval 2 detik */
    }
}

/* ============================================================
 * KOMBINASI 2: TIM2 CH2 → PB3, Bare-metal
 * ============================================================
 *
 * LANGKAH CUBEMX (.ioc):
 *   1. Timers → TIM2
 *        Channel 2    : Input Capture direct mode
 *        Prescaler    : 89
 *        Counter Mode : Up
 *        Period       : 65535
 *        Auto-Reload  : Disable
 *      → PB3 otomatis ter-set sebagai TIM2_CH2 (AF1)
 *
 *   2. NVIC → TIM2 global interrupt → Enable ✅
 *
 * WIRING:
 *   DHT22 DATA → PB3 + resistor pull-up 4.7kΩ ke 3.3V
 *
 * Gunakan kombinasi ini jika TIM3 sudah dipakai library lain
 * ============================================================ */
void Example_2_BareMetal_TIM2_CH2_PB3(void) {

    KamariDHT_t dht;

    /* Hanya beda di sini — timer dan pin */
    KamariDHT_Init(&dht, &htim2, TIM_CHANNEL_2, GPIOB, GPIO_PIN_3);
    log_println("DHT22 siap (TIM2 CH2, PB3)");

    KamariDHT_Data_t data;
    char buf[64];

    while (1) {
        KamariDHT_Status_t status = KamariDHT_Read(&dht, &data);

        if (status == KAMARI_DHT_OK) {
            snprintf(buf, sizeof(buf),
                     "Suhu: %.1f C | Kelembaban: %.1f %%",
                     data.temperature, data.humidity);
            log_println(buf);
        } else {
            log_println(KamariDHT_StatusStr(status));
        }

        HAL_Delay(2000);
    }
}

/* ============================================================
 * KOMBINASI 3: TIM3 CH1 → PA6, FreeRTOS
 * ============================================================
 *
 * LANGKAH CUBEMX (.ioc):
 *   1. Timers → TIM3 (sama dengan Kombinasi 1)
 *   2. NVIC → TIM3 global interrupt → Enable ✅
 *   3. Middleware → FREERTOS → aktifkan
 *
 * LANGKAH KamariDHT_Config.h:
 *   Uncomment: #define KAMARI_DHT_USE_RTOS
 *
 * PENTING: KamariDHT_Init() HARUS dipanggil di dalam task,
 * bukan di main() sebelum osKernelStart()!
 *
 * ============================================================ */
#ifdef KAMARI_DHT_USE_RTOS

KamariDHT_t dht_rtos;

void StartDHT22Task(void *argument) {

    /* Init di dalam task — semaphore butuh scheduler sudah jalan */
    KamariDHT_Init(&dht_rtos, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);
    log_println("DHT22 siap (FreeRTOS mode)");

    KamariDHT_Data_t data;
    char buf[64];

    for (;;) {
        KamariDHT_Status_t status = KamariDHT_Read(&dht_rtos, &data);

        if (status == KAMARI_DHT_OK) {
            snprintf(buf, sizeof(buf),
                     "Suhu: %.1f C | Kelembaban: %.1f %%",
                     data.temperature, data.humidity);
            log_println(buf);
        } else {
            log_println(KamariDHT_StatusStr(status));
        }

        /* FreeRTOS delay — tidak blocking task lain */
        osDelay(2000);
    }
}

#endif /* KAMARI_DHT_USE_RTOS */

/* ============================================================
 * KOMBINASI 4: DHT22 + KamariSD (logging CSV ke SD Card)
 * ============================================================
 *
 * LANGKAH CUBEMX (.ioc):
 *   TIM3 CH1 → PA6     (DHT22, sama dengan Kombinasi 1)
 *   SPI2 + PB12 CS     (SD Card, lihat README KamariSD)
 *
 * Format file CSV yang dibuat:
 *   Timestamp(ms),Suhu(C),Kelembaban(%)
 *   1000,28.5,65.2
 *   3000,28.6,65.0
 *   ...
 *
 * ============================================================ */
#include "KamariSD.h"
extern SPI_HandleTypeDef hspi2;

void Example_4_DHT22_Plus_SDCard(void) {

    /* Init DHT22 */
    KamariDHT_t dht;
    KamariDHT_Init(&dht, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);

    /* Init SD Card */
    KamariSD_t sd;
    KamariSD_Status_t sd_status = KamariSD_Init(&sd, &hspi2,
                                                  GPIOB, GPIO_PIN_12);
    if (sd_status != KAMARI_SD_OK) {
        log_println("SD Card gagal!");
        return;
    }

    /* Buat folder dan tulis header CSV */
    KamariSD_MakeDir(&sd, "SENSOR");
    KamariSD_WriteFile(&sd, "SENSOR/dht22.csv",
                        "Timestamp(ms),Suhu(C),Kelembaban(%)\r\n");

    KamariDHT_Data_t data;
    char line[64];

    while (1) {
        KamariDHT_Status_t status = KamariDHT_Read(&dht, &data);

        if (status == KAMARI_DHT_OK) {
            /* Format CSV dan simpan ke SD Card */
            snprintf(line, sizeof(line), "%lu,%.1f,%.1f\r\n",
                     data.timestamp,
                     data.temperature,
                     data.humidity);
            KamariSD_AppendFile(&sd, "SENSOR/dht22.csv", line);

            /* Log ke serial juga */
            log_print("Tersimpan: ");
            log_println(line);
        }

        HAL_Delay(2000);
    }
}

/* ============================================================
 * KOMBINASI 5: 2 Sensor DHT22 Sekaligus (TIM3 + TIM4)
 * ============================================================
 *
 * Contoh: sensor dalam ruang pengering + sensor luar
 *
 * LANGKAH CUBEMX (.ioc):
 *   TIM3 CH1 → PA6   (sensor dalam, DHT22 #1)
 *   TIM4 CH1 → PB6   (sensor luar,  DHT22 #2)
 *   Keduanya: Prescaler 89, Period 65535, Input Capture
 *   NVIC: TIM3 global + TIM4 global → Enable ✅
 *
 * PENTING: Callback harus memanggil KEDUA instance!
 *   Lihat bagian "WAJIB DITAMBAHKAN" di bawah.
 *
 * ============================================================ */
KamariDHT_t dht_dalam;   /* Sensor di dalam ruang pengering */
KamariDHT_t dht_luar;    /* Sensor referensi luar           */

void Example_5_Dual_DHT22(void) {

    /* Init kedua sensor */
    KamariDHT_Init(&dht_dalam, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);
    KamariDHT_Init(&dht_luar,  &htim4, TIM_CHANNEL_1, GPIOB, GPIO_PIN_6);

    KamariDHT_Data_t data_dalam, data_luar;
    char buf[128];

    while (1) {
        /* Baca sensor dalam */
        KamariDHT_Read(&dht_dalam, &data_dalam);
        HAL_Delay(100);

        /* Baca sensor luar */
        KamariDHT_Read(&dht_luar, &data_luar);

        /* Tampilkan perbandingan */
        snprintf(buf, sizeof(buf),
                 "Dalam: %.1fC %.1f%% | Luar: %.1fC %.1f%%",
                 data_dalam.temperature, data_dalam.humidity,
                 data_luar.temperature,  data_luar.humidity);
        log_println(buf);

        HAL_Delay(2000);
    }
}

/* ============================================================
 * WAJIB DITAMBAHKAN DI stm32f4xx_it.c atau tim callback
 * ============================================================
 *
 * Tambahkan fungsi ini di file stm32f4xx_it.c kamu:
 *
 *   #include "KamariDHT.h"
 *   extern KamariDHT_t dht;         // sesuaikan nama instance
 *
 *   void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
 *       KamariDHT_CaptureCallback(&dht, htim);
 *   }
 *
 * Jika pakai 2 sensor (Kombinasi 5):
 *   extern KamariDHT_t dht_dalam;
 *   extern KamariDHT_t dht_luar;
 *
 *   void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
 *       KamariDHT_CaptureCallback(&dht_dalam, htim);
 *       KamariDHT_CaptureCallback(&dht_luar,  htim);
 *   }
 *
 * Library otomatis filter timer yang sesuai instance masing-masing.
 * ============================================================ */
