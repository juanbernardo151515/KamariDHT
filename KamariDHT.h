/**
 * @file    KamariDHT.h
 * @brief   Library DHT22 via Input Capture Timer untuk STM32F446RE
 * @author  KamariTech
 * @version 1.0.0
 *
 * ============================================================
 *  CARA KERJA LIBRARY INI:
 *
 *  Library menggunakan Input Capture Timer (hardware) untuk
 *  menangkap timing sinyal DHT22 secara presisi tanpa
 *  mengganggu task/interrupt lain yang sedang berjalan.
 *
 *  Alur pembacaan:
 *  1. MCU kirim start signal (OUTPUT LOW 1ms)
 *  2. Pin ganti ke INPUT → Timer Input Capture aktif
 *  3. Hardware timer tangkap 40 rising edge secara otomatis
 *  4. ISR decode setiap bit dari lebar pulsa HIGH
 *  5. Susun 40 bit → humidity + temperature + CRC
 *  6. Validasi CRC → return data
 *
 * ============================================================
 *  PEMILIHAN TIMER & CHANNEL:
 *
 *  Timer dan channel BEBAS dipilih user sesuai ketersediaan
 *  di project masing-masing. Tidak ada timer yang di-hardcode
 *  di library ini.
 *
 *  Referensi pin yang valid untuk Input Capture STM32F446RE:
 *
 *  Timer    Channel    Pin    AF     Catatan
 *  ───────  ─────────  ─────  ────   ──────────────────────
 *  TIM2     CH1        PA0    AF1    Shared dgn TIM5 CH1
 *  TIM2     CH2        PB3    AF1
 *  TIM2     CH3        PB10   AF1    ⚠️ Dipakai KamariSD SCK
 *  TIM3     CH1        PA6    AF2    ✅ Rekomendasi default
 *  TIM3     CH2        PA7    AF2
 *  TIM4     CH1        PB6    AF2
 *  TIM4     CH2        PB7    AF2
 *  TIM5     CH1        PA0    AF2    Shared dgn TIM2 CH1
 *
 *  Cara menghitung Prescaler:
 *  APB1 Timer Clock = 90 MHz (STM32F446RE @ 180MHz SYSCLK)
 *  Target           = 1 µs per tick
 *  Prescaler        = (90,000,000 / 1,000,000) - 1 = 89
 *
 * ============================================================
 *  WIRING DHT22:
 *
 *  DHT22       STM32F446RE
 *  ─────       ───────────
 *  VCC  →      3.3V atau 5V
 *  GND  →      GND
 *  DATA →      Pin sesuai pilihan timer (lihat tabel di atas)
 *              + Resistor pull-up 4.7kΩ ke VCC (WAJIB)
 *
 *  Contoh jika pakai TIM3 CH1:
 *  DATA → PA6 + 4.7kΩ pull-up ke 3.3V
 *
 * ============================================================
 *  KONFIGURASI CubeMX (.ioc):
 *
 *  Timers → [pilih timer] → Channel [pilih channel]:
 *    Mode         : Input Capture direct mode
 *    Prescaler    : 89
 *    Counter Mode : Up
 *    Period       : 65535
 *    Auto-Reload  : Disable
 *
 *  NVIC → [TIM] global interrupt → Enable ✅
 *
 *  Pin DATA akan otomatis ter-set sebagai AF saat memilih
 *  timer channel di CubeMX. Tidak perlu set manual.
 *
 * ============================================================
 *  CONTOH PENGGUNAAN SINGKAT:
 *
 *  // Deklarasi instance
 *  KamariDHT_t dht;
 *
 *  // Init (sesuaikan dengan timer & pin yang dipilih)
 *  KamariDHT_Init(&dht, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);
 *
 *  // Baca data
 *  KamariDHT_Data_t data;
 *  KamariDHT_Status_t status = KamariDHT_Read(&dht, &data);
 *
 *  if (status == KAMARI_DHT_OK) {
 *      float suhu      = data.temperature;
 *      float kelembaban = data.humidity;
 *  }
 *
 *  // Lihat main_example.c untuk contoh lengkap semua kombinasi
 * ============================================================
 */

#ifndef KAMARI_DHT_H
#define KAMARI_DHT_H

#include "stm32f4xx_hal.h"
#include "KamariDHT_Config.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef KAMARI_DHT_USE_RTOS
#include "cmsis_os.h"
#endif

/* ----------------------------------------------------------
 * STATUS CODE
 * ---------------------------------------------------------- */
typedef enum {
    KAMARI_DHT_OK               = 0,  /**< Baca berhasil, data valid          */
    KAMARI_DHT_ERR_TIMEOUT      = 1,  /**< DHT22 tidak response               */
    KAMARI_DHT_ERR_CRC          = 2,  /**< Data corrupt, checksum gagal       */
    KAMARI_DHT_ERR_TOO_FAST     = 3,  /**< Dibaca < 2 detik dari baca terakhir*/
    KAMARI_DHT_ERR_NOT_READY    = 4,  /**< Belum di-init                      */
    KAMARI_DHT_ERR_BUSY         = 5,  /**< Sedang dalam proses baca           */
} KamariDHT_Status_t;

/* ----------------------------------------------------------
 * DATA RESULT
 * ---------------------------------------------------------- */
