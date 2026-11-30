/**
 * @file spi_frame.h
 * @brief Contrato binario de quadro SPI entre ESP32 (Master) e Cora Z7 (Slave).
 *
 * Define o layout empacotado de 1035 bytes (cabecalho de 8 B, payload de 1024 B,
 * CRC-16-CCITT de 2 B e delimitador EOF de 1 B) e a verificacao de integridade
 * compartilhada entre os dois firmwares no barramento VSPI Mode 0.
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

/* Tipos de pacote do protocolo SPI */
#define SPI_PKT_TYPE_LOOPBACK    0x01U  /* Requisicao de eco / loopback */
#define SPI_PKT_TYPE_TELEMETRY   0x02U  /* Quadro de telemetria (ADR-020, 1024 B) */
#define SPI_PKT_TYPE_ACK         0x81U  /* Confirmacao imediata (ACK) do slave */

/* Tamanhos maximo (ADR-020) e de bring-up do payload */
#define SPI_MAX_PAYLOAD_LEN      1024U
#define SPI_BRINGUP_PAYLOAD_LEN  64U

/**
 * @brief Layout empacotado do quadro SPI (payload de ate 1024 B, 1035 B no fio).
 *
 * Disposicao em memoria e no barramento VSPI Mode 0:
 *   [0]          Preambulo (0xA5)
 *   [1]          Tipo de pacote (0x01: Eco, 0x02: Telemetria, 0x81: ACK)
 *   [2..3]       Sequence ID (Big-Endian)
 *   [4..5]       Tamanho do payload em bytes (Big-Endian, 0x0400 para 1024 B)
 *   [6..7]       Padding de alinhamento em 32 bits (reserved_align, 0x0000)
 *   [8..1031]    Dados do payload (N = payload_len <= 1024, alinhado em 32 bits)
 *   [1032..1033] CRC-16-CCITT sobre [0..1031] (Big-Endian)
 *   [1034]       Delimitador fixo de fim de quadro EOF (0x5A)
 */
typedef struct __attribute__((packed)) {
    uint8_t  preamble;                         /* [0]    Byte fixo de inicio (0xA5) */
    uint8_t  pkt_type;                         /* [1]    0x01: Eco, 0x02: Telemetria, 0x81: ACK */
    uint16_t seq_id;                           /* [2..3] Contador monotonico de sequencia (Big-Endian) */
    uint16_t payload_len;                      /* [4..5] Tamanho do payload em bytes (Big-Endian) */
    uint16_t reserved_align;                   /* [6..7] Padding de alinhamento em 32 bits (0x0000) */
    uint8_t  payload[SPI_MAX_PAYLOAD_LEN];     /* [8..1031] Buffer de payload (alinhado em 32 bits) */
    uint16_t crc16;                            /* [1032..1033] CRC-16-CCITT (Big-Endian) */
    uint8_t  eof_delim;                        /* [1034] Delimitador fixo de fim de quadro (0x5A) */
} TelemetryFrame;

#define TELEMETRY_FRAME_TOTAL_SIZE   sizeof(TelemetryFrame)
#define TELEMETRY_FRAME_HEADER_SIZE  8U
#define TELEMETRY_FRAME_TRAILER_SIZE 3U
#define TELEMETRY_FRAME_CRC_OFFSET   offsetof(TelemetryFrame, crc16)

/**
 * @brief Layout fixo de quadro para bring-up inicial (75 bytes totais).
 */
typedef struct __attribute__((packed)) {
    uint8_t  preamble;                         /* [0]    Byte fixo de inicio (0xA5) */
    uint8_t  pkt_type;                         /* [1]    0x01: Eco, 0x02: Telemetria, 0x81: ACK */
    uint16_t seq_id;                           /* [2..3] Contador de sequencia (Big-Endian) */
    uint16_t payload_len;                      /* [4..5] Tamanho do payload em bytes (Big-Endian) */
    uint16_t reserved_align;                   /* [6..7] Padding de alinhamento em 32 bits (0x0000) */
    uint8_t  payload[SPI_BRINGUP_PAYLOAD_LEN]; /* [8..71] Padrao incremental de teste */
    uint16_t crc16;                            /* [72..73] CRC-16-CCITT sobre [0..71] (Big-Endian) */
    uint8_t  eof_delim;                        /* [74]   Delimitador fixo de fim de quadro (0x5A) */
} TelemetryFrameBringup;

#define TELEMETRY_BRINGUP_FRAME_SIZE sizeof(TelemetryFrameBringup)
#define TELEMETRY_BRINGUP_CRC_OFFSET offsetof(TelemetryFrameBringup, crc16)

/**
 * @brief Calcula CRC-16-CCITT padrao (polinomio 0x1021, valor inicial 0xFFFF).
 *        Calculo exato validado com o vetor CCITT ("123456789" -> 0x29B1).
 *
 * @param data Ponteiro para o buffer de entrada
 * @param len  Comprimento em bytes
 * @return uint16_t Checksum CRC-16 calculado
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
