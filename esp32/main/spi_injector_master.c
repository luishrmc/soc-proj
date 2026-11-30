/**
 * @file spi_injector_master.c
 * @brief Driver SPI Master (VSPI Mode 0) para injecao de quadros de telemetria
 *        de 1035 bytes do ESP32 para a Cora Z7-10 com leitura de ACK (0x81).
 */

#include "spi_injector_master.h"
#include <string.h>
#include <arpa/inet.h>
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"

static const char *TAG = "SPI_MASTER";

static spi_device_handle_t s_spi_dev = NULL;
static bool s_is_initialized = false;

/* Buffers estaticos pre-alocados em memoria apta para DMA */
static DMA_ATTR uint8_t s_dma_tx_buf[sizeof(TelemetryFrame) + 32];
static DMA_ATTR uint8_t s_dma_rx_buf[sizeof(TelemetryFrame) + 32];

esp_err_t spi_injector_init(int sclk_pin, int mosi_pin, int miso_pin, int cs_pin, int clock_speed_hz) {
    if (s_is_initialized) {
        ESP_LOGW(TAG, "SPI injector is already initialized.");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing SPI Master (SCLK=%d, MOSI=%d, MISO=%d, CS=%d, Freq=%d Hz)...",
             sclk_pin, mosi_pin, miso_pin, cs_pin, clock_speed_hz);

    spi_bus_config_t buscfg = {
        .miso_io_num = miso_pin,
        .mosi_io_num = mosi_pin,
        .sclk_io_num = sclk_pin,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(TelemetryFrame) + 64,
    };

    esp_err_t ret = spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Pull-up interno no CS para manter nivel alto (inativo) antes da transacao */
    gpio_set_pull_mode((gpio_num_t)cs_pin, GPIO_PULLUP_ONLY);

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = clock_speed_hz,
        .mode = 0,                  /* VSPI Mode 0: CPOL=0, CPHA=0 (MSB primeiro) */
        .spics_io_num = cs_pin,     /* Controle de CS por hardware */
        .queue_size = 4,
        .flags = 0,                 /* Transferencia full-duplex simultanea TX/RX */
        .cs_ena_pretrans = 2,       /* CS ativo 2 ciclos de clock SPI antes do SCK */
        .cs_ena_posttrans = 2,      /* CS ativo 2 ciclos de clock SPI apos o SCK */
    };

    ret = spi_bus_add_device(SPI3_HOST, &devcfg, &s_spi_dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_add_device failed: %s", esp_err_to_name(ret));
        spi_bus_free(SPI3_HOST);
        return ret;
    }

    s_is_initialized = true;
    ESP_LOGI(TAG, "SPI Master initialized successfully.");
    return ESP_OK;
}

void spi_injector_build_frame(TelemetryFrame *frame, uint8_t pkt_type, uint16_t seq_id, const uint8_t *payload, uint16_t len) {
    if (frame == NULL) return;

    if (len > SPI_MAX_PAYLOAD_LEN) {
        len = SPI_MAX_PAYLOAD_LEN;
    }

    uint8_t *raw = (uint8_t *)frame;

    /* Cabecalho de 8 bytes */
    frame->preamble = SPI_FRAME_PREAMBLE;
    frame->pkt_type = pkt_type;
    frame->seq_id = htons(seq_id);
    frame->payload_len = htons(len);
    frame->reserved_align = 0;

    /* Payload nos bytes 8 .. 8+len-1 (1024 B no contrato ADR-020) */
    if (payload != NULL) {
        memcpy(frame->payload, payload, len);
    } else {
        /* Padrao incremental deterministico: 0x00, 0x01, ..., 0xFF */
        for (uint16_t i = 0; i < len; i++) {
            frame->payload[i] = (uint8_t)(i & 0xFFU);
        }
    }

    /* Calcula CRC-16-CCITT sobre cabecalho (8 B) + payload (len B) */
    uint16_t crc = compute_crc16_ccitt((const uint8_t *)frame, 8U + (size_t)len);

    /* Grava CRC-16 em Big-Endian no deslocamento 8 + len */
    raw[8U + (size_t)len] = (uint8_t)((crc >> 8) & 0xFFU);
    raw[8U + (size_t)len + 1U] = (uint8_t)(crc & 0xFFU);

    /* Grava delimitador EOF (0x5A) no deslocamento 8 + len + 2 */
    raw[8U + (size_t)len + 2U] = SPI_FRAME_EOF_DELIM;

    /* Sincroniza campos da struct para inspecao e log */
    frame->crc16 = htons(crc);
    frame->eof_delim = SPI_FRAME_EOF_DELIM;
}

static bool find_ack_frame_offset(const uint8_t *buf, size_t buf_len, size_t *out_offset, uint16_t *out_plen) {
    for (size_t offset = 0; offset <= 4U; offset++) {
        if (offset + 6U > buf_len) {
            break;
        }
        if (buf[offset] == SPI_FRAME_PREAMBLE && buf[offset + 1U] == SPI_PKT_TYPE_ACK) {
            uint16_t plen = (uint16_t)(((uint16_t)buf[offset + 4U] << 8) | buf[offset + 5U]);
            if (plen <= SPI_MAX_PAYLOAD_LEN && (offset + 8U + (size_t)plen + 2U) < buf_len) {
                *out_offset = offset;
                *out_plen = plen;
                return true;
            }
        }
    }
    return false;
}

