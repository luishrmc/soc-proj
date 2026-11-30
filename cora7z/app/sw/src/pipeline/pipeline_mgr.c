/**
 * @file pipeline_mgr.c
 * @brief Implementacao do gerenciador de pipeline heterogeneo PS/PL Compress-then-Encrypt.
 *
 * Implementa os drivers bare-metal dos aceleradores via BRAM de porta dupla (LZSS e
 * AES-128-CTR) com instrumentacao de ciclos via ARM PMU, protecao por watchdog e
 * verificacao automatica de paridade exata entre os 4 cenarios de execucao.
 */

#include "pipeline/pipeline_mgr.h"
#include "compression/lzss_sw.h"
#include "crypto/aes_ctr_sw.h"
#include "utils/axi_io.h"
#include <string.h>

#if defined(__arm__) || defined(__aarch64__)
#include "xparameters.h"
#include "xil_printf.h"
#define PIPELINE_LOG xil_printf
#else
#include <stdio.h>
#define PIPELINE_LOG printf
#endif

/* Frequencia de clock da CPU Cortex-A9 na Digilent Cora Z7-10 (BSP APU_FREQ = 650 MHz) */
#ifdef XPAR_CPU_CORE_CLOCK_FREQ_HZ
  #define CPU_CLOCK_FREQ_HZ  ((uint32_t)XPAR_CPU_CORE_CLOCK_FREQ_HZ)
#else
  #define CPU_CLOCK_FREQ_HZ  650000000U
#endif
#define CPU_CLOCK_FREQ_MHZ   (CPU_CLOCK_FREQ_HZ / 1000000U)

static uint32_t s_pmu_overhead_cycles = 0U;

/* Buffers estaticos pre-alocados (alinhados em fronteiras de 32 bits) */
static uint8_t s_comp_buf[PIPELINE_MAX_FRAME_SIZE] __attribute__((aligned(4)));
static uint8_t s_dec_buf[PIPELINE_MAX_FRAME_SIZE] __attribute__((aligned(4)));
static lzss_workspace_t s_lzss_ws;

/* Chave simetrica padrao de 128 bits (conforme NIST SP 800-38A) */
static const uint8_t s_pipeline_key[AES_CTR_KEY_SIZE] = {
    0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
    0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
};

/* Bloco contador inicial dinamico ativo de 128 bits (conforme NIST SP 800-38A) */
static uint8_t s_active_iv[AES_CTR_BLOCK_SIZE] __attribute__((aligned(4)));
static uint16_t s_pipeline_seq_id = 1U;

void pipeline_set_frame_seq_id(uint16_t seq_id) {
    s_pipeline_seq_id = seq_id;
}

uint16_t pipeline_get_frame_seq_id(void) {
    return s_pipeline_seq_id;
}

void pipeline_set_pmu_overhead(uint32_t overhead_cycles) {
    s_pmu_overhead_cycles = overhead_cycles;
}

/** @brief Calcula ciclos decorridos tratando wrap-around de 32 bits e descontando sobrecarga da PMU. */
static inline uint32_t calc_calibrated_cycles(uint32_t start_cyc, uint32_t end_cyc) {
    uint32_t raw = (end_cyc >= start_cyc) ?
                   (end_cyc - start_cyc) :
                   ((0xFFFFFFFFU - start_cyc) + end_cyc + 1U);
    return (raw > s_pmu_overhead_cycles) ? (raw - s_pmu_overhead_cycles) : 0U;
}

void pipeline_generate_frame_iv(uint16_t seq_id, uint8_t iv_out[AES_CTR_BLOCK_SIZE]) {
    if (iv_out == NULL) {
        return;
    }
    /* Prefixo fixo de nonce de 80 bits (bytes 0..9) */
    static const uint8_t s_base_nonce_prefix[10] = {
        0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9
    };
    memcpy(iv_out, s_base_nonce_prefix, 10);

    /* Insere contador de sequencia de 16 bits nos bytes 10-11 (Big-Endian) */
    iv_out[10] = (uint8_t)((seq_id >> 8) & 0xFFU);
    iv_out[11] = (uint8_t)(seq_id & 0xFFU);

    /* Valor inicial do contador de 32 bits (0x00000001) nos bytes 12-15 */
    iv_out[12] = 0x00U;
    iv_out[13] = 0x00U;
    iv_out[14] = 0x00U;
    iv_out[15] = 0x01U;
}

/* ========================================================================= */
/* Funcoes auxiliares de baixo nivel (PMU, DEVCFG e rajadas BRAM)            */
/* ========================================================================= */

/**
 * @brief Le o contador de ciclos de 32 bits da PMU ARM (PMCCNTR via CP15).
 */
static inline uint32_t read_pmu_cycles(void) {
#if defined(__arm__)
    uint32_t cycles;
    __asm__ volatile("isb; mrc p15, 0, %0, c9, c13, 0; isb" : "=r"(cycles) :: "memory");
    return cycles;
#else
    return 0U;
#endif
}

