# Módulo de Software: `lzss_sw` (Compressão LZSS / Heatshrink em C11)
## Referência em Software e Descompressor para ARM Cortex-A9 a 650 MHz

Os arquivos [`lzss_sw.c`](../../cora7z/app/sw/src/compression/lzss_sw.c) e [`lzss_sw.h`](../../cora7z/app/sw/src/compression/lzss_sw.h) implementam o algoritmo de compressão e descompressão LZSS (Lempel-Ziv-Storer-Szymanski) em C11 bare-metal, servindo como modelo de referência funcional (*golden model*) e mecanismo de descompressão para validação reversa (*round-trip*).

---

## 1. Visão Geral e Propósito no Sistema

O módulo cumpre três papéis no projeto:
1. **Linha de Base de Software (Cenários 1 e 3):** executa a compressão diretamente no ARM Cortex-A9 a `650 MHz`.
2. **Validação Cruzada de Fidelidade:** comprova que a saída comprimida pelo acelerador `lzss_accel.vhdl` é descomprimida bit a bit pelo software em C, validando a interoperabilidade entre PL e PS.
3. **Avaliação Microarquitetural (Risco R9):** demonstra como a busca em dicionário se beneficia da cache L1 de dados de `32 KB` e do previsor de desvios da CPU frente à varredura sequencial em BRAM na FPGA a `100 MHz`.

---

## 2. Assinatura das Funções Principais

```c
#include "lzss_sw.h"

// Comprime um bloco de dados brutos utilizando janela deslizante compatível com Heatshrink
int lzss_sw_compress(const uint8_t *in_buf, uint32_t in_len, uint8_t *out_buf, uint32_t *out_len);

// Descomprime um fluxo codificado restaurando a sequência de bytes original
int lzss_sw_decompress(const uint8_t *in_buf, uint32_t in_len, uint8_t *out_buf, uint32_t *out_len);
```

### Parâmetros e Retorno
- `in_buf`: ponteiro constante para o buffer de entrada na memória DDR3.
- `in_len`: comprimento em bytes do bloco de entrada (`1024 B` na carga padronizada ADR-020).
- `out_buf`: ponteiro para o buffer de saída que recebe o fluxo comprimido ou restaurado.
- `out_len`: ponteiro preenchido com a contagem exata de bytes gerados.
- **Retorno:** inteiro indicando sucesso (`0`) ou erro de limites (valor negativo).

---

## 3. Mecânica do Algoritmo e Empacotamento de Tokens

O codificador percorre o fluxo de entrada mantendo uma janela deslizante de histórico de `256` bytes ($W=8$) e buscando casamentos de `3` a `16` bytes na configuração compatível com a PL (`c_min_match = 3`, `c_max_lookahead = 16`):

```text
Fluxo de Saída:
[Cabeçalho 16 bits Big-Endian: src_len] -> [Byte de Flags (8 tokens)] -> [Tokens...]
  - Bit de Flag = 0: [Byte Literal (8 bits)]
  - Bit de Flag = 1: [dist - 1 (8 bits)] [len - 3 (8 bits)]
```

Como todos os quadros do `Embedded Dataset` possuem casamento máximo menor ou igual a `15` bytes (`<= 16 B`), `lzss_sw` e `lzss_accel` produzem saídas idênticas bit a bit nos 30 quadros de teste.

---

## 4. Comportamento em Cache e Comparativo com a FPGA

Nos ensaios em hardware na Cora Z7-10, a janela de trabalho de `256` bytes e os buffers residem integralmente na **cache L1 de dados de `32 KB`** do Cortex-A9 a `650 MHz`, com predição de desvios sem estados de espera MMIO. Em contraste, `lzss_accel` executa varredura sequencial de 1 porta na BRAM a `100 MHz` (`3` ciclos por comparação mais `48` ciclos de recarga por token), resultando em execução `~1.58x` mais lenta nos Cenários 2 e 4 e confirmando o **Cenário 3 (`SW LZSS + PL AES-CTR`)** como a configuração de maior vazão.
