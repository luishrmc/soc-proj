# Acelerador Criptografico AES-128-CTR

Este diretorio implementa o coprocessador criptografico AES-128 (Advanced Encryption Standard com chave de 128 bits) em modo Counter (AES-CTR), seguindo as normas NIST FIPS-197 e NIST SP 800-38A. O nucleo gera blocos de keystream de 128 bits em hardware e aplica XOR sobre palavras de 32 bits lidas da BRAM de entrada, gravando o resultado cifrado na BRAM de saida.

## Inventario de arquivos

| Arquivo | Entidade | Descricao |
|---|---|---|
| [aes_accel.vhdl](aes_accel.vhdl) | `aes_accel` | Motor AES-128-CTR com expansao de chave em hardware, AXI4-Lite e BRAM |

## Mecanismo de funcionamento e integracao

Ao receber o pulso de inicio (`START`), a FSM do `aes_accel` executa `ST_EXPAND_KEYS` durante 10 ciclos de clock (1 subchave por ciclo) a partir da chave de 128 bits configurada nos registradores `KEY_0` a `KEY_3` (`0x14` a `0x20`). Para cada bloco de 16 bytes, o estado `ST_LOAD_CTR` concatena o vetor de inicializacao (IV) de 96 bits (`IV_0` a `IV_2` em `0x24` a `0x2C`) com o contador Big-Endian de 32 bits (`COUNTER_INIT` em `0x30`, incrementado automaticamente a cada bloco).

As transformacoes `SubBytes` (via tabela S-Box constante `c_sbox`), `ShiftRows` e `MixColumns` (multiplicacao em campo de Galois `GF(2^8)` via `xtime`) sao puramente combinacionais e executam 1 rodada por ciclo em `ST_ROUND_OP`, totalizando 10 ciclos por bloco de 128 bits. Em seguida, os estados `ST_FETCH_REQ`, `ST_FETCH_WAIT` e `ST_WRITE_WORD` leem ate 4 palavras de 32 bits de `bram_in`, aplicam o XOR com o keystream em ordem little-endian compativel com o Cortex-A9 e gravam em `bram_out` usando `bram_out_we` para preservar bytes finais nao alinhados.

No sistema integrado ([../../scripts/configure_block_design.tcl](../../scripts/configure_block_design.tcl)), os CSRs respondem em `0x43C10000`, a entrada reside em `0x40010000` (`bmg_aes_in`) e a saida em `0x40012000` (`bmg_aes_out`). A conformidade com o vetor oficial NIST SP 800-38A F.5.1 e com quadros multi-bloco ADR-020 e verificada em [../../test/tb_aes_accel.vhdl](../../test/tb_aes_accel.vhdl).