/**
 * @brief Converte ciclos de CPU Cortex-A9 para microssegundos.
 */
static inline uint32_t cycles_to_us(uint32_t cycles) {
    return cycles / CPU_CLOCK_FREQ_MHZ;
}

/**
 * @brief Verifica se a FPGA (PL) esta programada via registrador de status DEVCFG.
 */
bool pipeline_is_pl_ready(void) {
#if defined(__arm__) || defined(__aarch64__)
    volatile uint32_t *pcfg_status = (volatile uint32_t *)0xF800700CU;
    return (*pcfg_status & (1U << 2)) != 0U;
#else
    return true; /* Simulacao em host assume PL pronta */
#endif
}

/**
 * @brief Grava um fluxo de bytes na BRAM de porta dupla em palavras de 32 bits.
 *
 * Impõe transacoes MMIO alinhadas em 32 bits sobre o barramento AXI para evitar
 * falhas de alinhamento ou penalidades de byte-enable.
 *
 * @param[in] dest_bram_addr Endereco base fisico da janela BRAM de destino.
 * @param[in] src            Ponteiro do buffer de origem.
 * @param[in] len            Comprimento da carga util em bytes.
 */
static inline void bram_burst_write(uintptr_t dest_bram_addr, const uint8_t *src, size_t len) {
    size_t words = len / 4U;
    size_t rem   = len % 4U;
    const uint32_t *src32 = (const uint32_t *)src;

    if (((uintptr_t)src & 0x3U) == 0U) {
        for (size_t i = 0; i < words; i++) {
            AXI_IO_WRITE32(dest_bram_addr + (i * 4U), src32[i]);
        }
    } else {
        for (size_t i = 0; i < words; i++) {
            size_t b = i * 4U;
            uint32_t w = ((uint32_t)src[b + 0])        |
                         (((uint32_t)src[b + 1]) << 8)  |
                         (((uint32_t)src[b + 2]) << 16) |
                         (((uint32_t)src[b + 3]) << 24);
            AXI_IO_WRITE32(dest_bram_addr + b, w);
        }
    }

    if (rem > 0U) {
        size_t b = words * 4U;
        uint32_t w = 0U;
        for (size_t j = 0; j < rem; j++) {
            w |= (((uint32_t)src[b + j]) << (j * 8U));
        }
        AXI_IO_WRITE32(dest_bram_addr + b, w);
    }
}

/**
 * @brief Le um fluxo de bytes da BRAM de porta dupla em palavras de 32 bits.
 *
 * @param[in]  src_bram_addr Endereco base fisico da janela BRAM de origem.
 * @param[out] dst           Ponteiro do buffer de destino.
 * @param[in]  len           Comprimento da carga util em bytes.
 */
static inline void bram_burst_read(uintptr_t src_bram_addr, uint8_t *dst, size_t len) {
    size_t words = len / 4U;
    size_t rem   = len % 4U;
    uint32_t *dst32 = (uint32_t *)dst;

    if (((uintptr_t)dst & 0x3U) == 0U) {
        for (size_t i = 0; i < words; i++) {
            dst32[i] = AXI_IO_READ32(src_bram_addr + (i * 4U));
        }
    } else {
        for (size_t i = 0; i < words; i++) {
            uint32_t w = AXI_IO_READ32(src_bram_addr + (i * 4U));
            size_t b = i * 4U;
            dst[b + 0] = (uint8_t)(w & 0xFFU);
            dst[b + 1] = (uint8_t)((w >> 8) & 0xFFU);
            dst[b + 2] = (uint8_t)((w >> 16) & 0xFFU);
            dst[b + 3] = (uint8_t)((w >> 24) & 0xFFU);
        }
    }

    if (rem > 0U) {
        uint32_t w = AXI_IO_READ32(src_bram_addr + (words * 4U));
        size_t b = words * 4U;
        for (size_t j = 0; j < rem; j++) {
            dst[b + j] = (uint8_t)((w >> (j * 8U)) & 0xFFU);
        }
    }
}

/* ========================================================================= */
/* Inicializacao do pipeline e autotestes                                    */
/* ========================================================================= */

int pipeline_init(void) {
    /* Valida o autoteste AES-128-CTR em software contra NIST SP 800-38A */
    int rc = aes_128_ctr_self_test();
    if (rc != 0) {
        return PIPELINE_ERR_ENCRYPTION;
    }

    memset(s_comp_buf, 0, sizeof(s_comp_buf));
    memset(s_dec_buf, 0, sizeof(s_dec_buf));
    memset(&s_lzss_ws, 0, sizeof(s_lzss_ws));
    pipeline_generate_frame_iv(s_pipeline_seq_id, s_active_iv);

    /* Se a PL estiver pronta, aplica reinicio por software nos coprocessadores */
    if (pipeline_is_pl_ready()) {
        AXI_IO_WRITE32(LZSS_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_RESET);
        AXI_IO_WRITE32(AES_CSR_BASEADDR  + ACCEL_REG_CTRL, ACCEL_CTRL_RESET);
    }

    return PIPELINE_SUCCESS;
}

