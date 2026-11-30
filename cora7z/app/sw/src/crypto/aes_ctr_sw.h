/**
 * @file aes_ctr_sw.h
 * @brief Interface de alto nivel para o motor criptografico AES-128-CTR (NIST SP 800-38A).
 *
 * Encapsula a execucao FIPS-197 em modo contador (CTR) com incremento Big-Endian
 * de 128 bits, operando sem padding adicional e incluindo autoteste com vetores NIST.
 */

#ifndef AES_CTR_SW_H
#define AES_CTR_SW_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AES_CTR_KEY_SIZE    16U   /* Chave simetrica de 128 bits (16 bytes) */
#define AES_CTR_BLOCK_SIZE  16U   /* Tamanho do bloco de 128 bits (16 bytes) */

#define AES_CTR_SUCCESS      0
#define AES_CTR_ERR_PARAM   -1
#define AES_CTR_ERR_SELFTEST -2

/**
 * @brief Cifra ou decifra um fluxo de bytes de comprimento arbitrario via AES-128-CTR.
 *
 * No modo CTR, cifragem e decifragem sao identicas (XOR com o keystream gerado
 * pela cifragem do contador de 128 bits), sem necessidade de padding de bloco.
 *
 * @param[in]  key           Chave simetrica AES-128 de 16 bytes.
 * @param[in]  nonce_counter Bloco contador inicial de 16 bytes (Nonce + Contador).
 * @param[in]  src           Ponteiro para o buffer de entrada (texto claro ou cifrado).
 * @param[out] dst           Ponteiro para o buffer de saida (texto cifrado ou claro).
 * @param[in]  len           Comprimento dos dados em bytes.
 * @return AES_CTR_SUCCESS em sucesso, ou codigo de erro negativo.
 */
int aes_128_ctr_crypt(const uint8_t key[AES_CTR_KEY_SIZE],
                      const uint8_t nonce_counter[AES_CTR_BLOCK_SIZE],
                      const uint8_t *src,
                      uint8_t *dst,
                      size_t len);

/**
 * @brief Executa autoteste interno contra os vetores da secao F.5.1 do NIST SP 800-38A.
 *
 * Valida todos os 4 blocos oficiais de 16 bytes (cifragem e decifragem) com a chave e IV NIST.
 *
 * @return AES_CTR_SUCCESS (0) em correspondencia exata, ou codigo negativo em falha.
 */
int aes_128_ctr_self_test(void);

#ifdef __cplusplus
}
#endif

#endif /* AES_CTR_SW_H */
