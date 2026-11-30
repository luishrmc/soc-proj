/**
 * @file pipeline_mgr.h
 * @brief Gerenciador do pipeline heterogeneo PS/PL Compress-then-Encrypt (LZSS + AES-128-CTR).
 *
 * Fornece interface bare-metal unificada para a linha de base em software puro
 * e para os aceleradores em hardware via BRAM de porta dupla no Zynq-7000.
 *
 * Cenarios suportados:
 *   Caso 1: Software puro (LZSS SW -> AES-128-CTR SW)
 *   Caso 2: Offload de compressao (LZSS PL -> AES-128-CTR SW)
 *   Caso 3: Offload de cifragem (LZSS SW -> AES-128-CTR PL)
 *   Caso 4: Aceleracao completa em hardware (LZSS PL -> AES-128-CTR PL)
 */

#ifndef PIPELINE_MGR_H
#define PIPELINE_MGR_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================= */
/* Codigos de status e erro                                                  */
/* ========================================================================= */
#define PIPELINE_SUCCESS              0
#define PIPELINE_ERR_PARAM           -1
#define PIPELINE_ERR_COMPRESSION     -2
#define PIPELINE_ERR_ENCRYPTION      -3
#define PIPELINE_ERR_OVERFLOW        -4
#define PIPELINE_ERR_PL_NOT_READY    -5
#define PIPELINE_ERR_LZSS_TIMEOUT    -6
#define PIPELINE_ERR_AES_TIMEOUT     -7
#define PIPELINE_ERR_VERIFY_MISMATCH -8

/* Capacidade maxima de quadro e de buffer BRAM (bytes) */
#define PIPELINE_MAX_FRAME_SIZE      2048U
#define ACCEL_BRAM_CAPACITY_BYTES    2048U

#ifndef AES_CTR_BLOCK_SIZE
#define AES_CTR_BLOCK_SIZE           16U
#endif

/* ========================================================================= */
/* Mapa de enderecos de hardware (ADR-012, ADR-017)                          */
/* ========================================================================= */

/* Enderecos base abstratos dos aceleradores */
#define LZSS_ACCEL_BASE_ADDR         0x40000000U
#define AES_ACCEL_BASE_ADDR          0x40010000U

/* Deslocamentos das janelas BRAM relativos ao endereco base */
#define ACCEL_BRAM_IN_OFFSET         0x0000U
#define ACCEL_BRAM_OUT_OFFSET        0x2000U

/* Enderecos base fisicos das BRAMs (controladores AXI BRAM Porta A) */
#ifdef XPAR_AXI_BRAM_CTRL_LZSS_IN_BASEADDR
  #define LZSS_BRAM_IN_BASEADDR      XPAR_AXI_BRAM_CTRL_LZSS_IN_BASEADDR
#else
  #define LZSS_BRAM_IN_BASEADDR      0x40000000U
#endif

#ifdef XPAR_AXI_BRAM_CTRL_LZSS_OUT_BASEADDR
  #define LZSS_BRAM_OUT_BASEADDR     XPAR_AXI_BRAM_CTRL_LZSS_OUT_BASEADDR
#else
  #define LZSS_BRAM_OUT_BASEADDR     0x40002000U
#endif

#ifdef XPAR_AXI_BRAM_CTRL_AES_IN_BASEADDR
  #define AES_BRAM_IN_BASEADDR       XPAR_AXI_BRAM_CTRL_AES_IN_BASEADDR
#else
  #define AES_BRAM_IN_BASEADDR       0x40010000U
#endif

#ifdef XPAR_AXI_BRAM_CTRL_AES_OUT_BASEADDR
  #define AES_BRAM_OUT_BASEADDR      XPAR_AXI_BRAM_CTRL_AES_OUT_BASEADDR
#else
  #define AES_BRAM_OUT_BASEADDR      0x40012000U
#endif

/* Enderecos base fisicos dos CSRs dos aceleradores (escravos AXI4-Lite) */
#ifdef XPAR_LZSS_ACCEL_0_BASEADDR
  #define LZSS_CSR_BASEADDR          XPAR_LZSS_ACCEL_0_BASEADDR
#else
  #define LZSS_CSR_BASEADDR          0x43C00000U
#endif

#ifdef XPAR_AES_ACCEL_0_BASEADDR
  #define AES_CSR_BASEADDR           XPAR_AES_ACCEL_0_BASEADDR
#else
  #define AES_CSR_BASEADDR           0x43C10000U
#endif

/* ========================================================================= */
/* Deslocamentos de registradores e mascaras de bits                         */
/* ========================================================================= */