/* ========================================================================= */
/* Drivers de offload para aceleradores em hardware                          */
/* ========================================================================= */

int pipeline_lzss_hw_compress(const uint8_t *src,
                              size_t src_len,
                              uint8_t *dst,
                              size_t *dst_len,
                              uint32_t *hw_cycles) {
    if (src == NULL || dst == NULL || dst_len == NULL) {
        return PIPELINE_ERR_PARAM;
    }
    if (src_len == 0U || src_len > ACCEL_BRAM_CAPACITY_BYTES) {
        return PIPELINE_ERR_PARAM;
    }
    if (!pipeline_is_pl_ready()) {
        return PIPELINE_ERR_PL_NOT_READY;
    }

    /* 1. Descarrega dados da cache L1/L2 antes da escrita na BRAM */
    AXI_DCACHE_FLUSH(src, src_len);

    /* 2. Limpa status e aplica reset sincrono antes da nova transacao */
    AXI_IO_WRITE32(LZSS_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_RESET);

    /* 3. Transfere carga util nao comprimida para a BRAM de entrada */
    bram_burst_write(LZSS_BRAM_IN_BASEADDR, src, src_len);

    /* 4. Configura registrador de comprimento de entrada */
    AXI_IO_WRITE32(LZSS_CSR_BASEADDR + ACCEL_REG_INPUT_LEN, (uint32_t)src_len);

    /* 5. Pulsa o bit START no registrador de controle */
    AXI_IO_WRITE32(LZSS_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_START);

    /* 6. Aguarda o nucleo reconhecer START e limpar o DONE anterior */
    uint32_t watchdog = 0U;
    uint32_t status = 0U;
    while (watchdog < 1000U) {
        status = AXI_IO_READ32(LZSS_CSR_BASEADDR + ACCEL_REG_STATUS);
        if ((status & ACCEL_STATUS_DONE) == 0U) {
            break;
        }
        watchdog++;
    }

    /* 7. Faz polling do registrador de status aguardando DONE com watchdog */
    watchdog = 0U;
    while (watchdog < ACCEL_WATCHDOG_MAX_ITERS) {
        status = AXI_IO_READ32(LZSS_CSR_BASEADDR + ACCEL_REG_STATUS);
        if ((status & ACCEL_STATUS_DONE) != 0U) {
            break;
        }
        if ((status & ACCEL_STATUS_ERROR) != 0U) {
            return PIPELINE_ERR_COMPRESSION;
        }
        watchdog++;
    }

    if (watchdog >= ACCEL_WATCHDOG_MAX_ITERS) {
        /* Estouro de watchdog; reinicia o nucleo para restaurar o estado */
        AXI_IO_WRITE32(LZSS_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_RESET);
        return PIPELINE_ERR_LZSS_TIMEOUT;
    }

    /* 8. Le o comprimento comprimido de saida e o contador de ciclos da PL */
    uint32_t compressed_len = AXI_IO_READ32(LZSS_CSR_BASEADDR + ACCEL_REG_OUTPUT_LEN);
    uint32_t cycles = AXI_IO_READ32(LZSS_CSR_BASEADDR + ACCEL_REG_CYCLES);

    if (hw_cycles != NULL) {
        *hw_cycles = cycles;
    }

    if ((size_t)compressed_len > *dst_len) {
        return PIPELINE_ERR_OVERFLOW;
    }

    *dst_len = (size_t)compressed_len;

    /* 9. Drena em rajada o fluxo comprimido da BRAM de saida */
    bram_burst_read(LZSS_BRAM_OUT_BASEADDR, dst, (size_t)compressed_len);

    return PIPELINE_SUCCESS;
}

