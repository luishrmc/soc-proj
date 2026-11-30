# Fontes RTL Sintetizaveis

Este diretorio contem os modulos RTL em VHDL-2008 sintetizaveis para a PL do Zynq-7010. Cada entidade implementa um coprocessador autonomo com interface escrava AXI4-Lite de 32 bits para configuracao e duas interfaces nativas de BRAM (Porta B de `bram_in` e `bram_out`) operando em 100 MHz (`aclk`).

Os modulos seguem a arquitetura de memoria explicita no Block Design (ADR-012 e ADR-017): nenhuma memoria de dados grande e inferida dentro do VHDL, pois os blocos `blk_mem_gen` instanciados no Vivado isolam o acesso do Cortex-A9 (Porta A via `axi_bram_ctrl`) do acesso sincrono da maquina de estados (FSM) do acelerador (Porta B).

## Inventario de subdiretorios

| Subdiretorio | Entidade | Algoritmo e papel |
|---|---|---|
| [compression/](compression/README.md) | `lzss_accel` | Compressor Lempel-Ziv-Storer-Szymanski (LZSS) com janela deslizante de 256 bytes |
| [crypto/](crypto/README.md) | `aes_accel` | Motor criptografico AES-128 em modo Counter (AES-CTR) conforme NIST SP 800-38A |

## Convencoes de interface compartilhadas

Ambos os aceleradores expoem o mesmo contrato de controle nos deslocamentos `0x00` a `0x10` do espaco AXI4-Lite, permitindo que o firmware bare-metal em [../../sw/](../../sw/) acione qualquer nucleo de forma uniforme:

- `0x00` (`CONTROL`): bit 0 inicia o processamento (`START`), bit 1 executa reset sincrono interno (`RESET_CORE`) e bit 2 habilita interrupcao em `irq_o` (`IRQ_EN`).
- `0x04` (`STATUS`): bit 0 indica operacao ativa (`BUSY`), bit 1 sinaliza conclusao (`DONE`) e bit 2 indica erro (`ERR`).
- `0x08` (`SRC_LEN`): tamanho do payload de entrada em bytes.
- `0x0C` (`DST_LEN`): tamanho do payload gerado na BRAM de saida em bytes.
- `0x10` (`CYCLE_COUNT`): contador de ciclos de 32 bits a 100 MHz medido entre `START` e `DONE`.