/* Deslocamentos padrao dos registradores de controle e status (alinhados em 32 bits) */
#define ACCEL_REG_CTRL               0x00U  /* Registrador de controle (RW) */
#define ACCEL_REG_STATUS             0x04U  /* Registrador de status (RO) */
#define ACCEL_REG_INPUT_LEN          0x08U  /* Tamanho da entrada em bytes (RW) */
#define ACCEL_REG_OUTPUT_LEN         0x0CU  /* Tamanho da saida em bytes (RO) */
#define ACCEL_REG_CYCLES             0x10U  /* Contador de ciclos em hardware (RO) */

/* Deslocamentos de chave e nonce/contador especificos do AES-128-CTR */
#define AES_REG_KEY0                 0x14U  /* Bytes da chave [0..3] (RW) */
#define AES_REG_KEY1                 0x18U  /* Bytes da chave [4..7] (RW) */
#define AES_REG_KEY2                 0x1CU  /* Bytes da chave [8..11] (RW) */
#define AES_REG_KEY3                 0x20U  /* Bytes da chave [12..15] (RW) */
#define AES_REG_IV0                  0x24U  /* Bytes do IV [0..3] (RW) */
#define AES_REG_IV1                  0x28U  /* Bytes do IV [4..7] (RW) */
#define AES_REG_IV2                  0x2CU  /* Bytes do IV [8..11] (RW) */
#define AES_REG_CTR_INIT             0x30U  /* Valor inicial do contador de 32 bits (RW) */

/* Mascaras do registrador de controle (ACCEL_REG_CTRL @ 0x00) */
#define ACCEL_CTRL_START             (1U << 0)  /* Pulso: inicia execucao do nucleo */
#define ACCEL_CTRL_RESET             (1U << 1)  /* Pulso: reinicio sincrono por software */
#define ACCEL_CTRL_IRQ_EN            (1U << 2)  /* Nivel: habilita interrupcao de hardware */

/* Mascaras do registrador de status (ACCEL_REG_STATUS @ 0x04) */
#define ACCEL_STATUS_BUSY            (1U << 0)  /* FSM do nucleo em processamento ativo */
#define ACCEL_STATUS_DONE            (1U << 1)  /* Execucao do nucleo concluida */
#define ACCEL_STATUS_ERROR           (1U << 2)  /* Erro de processamento ou enquadramento */

/* Limite de iteracoes do watchdog de polling dos aceleradores */
#define ACCEL_WATCHDOG_MAX_ITERS     1200000U

/* ========================================================================= */
/* Cenarios de execucao e metricas do pipeline                               */
/* ========================================================================= */

/**
 * @brief Cenarios de execucao para o benchmark heterogeneo PS/PL.
 */
typedef enum {
    PIPELINE_SCENARIO_SW_SW = 0,  /* Caso 1: Software puro (LZSS SW -> AES SW) */
    PIPELINE_SCENARIO_HW_SW = 1,  /* Caso 2: Offload de compressao (LZSS HW -> AES SW) */
    PIPELINE_SCENARIO_SW_HW = 2,  /* Caso 3: Offload de cifragem (LZSS SW -> AES HW) */
    PIPELINE_SCENARIO_HW_HW = 3   /* Caso 4: Aceleracao completa (LZSS HW -> AES HW) */
} pipeline_scenario_t;

/**
 * @brief Estrutura de metricas de desempenho e telemetria por quadro.
 */
typedef struct {
    uint32_t            raw_len;           /* Tamanho original nao comprimido (bytes) */
    uint32_t            comp_len;          /* Tamanho comprimido pelo LZSS (bytes) */
    uint32_t            crypt_len;         /* Tamanho cifrado pelo AES-128-CTR (bytes) */
    uint32_t            comp_cycles;       /* Ciclos PMU do Cortex-A9 gastos na compressao */
    uint32_t            crypt_cycles;      /* Ciclos PMU do Cortex-A9 gastos na cifragem */
    uint32_t            total_cycles;      /* Total de ciclos de CPU no pipeline */
    uint32_t            comp_hw_cycles;    /* Contador de ciclos na PL para LZSS (clock 100 MHz) */
    uint32_t            crypt_hw_cycles;   /* Contador de ciclos na PL para AES (clock 100 MHz) */
    uint32_t            comp_time_us;      /* Tempo de compressao em microssegundos */
    uint32_t            crypt_time_us;     /* Tempo de cifragem em microssegundos */
    uint32_t            total_time_us;     /* Tempo total do pipeline em microssegundos */
    float               compression_ratio; /* CR = 1.0 - (comp_len / raw_len) */
    float               throughput_mbs;    /* Vazao em MB/s com base na entrada original */
    pipeline_scenario_t scenario;          /* Cenario de execucao utilizado */
} pipeline_metrics_t;

