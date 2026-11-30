/**
 * @file axi_spi_receiver.h
 * @brief Driver receptor escravo para o nucleo Xilinx AXI Quad SPI v3.2.
 *
 * Implementa a recepcao em modo escravo (SPI Mode 0) a partir do injetor ESP32,
 * gerenciamento de esvaziamento das FIFOs, delimitacao de quadros e verificacao
 * CRC-16-CCITT conforme cora7z/app/hw/src/INTERFACES.md.
 */

#ifndef AXI_SPI_RECEIVER_H
#define AXI_SPI_RECEIVER_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "spi_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Endereco base padrao do AXI Quad SPI definido em INTERFACES.md */
#define AXI_SPI_DEFAULT_BASEADDR 0x41E00000U

/* ========================================================================= */
/* Deslocamentos de registradores AXI Quad SPI (Xilinx PG153 Tabela 2-4)     */
/* ========================================================================= */
#define SPI_REG_SRR              0x40U  /* Software Reset Register (escrever 0xA para reiniciar) */
#define SPI_REG_SPICR            0x60U  /* SPI Control Register */
#define SPI_REG_SPISR            0x64U  /* SPI Status Register */
#define SPI_REG_DTR              0x68U  /* Data Transmit Register */
#define SPI_REG_DRR              0x6CU  /* Data Receive Register */
#define SPI_REG_SPISSR           0x70U  /* Slave Select Register */
#define SPI_REG_TX_FIFO_OCY      0x74U  /* Ocupacao da FIFO de transmissao (TX) */
#define SPI_REG_RX_FIFO_OCY      0x78U  /* Ocupacao da FIFO de recepcao (RX) */
#define SPI_REG_DGIER            0x1CU  /* Device Global Interrupt Enable Register */
#define SPI_REG_IPISR            0x20U  /* IP Interrupt Status Register */
#define SPI_REG_IPIER            0x28U  /* IP Interrupt Enable Register */

/* ========================================================================= */
/* Definicoes de bits do registrador SPICR                                   */
/* ========================================================================= */
#define SPI_CR_LOOP_MASK         (1U << 0)  /* Loopback local */
#define SPI_CR_SPE_MASK          (1U << 1)  /* Habilitacao do sistema SPI */
#define SPI_CR_MASTER_MASK       (1U << 2)  /* 1=Mestre, 0=Escravo */
#define SPI_CR_CPOL_MASK         (1U << 3)  /* Polaridade do clock */
#define SPI_CR_CPHA_MASK         (1U << 4)  /* Fase do clock */
#define SPI_CR_TXFIFO_RST_MASK   (1U << 5)  /* Reinicio da FIFO TX */
#define SPI_CR_RXFIFO_RST_MASK   (1U << 6)  /* Reinicio da FIFO RX */
#define SPI_CR_MANUAL_SS_MASK    (1U << 7)  /* Selecao manual de escravo */
#define SPI_CR_MASTER_INHIBIT    (1U << 8)  /* Inibicao de transacao mestre */

/* ========================================================================= */
/* Definicoes de bits do registrador SPISR                                   */
/* ========================================================================= */
#define SPI_SR_RX_EMPTY_MASK     (1U << 0)  /* FIFO RX vazia */
#define SPI_SR_RX_FULL_MASK      (1U << 1)  /* FIFO RX cheia */
#define SPI_SR_TX_EMPTY_MASK     (1U << 2)  /* FIFO TX vazia */
#define SPI_SR_TX_FULL_MASK      (1U << 3)  /* FIFO TX cheia */
#define SPI_SR_MODF_MASK         (1U << 4)  /* Falha de modo (Mode Fault) */

/* ========================================================================= */
/* Constantes do protocolo de pacote SPI legado (INTERFACES.md Secao 1.3)    */
/* ========================================================================= */
#define SPI_PREAMBLE_BYTE0       0xAAU
#define SPI_PREAMBLE_BYTE1       0x55U

/* Tipos de carga util */
#define SPI_TYPE_REDUNDANT       0x01U  /* Padroes repetitivos (RLE/LZ4) */
#define SPI_TYPE_RANDOM          0x02U  /* Pseudoaleatorio de alta entropia */
#define SPI_TYPE_TELEMETRY       0x03U  /* Telemetria estruturada de sensores */

