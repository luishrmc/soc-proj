/**
 * @file spi_frame.h
 * @brief Contrato binario de quadro para o enlace SPI entre ESP32 (mestre) e Cora Z7 (escravo).
 *
 * Define o formato empacotado dos quadros binarios e o calculo de verificacao
 * CRC-16-CCITT compartilhado pelos firmwares do ESP32 e do Zynq-7010.
 */

#ifndef SPI_FRAME_H
#define SPI_FRAME_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Macros de conversao de endianness para serializacao em rede e bare-metal */
#ifndef htons
#define htons(x) ((uint16_t)((((uint16_t)(x) & 0x00FFU) << 8) | (((uint16_t)(x) & 0xFF00U) >> 8)))
#endif
#ifndef ntohs
#define ntohs(x) htons(x)
#endif
#ifndef htonl
#define htonl(x) ((uint32_t)((((uint32_t)(x) & 0x000000FFU) << 24) | \
                             (((uint32_t)(x) & 0x0000FF00U) << 8)  | \
                             (((uint32_t)(x) & 0x00FF0000U) >> 8)  | \
                             (((uint32_t)(x) & 0xFF000000U) >> 24)))
#endif
#ifndef ntohl
#define ntohl(x) htonl(x)
#endif

/* Delimitadores fixos de inicio e fim de quadro */
#define SPI_FRAME_PREAMBLE       0xA5U
#define SPI_FRAME_EOF_DELIM      0x5AU

/* Tipos de pacote */
#define SPI_PKT_TYPE_LOOPBACK    0x01U  /* Requisicao de eco (loopback) */
#define SPI_PKT_TYPE_TELEMETRY   0x02U  /* Requisicao de ingestao de telemetria */
#define SPI_PKT_TYPE_ACK         0x81U  /* Resposta imediata de confirmacao (ACK) */

/* Tamanhos maximo e de bring-up da carga util (payload) */
#define SPI_MAX_PAYLOAD_LEN      1024U
#define SPI_BRINGUP_PAYLOAD_LEN  64U

/**
 * @brief Estrutura empacotada do quadro de telemetria e comando (ate 1024 B de carga util, 1035 B no fio).
 *
 * Disposicao no fio e na memoria:
 *   [0]          Preambulo (0xA5)
 *   [1]          Tipo de pacote (0x01: Eco, 0x02: Telemetria, 0x81: ACK)
 *   [2..3]       ID de sequencia (Big-Endian)
 *   [4..5]       Tamanho da carga util em bytes (Big-Endian)
 *   [6..7]       Preenchimento de alinhamento em 32 bits (reserved_align, 0x0000)
 *   [8..8+N-1]   Dados da carga util (N = payload_len <= 1024, alinhado em 32 bits)
 *   [1032..1033] CRC-16-CCITT (Big-Endian)
 *   [1034]       Delimitador fixo de fim de quadro (0x5A)
 */
typedef struct __attribute__((packed)) {
    uint8_t  preamble;                         /* [0]    Byte fixo de preambulo (0xA5) */
    uint8_t  pkt_type;                         /* [1]    0x01: Eco, 0x02: Telemetria, 0x81: ACK */
    uint16_t seq_id;                           /* [2..3] Contador de sequencia do pacote (Big-Endian) */
    uint16_t payload_len;                      /* [4..5] Tamanho da carga util em bytes (Big-Endian) */
    uint16_t reserved_align;                   /* [6..7] Preenchimento de alinhamento em 32 bits (0x0000) */
    uint8_t  payload[SPI_MAX_PAYLOAD_LEN];     /* [8..1031] Buffer da carga util (alinhado em 32 bits) */
    uint16_t crc16;                            /* [1032..1033] CRC-16-CCITT (Big-Endian) */
    uint8_t  eof_delim;                        /* [1034] Delimitador fixo de fim de quadro (0x5A) */
} TelemetryFrame;

#define TELEMETRY_FRAME_TOTAL_SIZE   sizeof(TelemetryFrame)
#define TELEMETRY_FRAME_HEADER_SIZE  8U
#define TELEMETRY_FRAME_TRAILER_SIZE 3U
#define TELEMETRY_FRAME_CRC_OFFSET   offsetof(TelemetryFrame, crc16)

/**
 * @brief Estrutura fixa de quadro de telemetria para bring-up (75 bytes no total).
 */
typedef struct __attribute__((packed)) {
    uint8_t  preamble;                         /* [0]    Byte fixo de preambulo (0xA5) */
    uint8_t  pkt_type;                         /* [1]    0x01: Eco, 0x02: Telemetria, 0x81: ACK */
    uint16_t seq_id;                           /* [2..3] Contador de sequencia do pacote (Big-Endian) */
    uint16_t payload_len;                      /* [4..5] Tamanho da carga util em bytes (Big-Endian) */
    uint16_t reserved_align;                   /* [6..7] Preenchimento de alinhamento em 32 bits (0x0000) */
    uint8_t  payload[SPI_BRINGUP_PAYLOAD_LEN]; /* [8..71] Padrao incremental de teste */
    uint16_t crc16;                            /* [72..73] CRC-16-CCITT sobre [0..71] (Big-Endian) */
    uint8_t  eof_delim;                        /* [74]   Delimitador fixo de fim de quadro (0x5A) */
} TelemetryFrameBringup;

#define TELEMETRY_BRINGUP_FRAME_SIZE sizeof(TelemetryFrameBringup)
#define TELEMETRY_BRINGUP_CRC_OFFSET offsetof(TelemetryFrameBringup, crc16)

/**
 * @brief Calcula CRC-16-CCITT padrao (polinomio 0x1021, valor inicial 0xFFFF).
 *        Calculo exato validado com o vetor de teste CCITT ("123456789" -> 0x29B1).
 *
 * @param data Ponteiro para o buffer de entrada.
 * @param len  Tamanho do buffer em bytes.
 * @return uint16_t Soma de verificacao CRC de 16 bits.
 */
static inline uint16_t compute_crc16_ccitt(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int b = 0; b < 8; b++) {
            if (crc & 0x8000U) {
                crc = (crc << 1) ^ 0x1021U;
            } else {
                crc = crc << 1;
            }
        }
    }
    return crc;
}

#ifdef __cplusplus
}
#endif

#endif /* SPI_FRAME_H */
