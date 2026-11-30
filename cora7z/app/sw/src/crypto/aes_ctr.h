/**
 * @file aes_ctr.h
 * @brief Implementacao de referencia do AES-128 em modo contador (AES-CTR).
 *
 * Implementa cifragem e decifragem AES-128-CTR conforme NIST SP 800-38A,
 * executavel em bare-metal e em host sem alocacao dinamica de memoria.
 */

#ifndef AES_CTR_H
#define AES_CTR_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AES_BLOCK_SIZE     16U
#define AES128_KEY_SIZE    16U

typedef struct {
    uint32_t round_keys[44];    /* 11 chaves de rodada * 4 palavras de 32 bits */
    uint8_t  counter[AES_BLOCK_SIZE]; /* Bloco contador atual de 128 bits */
} aes128_ctr_ctx_t;

/**
 * @brief Inicializa o contexto AES-128-CTR com a chave e o bloco contador/IV inicial.
 *
 * @param ctx Ponteiro para a estrutura de contexto a preencher.
 * @param key Chave simetrica de 16 bytes (128 bits).
 * @param iv  Bloco contador inicial de 16 bytes (nonce + contador de 32 bits).
 */
void aes128_ctr_init(aes128_ctr_ctx_t *ctx, const uint8_t key[AES128_KEY_SIZE], const uint8_t iv[AES_BLOCK_SIZE]);

/**
 * @brief Cifra ou decifra um fluxo de dados usando AES-128-CTR.
 *        No modo CTR, cifragem e decifragem sao operacoes simetricas via XOR.
 *
 * @param ctx Ponteiro para o contexto AES-128-CTR inicializado.
 * @param src Ponteiro para os dados de entrada (texto claro ou cifrado).
 * @param dst Ponteiro para o buffer de saida (texto cifrado ou claro).
 * @param len Comprimento dos dados em bytes.
 */
void aes128_ctr_crypt(aes128_ctr_ctx_t *ctx, const uint8_t *src, uint8_t *dst, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* AES_CTR_H */
