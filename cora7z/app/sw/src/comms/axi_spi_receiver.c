/**
 * @file axi_spi_receiver.c
 * @brief Implementacao do driver receptor escravo para o nucleo AXI Quad SPI v3.2.
 */

#include "comms/axi_spi_receiver.h"
#include "utils/axi_io.h"
#include <string.h>

void axi_spi_reset_tx_fifo(uintptr_t base_addr) {
    uint32_t cr = AXI_IO_READ32(base_addr + SPI_REG_SPICR);
    AXI_IO_WRITE32(base_addr + SPI_REG_SPICR, cr | SPI_CR_TXFIFO_RST_MASK);
    AXI_IO_WRITE32(base_addr + SPI_REG_SPICR, cr);
}

void axi_spi_reset_rx_fifo(uintptr_t base_addr) {
    uint32_t cr = AXI_IO_READ32(base_addr + SPI_REG_SPICR);
    AXI_IO_WRITE32(base_addr + SPI_REG_SPICR, cr | SPI_CR_RXFIFO_RST_MASK);
    AXI_IO_WRITE32(base_addr + SPI_REG_SPICR, cr);
}

int axi_spi_read_frame(uintptr_t base_addr,
                       TelemetryFrame *frame_out,
                       uint32_t max_poll_cycles) {
    if (frame_out == NULL) {
        return -1;
    }

    uint8_t *raw_buf = (uint8_t *)frame_out;
    uint32_t cycles = 0;
    size_t rx_idx = 0;
    bool found_preamble = false;
    uint16_t payload_len = 0;

    while (cycles < max_poll_cycles) {
        uint8_t b = 0;
        if (axi_spi_read_byte(base_addr, &b) == 0) {
            cycles = 0; /* Zera o contador a cada byte valido para aplicar timeout entre bytes */
            if (!found_preamble) {
                if (b == SPI_FRAME_PREAMBLE) {
                    raw_buf[0] = b;
                    rx_idx = 1;
                    found_preamble = true;
                }
            } else if (rx_idx < TELEMETRY_FRAME_HEADER_SIZE) {
                raw_buf[rx_idx++] = b;
                if (rx_idx == TELEMETRY_FRAME_HEADER_SIZE) {
                    /* Cabecalho completo (8 bytes: preambulo, pkt_type, seq_id, payload_len, reserved_align) */
                    payload_len = ntohs(frame_out->payload_len);
                    if (payload_len > SPI_MAX_PAYLOAD_LEN) {
                        return -4; /* Erro de comprimento: excede a capacidade maxima da carga util */
                    }
                }
            } else if (rx_idx < (TELEMETRY_FRAME_HEADER_SIZE + (size_t)payload_len)) {
                /* Grava os bytes da carga util diretamente em frame_out->payload */
                frame_out->payload[rx_idx - TELEMETRY_FRAME_HEADER_SIZE] = b;
                rx_idx++;
            } else if (rx_idx == (TELEMETRY_FRAME_HEADER_SIZE + (size_t)payload_len)) {
                /* Byte mais significativo (MSB) do CRC-16 */
                frame_out->crc16 = (uint16_t)((uint16_t)b << 8);
                rx_idx++;
            } else if (rx_idx == (TELEMETRY_FRAME_HEADER_SIZE + (size_t)payload_len + 1U)) {
                /* Byte menos significativo (LSB) do CRC-16 */
                frame_out->crc16 |= (uint16_t)b;
                rx_idx++;
            } else if (rx_idx == (TELEMETRY_FRAME_HEADER_SIZE + (size_t)payload_len + 2U)) {
                /* Delimitador de fim de quadro (EOF) */
                frame_out->eof_delim = b;
                rx_idx++;

                /* Confere delimitador EOF */
                if (frame_out->eof_delim != SPI_FRAME_EOF_DELIM) {
                    return -2; /* Erro de enquadramento ou delimitador EOF */
                }

                /* Verifica CRC-16-CCITT calculado sobre cabecalho (8 B) + carga util (payload_len B) */
                uint16_t expected_crc = frame_out->crc16;
                uint16_t computed_crc = compute_crc16_ccitt(raw_buf, TELEMETRY_FRAME_HEADER_SIZE + (size_t)payload_len);
                if (expected_crc != computed_crc) {
                    return -3; /* Divergencia na soma de verificacao */
                }

                return 0; /* Quadro valido */
            }
        } else {
            cycles++;
        }
    }

    return -1; /* Timeout na espera de bytes */
}

