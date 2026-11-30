/******************************************************************************
* Empresa:       UFMG / Laboratorio de Sistemas Embarcados e SoC
* Projeto:       Benchmark Heterogeneo PS/PL (Compressao e Cifragem) no Zynq-7010
* SoC Alvo:      Xilinx Zynq-7010 (Digilent Cora Z7-10)
* Ferramentas:   Vitis 2026.1 Unified / ARM GCC 13.x
* Arquivo:       main.c
* Descricao:     Firmware bare-metal principal no Cortex-A9 (Core 0).
*                Calibra a PMU, valida o modelo de referencia AES-CTR contra
*                vetores NIST SP 800-38A, dispara rajadas do ESP32 via PMOD JA1
*                e executa ingestao SPI com bufferizacao sem perda.
******************************************************************************/

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "xil_printf.h"
#include "xil_io.h"
#include "xparameters.h"
#include "sleep.h"
#include "comms/axi_spi_receiver.h"
#include "crypto/aes_ctr.h"
#include "pipeline/pipeline_mgr.h"
#include "utils/telemetry_dataset.h"
#include "utils/test_sw_pipeline.h"

/** @brief Identifica o perfil de entropia comparando a carga util com o conjunto embarcado. */
static const char *identify_entropy_profile(const uint8_t *payload, size_t len) {
    if (payload != NULL && len == TELEMETRY_PAYLOAD_SIZE) {
        for (size_t i = 0; i < TELEMETRY_DATASET_FRAME_COUNT; i++) {
            if (memcmp(payload, g_telemetry_dataset[i].payload, TELEMETRY_PAYLOAD_SIZE) == 0) {
                return telemetry_profile_name(g_telemetry_dataset[i].profile);
            }
        }
    }
    return "Custom";
}

/* ========================================================================= */
/* Disparo por hardware via GPIO EMIO do PS para o injetor de dados ESP32    */
/* PMOD JA Pino 1 (Pino Y18 do encapsulamento, Banco 34, 3.3V LVCMOS)        */
/* Pulso ativo em nivel baixo enviado ao pino BTN_TRIGGER (GPIO 32) do ESP32 */
/* ========================================================================= */
#define PS_GPIO_BASEADDR       0xE000A000U
#define PS_GPIO_DATA_2_OFFSET  0x0048U  /* Dados do Banco 2 (EMIO [31:0]) */
#define PS_GPIO_DIRM_2_OFFSET  0x0284U  /* Direcao do Banco 2 */
#define PS_GPIO_OEN_2_OFFSET   0x0288U  /* Habilitacao de saida do Banco 2 */

/** @brief Configura o pino EMIO 0 (Banco 2) como saida em nivel alto (repouso). */
static void esp32_trigger_init(void) {
    /* Define bit 0 do Banco 2 (EMIO pino 0) como saida */
    uint32_t dirm = Xil_In32(PS_GPIO_BASEADDR + PS_GPIO_DIRM_2_OFFSET);
    Xil_Out32(PS_GPIO_BASEADDR + PS_GPIO_DIRM_2_OFFSET, dirm | 0x01U);

    /* Habilita o driver de saida para o bit 0 do Banco 2 */
    uint32_t oen = Xil_In32(PS_GPIO_BASEADDR + PS_GPIO_OEN_2_OFFSET);
    Xil_Out32(PS_GPIO_BASEADDR + PS_GPIO_OEN_2_OFFSET, oen | 0x01U);

    /* Estado de repouso: ALTO (inativo para entrada ativa em baixo com pull-up) */
    uint32_t data = Xil_In32(PS_GPIO_BASEADDR + PS_GPIO_DATA_2_OFFSET);
    Xil_Out32(PS_GPIO_BASEADDR + PS_GPIO_DATA_2_OFFSET, data | 0x01U);
}

/** @brief Emite pulso ativo em baixo de 250 us para disparar uma rajada SPI no ESP32. */
static void trigger_esp32_burst(void) {
    /* Coloca em BAIXO (GPIO 32 do ESP32 dispara na borda de descida com trava de 50 ms) */
    uint32_t data = Xil_In32(PS_GPIO_BASEADDR + PS_GPIO_DATA_2_OFFSET);
    Xil_Out32(PS_GPIO_BASEADDR + PS_GPIO_DATA_2_OFFSET, data & ~0x01U);

    /* Pulso curto de 250 us evita bloquear antes da chegada do Quadro 0 (~4,14 ms a 2 MHz) */
    usleep(250);

    /* Retorna para nivel ALTO (repouso) */
    data = Xil_In32(PS_GPIO_BASEADDR + PS_GPIO_DATA_2_OFFSET);
    Xil_Out32(PS_GPIO_BASEADDR + PS_GPIO_DATA_2_OFFSET, data | 0x01U);
}