/* ========================================================================= */
/* Prototipos das funcoes do driver                                          */
/* ========================================================================= */

/**
 * @brief Inicializa o gerenciador de pipeline e executa autoteste AES-128-CTR.
 * @return PIPELINE_SUCCESS (0) em sucesso, ou codigo de erro negativo.
 */
int pipeline_init(void);

/**
 * @brief Gera o bloco contador inicial (IV) do AES-128-CTR a partir do ID de sequencia.
 *
 * Insere seq_id em Big-Endian nos bytes 10-11 do nonce de 96 bits, com contador
 * inicial 0x00000001 nos bytes 12-15 conforme NIST SP 800-38A.
 *
 * @param[in]  seq_id Contador de sequencia de 16 bits do quadro.
 * @param[out] iv_out Buffer de 16 bytes que recebe o bloco contador inicializado.
 */
void pipeline_generate_frame_iv(uint16_t seq_id, uint8_t iv_out[AES_CTR_BLOCK_SIZE]);

/**
 * @brief Define o ID de sequencia ativo usado na derivacao dinamica do IV.
 * @param[in] seq_id Identificador de sequencia do quadro atual.
 */
void pipeline_set_frame_seq_id(uint16_t seq_id);

/**
 * @brief Retorna o ID de sequencia ativo atualmente configurado.
 * @return Contador de sequencia de 16 bits atual.
 */
uint16_t pipeline_get_frame_seq_id(void);

/**
 * @brief Registra a sobrecarga calibrada de leitura do PMCCNTR (em ciclos) para desconto.
 */
void pipeline_set_pmu_overhead(uint32_t overhead_cycles);

/**
 * @brief Verifica se o bitstream da logica programavel (PL) esta carregado.
 * @return true se PCFG_DONE=1, false caso contrario.
 */
bool pipeline_is_pl_ready(void);

/**
 * @brief Executa compressao LZSS em hardware (PL) via BRAM de porta dupla.
 *
 * Etapas:
 *   1. Transfere src para a BRAM de entrada do LZSS (escrita em rajada de 32 bits).
 *   2. Configura REG_INPUT_LEN e pulsa START em REG_CTRL.
 *   3. Faz polling em REG_STATUS ate DONE (protegido por watchdog).
 *   4. Le REG_OUTPUT_LEN, REG_CYCLES e drena a BRAM de saida do LZSS.
 *
 * @param[in]     src        Ponteiro para a carga util nao comprimida.
 * @param[in]     src_len    Comprimento da entrada em bytes (1..2048).
 * @param[out]    dst        Buffer de destino para a saida comprimida.
 * @param[in,out] dst_len    Capacidade de dst na entrada; bytes comprimidos na saida.
 * @param[out]    hw_cycles  Ponteiro que recebe a contagem de ciclos do hardware na PL.
 * @return PIPELINE_SUCCESS em sucesso, ou codigo de erro negativo.
 */
int pipeline_lzss_hw_compress(const uint8_t *src,
                              size_t src_len,
                              uint8_t *dst,
                              size_t *dst_len,
                              uint32_t *hw_cycles);

/**
 * @brief Executa cifragem AES-128-CTR em hardware (PL) via BRAM de porta dupla.
 *
 * Etapas:
 *   1. Programa chave de 128 bits, nonce de 96 bits e contador de 32 bits.
 *   2. Transfere src para a BRAM de entrada do AES (escrita em rajada de 32 bits).
 *   3. Configura REG_INPUT_LEN e pulsa START em REG_CTRL.
 *   4. Faz polling em REG_STATUS ate DONE (protegido por watchdog).
 *   5. Le REG_CYCLES e drena a BRAM de saida do AES para dst.
 *
 * @param[in]  key       Ponteiro para a chave simetrica de 16 bytes.
 * @param[in]  iv        Ponteiro para o bloco contador inicial de 16 bytes.
 * @param[in]  src       Ponteiro para a entrada em texto claro.
 * @param[in]  len       Comprimento em bytes (1..2048).
 * @param[out] dst       Buffer de destino para o texto cifrado.
 * @param[out] hw_cycles Ponteiro que recebe a contagem de ciclos do hardware na PL.
 * @return PIPELINE_SUCCESS em sucesso, ou codigo de erro negativo.
 */