esp_err_t spi_injector_transfer_frame(const TelemetryFrame *tx_frame, TelemetryFrame *rx_ack_frame) {
    if (!s_is_initialized || s_spi_dev == NULL) {
        ESP_LOGE(TAG, "SPI injector not initialized.");
        return ESP_ERR_INVALID_STATE;
    }
    if (tx_frame == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t tx_bytes = 8U + (size_t)ntohs(tx_frame->payload_len) + 3U;
    if (tx_bytes > sizeof(s_dma_tx_buf)) {
        return ESP_ERR_INVALID_SIZE;
    }

    memcpy(s_dma_tx_buf, tx_frame, tx_bytes);
    memset(s_dma_rx_buf, 0, tx_bytes);

    spi_transaction_t trans = {
        .length = tx_bytes * 8, /* Comprimento da transacao em bits (1035 * 8 = 8280 bits) */
        .tx_buffer = s_dma_tx_buf,
        .rx_buffer = s_dma_rx_buf,
    };

    esp_err_t ret = spi_device_transmit(s_spi_dev, &trans);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_device_transmit failed: %s", esp_err_to_name(ret));
        return ret;
    }

    if (rx_ack_frame != NULL) {
        /* Aguarda 1000 us para o PS da Cora Z7 drenar a FIFO, validar o CRC e carregar o ACK no DTR */
        esp_rom_delay_us(1000);

        /* Tamanho esperado do ACK (0x81): 15 B (8 B cabecalho + 4 B payload + 2 B CRC + 1 B EOF) + 5 B margem */
        size_t ack_bytes = 20U;
        memset(s_dma_tx_buf, 0, ack_bytes);
        memset(s_dma_rx_buf, 0, sizeof(TelemetryFrame));

        spi_transaction_t ack_trans = {
            .length = ack_bytes * 8, /* 20 * 8 = 160 bits para leitura do ACK */
            .tx_buffer = s_dma_tx_buf,
            .rx_buffer = s_dma_rx_buf,
        };

        ret = spi_device_transmit(s_spi_dev, &ack_trans);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "spi_device_transmit (ack read) failed: %s", esp_err_to_name(ret));
            return ret;
        }

        memcpy(rx_ack_frame, s_dma_rx_buf, sizeof(TelemetryFrame));

        /* Quando o ACK dinamico e localizado, sincroniza crc16 e eof_delim na struct */
        size_t offset = 0;
        uint16_t plen = 0;
        if (find_ack_frame_offset(s_dma_rx_buf, sizeof(TelemetryFrame), &offset, &plen)) {
            size_t crc_off = offset + 8U + (size_t)plen;
            memcpy(&rx_ack_frame->crc16, &s_dma_rx_buf[crc_off], 2);
            rx_ack_frame->eof_delim = s_dma_rx_buf[crc_off + 2U];
        }
    }

    return ESP_OK;
}

bool spi_injector_validate_ack(const TelemetryFrame *ack_frame, uint16_t expected_seq_id) {
    if (ack_frame == NULL) return false;

    const uint8_t *buf = (const uint8_t *)ack_frame;

    /* Varre ate os 4 primeiros bytes pelo preambulo 0xA5 + 0x81 caso haja deslocamento de clock */
    size_t offset = 0;
    uint16_t plen = 0;
    if (find_ack_frame_offset(buf, sizeof(TelemetryFrame), &offset, &plen)) {
        const uint8_t *raw = &buf[offset];
        uint16_t rx_seq = (uint16_t)(((uint16_t)raw[2] << 8) | raw[3]);
        if (rx_seq != expected_seq_id) {
            return false;
        }
        size_t crc_off = 8U + (size_t)plen;
        size_t eof_off = crc_off + 2U;
        if (raw[eof_off] == SPI_FRAME_EOF_DELIM) {
            uint16_t expected_crc = (uint16_t)(((uint16_t)raw[crc_off] << 8) | raw[crc_off + 1U]);
            uint16_t computed_crc = compute_crc16_ccitt(raw, crc_off);
            if (expected_crc == computed_crc) {
                return true;
            }
        }
    }

    /* Verificacao alternativa para quadro de capacidade fixa */
    if (ack_frame->eof_delim == SPI_FRAME_EOF_DELIM &&
        ack_frame->preamble == SPI_FRAME_PREAMBLE &&
        ack_frame->pkt_type == SPI_PKT_TYPE_ACK &&
        ntohs(ack_frame->seq_id) == expected_seq_id) {
        uint16_t expected_crc = ntohs(ack_frame->crc16);
        uint16_t computed_crc = compute_crc16_ccitt((const uint8_t *)ack_frame, TELEMETRY_FRAME_CRC_OFFSET);
        return (expected_crc == computed_crc);
    }

    return false;
}

void spi_injector_deinit(void) {
    if (s_is_initialized) {
        if (s_spi_dev != NULL) {
            spi_bus_remove_device(s_spi_dev);
            s_spi_dev = NULL;
        }
        spi_bus_free(SPI3_HOST);
        s_is_initialized = false;
        ESP_LOGI(TAG, "SPI injector de-initialized.");
    }
}