int axi_spi_stage_ack(uintptr_t base_addr,
                      uint16_t seq_id,
                      uint8_t status_code) {
    /* Pacote ACK com preenchimento alinhado (15 bytes no total):
     * [0]      Preambulo (0xA5)
     * [1]      Tipo de pacote (0x81: ACK)
     * [2..3]   ID de sequencia (Big-Endian)
     * [4..5]   Tamanho da carga util (4 bytes, Big-Endian)
     * [6..7]   Preenchimento de alinhamento reservado (0x0000)
     * [8..11]  Carga util (status_code, 0, 0, 0)
     * [12..13] CRC-16-CCITT sobre [0..11] (Big-Endian)
     * [14]     Delimitador EOF (0x5A)
     */
    uint8_t ack_pkt[15];
    uint16_t plen = 4U;

    ack_pkt[0] = SPI_FRAME_PREAMBLE;
    ack_pkt[1] = SPI_PKT_TYPE_ACK;
    ack_pkt[2] = (uint8_t)((seq_id >> 8) & 0xFFU);
    ack_pkt[3] = (uint8_t)(seq_id & 0xFFU);
    ack_pkt[4] = (uint8_t)((plen >> 8) & 0xFFU);
    ack_pkt[5] = (uint8_t)(plen & 0xFFU);
    ack_pkt[6] = 0x00U; /* reserved_align */
    ack_pkt[7] = 0x00U; /* reserved_align */
    ack_pkt[8] = status_code;
    ack_pkt[9] = 0x00U;
    ack_pkt[10] = 0x00U;
    ack_pkt[11] = 0x00U;

    uint16_t crc = compute_crc16_ccitt(ack_pkt, 8U + (size_t)plen);
    ack_pkt[12] = (uint8_t)((crc >> 8) & 0xFFU);
    ack_pkt[13] = (uint8_t)(crc & 0xFFU);
    ack_pkt[14] = SPI_FRAME_EOF_DELIM;

    /* Descarta bytes residuais da FIFO TX para o ACK iniciar na palavra 0 */
    axi_spi_reset_tx_fifo(base_addr);

    for (size_t i = 0; i < sizeof(ack_pkt); i++) {
        if (axi_spi_write_byte(base_addr, ack_pkt[i]) != 0) {
            return -1; /* FIFO TX cheia */
        }
    }

    return 0;
}