int pipeline_aes_hw_crypt(const uint8_t *key,
                          const uint8_t *iv,
                          const uint8_t *src,
                          size_t len,
                          uint8_t *dst,
                          uint32_t *hw_cycles);

/**
 * @brief Executa o pipeline Compress-then-Encrypt em um cenario especifico.
 *
 * @param[in]  scenario    Cenario de execucao (SW_SW, HW_SW, SW_HW, HW_HW).
 * @param[in]  raw_in      Ponteiro para o buffer bruto de telemetria.
 * @param[in]  raw_len     Tamanho da entrada em bytes.
 * @param[out] cipher_out  Buffer de destino para o texto cifrado final.
 * @param[in]  max_out_len Capacidade do buffer cipher_out.
 * @param[out] final_len   Ponteiro que recebe o tamanho final do texto cifrado.
 * @param[out] metrics     Ponteiro que recebe ciclos, tempo e taxa de compressao.
 * @return PIPELINE_SUCCESS em sucesso, ou codigo de erro negativo.
 */
int pipeline_process_frame_scenario(pipeline_scenario_t scenario,
                                    const uint8_t *raw_in,
                                    size_t raw_len,
                                    uint8_t *cipher_out,
                                    size_t max_out_len,
                                    size_t *final_len,
                                    pipeline_metrics_t *metrics);

/**
 * @brief Processador padrao retrocompativel de quadros.
 * Seleciona automaticamente o Caso 4 (Hardware completo) se a PL estiver pronta,
 * ou recua para o Caso 1 (Software puro) se a FPGA nao estiver programada.
 */
int pipeline_process_frame(const uint8_t *raw_in,
                           size_t raw_len,
                           uint8_t *cipher_out,
                           size_t max_out_len,
                           size_t *final_len,
                           pipeline_metrics_t *metrics);

/**
 * @brief Executa o pipeline reverso (Decrypt-then-Decompress) para verificacao em loopback.
 */
int pipeline_reverse_frame(const uint8_t *cipher_in,
                           size_t cipher_len,
                           uint8_t *raw_out,
                           size_t max_out_len,
                           size_t *recovered_len);

/**
 * @brief Estrutura agregada de metricas para execucoes de paridade e benchmark nos 4 cenarios.
 */
typedef struct {
    pipeline_metrics_t scen[4]; /**< Metricas dos Casos 1..4 (SW/SW, HW/SW, SW/HW, HW/HW) */
    bool               pl_tested; /**< true quando os cenarios de hardware 2..4 foram executados */
} pipeline_4scen_result_t;

/**
 * @brief Rotina de verificacao e instrumentacao dos 4 cenarios por perfil de entropia.
 *
 * Executa os cenarios 1..4 sobre raw_in com o seq_id informado, valida a reconstrucao
 * reversa em SW e HW alem da paridade Caso 3 == Caso 1 e Caso 4 == Caso 2, emitindo
 * log detalhado [VERIFY] ou linha compacta [HIL_BENCH].
 *
 * @param[in]  profile_label Nome do perfil de entropia ("Quiescent", "Dynamic", "Chaotic").
 * @param[in]  seq_id        ID de sequencia do quadro para derivacao do nonce AES-128-CTR.
 * @param[in]  raw_in        Ponteiro para a carga util de teste.
 * @param[in]  raw_len       Comprimento da carga util em bytes.
 * @param[in]  compact_log   true para emitir linha unica compacta [HIL_BENCH].
 * @param[out] out_res       Ponteiro opcional para receber as metricas dos 4 cenarios.
 * @return PIPELINE_SUCCESS em equivalencia exata, ou codigo de erro negativo.
 */
int pipeline_verify_profile_scenarios(const char *profile_label,
                                      uint16_t seq_id,
                                      const uint8_t *raw_in,
                                      size_t raw_len,
                                      bool compact_log,
                                      pipeline_4scen_result_t *out_res);

/**
 * @brief Teste unitario de verificacao que valida paridade exata nos 4 cenarios.
 *
 * Executa os cenarios 1, 2, 3 e 4 sobre raw_in, compara os textos cifrados bit a bit
 * e valida a recuperacao em loopback.
 *
 * @param[in] raw_in  Ponteiro para a carga util de teste.
 * @param[in] raw_len Comprimento em bytes.
 * @return PIPELINE_SUCCESS em paridade exata, PIPELINE_ERR_VERIFY_MISMATCH em falha.
 */
int pipeline_verify_all_scenarios(const uint8_t *raw_in, size_t raw_len);

#ifdef __cplusplus
}
#endif

#endif /* PIPELINE_MGR_H */