typedef struct {
    float    temperature;   /**< Suhu dalam Celsius, resolusi 0.1°C  */
    float    humidity;      /**< Kelembaban dalam %RH, resolusi 0.1% */
    uint32_t timestamp;     /**< HAL_GetTick() saat data dibaca       */
} KamariDHT_Data_t;

/* ----------------------------------------------------------
 * INSTANCE STRUCT
 * ---------------------------------------------------------- */
typedef struct {
    /* Konfigurasi hardware */
    TIM_HandleTypeDef *htim;        /**< Handle timer dari CubeMX             */
    uint32_t           channel;     /**< Channel timer (TIM_CHANNEL_x)        */
    GPIO_TypeDef      *port;        /**< Port GPIO pin DATA                   */
    uint16_t           pin;         /**< Nomor pin DATA                       */

    /* State internal — jangan diakses langsung */
    volatile uint8_t   bit_count;   /**< Counter bit yang sudah di-capture    */
    volatile uint32_t  capture_buf[40]; /**< Buffer raw capture value         */
    volatile bool      done;        /**< Flag: 40 bit sudah selesai di-capture*/
    bool               initialized; /**< Flag: sudah di-init                  */
    uint32_t           last_read;   /**< Timestamp baca terakhir (ms)         */
    KamariDHT_Data_t   last_data;  /**< Cache data terakhir yang valid        */

#ifdef KAMARI_DHT_USE_RTOS
    osSemaphoreId_t    semaphore;   /**< Semaphore tunggu capture selesai     */
#endif
} KamariDHT_t;

/* ----------------------------------------------------------
 * PUBLIC API
 * ---------------------------------------------------------- */

/**
 * @brief  Inisialisasi instance DHT22
 *
 * @param  dht      Pointer ke instance KamariDHT_t
 * @param  htim     Pointer ke handle timer (contoh: &htim3)
 *                  Timer harus sudah dikonfigurasi di CubeMX:
 *                  Input Capture, Prescaler 89, Period 65535
 * @param  channel  Channel timer (TIM_CHANNEL_1 s/d TIM_CHANNEL_4)
 * @param  port     Port GPIO pin DATA (contoh: GPIOA)
 * @param  pin      Nomor pin DATA (contoh: GPIO_PIN_6)
 *
 * @retval KAMARI_DHT_OK jika berhasil
 *
 * @note   Jika KAMARI_DHT_USE_RTOS aktif, panggil di dalam
 *         FreeRTOS task setelah scheduler start
 *
 * @example
 *   // TIM3 CH1, pin PA6
 *   KamariDHT_Init(&dht, &htim3, TIM_CHANNEL_1, GPIOA, GPIO_PIN_6);
 *
 *   // TIM2 CH2, pin PB3
 *   KamariDHT_Init(&dht, &htim2, TIM_CHANNEL_2, GPIOB, GPIO_PIN_3);
 */
KamariDHT_Status_t KamariDHT_Init(KamariDHT_t *dht,
                                    TIM_HandleTypeDef *htim,
                                    uint32_t channel,
                                    GPIO_TypeDef *port,
                                    uint16_t pin);

/**
 * @brief  Baca data suhu dan kelembaban dari DHT22
 *
 * @param  dht   Pointer ke instance KamariDHT_t
 * @param  data  Pointer ke struct hasil baca
 *
 * @retval KAMARI_DHT_OK          → data valid, isi struct data
 * @retval KAMARI_DHT_ERR_TOO_FAST → tunggu minimal 2 detik
 * @retval KAMARI_DHT_ERR_TIMEOUT  → cek wiring & pull-up resistor
 * @retval KAMARI_DHT_ERR_CRC      → data corrupt, coba lagi
 *
 * @note   DHT22 butuh minimal 2 detik antar pembacaan.
 *         Library otomatis return ERR_TOO_FAST jika terlalu cepat.
 */
KamariDHT_Status_t KamariDHT_Read(KamariDHT_t *dht,
                                    KamariDHT_Data_t *data);

/**
 * @brief  Ambil data terakhir yang valid (tanpa baca ulang sensor)
 * @param  dht   Pointer ke instance KamariDHT_t
 * @param  data  Pointer ke struct hasil
 * @retval KAMARI_DHT_OK jika ada data valid sebelumnya
 */
KamariDHT_Status_t KamariDHT_GetLastData(KamariDHT_t *dht,
                                           KamariDHT_Data_t *data);

/**
 * @brief  Cek apakah DHT22 sudah di-init
 */
bool KamariDHT_IsReady(KamariDHT_t *dht);

/**
 * @brief  Konversi status ke string untuk debug
 */
const char* KamariDHT_StatusStr(KamariDHT_Status_t status);

/**
 * @brief  Callback — dipanggil dari HAL_TIM_IC_CaptureCallback
 *
 * Tambahkan baris ini di stm32f4xx_it.c atau tim callback kamu:
 *
 *   void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
 *       KamariDHT_CaptureCallback(&dht, htim);
 *   }
 *
 * Jika punya lebih dari 1 instance DHT22, panggil semua:
 *   KamariDHT_CaptureCallback(&dht1, htim);
 *   KamariDHT_CaptureCallback(&dht2, htim);
 *
 * @param  dht   Pointer ke instance KamariDHT_t
 * @param  htim  Handle timer dari callback HAL
 */
void KamariDHT_CaptureCallback(KamariDHT_t *dht,
                                 TIM_HandleTypeDef *htim);

#endif /* KAMARI_DHT_H */