/* Tabela de consulta CRC-16-CCITT (polinomio 0x1021) compativel com o injetor ESP32 */
static const uint16_t s_crc16_table[256] = {
    0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50A5, 0x60C6, 0x70E7,
    0x8108, 0x9129, 0xA14A, 0xB16B, 0xC18C, 0xD1AD, 0xE1CE, 0xF1EF,
    0x1231, 0x0210, 0x3273, 0x2252, 0x52B5, 0x4294, 0x72F7, 0x62D6,
    0x9339, 0x8318, 0xB37B, 0xA35A, 0xD3BD, 0xC39C, 0xF3FF, 0xE3DE,
    0x2462, 0x3443, 0x0420, 0x1401, 0x64E6, 0x74C7, 0x44A4, 0x5485,
    0xA56A, 0xB54B, 0x8528, 0x9509, 0xE5EE, 0xF5CF, 0xC5AC, 0xD58D,
    0x3653, 0x2672, 0x1611, 0x0630, 0x76D7, 0x66F6, 0x5695, 0x46B4,
    0xB75B, 0xA77A, 0x9719, 0x8738, 0xF7DF, 0xE7FE, 0xD79D, 0xC7BC,
    0x48C4, 0x58E5, 0x6886, 0x78A7, 0x0840, 0x1861, 0x2802, 0x3823,
    0xC9CC, 0xD9ED, 0xE98E, 0xF9AF, 0x8948, 0x9969, 0xA90A, 0xB92B,
    0x5AF5, 0x4AD4, 0x7AB7, 0x6A96, 0x1A71, 0x0A50, 0x3A33, 0x2A12,
    0xDBFD, 0xCBDC, 0xFBBF, 0xEB9E, 0x9B79, 0x8B58, 0xBB3B, 0xAB1A,
    0x6CA6, 0x7C87, 0x4CE4, 0x5CC5, 0x2C22, 0x3C03, 0x0C60, 0x1C41,
    0xEDAE, 0xFD8F, 0xCDEC, 0xDDCD, 0xAD2A, 0xBD0B, 0x8D68, 0x9D49,
    0x7E97, 0x6EB6, 0x5ED5, 0x4EF4, 0x3E13, 0x2E32, 0x1E51, 0x0E70,
    0xFF9F, 0xEFBE, 0xDFDD, 0xCFFC, 0xBF1B, 0xAF3A, 0x9F59, 0x8F78,
    0x9188, 0x81A9, 0xB1CA, 0xA1EB, 0xD10C, 0xC12D, 0xF14E, 0xE16F,
    0x1080, 0x00A1, 0x30C2, 0x20E3, 0x5004, 0x4025, 0x7046, 0x6067,
    0x83B9, 0x9398, 0xA3FB, 0xB3DA, 0xC33D, 0xD31C, 0xE37F, 0xF35E,
    0x02B1, 0x1290, 0x22F3, 0x32D2, 0x4235, 0x5214, 0x6277, 0x7256,
    0xB5EA, 0xA5CB, 0x95A8, 0x8589, 0xF56E, 0xE54F, 0xD52C, 0xC50D,
    0x34E2, 0x24C3, 0x14A0, 0x0481, 0x7466, 0x6447, 0x5424, 0x4405,
    0xA7DB, 0xB7FA, 0x8799, 0x97B8, 0xE75F, 0xF77E, 0xC71D, 0xD73C,
    0x26D3, 0x36F2, 0x0691, 0x16B0, 0x6657, 0x7676, 0x4615, 0x5634,
    0xD94C, 0xC96D, 0xF90E, 0xE92F, 0x99C8, 0x89E9, 0xB98A, 0xA9AB,
    0x5844, 0x4865, 0x7806, 0x6827, 0x18C0, 0x08E1, 0x3882, 0x28A3,
    0xCB7D, 0xDB5C, 0xEB3F, 0xFB1E, 0x8BF9, 0x9BD8, 0xABBB, 0xBB9A,
    0x4A75, 0x5A54, 0x6A37, 0x7A16, 0x0AF1, 0x1AD0, 0x2AB3, 0x3A92,
    0xFD2E, 0xED0F, 0xDD6C, 0xCD4D, 0xBDAA, 0xAD8B, 0x9DE8, 0x8DC9,
    0x7C26, 0x6C07, 0x5C64, 0x4C45, 0x3CA2, 0x2C83, 0x1CE0, 0x0CC1,
    0xEF1F, 0xFF3E, 0xCF5D, 0xDF7C, 0xAF9B, 0xBFBA, 0x8FD9, 0x9FF8,
    0x6E17, 0x7E36, 0x4E55, 0x5E74, 0x2E93, 0x3EB2, 0x0ED1, 0x1EF0
};

uint16_t axi_spi_crc16(const uint8_t *data, size_t len, uint16_t init_crc) {
    uint16_t crc = init_crc;
    for (size_t i = 0; i < len; i++) {
        uint8_t index = (uint8_t)((crc >> 8) ^ data[i]);
        crc = (uint16_t)((crc << 8) ^ s_crc16_table[index]);
    }
    return crc;
}

int axi_spi_init(uintptr_t base_addr) {
    /* 1. Reinicio por software via registrador SRR */
    AXI_IO_WRITE32(base_addr + SPI_REG_SRR, 0x0000000AU);

    /* 2. Reinicia as FIFOs TX e RX */
    uint32_t cr = SPI_CR_SPE_MASK |
                  SPI_CR_TXFIFO_RST_MASK |
                  SPI_CR_RXFIFO_RST_MASK |
                  SPI_CR_MASTER_INHIBIT;
    AXI_IO_WRITE32(base_addr + SPI_REG_SPICR, cr);

    /* 3. Habilita o subsistema SPI em modo escravo (Master=0, CPOL=0, CPHA=0) */
    cr = SPI_CR_SPE_MASK | SPI_CR_MASTER_INHIBIT;
    AXI_IO_WRITE32(base_addr + SPI_REG_SPICR, cr);

    return 0;
}

