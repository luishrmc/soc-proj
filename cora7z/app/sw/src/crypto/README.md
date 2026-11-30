# Modulo Criptografico AES-128-CTR em Software (`src/crypto/`)

Este modulo implementa a cifragem e decifragem AES-128 (Advanced Encryption Standard com chave de 128 bits) no modo contador (CTR, Counter Mode), em conformidade com as normas FIPS-197 e NIST SP 800-38A. Ele atua como linha de base em software no Cortex-A9 e como referencia para validar paridade bit a bit contra o acelerador AES-128-CTR na PL.

## Arquivos do Modulo

| Arquivo | Funcao no Sistema |
|---|---|
| [aes_ctr.h](aes_ctr.h) | Declara o contexto `aes128_ctr_ctx_t` (44 palavras de subchaves expandidas e bloco contador de 16 bytes) e as funcoes `aes128_ctr_init()` e `aes128_ctr_crypt()`. |
| [aes_ctr.c](aes_ctr.c) | Implementa a expansao de chave de 128 bits, as 10 rodadas da cifra de bloco AES (SubBytes, ShiftRows, MixColumns e AddRoundKey) e o incremento Big-Endian do contador de 128 bits (Secao B.2 do NIST SP 800-38A). |
| [aes_ctr_sw.h](aes_ctr_sw.h) | Expoe a API simplificada `aes_128_ctr_crypt()` sem estado persistente e o prototipo do autoteste `aes_128_ctr_self_test()`. |
| [aes_ctr_sw.c](aes_ctr_sw.c) | Implementa o encapsulamento de chamada unica e a verificacao contra os 4 blocos oficiais de 16 bytes da Secao F.5.1 do NIST SP 800-38A. |

## Propriedades de Fluxo e Integracao

O modo CTR transforma a cifra de bloco em cifra de fluxo aplicando XOR entre o texto claro (ou cifrado) e o bloco contador cifrado, eliminando qualquer sobrecarga de padding para fluxos comprimidos de tamanho arbitrario. Na integracao com o pipeline, a funcao `pipeline_generate_frame_iv()` deriva o bloco contador inicial de 16 bytes combinando um prefixo de 80 bits, o `seq_id` de 16 bits em Big-Endian nos bytes 10 e 11 e o contador inicial `0x00000001` nos bytes 12 a 15.