int pipeline_aes_hw_crypt(const uint8_t *key,
                          const uint8_t *iv,
                          const uint8_t *src,
                          size_t len,
                          uint8_t *dst,
                          uint32_t *hw_cycles) {
    if (key == NULL || iv == NULL || src == NULL || dst == NULL) {
        return PIPELINE_ERR_PARAM;
    }
    if (len == 0U) {
        if (hw_cycles != NULL) *hw_cycles = 0U;
        return PIPELINE_SUCCESS;
    }
    if (len > ACCEL_BRAM_CAPACITY_BYTES) {
        return PIPELINE_ERR_OVERFLOW;
    }
    if (!pipeline_is_pl_ready()) {
        return PIPELINE_ERR_PL_NOT_READY;
    }

    /* 1. Descarrega buffer de origem da cache L1/L2 */
    AXI_DCACHE_FLUSH(src, len);

    /* 2. Programa registradores da chave de 128 bits em palavras Big-Endian */
    uint32_t k0 = (((uint32_t)key[0]) << 24) | (((uint32_t)key[1]) << 16) |
                  (((uint32_t)key[2]) << 8)  | ((uint32_t)key[3]);
    uint32_t k1 = (((uint32_t)key[4]) << 24) | (((uint32_t)key[5]) << 16) |
                  (((uint32_t)key[6]) << 8)  | ((uint32_t)key[7]);
    uint32_t k2 = (((uint32_t)key[8]) << 24) | (((uint32_t)key[9]) << 16) |
                  (((uint32_t)key[10]) << 8) | ((uint32_t)key[11]);
    uint32_t k3 = (((uint32_t)key[12]) << 24) | (((uint32_t)key[13]) << 16) |
                  (((uint32_t)key[14]) << 8) | ((uint32_t)key[15]);

    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_KEY0, k0);
    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_KEY1, k1);
    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_KEY2, k2);
    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_KEY3, k3);

    /* 3. Programa registradores do nonce de 96 bits e do contador de 32 bits */
    uint32_t iv0 = (((uint32_t)iv[0]) << 24) | (((uint32_t)iv[1]) << 16) |
                   (((uint32_t)iv[2]) << 8)  | ((uint32_t)iv[3]);
    uint32_t iv1 = (((uint32_t)iv[4]) << 24) | (((uint32_t)iv[5]) << 16) |
                   (((uint32_t)iv[6]) << 8)  | ((uint32_t)iv[7]);
    uint32_t iv2 = (((uint32_t)iv[8]) << 24) | (((uint32_t)iv[9]) << 16) |
                   (((uint32_t)iv[10]) << 8) | ((uint32_t)iv[11]);
    uint32_t ctr = (((uint32_t)iv[12]) << 24) | (((uint32_t)iv[13]) << 16) |
                   (((uint32_t)iv[14]) << 8) | ((uint32_t)iv[15]);

    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_IV0, iv0);
    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_IV1, iv1);
    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_IV2, iv2);
    AXI_IO_WRITE32(AES_CSR_BASEADDR + AES_REG_CTR_INIT, ctr);

    /* Limpa status e aplica reset sincrono antes da nova transacao */
    AXI_IO_WRITE32(AES_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_RESET);

    /* 4. Transfere dados de entrada para a BRAM de entrada do AES */
    bram_burst_write(AES_BRAM_IN_BASEADDR, src, len);

    /* 5. Configura a contagem de bytes da carga util */
    AXI_IO_WRITE32(AES_CSR_BASEADDR + ACCEL_REG_INPUT_LEN, (uint32_t)len);

    /* 6. Pulsa START no registrador de controle */
    AXI_IO_WRITE32(AES_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_START);

    /* 7. Aguarda o nucleo reconhecer START e limpar o DONE anterior */
    uint32_t watchdog = 0U;
    uint32_t status = 0U;
    while (watchdog < 1000U) {
        status = AXI_IO_READ32(AES_CSR_BASEADDR + ACCEL_REG_STATUS);
        if ((status & ACCEL_STATUS_DONE) == 0U) {
            break;
        }
        watchdog++;
    }

    /* 8. Faz polling do registrador de status aguardando DONE */
    watchdog = 0U;
    while (watchdog < ACCEL_WATCHDOG_MAX_ITERS) {
        status = AXI_IO_READ32(AES_CSR_BASEADDR + ACCEL_REG_STATUS);
        if ((status & ACCEL_STATUS_DONE) != 0U) {
            break;
        }
        watchdog++;
    }

    if (watchdog >= ACCEL_WATCHDOG_MAX_ITERS) {
        AXI_IO_WRITE32(AES_CSR_BASEADDR + ACCEL_REG_CTRL, ACCEL_CTRL_RESET);
        return PIPELINE_ERR_AES_TIMEOUT;
    }

    /* 9. Le o contador de ciclos em hardware */
    uint32_t cycles = AXI_IO_READ32(AES_CSR_BASEADDR + ACCEL_REG_CYCLES);
    if (hw_cycles != NULL) {
        *hw_cycles = cycles;
    }

    /* 10. Drena o texto cifrado da BRAM de saida do AES */
    bram_burst_read(AES_BRAM_OUT_BASEADDR, dst, len);

    return PIPELINE_SUCCESS;
}

/* ========================================================================= */
/* Despachante dos 4 cenarios de benchmark                                   */
/* ========================================================================= */

