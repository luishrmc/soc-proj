/**
 * @file lzss_sw.h
 * @brief Motor de compressao e descompressao LZSS sem alocacao dinamica para ARM Cortex-A9.
 *
 * Implementa um compressor e descompressor LZSS por janela deslizante para quadros
 * de telemetria (64 B a 1024 B), sem uso de heap (malloc) e com alinhamento de
 * 32 bits para a cache D-cache.
 */

#ifndef LZSS_SW_H
#define LZSS_SW_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Codigos de retorno de status */
#define LZSS_SUCCESS                 0
#define LZSS_ERR_BUFFER_OVERFLOW    -1
#define LZSS_ERR_INVALID_PARAM      -2
#define LZSS_ERR_CORRUPT_DATA       -3

/* Limites da janela deslizante e das correspondencias */
#define LZSS_WINDOW_SIZE            256U   /* Janela de retrocesso de 8 bits (256 B) */
#define LZSS_MIN_MATCH              3U     /* Comprimento minimo de correspondencia (bytes) */
#define LZSS_MAX_MATCH              258U   /* Comprimento maximo de correspondencia (3 + 255) */
#define LZSS_MAX_FRAME_SIZE         2048U  /* Capacidade maxima suportada por quadro */

/**
 * @brief Area de trabalho estatica pre-alocada para compressao LZSS.
 *        Alinhada em 32 bits para coincidir com linhas da cache L1 de dados do Cortex-A9.
 */
typedef struct __attribute__((aligned(4))) {
    uint32_t scratch_word;                     /* Preenchimento de alinhamento */
    uint8_t  window[LZSS_WINDOW_SIZE];         /* Buffer de referencia da janela deslizante */
} lzss_workspace_t;

/**
 * @brief Comprime um fluxo bruto de bytes usando LZSS com janela deslizante.
 *
 * Grava o comprimento original em um cabecalho Big-Endian de 16 bits, seguido
 * por blocos de 8 tokens regidos por uma mascara de flags de 1 byte:
 *   - Bit de flag = 0: token literal de 1 byte.
 *   - Bit de flag = 1: token de correspondencia de 2 bytes (distancia - 1, comprimento - 3).
 *
 * @param[in]     src      Ponteiro para o buffer de entrada bruto.
 * @param[in]     src_len  Tamanho da entrada em bytes (ate 65535).
 * @param[out]    dst      Ponteiro para o buffer de destino comprimido.
 * @param[in,out] dst_len  Na entrada: capacidade maxima de dst.
 *                         Na saida: quantidade real de bytes gravados em dst.
 * @param[in]     ws       Ponteiro para a area de trabalho estatica (sem alocacao dinamica).
 * @return LZSS_SUCCESS em sucesso, ou codigo de erro negativo.
 */
int lzss_compress(const uint8_t *src,
                  size_t src_len,
                  uint8_t *dst,
                  size_t *dst_len,
                  lzss_workspace_t *ws);

/**
 * @brief Descomprime um fluxo codificado em LZSS de volta para os bytes originais.
 *
 * Le o cabecalho de 16 bits com o comprimento original e reconstroi os dados
 * exatos sem exigir memoria dinamica ou area de trabalho externa.
 *
 * @param[in]     src      Ponteiro para o buffer comprimido de entrada.
 * @param[in]     src_len  Tamanho do fluxo comprimido em bytes.
 * @param[out]    dst      Ponteiro para o buffer de destino dos dados reconstruidos.
 * @param[in,out] dst_len  Na entrada: capacidade maxima de dst.
 *                         Na saida: quantidade real de bytes descomprimidos.
 * @return LZSS_SUCCESS em sucesso, ou codigo de erro negativo.
 */
int lzss_decompress(const uint8_t *src,
                    size_t src_len,
                    uint8_t *dst,
                    size_t *dst_len);

#ifdef __cplusplus
}
#endif

#endif /* LZSS_SW_H */