uint32_t axi_spi_rx_count(uintptr_t base_addr) {
    uint32_t sr = AXI_IO_READ32(base_addr + SPI_REG_SPISR);
    if ((sr & SPI_SR_RX_EMPTY_MASK) != 0U) {
        return 0U;
    }
    /* Quando nao vazia, o registrador de ocupacao indica (numero de palavras - 1) */
    uint32_t ocy = AXI_IO_READ32(base_addr + SPI_REG_RX_FIFO_OCY);
    return ocy + 1U;
}

int axi_spi_read_byte(uintptr_t base_addr, uint8_t *byte_out) {
    uint32_t sr = AXI_IO_READ32(base_addr + SPI_REG_SPISR);
    if ((sr & SPI_SR_RX_EMPTY_MASK) != 0U) {
        return -1; /* FIFO RX vazia */
    }
    uint32_t data = AXI_IO_READ32(base_addr + SPI_REG_DRR);
    if (byte_out != NULL) {
        *byte_out = (uint8_t)(data & 0xFFU);
    }
    return 0;
}

int axi_spi_write_byte(uintptr_t base_addr, uint8_t byte_in) {
    uint32_t sr = AXI_IO_READ32(base_addr + SPI_REG_SPISR);
    if ((sr & SPI_SR_TX_FULL_MASK) != 0U) {
        return -1; /* FIFO TX cheia */
    }
    AXI_IO_WRITE32(base_addr + SPI_REG_DTR, (uint32_t)byte_in);
    return 0;
}

int axi_spi_parse_packet(const uint8_t *raw_buf,
                         size_t raw_len,
                         uint8_t *payload_out,
                         size_t max_payload_len,
                         spi_frame_t *frame_out) {
    if (raw_buf == NULL || frame_out == NULL) {
        return -4;
    }

    if (raw_len < (SPI_HEADER_SIZE + SPI_TRAILER_SIZE)) {
        return -4; /* Pacote incompleto */
    }

    /* Valida preambulo */
    if (raw_buf[0] != SPI_PREAMBLE_BYTE0 || raw_buf[1] != SPI_PREAMBLE_BYTE1) {
        return -2; /* Preambulo invalido */
    }

    frame_out->header.payload_type = raw_buf[2];
    frame_out->header.flags        = raw_buf[3];
    frame_out->header.payload_len  = (((uint32_t)raw_buf[4]) << 24) |
                                     (((uint32_t)raw_buf[5]) << 16) |
                                     (((uint32_t)raw_buf[6]) << 8)  |
                                     (((uint32_t)raw_buf[7]));

    uint32_t plen = frame_out->header.payload_len;
    if (plen > max_payload_len) {
        return -1; /* Excede a capacidade do buffer */
    }

    size_t expected_total = SPI_HEADER_SIZE + (size_t)plen + SPI_TRAILER_SIZE;
    if (raw_len < expected_total) {
        return -4; /* Carga util truncada */
    }

    /* Copia os dados da carga util */
    if (plen > 0U && payload_out != NULL) {
        memcpy(payload_out, &raw_buf[SPI_HEADER_SIZE], plen);
        frame_out->payload = payload_out;
    } else {
        frame_out->payload = NULL;
    }

    /* Extrai CRC-16 recebido (Big-Endian) */
    size_t crc_offset = SPI_HEADER_SIZE + plen;
    frame_out->crc16_received = (uint16_t)(((uint16_t)raw_buf[crc_offset] << 8) |
                                           ((uint16_t)raw_buf[crc_offset + 1]));

    /* Calcula CRC-16 sobre cabecalho + carga util */
    frame_out->crc16_computed = axi_spi_crc16(raw_buf, SPI_HEADER_SIZE + plen, 0xFFFFU);
    frame_out->crc_valid = (frame_out->crc16_computed == frame_out->crc16_received);

    return frame_out->crc_valid ? 0 : -3;
}