int pipeline_process_frame_scenario(pipeline_scenario_t scenario,
                                    const uint8_t *raw_in,
                                    size_t raw_len,
                                    uint8_t *cipher_out,
                                    size_t max_out_len,
                                    size_t *final_len,
                                    pipeline_metrics_t *metrics) {
    if (raw_in == NULL || cipher_out == NULL || final_len == NULL) {
        return PIPELINE_ERR_PARAM;
    }
    if (raw_len == 0U || raw_len > PIPELINE_MAX_FRAME_SIZE) {
        return PIPELINE_ERR_PARAM;
    }

    size_t comp_len = sizeof(s_comp_buf);
    uint32_t comp_hw_cycles = 0U;
    uint32_t crypt_hw_cycles = 0U;

    /* --------------------------------------------------------------------- */
    /* Estagio 1: Compressao (SW ou offload em HW)                           */
    /* --------------------------------------------------------------------- */
    uint32_t t_comp_start_cyc = read_pmu_cycles();
    int comp_rc;

    if (scenario == PIPELINE_SCENARIO_HW_SW || scenario == PIPELINE_SCENARIO_HW_HW) {
        comp_rc = pipeline_lzss_hw_compress(raw_in, raw_len, s_comp_buf, &comp_len, &comp_hw_cycles);
    } else {
        comp_rc = lzss_compress(raw_in, raw_len, s_comp_buf, &comp_len, &s_lzss_ws);
    }

    uint32_t t_comp_end_cyc = read_pmu_cycles();

    if (comp_rc != 0) {
        return (comp_rc == PIPELINE_ERR_LZSS_TIMEOUT) ? PIPELINE_ERR_LZSS_TIMEOUT : PIPELINE_ERR_COMPRESSION;
    }

    if (comp_len > max_out_len) {
        return PIPELINE_ERR_OVERFLOW;
    }

    /* --------------------------------------------------------------------- */
    /* Estagio 2: Cifragem (SW ou offload em HW)                             */
    /* --------------------------------------------------------------------- */
    uint32_t t_crypt_start_cyc = read_pmu_cycles();
    int crypt_rc;

    /* Deriva o IV dinamico para o ID de sequencia ativo (NIST SP 800-38A) */
    pipeline_generate_frame_iv(s_pipeline_seq_id, s_active_iv);

    if (scenario == PIPELINE_SCENARIO_SW_HW || scenario == PIPELINE_SCENARIO_HW_HW) {
        crypt_rc = pipeline_aes_hw_crypt(s_pipeline_key,
                                         s_active_iv,
                                         s_comp_buf,
                                         comp_len,
                                         cipher_out,
                                         &crypt_hw_cycles);
    } else {
        crypt_rc = aes_128_ctr_crypt(s_pipeline_key,
                                     s_active_iv,
                                     s_comp_buf,
                                     cipher_out,
                                     comp_len);
    }

    uint32_t t_crypt_end_cyc = read_pmu_cycles();

    if (crypt_rc != 0) {
        return (crypt_rc == PIPELINE_ERR_AES_TIMEOUT) ? PIPELINE_ERR_AES_TIMEOUT : PIPELINE_ERR_ENCRYPTION;
    }

    *final_len = comp_len;

    /* --------------------------------------------------------------------- */
    /* Estagio 3: Instrumentacao e consolidacao de metricas                  */
    /* --------------------------------------------------------------------- */
    if (metrics != NULL) {
        metrics->scenario        = scenario;
        metrics->raw_len         = (uint32_t)raw_len;
        metrics->comp_len        = (uint32_t)comp_len;
        metrics->crypt_len       = (uint32_t)comp_len;
        metrics->comp_hw_cycles  = comp_hw_cycles;
        metrics->crypt_hw_cycles = crypt_hw_cycles;

        metrics->comp_cycles  = calc_calibrated_cycles(t_comp_start_cyc, t_comp_end_cyc);
        metrics->crypt_cycles = calc_calibrated_cycles(t_crypt_start_cyc, t_crypt_end_cyc);
        metrics->total_cycles = metrics->comp_cycles + metrics->crypt_cycles;

        metrics->comp_time_us  = cycles_to_us(metrics->comp_cycles);
        metrics->crypt_time_us = cycles_to_us(metrics->crypt_cycles);
        metrics->total_time_us = metrics->comp_time_us + metrics->crypt_time_us;

        if (raw_len > 0U) {
            metrics->compression_ratio = 1.0f - ((float)comp_len / (float)raw_len);
        } else {
            metrics->compression_ratio = 0.0f;
        }

        float elapsed_sec = (float)metrics->total_cycles / (float)CPU_CLOCK_FREQ_HZ;
        metrics->throughput_mbs = (elapsed_sec > 0.0f) ?
                                  (((float)raw_len / (1024.0f * 1024.0f)) / elapsed_sec) : 0.0f;
    }

    return PIPELINE_SUCCESS;
}

