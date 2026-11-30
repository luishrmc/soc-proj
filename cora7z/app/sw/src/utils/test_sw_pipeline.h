/**
 * @file test_sw_pipeline.h
 * @brief Suite de testes unitarios e varredura de benchmark para o pipeline PS/PL.
 */

#ifndef TEST_SW_PIPELINE_H
#define TEST_SW_PIPELINE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Executa todos os testes unitarios e imprime o relatorio no console.
 *
 * Etapas:
 *   1. Verificacao de 4 blocos AES-128-CTR conforme NIST SP 800-38A.
 *   2. Teste de fidelidade em ida e volta (compressao e descompressao LZSS).
 *   3. Teste de estresse em fronteiras de buffer (0 B, comprimentos impares, 1024 B).
 *   4. Loopback completo Compress-then-Encrypt -> Decrypt-then-Decompress.
 *   5. Paridade nos 4 cenarios de hardware para perfis Dynamic e Chaotic (1024 B).
 *
 * @return 0 se todos os testes passarem, ou quantidade de falhas encontrada.
 */
int test_sw_pipeline_run_all(void);

/**
 * @brief Executa varredura de benchmark de 12 combinacoes (3 perfis x 4 cenarios) em 1024 B.
 *
 * Executa os 4 cenarios (SW/SW, HW/SW, SW/HW, HW/HW) sobre os perfis Quiescent,
 * Dynamic e Chaotic (1024 B), validando paridade exata de texto cifrado,
 * reconstrucao em loopback e ciclos PMU/PL.
 *
 * @return 0 se todas as 12 combinacoes passarem, ou contagem de falhas.
 */
int test_sw_pipeline_benchmark_sweep(void);

#ifdef __cplusplus
}
#endif

#endif /* TEST_SW_PIPELINE_H */
