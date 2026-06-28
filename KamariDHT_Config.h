/**
 * @file    KamariDHT_Config.h
 * @brief   Konfigurasi perilaku library KamariDHT
 * @author  KamariTech
 * @version 1.0.0
 *
 * ============================================================
 *  CATATAN PENTING:
 *  File ini TIDAK mengatur timer mana yang dipakai.
 *  Timer dan channel ditentukan saat memanggil KamariDHT_Init()
 *  di main.c. Lihat main_example.c untuk panduan lengkap.
 * ============================================================
 */

#ifndef KAMARI_DHT_CONFIG_H
#define KAMARI_DHT_CONFIG_H

/* ----------------------------------------------------------
 * RTOS SUPPORT
 * Uncomment jika project menggunakan FreeRTOS
 * ---------------------------------------------------------- */
// #define KAMARI_DHT_USE_RTOS

/* ----------------------------------------------------------
 * THRESHOLD DECODE BIT
 *
 * DHT22 protokol:
 *   Bit 0 → HIGH selama ~28 µs
 *   Bit 1 → HIGH selama ~70 µs
 *
 * Threshold = titik tengah antara 28 dan 70 = 50 µs
 * Jika lebar HIGH > 50µs → bit 1
 * Jika lebar HIGH < 50µs → bit 0
 *
 * Ubah nilai ini jika sensor membaca tidak akurat
 * ---------------------------------------------------------- */
#define KAMARI_DHT_BIT_THRESHOLD_US     50

/* ----------------------------------------------------------
 * TIMEOUT
 * Waktu maksimal tunggu response dari DHT22 (µs)
 * Jika DHT22 tidak response dalam waktu ini → error
 * ---------------------------------------------------------- */
#define KAMARI_DHT_TIMEOUT_US           1000

/* ----------------------------------------------------------
 * MINIMUM SAMPLING INTERVAL
 * DHT22 butuh recovery time minimal 2 detik antar pembacaan
 * Library akan return error jika dibaca terlalu cepat
 * ---------------------------------------------------------- */
#define KAMARI_DHT_MIN_INTERVAL_MS      2000

#endif /* KAMARI_DHT_CONFIG_H */
