/**
 * @file spi_injector_master.h
 * @brief Driver SPI Master (VSPI Mode 0) para injecao de telemetria sintetica
 *        do ESP32 para a placa Digilent Cora Z7-10 (Zynq-7010).
 *
 * Implementa a configuracao do barramento SPI3_HOST (CPOL=0, CPHA=0) com DMA,
 * montagem de quadros de 1035 B com CRC-16-CCITT e validacao de resposta ACK (0x81).
 */

#ifndef SPI_INJECTOR_MASTER_H
#define SPI_INJECTOR_MASTER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "spi_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================= */
/* Mapeamento padrao de pinos (ESP32 VSPI -> Header J7 da Cora Z7)          */
/* ========================================================================= */
/* Pinos FPGA Cora Z7: SCLK=H15 (J7.3), MOSI=T12 (J7.4), MISO=W15 (J7.1), CS_N=F16 (J7.5) */
#define SPI_INJECTOR_DEFAULT_SCLK_PIN  18  /* VSPI SCK  -> Cora Z7 H15 (J7.3) */
#define SPI_INJECTOR_DEFAULT_MOSI_PIN  23  /* VSPI MOSI -> Cora Z7 T12 (J7.4) */
#define SPI_INJECTOR_DEFAULT_MISO_PIN  19  /* VSPI MISO -> Cora Z7 W15 (J7.1) */
#define SPI_INJECTOR_DEFAULT_CS_PIN    5   /* VSPI CS0  -> Cora Z7 F16 (J7.5) */

/* Frequencias padrao de barramento para bring-up e operacao */
#define SPI_SPEED_1MHZ                 1000000   /* 1,0 MHz: frequencia conservadora de bring-up */
#define SPI_SPEED_2MHZ                 2000000   /* 2,0 MHz: frequencia padrao de operacao */
#define SPI_SPEED_10MHZ                10000000  /* 10,0 MHz: frequencia intermediaria */
#define SPI_SPEED_25MHZ                25000000  /* 25,0 MHz: frequencia maxima do barramento */

/* ========================================================================= */
/* API Publica                                                               */
/* ========================================================================= */

/**
 * @brief Inicializa o controlador SPI Master (SPI3_HOST) em Mode 0 com DMA.
 *
 * @param sclk_pin Numero do GPIO para SCLK
 * @param mosi_pin Numero do GPIO para MOSI
 * @param miso_pin Numero do GPIO para MISO
 * @param cs_pin Numero do GPIO para CS (ativo em nivel baixo)
 * @param clock_speed_hz Frequencia do clock SPI em Hz (ex.: 2000000)
 * @return esp_err_t ESP_OK em sucesso, ou codigo de erro ESP-IDF
 */
esp_err_t spi_injector_init(int sclk_pin, int mosi_pin, int miso_pin, int cs_pin, int clock_speed_hz);

/**
 * @brief Monta um TelemetryFrame completo com cabecalho, payload e CRC-16-CCITT.
 *
 * @param frame Ponteiro para a struct de destino
 * @param pkt_type Tipo do pacote (0x01: Eco, 0x02: Telemetria)
 * @param seq_id Contador monotonico de sequencia
 * @param payload Buffer de payload (se NULL, gera padrao incremental 0x00..0xFF)
 * @param len Comprimento em bytes (limitado a SPI_MAX_PAYLOAD_LEN = 1024 B)
 */
void spi_injector_build_frame(TelemetryFrame *frame, uint8_t pkt_type, uint16_t seq_id, const uint8_t *payload, uint16_t len);

/**
 * @brief Executa transferencia sincrona de um TelemetryFrame e le o ACK (0x81).
 *
 * Envia tx_frame via DMA em VSPI Mode 0, aguarda 1000 us para o PS da Cora Z7
 * drenar a FIFO e preparar o DTR, e executa uma segunda transacao de 20 B
 * para capturar o quadro ACK em rx_ack_frame.
 *
 * @param tx_frame Ponteiro para o quadro de saida
 * @param rx_ack_frame Ponteiro para o buffer de resposta ACK (pode ser NULL)
 * @return esp_err_t ESP_OK em sucesso no barramento, ou codigo de erro ESP-IDF
 */
esp_err_t spi_injector_transfer_frame(const TelemetryFrame *tx_frame, TelemetryFrame *rx_ack_frame);

/**
 * @brief Valida o quadro ACK (0x81) recebido do slave Cora Z7.
 *
 * @param ack_frame Ponteiro para o quadro recebido
 * @param expected_seq_id Sequence ID esperado correspondente ao quadro enviado
 * @return bool true se preambulo, pkt_type (0x81), seq_id, EOF (0x5A) e CRC-16 forem validos
 */
bool spi_injector_validate_ack(const TelemetryFrame *ack_frame, uint16_t expected_seq_id);

/**
 * @brief Desinicializa o barramento SPI e libera o dispositivo e recursos de DMA.
 */
void spi_injector_deinit(void);

#ifdef __cplusplus
}
#endif

#endif /* SPI_INJECTOR_MASTER_H */