/* Flags de cabecalho */
#define SPI_FLAG_COMPRESS_EN     (1U << 0)  /* Bit 0: Habilita compressao */
#define SPI_FLAG_ENCRYPT_EN      (1U << 1)  /* Bit 1: Habilita cifragem */
#define SPI_FLAG_COMP_ALGO_SEL   (1U << 2)  /* Bit 2: 0=RLE, 1=LZ4 */
#define SPI_FLAG_CRYPTO_ALGO_SEL (1U << 3)  /* Bit 3: 0=AES-128-CTR, 1=ChaCha20 */

#define SPI_HEADER_SIZE          8U   /* Preambulo (2) + Tipo (1) + Flags (1) + Tamanho (4) */
#define SPI_TRAILER_SIZE         2U   /* CRC-16 (2) */

typedef struct {
    uint8_t  payload_type;
    uint8_t  flags;
    uint32_t payload_len;
} spi_header_t;

typedef struct {
    spi_header_t header;
    uint8_t      *payload;
    uint16_t     crc16_computed;
    uint16_t     crc16_received;
    bool         crc_valid;
} spi_frame_t;

/**
 * @brief Contadores de estatisticas do enlace de telemetria.
 */
typedef struct {
    uint32_t total_packets_received;
    uint32_t valid_packets;
    uint32_t crc_mismatches;
    uint32_t frame_errors;
    uint32_t len_errors;
    uint32_t timeouts;
} axi_spi_metrics_t;

/* ========================================================================= */
/* Prototipos das funcoes do driver                                          */
/* ========================================================================= */

/**
 * @brief Reinicia a FIFO de transmissao (TX) do controlador SPI.
 * @param base_addr Endereco base do nucleo AXI Quad SPI.
 */
void axi_spi_reset_tx_fifo(uintptr_t base_addr);

/**
 * @brief Reinicia a FIFO de recepcao (RX) do controlador SPI.
 * @param base_addr Endereco base do nucleo AXI Quad SPI.
 */
void axi_spi_reset_rx_fifo(uintptr_t base_addr);

/**
 * @brief Le e valida um quadro empacotado TelemetryFrame (ate 1035 bytes) da FIFO RX SPI.
 *
 * Alinha no preambulo (0xA5), le o cabecalho e a carga util, verifica o delimitador
 * EOF (0x5A) e confere a soma CRC-16-CCITT sobre cabecalho e carga util.
 *
 * @param base_addr Endereco base do nucleo AXI Quad SPI.
 * @param[out] frame_out Ponteiro para o buffer de destino TelemetryFrame.
 * @param max_poll_cycles Limite de iteracoes de polling entre bytes antes do timeout.
 * @return 0 em sucesso com CRC valido,
 *        -1 em timeout ou quadro incompleto,
 *        -2 em erro de delimitador EOF,
 *        -3 em divergencia de CRC-16,
 *        -4 em payload_len acima de SPI_MAX_PAYLOAD_LEN.
 */
int axi_spi_read_frame(uintptr_t base_addr,
                       TelemetryFrame *frame_out,
                       uint32_t max_poll_cycles);

/**
 * @brief Monta e carrega um quadro de confirmacao ACK (0x81) na FIFO TX do AXI Quad SPI.
 *
 * Descarta bytes residuais da FIFO TX e grava os 15 bytes do pacote ACK
 * (com seq_id espelhado, codigo de status e CRC-16-CCITT valido) para envio
 * ao mestre ESP32 na transacao SPI seguinte.
 *
 * @param base_addr Endereco base do nucleo AXI Quad SPI.
 * @param seq_id ID de sequencia do quadro confirmado.
 * @param status_code 0 para sucesso (OK), valor diferente de zero para erro.
 * @return 0 em sucesso, -1 se ocorrer estouro da FIFO TX.
 */
int axi_spi_stage_ack(uintptr_t base_addr,
                      uint16_t seq_id,
                      uint8_t status_code);

