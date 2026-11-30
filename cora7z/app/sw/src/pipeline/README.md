# Modulo de Orquestracao do Pipeline e Aplicacao Principal (`src/pipeline/`)

Este modulo coordena o ciclo completo do firmware bare-metal no Cortex-A9: inicializacao da PMU (Performance Monitoring Unit), execucao da suite de autotestes, varredura inicial de benchmark, disparo autonomo do injetor ESP32 via GPIO EMIO, recepcao de rajadas SPI sem perda e despacho dos quatro cenarios de particionamento PS/PL.

## Arquivos do Modulo

| Arquivo | Funcao no Sistema |
|---|---|
| [main.c](main.c) | Ponto de entrada da aplicacao. Configura PMU (`PMCCNTR`), testa AES-CTR, dispara o pino PMOD JA1 (GPIO EMIO Banco 2 bit 0, `0xE000A000`) com pulso de 250 us e mantem o laco de recepcao em rajada de 30 quadros antes de avaliar os 4 cenarios offline. |
| [pipeline_mgr.h](pipeline_mgr.h) | Define o mapa de enderecos MMIO dos aceleradores (`0x40000000` e `0x40010000` para BRAMs; `0x43C00000` e `0x43C10000` para CSRs AXI4-Lite), codigos de erro, `pipeline_metrics_t` e prototipos do driver. |
| [pipeline_mgr.c](pipeline_mgr.c) | Implementa transferencias em rajada de 32 bits para BRAM (`bram_burst_write`, `bram_burst_read`), drivers de offload (`pipeline_lzss_hw_compress`, `pipeline_aes_hw_crypt`) com watchdog de 1.200.000 iteracoes, calculo de ciclos calibrados e verificacao de paridade bit a bit. |

## Invariantes de Transferencia BRAM e Bufferizacao de Rajadas

Os controladores AXI BRAM na PL exigem transacoes alinhadas em 32 bits. Por isso, `bram_burst_write()` e `bram_burst_read()` empacotam ou desempacotam bytes residuais em acessos de 32 bits e executam `AXI_DCACHE_FLUSH` antes de acionar os aceleradores, garantindo coerencia entre a cache L1/L2 do Cortex-A9 e a memoria visivel pela PL.

No laco principal em `main.c`, a recepcao de cada rajada de 30 quadros armazena as cargas uteis em `s_burst_buf` e responde imediatamente com `axi_spi_stage_ack()`. Os logs UART e a execucao dos 4 cenarios em `pipeline_verify_profile_scenarios()` ocorrem somente apos o fechamento da rajada, evitando que a latencia de impressao ou de processamento cause estouro da FIFO RX do AXI Quad SPI durante o envio consecutivo pelo ESP32.
