# Suite de Testes em Host e Modelo Comportamental (`test/`)

Este diretorio contem a suite de verificacao nativa em C11 (`-std=c11 -Wall -Wextra -Werror`) para validar a logica do firmware bare-metal sem depender da placa Cora Z7-10 conectada. O binario de teste exercita os modulos de comunicacao, compressao, cifragem e orquestracao usando um modelo comportamental dos registradores e BRAMs da logica programavel.

## Arquivos do Diretorio

| Arquivo | Funcao no Sistema |
|---|---|
| [test_host_adr020.c](test_host_adr020.c) | Implementa `host_mock_read32()` e `host_mock_write32()` simulando as BRAMs de porta dupla (`0x40000000`, `0x40010000`), os CSRs AXI4-Lite (`0x43C00000`, `0x43C10000`) com modelo exato de `lzss_accel.vhdl` (janela 256 B, lookahead 16 B) e as FIFOs RX/TX do AXI Quad SPI (`0x41E00000`). |

## Cobertura dos Testes

Ao executar o binario compilado em host, `main()` valida quatro etapas em sequencia:

1. Executa `test_sw_pipeline_run_all()` (5 testes unitarios de base e paridade).
2. Executa `test_sw_pipeline_benchmark_sweep()` (3 perfis x 4 cenarios em 1024 B).
3. Valida todos os 30 quadros do conjunto embarcado nos 4 cenarios (`verify_full_30_frame_dataset`), conferindo ordenacao das taxas de compressao (`Quiescent > 40%`, `0% < Dynamic < Quiescent`, `Chaotic < 0%`) e limite maximo de expansao de 1154 B.
4. Valida o contrato SPI de 1035 B e resposta ACK de 15 B (`verify_spi_wire_frame_contract`), incluindo a rejeicao com codigo `-4` quando `payload_len` ultrapassa 1024 B.

## Comando de Compilacao e Execucao

```bash
gcc -std=c11 -Wall -Wextra -Werror -Icora7z/app/sw/src \
  cora7z/app/sw/test/test_host_adr020.c \
  cora7z/app/sw/src/comms/axi_spi_receiver.c \
  cora7z/app/sw/src/compression/lzss_sw.c \
  cora7z/app/sw/src/crypto/aes_ctr.c \
  cora7z/app/sw/src/crypto/aes_ctr_sw.c \
  cora7z/app/sw/src/pipeline/pipeline_mgr.c \
  cora7z/app/sw/src/utils/telemetry_dataset.c \
  cora7z/app/sw/src/utils/test_sw_pipeline.c \
  -o /tmp/test_host_adr020 && /tmp/test_host_adr020
```
