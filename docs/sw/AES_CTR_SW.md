# Módulo de Software: `aes_ctr_sw` (Cifragem AES-128-CTR em C11)
## Modelo de Referência NIST SP 800-38A para ARM Cortex-A9 a 650 MHz

Os arquivos [`aes_ctr_sw.c`](../../cora7z/app/sw/src/crypto/aes_ctr_sw.c) e [`aes_ctr_sw.h`](../../cora7z/app/sw/src/crypto/aes_ctr_sw.h) fornecem a implementação em C11 da cifra simétrica de bloco AES-128 operando no Modo Contador (CTR), servindo como padrão de referência funcional (*golden model*) e como componente de software dos Cenários 1 e 2.

---

## 1. Visão Geral e Propósito no Sistema

O módulo implementa a especificação **NIST FIPS-197** e **NIST SP 800-38A**:
1. **Linha de Base Criptográfica:** mensura o custo computacional imposto à CPU quando ela executa transformações de matriz de Galois, tabelas S-Box e expansão de chaves sequencialmente em software.
2. **Validação de Vetores de Ouro:** valida bit a bit a saída do acelerador de hardware na FPGA (`aes_accel.vhdl`) contra vetores oficiais do NIST e nos testes de paridade HIL (`Case 3 == Case 1`, `Case 4 == Case 2`).
3. **Simetria de Cifragem e Decifragem:** no modo CTR, a decifragem executa a mesma operação XOR com a mesma chave e o mesmo IV, permitindo verificar a integridade ponta a ponta via loopback reverso.

---

## 2. Assinatura das Funções e Interface de Chamada

```c
#include "aes_ctr_sw.h"

// Inicializa o contexto criptográfico com chave de 128 bits e IV
void aes_ctr_sw_init(aes_ctr_ctx_t *ctx, const uint8_t *key, const uint8_t *iv);

// Cifra ou decifra um bloco de texto plano/cifrado de comprimento arbitrário
void aes_ctr_sw_crypt(aes_ctr_ctx_t *ctx, const uint8_t *in, uint8_t *out, uint32_t len);
```

### Estrutura de Contexto (`aes_ctr_ctx_t`)
```c
typedef struct {
    uint32_t round_keys[44];    // 10 rodadas * 4 palavras + 4 palavras da chave original
    uint8_t  counter_block[16]; // Vetor IV de 128 bits com contador Big-Endian
    uint8_t  keystream[16];     // Bloco ativo de keystream para operação XOR
    uint32_t keystream_pos;     // Deslocamento de byte dentro do bloco
} aes_ctr_ctx_t;
```

---

## 3. Custo Computacional na CPU e Ganho do Offload

A execução em software puro do AES-128-CTR exige 10 chamadas de rodada para cada bloco de 16 bytes, envolvendo consultas a tabelas de substituição em memória, permutações de bytes e multiplicações em $\text{GF}(2^8)$ via `xtime`:
- **Custo em Ciclos de CPU:** nas cargas ADR-020 (`453 B` a `1154 B` após LZSS), a etapa criptográfica em software consome aproximadamente `590k` a `1,330k` ciclos no ARM Cortex-A9 a `650 MHz` (`~0.91` a `2.05 ms`).
- **Ganho do Offload para a PL:** o acelerador [`aes_accel.vhdl`](../hw/AES_ACCEL.md) executa a mesma operação em `668` a `1,679` ciclos a `100 MHz` (`6.68` a `16.79 us`), economizando `474k` a `1,215k` ciclos líquidos de CPU e entregando **`1.17x` a `1.24x` de aceleração ponta a ponta** no Cenário 3 (`SW LZSS + PL AES-CTR`).