/* ========================================================================= */
/* Rotinas da Unidade de Monitoramento de Desempenho (PMU / CP15) Cortex-A9  */
/* ========================================================================= */

/**
 * @brief Inicializa e habilita a PMU do Cortex-A9.
 *        Habilita PMCCNTR e reinicia o contador de ciclos.
 */
static inline void pmu_enable(void) {
    /* PMCR: habilita todos os contadores (bit 0) e zera o contador de ciclos (bit 2) */
    uint32_t pmcr_val = (1U << 0) | (1U << 2);
    __asm__ volatile("mcr p15, 0, %0, c9, c12, 0" :: "r"(pmcr_val));

    /* PMCNTENSET: habilita especificamente o registrador PMCCNTR (bit 31) */
    uint32_t enable_cc = (1U << 31);
    __asm__ volatile("mcr p15, 0, %0, c9, c12, 1" :: "r"(enable_cc));
}

/**
 * @brief Le o contador de ciclos de 32 bits da PMU (PMCCNTR) com barreiras ISB.
 * @return Contagem atual de ciclos de CPU em 32 bits.
 */
static inline uint32_t pmu_read_cycles(void) {
    uint32_t cycles;
    __asm__ volatile("isb; mrc p15, 0, %0, c9, c13, 0; isb" : "=r"(cycles) :: "memory");
    return cycles;
}

/**
 * @brief Calibra a sobrecarga de duas chamadas consecutivas a pmu_read_cycles().
 * @return Media da sobrecarga em ciclos de clock.
 */
static uint32_t pmu_calibrate(void) {
    uint32_t t_start, t_end;
    uint32_t sum = 0;
    uint32_t count = 0;
    const uint32_t iterations = 20;

    for (uint32_t i = 0; i < iterations; i++) {
        t_start = pmu_read_cycles();
        t_end   = pmu_read_cycles();
        if (t_end >= t_start) {
            sum += (t_end - t_start);
            count++;
        }
    }

    return (count > 0U) ? (sum / count) : 0U;
}

/* Definicoes da interface DEVCFG para auditoria do estado da FPGA (PL) */
#define DEVCFG_BASEADDR          0xF8007000U
#define DEVCFG_INT_STS_OFFSET    0x0CU
#define DEVCFG_PCFG_DONE_MASK    (1U << 2)

/** @brief Consulta DEVCFG.INT_STS[PCFG_DONE] antes de acessar perifericos na PL. */
static inline bool is_pl_programmed(void) {
    uint32_t int_sts = Xil_In32(DEVCFG_BASEADDR + DEVCFG_INT_STS_OFFSET);
    return ((int_sts & DEVCFG_PCFG_DONE_MASK) != 0U);
}

/* ========================================================================= */
/* Autoteste da linha de base criptografica em software                      */
/* ========================================================================= */

/** @brief Valida o primeiro bloco NIST SP 800-38A F.5.1 usando aes128_ctr_crypt(). */
static bool test_software_aes_ctr(void) {
    /* Vetor de referencia NIST SP 800-38A Secao F.5.1 (chave de 128 bits) */
    static const uint8_t key[16] = {
        0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
        0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
    };
    static const uint8_t iv[16] = {
        0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
        0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff
    };
    static const uint8_t plaintext[16] = {
        0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
        0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a
    };
    static const uint8_t expected_cipher[16] = {
        0x87, 0x4d, 0x61, 0x91, 0xb6, 0x20, 0xe3, 0x26,
        0x1b, 0xef, 0x68, 0x64, 0x99, 0x0d, 0xb6, 0xce
    };

    uint8_t ciphertext[16];
    aes128_ctr_ctx_t ctx;

    aes128_ctr_init(&ctx, key, iv);
    aes128_ctr_crypt(&ctx, plaintext, ciphertext, 16);

    if (memcmp(ciphertext, expected_cipher, 16) == 0) {
        xil_printf("[TEST] SW AES-128-CTR NIST SP 800-38A Golden Vector: PASS\r\n");
        return true;
    } else {
        xil_printf("[TEST] SW AES-128-CTR NIST SP 800-38A Golden Vector: FAIL\r\n");
        return false;
    }
}

/* ========================================================================= */
/* Ponto de entrada da aplicacao bare-metal                                  */
/* ========================================================================= */