int pipeline_process_frame(const uint8_t *raw_in,
                           size_t raw_len,
                           uint8_t *cipher_out,
                           size_t max_out_len,
                           size_t *final_len,
                           pipeline_metrics_t *metrics) {
    /* Se a PL estiver pronta, seleciona Caso 4 (HW completo); senao, recua para Caso 1 (SW puro) */
    pipeline_scenario_t scen = pipeline_is_pl_ready() ?
                               PIPELINE_SCENARIO_HW_HW :
                               PIPELINE_SCENARIO_SW_SW;

    return pipeline_process_frame_scenario(scen,
                                           raw_in,
                                           raw_len,
                                           cipher_out,
                                           max_out_len,
                                           final_len,
                                           metrics);
}

int pipeline_reverse_frame(const uint8_t *cipher_in,
                           size_t cipher_len,
                           uint8_t *raw_out,
                           size_t max_out_len,
                           size_t *recovered_len) {
    if (cipher_in == NULL || raw_out == NULL || recovered_len == NULL || cipher_len == 0U) {
        return PIPELINE_ERR_PARAM;
    }
    if (cipher_len > sizeof(s_dec_buf)) {
        return PIPELINE_ERR_OVERFLOW;
    }

    /* 1. Decifra texto cifrado -> fluxo comprimido intermediario */
    int crypt_rc = aes_128_ctr_crypt(s_pipeline_key,
                                     s_active_iv,
                                     cipher_in,
                                     s_dec_buf,
                                     cipher_len);
    if (crypt_rc != 0) {
        return PIPELINE_ERR_ENCRYPTION;
    }

    /* 2. Descomprime fluxo intermediario -> carga util original */
    size_t decomp_len = max_out_len;
    int decomp_rc = lzss_decompress(s_dec_buf, cipher_len, raw_out, &decomp_len);
    if (decomp_rc != 0) {
        return PIPELINE_ERR_COMPRESSION;
    }

    *recovered_len = decomp_len;
    return PIPELINE_SUCCESS;
}

/* ========================================================================= */
/* Rotina de verificacao de paridade bit a bit nos 4 cenarios                */
/* ========================================================================= */