/**
 * @brief Inicializa o IP AXI Quad SPI em modo escravo Mode 0 (CPOL=0, CPHA=0).
 * @param base_addr Endereco base do nucleo AXI Quad SPI.
 * @return 0 em sucesso, negativo em erro.
 */
int axi_spi_init(uintptr_t base_addr);

/**
 * @brief Consulta quantos bytes nao lidos estao disponiveis na FIFO RX SPI.
 * @param base_addr Endereco base do AXI Quad SPI.
 * @return Quantidade de bytes pendentes na FIFO RX.
 */
uint32_t axi_spi_rx_count(uintptr_t base_addr);

/**
 * @brief Le um unico byte da FIFO RX SPI.
 * @param base_addr Endereco base do AXI Quad SPI.
 * @param[out] byte_out Ponteiro de destino para o byte lido.
 * @return 0 em sucesso, -1 se a FIFO estiver vazia.
 */
int axi_spi_read_byte(uintptr_t base_addr, uint8_t *byte_out);

/**
 * @brief Grava um unico byte na FIFO TX SPI (resposta ou loopback).
 * @param base_addr Endereco base do AXI Quad SPI.
 * @param byte_in Byte a transmitir.
 * @return 0 em sucesso, -1 se a FIFO TX estiver cheia.
 */
int axi_spi_write_byte(uintptr_t base_addr, uint8_t byte_in);

/**
 * @brief Calcula a soma de verificacao CRC-16-CCITT sobre um buffer.
 *
 * Polinomio: 0x1021 (x^16 + x^12 + x^5 + 1), valor inicial tipico: 0xFFFF.
 *
 * @param data Buffer de bytes de entrada.
 * @param len Tamanho do buffer em bytes.
 * @param init_crc Acumulador inicial de CRC (tipicamente 0xFFFF).
 * @return Soma CRC-16 calculada.
 */
uint16_t axi_spi_crc16(const uint8_t *data, size_t len, uint16_t init_crc);

/**
 * @brief Analisa e valida um buffer bruto com pacote SPI serializado (formato legado 0xAA 0x55).
 *
 * Valida o preambulo (0xAA, 0x55), extrai campos do cabecalho, verifica limites
 * de capacidade e calcula a soma CRC-16-CCITT.
 *
 * @param raw_buf Buffer bruto com o pacote serializado.
 * @param raw_len Quantidade total de bytes em raw_buf.
 * @param[out] payload_out Buffer de destino para a carga util extraida.
 * @param max_payload_len Capacidade do buffer payload_out.
 * @param[out] frame_out Ponteiro para a estrutura de resultado do quadro.
 * @return 0 em sucesso com CRC valido,
 *        -1 se o tamanho da carga util exceder max_payload_len,
 *        -2 se o preambulo for invalido,
 *        -3 se a verificacao CRC falhar,
 *        -4 se o buffer for menor que o cabecalho minimo.
 */
int axi_spi_parse_packet(const uint8_t *raw_buf,
                         size_t raw_len,
                         uint8_t *payload_out,
                         size_t max_payload_len,
                         spi_frame_t *frame_out);

/**
 * @brief Drena um quadro SPI completo (formato legado 0xAA 0x55) da FIFO AXI Quad SPI.
 *
 * Faz polling da FIFO de hardware com timeout, sincroniza no preambulo, extrai
 * o tamanho e a carga util e executa validacao CRC-16.
 *
 * @param base_addr Endereco base do AXI Quad SPI.
 * @param[out] payload_buf Buffer de destino para a carga util.
 * @param max_payload_len Capacidade do buffer de destino.
 * @param[out] frame_out Metadados estruturados do pacote.
 * @param max_poll_cycles Limite do contador de polling para timeout.
 * @return 0 em sucesso com CRC verificado, negativo em erro ou timeout.
 */
int axi_spi_drain_frame(uintptr_t base_addr,
                        uint8_t *payload_buf,
                        size_t max_payload_len,
                        spi_frame_t *frame_out,
                        uint32_t max_poll_cycles);

#ifdef __cplusplus
}
#endif

#endif /* AXI_SPI_RECEIVER_H */