int main(void) {
    xil_printf("\r\n");
    xil_printf("================================================================\r\n");
    xil_printf("  Digilent Cora Z7-10: SoC PS/PL Baseline Firmware Initialized  \r\n");
    xil_printf("  ARM Cortex-A9 Core 0 @ 650 MHz (Bare-Metal Standalone BSP)    \r\n");
    xil_printf("================================================================\r\n\r\n");

    /* Inicializa e calibra a PMU ARM */
    pmu_enable();
    uint32_t pmu_overhead = pmu_calibrate();
    pipeline_set_pmu_overhead(pmu_overhead);
    xil_printf("[PMU] Performance Monitor Unit initialized.\r\n");
    xil_printf("[PMU] Average PMCCNTR read overhead: %d CPU cycles\r\n\r\n", (int)pmu_overhead);

    /* Verifica estado da logica programavel (PL) */
    if (is_pl_programmed()) {
        xil_printf("[DEVCFG] FPGA fabric (PL) is programmed (PCFG_DONE = 1).\r\n");
    } else {
        xil_printf("[DEVCFG] Note: FPGA fabric (PL) is not yet programmed.\r\n");
    }

    /* Executa autoteste criptografico em software */
    test_software_aes_ctr();

    /* Executa suite de verificacao do pipeline */
    test_sw_pipeline_run_all();

    /* Inicializa o gerenciador do pipeline Compress-then-Encrypt */
    pipeline_init();

    /* Executa varredura de benchmark de 12 combinacoes (3 perfis x 4 cenarios) */
    test_sw_pipeline_benchmark_sweep();

    /* Inicializa linha autonoma de disparo do ESP32 (PMOD JA Pino 1 -> ESP32 GPIO 32) */
    esp32_trigger_init();
    xil_printf("[TRIGGER] PS EMIO GPIO Initialized on PMOD JA Pin 1 (Package Pin Y18).\r\n");
    xil_printf("[TRIGGER] Connected to ESP32 GPIO 32 for automatic burst control.\r\n\r\n");

    /* Laco ativo de ingestao SPI e benchmark */
    xil_printf("================================================================\r\n");
    xil_printf("  [SPI_RX] Listening for incoming packets from ESP32 on J7...\r\n");
    xil_printf("  Pinout: SCLK=H15 (J7.3), MOSI=T12 (J7.4), MISO=W15 (J7.1), SS=F16 (J7.5)\r\n");
    xil_printf("================================================================\r\n\r\n");

    /* Confirma PCFG_DONE=1 antes de acessar AXI Quad SPI via M_AXI_GP0 */
    if (!is_pl_programmed()) {
        xil_printf("[AXI_SPI] WARNING: PL bitstream is NOT loaded (PCFG_DONE=0).\r\n");
        xil_printf("[AXI_SPI] Cannot initialize AXI Quad SPI at 0x%08X without PL bitstream.\r\n",
                   (unsigned int)AXI_SPI_DEFAULT_BASEADDR);
        xil_printf("[AXI_SPI] Waiting for PL to be programmed via JTAG/DevC...\r\n");
        while (!is_pl_programmed()) {
            usleep(100000);
        }
        xil_printf("[AXI_SPI] PL bitstream detected! Proceeding with initialization.\r\n");
    }

    /* Inicializa AXI Quad SPI em modo escravo Mode 0 */
    axi_spi_init(AXI_SPI_DEFAULT_BASEADDR);
    xil_printf("[AXI_SPI] AXI Quad SPI core at 0x%08X initialized in Slave Mode 0.\r\n",
               (unsigned int)AXI_SPI_DEFAULT_BASEADDR);

    /* Dispara a primeira rajada automaticamente (pulso 250 us -> entrada imediata em RX) */
    xil_printf("[TRIGGER] Emitting initial active-low pulse (250 us) to ESP32 on PMOD JA1...\r\n");
    trigger_esp32_burst();

    /* Invariante de bufferizacao de rajada: recebe os 30 quadros e prepara ACK sem imprimir
     * ou rodar o benchmark durante o intervalo entre quadros, evitando perda na FIFO RX. */
    #define HIL_BURST_CAPACITY 30U
    typedef struct {
        uint16_t seq_id;
        uint16_t payload_len;
        uint8_t  payload[SPI_MAX_PAYLOAD_LEN];
    } burst_slot_t;

    static burst_slot_t s_burst_buf[HIL_BURST_CAPACITY] __attribute__((aligned(4)));
    static TelemetryFrame rx_frame __attribute__((aligned(4)));
    static axi_spi_metrics_t metrics = {0};
    size_t burst_count = 0U;
    uint32_t burst_idle_ticks = 0U;
    uint32_t hb_ticks = 0U;

    while (1) {
        int rc = axi_spi_read_frame(AXI_SPI_DEFAULT_BASEADDR, &rx_frame, 5000U);
        if (rc == 0) {
            metrics.total_packets_received++;
            metrics.valid_packets++;
            uint16_t rx_seq = ntohs(rx_frame.seq_id);
            uint16_t rx_len = ntohs(rx_frame.payload_len);

            /* Carrega ACK (0x81) imediatamente (< 50 us) e armazena o quadro em RAM */
            axi_spi_stage_ack(AXI_SPI_DEFAULT_BASEADDR, rx_seq, 0x00U);

            if (rx_len > 0U && rx_len <= SPI_MAX_PAYLOAD_LEN && burst_count < HIL_BURST_CAPACITY) {
                s_burst_buf[burst_count].seq_id = rx_seq;
                s_burst_buf[burst_count].payload_len = rx_len;
                memcpy(s_burst_buf[burst_count].payload, rx_frame.payload, (size_t)rx_len);
                burst_count++;
            }
            burst_idle_ticks = 0U;
        } else if (rc == -1) {
            metrics.timeouts++;
            if (burst_count > 0U) {
                burst_idle_ticks++;
            }
        } else if (rc == -2) {
            metrics.total_packets_received++;
            metrics.frame_errors++;
            burst_idle_ticks = 0U;
            xil_printf("[SPI_RX] Frame Error! Bad EOF delimiter (expected 0x5A, got 0x%02X) [Err: %u/%u]\r\n",
                       (unsigned int)rx_frame.eof_delim,
                       (unsigned int)metrics.frame_errors,
                       (unsigned int)metrics.total_packets_received);
        } else if (rc == -3) {
            metrics.total_packets_received++;
            metrics.crc_mismatches++;
            burst_idle_ticks = 0U;
            xil_printf("[SPI_RX] Checksum Error! CRC mismatch (Recv: 0x%04X) [CRC Err: %u/%u]\r\n",
                       (unsigned int)rx_frame.crc16,
                       (unsigned int)metrics.crc_mismatches,
                       (unsigned int)metrics.total_packets_received);
        } else if (rc == -4) {
            metrics.total_packets_received++;
            metrics.len_errors++;
            burst_idle_ticks = 0U;
            xil_printf("[SPI_RX] Length Error! Oversized payload_len=%u (> %u) [LenErr: %u/%u]\r\n",
                       (unsigned int)ntohs(rx_frame.payload_len),
                       (unsigned int)SPI_MAX_PAYLOAD_LEN,
                       (unsigned int)metrics.len_errors,
                       (unsigned int)metrics.total_packets_received);
        }

        /* Avalia a rajada completa de 30 quadros (ou parcial apos intervalo ocioso) fora da janela SPI */
        if (burst_count >= HIL_BURST_CAPACITY || (burst_count > 0U && burst_idle_ticks >= 40U)) {
            xil_printf("[BURST] Captured %u/%u frames (CRC Err: %u | Frame Err: %u | Len Err: %u). Running 4-scenario eval...\r\n",
                       (unsigned int)burst_count,
                       (unsigned int)HIL_BURST_CAPACITY,
                       (unsigned int)metrics.crc_mismatches,
                       (unsigned int)metrics.frame_errors,
                       (unsigned int)metrics.len_errors);

            for (size_t i = 0; i < burst_count; i++) {
                const char *prof_name = identify_entropy_profile(s_burst_buf[i].payload,
                                                                 (size_t)s_burst_buf[i].payload_len);
                int pipe_rc = pipeline_verify_profile_scenarios(prof_name,
                                                                s_burst_buf[i].seq_id,
                                                                s_burst_buf[i].payload,
                                                                (size_t)s_burst_buf[i].payload_len,
                                                                true,
                                                                NULL);
                if (pipe_rc != PIPELINE_SUCCESS) {
                    xil_printf("[SPI_RX] Seq: %u | Prof: %s | 4-Scenario Error: %d\r\n",
                               (unsigned int)s_burst_buf[i].seq_id,
                               prof_name,
                               pipe_rc);
                }
            }

            axi_spi_reset_rx_fifo(AXI_SPI_DEFAULT_BASEADDR);
            burst_count = 0U;
            burst_idle_ticks = 0U;
            hb_ticks = 0U;
        }

        hb_ticks++;
        if (burst_count == 0U && hb_ticks >= 2000U) {
            hb_ticks = 0;
            uint32_t spisr = Xil_In32(AXI_SPI_DEFAULT_BASEADDR + SPI_REG_SPISR);
            uint32_t fifo_cnt = axi_spi_rx_count(AXI_SPI_DEFAULT_BASEADDR);
            xil_printf("[CORA_Z7] Standby | J7 SPI Listening | SPISR=0x%02X | FIFO=%u | Valid: %u | CRC Err: %u | Frame Err: %u | Len Err: %u\r\n",
                       (unsigned int)spisr,
                       (unsigned int)fifo_cnt,
                       (unsigned int)metrics.valid_packets,
                       (unsigned int)metrics.crc_mismatches,
                       (unsigned int)metrics.frame_errors,
                       (unsigned int)metrics.len_errors);

            /* Dispara a proxima rajada enquanto o enlace estiver ocioso */
            xil_printf("[CORA_Z7] Triggering burst on ESP32 via PMOD JA1...\r\n");
            trigger_esp32_burst();
        }
    }

    return 0;
}
