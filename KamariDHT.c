/**
 * @file    KamariDHT.c
 * @brief   Implementasi library KamariDHT
 * @author  KamariTech
 * @version 1.0.0
 */

#include "KamariDHT.h"
#include <string.h>

/* ----------------------------------------------------------
 * PRIVATE: GPIO MODE SWITCH
 * Pin DATA harus ganti mode: OUTPUT saat start, INPUT saat capture
 * ---------------------------------------------------------- */
static void DHT_SetPinOutput(KamariDHT_t *dht) {
    GPIO_InitTypeDef cfg = {0};
    cfg.Pin   = dht->pin;
    cfg.Mode  = GPIO_MODE_OUTPUT_PP;
    cfg.Pull  = GPIO_NOPULL;
    cfg.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(dht->port, &cfg);
}

static void DHT_SetPinInput(KamariDHT_t *dht) {
    GPIO_InitTypeDef cfg = {0};
    cfg.Pin       = dht->pin;
    cfg.Mode      = GPIO_MODE_AF_PP;
    cfg.Pull      = GPIO_PULLUP;
    cfg.Speed     = GPIO_SPEED_FREQ_HIGH;
    /* AF ditentukan dari timer yang dipakai user:
     * TIM2 → AF1, TIM3/TIM4/TIM5 → AF2
     * Library deteksi otomatis dari instance timer */
    if (dht->htim->Instance == TIM2) {
        cfg.Alternate = GPIO_AF1_TIM2;
    } else if (dht->htim->Instance == TIM3) {
        cfg.Alternate = GPIO_AF2_TIM3;
    } else if (dht->htim->Instance == TIM4) {
        cfg.Alternate = GPIO_AF2_TIM4;
    } else if (dht->htim->Instance == TIM5) {
        cfg.Alternate = GPIO_AF2_TIM5;
    }
    HAL_GPIO_Init(dht->port, &cfg);
}

/* ----------------------------------------------------------
 * PRIVATE: DELAY µs
 * Pakai timer counter yang sama (baca CNT langsung)
 * ---------------------------------------------------------- */
static void DHT_DelayUs(KamariDHT_t *dht, uint32_t us) {
    /* Reset counter lalu tunggu */
    __HAL_TIM_SET_COUNTER(dht->htim, 0);
    while (__HAL_TIM_GET_COUNTER(dht->htim) < us);
}

/* ----------------------------------------------------------
 * PRIVATE: DECODE 40 BIT → HUMIDITY + TEMPERATURE + CRC
 * ---------------------------------------------------------- */
static KamariDHT_Status_t DHT_Decode(KamariDHT_t *dht,
                                      KamariDHT_Data_t *data)
{
    uint8_t bytes[5] = {0};

    /* Decode setiap bit dari lebar HIGH pulsa
     * Lebar > THRESHOLD → bit 1
     * Lebar < THRESHOLD → bit 0 */
    for (uint8_t i = 0; i < 40; i++) {
        uint8_t byte_idx = i / 8;
        uint8_t bit_idx  = 7 - (i % 8);  /* MSB first */

        if (dht->capture_buf[i] > KAMARI_DHT_BIT_THRESHOLD_US) {
            bytes[byte_idx] |= (1 << bit_idx);
        }
    }

    /* Validasi CRC
     * CRC = (byte0 + byte1 + byte2 + byte3) & 0xFF */
    uint8_t crc = (bytes[0] + bytes[1] + bytes[2] + bytes[3]) & 0xFF;
    if (crc != bytes[4]) return KAMARI_DHT_ERR_CRC;

    /* Parse humidity (byte 0-1) */
    uint16_t raw_hum = ((uint16_t)bytes[0] << 8) | bytes[1];
    data->humidity   = raw_hum / 10.0f;

    /* Parse temperature (byte 2-3)
     * Bit MSB byte[2] = sign bit (1 = negatif) */
    uint16_t raw_temp = ((uint16_t)(bytes[2] & 0x7F) << 8) | bytes[3];
    data->temperature = raw_temp / 10.0f;
    if (bytes[2] & 0x80) data->temperature = -data->temperature;

    data->timestamp = HAL_GetTick();
    return KAMARI_DHT_OK;
}