int pipeline_verify_profile_scenarios(const char *profile_label,
                                      uint16_t seq_id,
                                      const uint8_t *raw_in,
                                      size_t raw_len,
                                      bool compact_log,
                                      pipeline_4scen_result_t *out_res) {
    if (raw_in == NULL || raw_len == 0U || raw_len > ACCEL_BRAM_CAPACITY_BYTES) {
        return PIPELINE_ERR_PARAM;
    }

    const char *label = (profile_label != NULL) ? profile_label : "Custom";
    pipeline_set_frame_seq_id(seq_id);

    static uint8_t ct_sw_sw[PIPELINE_MAX_FRAME_SIZE];
    static uint8_t ct_hw_sw[PIPELINE_MAX_FRAME_SIZE];
    static uint8_t ct_sw_hw[PIPELINE_MAX_FRAME_SIZE];
    static uint8_t ct_hw_hw[PIPELINE_MAX_FRAME_SIZE];
    static uint8_t recovered[PIPELINE_MAX_FRAME_SIZE];

    size_t len_sw_sw = 0;
    size_t len_hw_sw = 0;
    size_t len_sw_hw = 0;
    size_t len_hw_hw = 0;
    size_t rec_len   = 0;

    pipeline_metrics_t m1 = {0};
    pipeline_metrics_t m2 = {0};
    pipeline_metrics_t m3 = {0};
    pipeline_metrics_t m4 = {0};

    /* Executa Caso 1: Software puro */
    int rc1 = pipeline_process_frame_scenario(PIPELINE_SCENARIO_SW_SW, raw_in, raw_len,
                                              ct_sw_sw, sizeof(ct_sw_sw), &len_sw_sw, &m1);
    if (rc1 != PIPELINE_SUCCESS) {
        PIPELINE_LOG("[VERIFY] Case 1 (SW/SW) [%s] failed: %d\r\n", label, rc1);
        return rc1;
    }

    /* Verifica loopback reverso do Caso 1 tanto em host quanto no hardware alvo */
    int rc_sw_rev = pipeline_reverse_frame(ct_sw_sw, len_sw_sw, recovered, sizeof(recovered), &rec_len);
    if (rc_sw_rev != PIPELINE_SUCCESS || rec_len != raw_len || memcmp(raw_in, recovered, raw_len) != 0) {
        PIPELINE_LOG("[VERIFY] ERROR: Reverse loopback on Case 1 (SW/SW) [%s] failed!\r\n", label);
        return PIPELINE_ERR_VERIFY_MISMATCH;
    }

    /* Se a PL nao estiver pronta, registra o Caso 1 e ignora os cenarios de hardware */
    if (!pipeline_is_pl_ready()) {
        if (out_res != NULL) {
            out_res->scen[0] = m1;
            out_res->pl_tested = false;
        }
        PIPELINE_LOG("[VERIFY] Warning: PL not programmed; skipping HW offload checks [%s] (Raw: %u B | SW Comp: %u B).\r\n",
                     label, (unsigned int)raw_len, (unsigned int)m1.comp_len);
        return PIPELINE_SUCCESS;
    }

    /* Executa Caso 2: Offload de compressao (LZSS HW -> AES SW) */
    int rc2 = pipeline_process_frame_scenario(PIPELINE_SCENARIO_HW_SW, raw_in, raw_len,
                                             ct_hw_sw, sizeof(ct_hw_sw), &len_hw_sw, &m2);
    if (rc2 != PIPELINE_SUCCESS) {
        PIPELINE_LOG("[VERIFY] Case 2 (HW/SW) failed: %d\r\n", rc2);
        return rc2;
    }

    /* Executa Caso 3: Offload de cifragem (LZSS SW -> AES HW) */
    int rc3 = pipeline_process_frame_scenario(PIPELINE_SCENARIO_SW_HW, raw_in, raw_len,
                                             ct_sw_hw, sizeof(ct_sw_hw), &len_sw_hw, &m3);
    if (rc3 != PIPELINE_SUCCESS) {
        PIPELINE_LOG("[VERIFY] Case 3 (SW/HW) failed: %d\r\n", rc3);
        return rc3;
    }

    /* Executa Caso 4: Aceleracao completa (LZSS HW -> AES HW) */
    int rc4 = pipeline_process_frame_scenario(PIPELINE_SCENARIO_HW_HW, raw_in, raw_len,
                                             ct_hw_hw, sizeof(ct_hw_hw), &len_hw_hw, &m4);
    if (rc4 != PIPELINE_SUCCESS) {
        PIPELINE_LOG("[VERIFY] Case 4 (HW/HW) failed: %d\r\n", rc4);
        return rc4;
    }

    /* Verifica paridade: Caso 3 (LZSS SW -> AES HW) deve igualar Caso 1 (LZSS SW -> AES SW) */
    if (len_sw_hw != len_sw_sw || memcmp(ct_sw_hw, ct_sw_sw, len_sw_sw) != 0) {
        PIPELINE_LOG("[VERIFY] ERROR: Ciphertext mismatch between Case 3 (SW/HW) and Case 1 (SW/SW)!\r\n");
        PIPELINE_LOG("         len_sw_sw=%u, len_sw_hw=%u\r\n", (unsigned int)len_sw_sw, (unsigned int)len_sw_hw);
        PIPELINE_LOG("         s_comp_buf[0..15]:");
        for (size_t i = 0; i < 16 && i < len_sw_sw; i++) PIPELINE_LOG(" %02X", s_comp_buf[i]);
        PIPELINE_LOG("\r\n         ct_sw_sw  [0..15]:");
        for (size_t i = 0; i < 16 && i < len_sw_sw; i++) PIPELINE_LOG(" %02X", ct_sw_sw[i]);
        PIPELINE_LOG("\r\n         ct_sw_hw  [0..15]:");
        for (size_t i = 0; i < 16 && i < len_sw_hw; i++) PIPELINE_LOG(" %02X", ct_sw_hw[i]);
        PIPELINE_LOG("\r\n         AES_BRAM_IN [0..3]: 0x%08X 0x%08X 0x%08X 0x%08X\r\n",
                     (unsigned int)AXI_IO_READ32(AES_BRAM_IN_BASEADDR + 0),
                     (unsigned int)AXI_IO_READ32(AES_BRAM_IN_BASEADDR + 4),
                     (unsigned int)AXI_IO_READ32(AES_BRAM_IN_BASEADDR + 8),
                     (unsigned int)AXI_IO_READ32(AES_BRAM_IN_BASEADDR + 12));
        PIPELINE_LOG("         AES_BRAM_OUT[0..3]: 0x%08X 0x%08X 0x%08X 0x%08X\r\n",
                     (unsigned int)AXI_IO_READ32(AES_BRAM_OUT_BASEADDR + 0),
                     (unsigned int)AXI_IO_READ32(AES_BRAM_OUT_BASEADDR + 4),
                     (unsigned int)AXI_IO_READ32(AES_BRAM_OUT_BASEADDR + 8),
                     (unsigned int)AXI_IO_READ32(AES_BRAM_OUT_BASEADDR + 12));
        for (size_t i = 0; i < len_sw_sw; i++) {
            if (ct_sw_sw[i] != ct_sw_hw[i]) {
                PIPELINE_LOG("         First mismatch at byte %u: sw=0x%02X, hw=0x%02X (block %u, word %u, lane %u)\r\n",
                             (unsigned int)i, ct_sw_sw[i], ct_sw_hw[i],
                             (unsigned int)(i / 16), (unsigned int)((i % 16) / 4), (unsigned int)(i % 4));
                break;
            }
        }
        return PIPELINE_ERR_VERIFY_MISMATCH;
    }

    /* Verifica paridade: Caso 4 (LZSS HW -> AES HW) deve igualar Caso 2 (LZSS HW -> AES SW) */
    if (len_hw_hw != len_hw_sw || memcmp(ct_hw_hw, ct_hw_sw, len_hw_sw) != 0) {
        PIPELINE_LOG("[VERIFY] ERROR: Ciphertext mismatch between Case 4 (HW/HW) and Case 2 (HW/SW)!\r\n");
        PIPELINE_LOG("         len_hw_sw=%u, len_hw_hw=%u\r\n", (unsigned int)len_hw_sw, (unsigned int)len_hw_hw);
        PIPELINE_LOG("         ct_hw_sw  [0..15]:");
        for (size_t i = 0; i < 16 && i < len_hw_sw; i++) PIPELINE_LOG(" %02X", ct_hw_sw[i]);
        PIPELINE_LOG("\r\n         ct_hw_hw  [0..15]:");
        for (size_t i = 0; i < 16 && i < len_hw_hw; i++) PIPELINE_LOG(" %02X", ct_hw_hw[i]);
        PIPELINE_LOG("\r\n");
        for (size_t i = 0; i < len_hw_sw; i++) {
            if (ct_hw_sw[i] != ct_hw_hw[i]) {
                PIPELINE_LOG("         First mismatch at byte %u: sw=0x%02X, hw=0x%02X (block %u, word %u, lane %u)\r\n",
                             (unsigned int)i, ct_hw_sw[i], ct_hw_hw[i],
                             (unsigned int)(i / 16), (unsigned int)((i % 16) / 4), (unsigned int)(i % 4));
                break;
            }
        }
        return PIPELINE_ERR_VERIFY_MISMATCH;
    }

    /* Verifica loopback: decifra e descomprime a saida do Caso 4 conferindo com raw_in */
    int rc_rev = pipeline_reverse_frame(ct_hw_hw, len_hw_hw, recovered, sizeof(recovered), &rec_len);
    if (rc_rev != PIPELINE_SUCCESS || rec_len != raw_len || memcmp(raw_in, recovered, raw_len) != 0) {
        PIPELINE_LOG("[VERIFY] ERROR: Reverse loopback on Case 4 output failed or payload corrupted!\r\n");
        return PIPELINE_ERR_VERIFY_MISMATCH;
    }

    if (out_res != NULL) {
        out_res->scen[0] = m1;
        out_res->scen[1] = m2;
        out_res->scen[2] = m3;
        out_res->scen[3] = m4;
        out_res->pl_tested = true;
    }

    if (compact_log) {
        PIPELINE_LOG("[HIL_BENCH] Seq:%u Prof:%s Raw:%uB | C1:%u/0cyc(%uB) C2:%u/%ucyc(%uB) C3:%u/%ucyc(%uB) C4:%u/%u+%ucyc(%uB)\r\n",
                     (unsigned int)seq_id,
                     label,
                     (unsigned int)raw_len,
                     (unsigned int)m1.total_cycles, (unsigned int)m1.comp_len,
                     (unsigned int)m2.total_cycles, (unsigned int)m2.comp_hw_cycles, (unsigned int)m2.comp_len,
                     (unsigned int)m3.total_cycles, (unsigned int)m3.crypt_hw_cycles, (unsigned int)m3.comp_len,
                     (unsigned int)m4.total_cycles, (unsigned int)m4.comp_hw_cycles, (unsigned int)m4.crypt_hw_cycles, (unsigned int)m4.comp_len);
    } else {
        PIPELINE_LOG("[VERIFY] 4-Scenario Bit-Exact Parity & Loopback Verified! (Profile: %s | Raw: %u B | SW Comp: %u B | HW Comp: %u B)\r\n",
                     label, (unsigned int)raw_len, (unsigned int)m1.comp_len, (unsigned int)m4.comp_len);
        PIPELINE_LOG("         Case 1 (SW/SW): %u CPU cyc\r\n", (unsigned int)m1.total_cycles);
        PIPELINE_LOG("         Case 2 (HW/SW): %u CPU cyc (LZSS PL: %u cyc)\r\n",
                     (unsigned int)m2.total_cycles, (unsigned int)m2.comp_hw_cycles);
        PIPELINE_LOG("         Case 3 (SW/HW): %u CPU cyc (AES  PL: %u cyc)\r\n",
                     (unsigned int)m3.total_cycles, (unsigned int)m3.crypt_hw_cycles);
        PIPELINE_LOG("         Case 4 (HW/HW): %u CPU cyc (LZSS PL: %u cyc, AES PL: %u cyc)\r\n",
                     (unsigned int)m4.total_cycles, (unsigned int)m4.comp_hw_cycles, (unsigned int)m4.crypt_hw_cycles);
    }

    return PIPELINE_SUCCESS;
}

int pipeline_verify_all_scenarios(const uint8_t *raw_in, size_t raw_len) {
    return pipeline_verify_profile_scenarios("Custom", 0x0001U, raw_in, raw_len, false, NULL);
}