/* Estado interno da FSM de drenagem para pacotes SPI legados */
static uint8_t s_hdr[SPI_HEADER_SIZE];
static uint8_t s_trl[SPI_TRAILER_SIZE];
static size_t  s_rx_idx = 0;
static uint32_t s_plen = 0;
static bool    s_found_sync = false;
static uint32_t s_idle_cycles = 0;

int axi_spi_drain_frame(uintptr_t base_addr,
                        uint8_t *payload_buf,
                        size_t max_payload_len,
                        spi_frame_t *frame_out,
                        uint32_t max_poll_cycles) {
    if (payload_buf == NULL || frame_out == NULL) {
        return -1;
    }

    uint32_t cycles = 0;
    uint8_t b = 0;

    while (cycles < max_poll_cycles) {
        if (axi_spi_read_byte(base_addr, &b) == 0) {
            s_idle_cycles = 0;

            if (!s_found_sync) {
                if (s_rx_idx == 0 && b == SPI_PREAMBLE_BYTE0) {
                    s_hdr[0] = b;
                    s_rx_idx = 1;
                } else if (s_rx_idx == 1) {
                    if (b == SPI_PREAMBLE_BYTE1) {
                        s_hdr[1] = b;
                        s_rx_idx = 2;
                        s_found_sync = true;
                    } else if (b == SPI_PREAMBLE_BYTE0) {
                        s_hdr[0] = b;
                        s_rx_idx = 1;
                    } else {
                        s_rx_idx = 0;
                    }
                }
            } else if (s_rx_idx < SPI_HEADER_SIZE) {
                s_hdr[s_rx_idx++] = b;
                if (s_rx_idx == SPI_HEADER_SIZE) {
                    frame_out->header.payload_type = s_hdr[2];
                    frame_out->header.flags        = s_hdr[3];
                    s_plen = (((uint32_t)s_hdr[4]) << 24) |
                             (((uint32_t)s_hdr[5]) << 16) |
                             (((uint32_t)s_hdr[6]) << 8)  |
                             (((uint32_t)s_hdr[7]));
                    frame_out->header.payload_len = s_plen;
                    if (s_plen > max_payload_len) {
                        s_found_sync = false;
                        s_rx_idx = 0;
                        return -1; /* Estouro da carga util */
                    }
                }
            } else if (s_rx_idx < (SPI_HEADER_SIZE + (size_t)s_plen)) {
                payload_buf[s_rx_idx - SPI_HEADER_SIZE] = b;
                s_rx_idx++;
            } else {
                s_trl[s_rx_idx - SPI_HEADER_SIZE - (size_t)s_plen] = b;
                s_rx_idx++;
                if (s_rx_idx == (SPI_HEADER_SIZE + (size_t)s_plen + SPI_TRAILER_SIZE)) {
                    frame_out->payload = (s_plen > 0U) ? payload_buf : NULL;
                    frame_out->crc16_received = (uint16_t)(((uint16_t)s_trl[0] << 8) | (uint16_t)s_trl[1]);
                    uint16_t crc = axi_spi_crc16(s_hdr, SPI_HEADER_SIZE, 0xFFFFU);
                    if (s_plen > 0U) {
                        crc = axi_spi_crc16(payload_buf, s_plen, crc);
                    }
                    frame_out->crc16_computed = crc;
                    frame_out->crc_valid = (crc == frame_out->crc16_received);

                    /* Reinicia a FSM para o proximo pacote */
                    s_found_sync = false;
                    s_rx_idx = 0;
                    s_plen = 0;
                    return frame_out->crc_valid ? 0 : -3;
                }
            }
        } else {
            cycles++;
            if (s_found_sync) {
                s_idle_cycles++;
                /* Se o pacote em andamento travar por mais de 1.000.000 ciclos (~1,5 ms), reinicia */
                if (s_idle_cycles > 1000000U) {
                    s_found_sync = false;
                    s_rx_idx = 0;
                    s_idle_cycles = 0;
                }
            }
        }
    }

    return -1; /* Timeout ou recepcao em andamento */
}