/* ==========================================================
 * PUBLIC API
 * ========================================================== */

KamariDHT_Status_t KamariDHT_Init(KamariDHT_t *dht,
                                    TIM_HandleTypeDef *htim,
                                    uint32_t channel,
                                    GPIO_TypeDef *port,
                                    uint16_t pin)
{
    memset(dht, 0, sizeof(KamariDHT_t));

    dht->htim    = htim;
    dht->channel = channel;
    dht->port    = port;
    dht->pin     = pin;

#ifdef KAMARI_DHT_USE_RTOS
    dht->semaphore = osSemaphoreNew(1, 0, NULL);
    if (dht->semaphore == NULL) return KAMARI_DHT_ERR_NOT_READY;
#endif

    /* Start timer counter untuk µs delay & input capture */
    HAL_TIM_Base_Start(dht->htim);

    /* Set pin ke OUTPUT awal (idle HIGH) */
    DHT_SetPinOutput(dht);
    HAL_GPIO_WritePin(dht->port, dht->pin, GPIO_PIN_SET);

    dht->initialized = true;
    return KAMARI_DHT_OK;
}

KamariDHT_Status_t KamariDHT_Read(KamariDHT_t *dht,
                                    KamariDHT_Data_t *data)
{
    if (!dht->initialized) return KAMARI_DHT_ERR_NOT_READY;

    /* Cek minimum interval 2 detik */
    if (dht->last_read != 0) {
        uint32_t elapsed = HAL_GetTick() - dht->last_read;
        if (elapsed < KAMARI_DHT_MIN_INTERVAL_MS) {
            return KAMARI_DHT_ERR_TOO_FAST;
        }
    }

    /* Reset state capture */
    dht->bit_count = 0;
    dht->done      = false;
    memset((void*)dht->capture_buf, 0, sizeof(dht->capture_buf));

    /* ── PHASE 1: START SIGNAL ──────────────────────────────
     * Tarik LOW minimal 1ms untuk "bangunkan" DHT22 */
    DHT_SetPinOutput(dht);
    HAL_GPIO_WritePin(dht->port, dht->pin, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(dht->port, dht->pin, GPIO_PIN_SET);

    /* ── PHASE 2: TUNGGU RESPONSE ───────────────────────────
     * DHT22 akan tarik LOW ~80µs lalu HIGH ~80µs */
    DHT_SetPinInput(dht);

    /* Tunggu DHT22 tarik LOW (response start) */
    uint32_t t_start = HAL_GetTick();
    while (HAL_GPIO_ReadPin(dht->port, dht->pin) == GPIO_PIN_SET) {
        if ((HAL_GetTick() - t_start) > 2) return KAMARI_DHT_ERR_TIMEOUT;
    }

    /* Tunggu DHT22 lepas HIGH (mulai kirim data) */
    t_start = HAL_GetTick();
    while (HAL_GPIO_ReadPin(dht->port, dht->pin) == GPIO_PIN_RESET) {
        if ((HAL_GetTick() - t_start) > 2) return KAMARI_DHT_ERR_TIMEOUT;
    }

    /* ── PHASE 3: INPUT CAPTURE ─────────────────────────────
     * Aktifkan Input Capture untuk tangkap 40 bit */
    HAL_TIM_IC_Start_IT(dht->htim, dht->channel);

    /* Tunggu 40 bit selesai di-capture */
#ifdef KAMARI_DHT_USE_RTOS
    /* FreeRTOS: tunggu semaphore dari ISR, tidak blocking task lain */
    if (osSemaphoreAcquire(dht->semaphore, 10) != osOK) {
        HAL_TIM_IC_Stop_IT(dht->htim, dht->channel);
        return KAMARI_DHT_ERR_TIMEOUT;
    }
#else
    /* Bare-metal: polling flag done dari ISR */
    uint32_t t_wait = HAL_GetTick();
    while (!dht->done) {
        if ((HAL_GetTick() - t_wait) > 10) {
            HAL_TIM_IC_Stop_IT(dht->htim, dht->channel);
            return KAMARI_DHT_ERR_TIMEOUT;
        }
    }
#endif

    /* Stop capture */
    HAL_TIM_IC_Stop_IT(dht->htim, dht->channel);

    /* Pin kembali ke OUTPUT idle HIGH */
    DHT_SetPinOutput(dht);
    HAL_GPIO_WritePin(dht->port, dht->pin, GPIO_PIN_SET);

    /* ── PHASE 4: DECODE DATA ───────────────────────────────*/
    KamariDHT_Status_t status = DHT_Decode(dht, data);

    if (status == KAMARI_DHT_OK) {
        dht->last_data = *data;
        dht->last_read = HAL_GetTick();
    }

    return status;
}

KamariDHT_Status_t KamariDHT_GetLastData(KamariDHT_t *dht,
                                           KamariDHT_Data_t *data)
{
    if (!dht->initialized) return KAMARI_DHT_ERR_NOT_READY;
    if (dht->last_read == 0) return KAMARI_DHT_ERR_NOT_READY;
    *data = dht->last_data;
    return KAMARI_DHT_OK;
}

bool KamariDHT_IsReady(KamariDHT_t *dht) {
    return (dht != NULL && dht->initialized);
}

const char* KamariDHT_StatusStr(KamariDHT_Status_t status) {
    switch (status) {
        case KAMARI_DHT_OK:            return "OK";
        case KAMARI_DHT_ERR_TIMEOUT:   return "ERR: Timeout - cek wiring & pull-up";
        case KAMARI_DHT_ERR_CRC:       return "ERR: CRC gagal - data corrupt";
        case KAMARI_DHT_ERR_TOO_FAST:  return "ERR: Terlalu cepat - tunggu 2 detik";
        case KAMARI_DHT_ERR_NOT_READY: return "ERR: Belum di-init";
        case KAMARI_DHT_ERR_BUSY:      return "ERR: Sedang proses";
        default:                        return "ERR: Unknown";
    }
}

/* ----------------------------------------------------------
 * CAPTURE CALLBACK
 * Dipanggil dari HAL_TIM_IC_CaptureCallback di stm32f4xx_it.c
 *
 * Cara kerja:
 * Setiap rising edge pada pin DATA akan trigger ISR ini.
 * Kita catat nilai CNT saat rising edge → lebar pulsa HIGH
 * dihitung dari selisih dengan capture sebelumnya.
 *
 * Rising edge ke-N: t_now - t_prev = lebar LOW+HIGH sebelumnya
 * Lebar HIGH saja = t_now - t_falling (butuh 2 channel)
 *
 * Simplifikasi: gunakan selisih antar rising edge
 * Periode satu bit = 50µs LOW + (28 atau 70µs) HIGH
 * Jika selisih > (50 + THRESHOLD) → bit 1
 * Jika selisih < (50 + THRESHOLD) → bit 0
 * ---------------------------------------------------------- */
void KamariDHT_CaptureCallback(KamariDHT_t *dht,
                                 TIM_HandleTypeDef *htim)
{
    /* Pastikan callback dari timer yang benar */
    if (htim->Instance != dht->htim->Instance) return;
    if (dht->done) return;

    static uint32_t last_capture = 0;
    uint32_t current_capture = HAL_TIM_ReadCapturedValue(htim, dht->channel);

    /* Hitung selisih (handle overflow counter 16-bit) */
    uint32_t pulse_width;
    if (current_capture >= last_capture) {
        pulse_width = current_capture - last_capture;
    } else {
        pulse_width = (65535 - last_capture) + current_capture;
    }
    last_capture = current_capture;

    /* Skip capture pertama (response DHT22, bukan data bit) */
    if (dht->bit_count == 0 && pulse_width > 100) {
        /* Ini adalah response pulse ~160µs, skip */
        return;
    }

    /* Simpan lebar pulsa ke buffer */
    if (dht->bit_count < 40) {
        dht->capture_buf[dht->bit_count] = pulse_width;
        dht->bit_count++;
    }

    /* 40 bit selesai */
    if (dht->bit_count >= 40) {
        dht->done = true;

#ifdef KAMARI_DHT_USE_RTOS
        /* Release semaphore untuk bebaskan task yang menunggu */
        osSemaphoreRelease(dht->semaphore);
#endif
    }
}
