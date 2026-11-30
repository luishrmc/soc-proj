# Firmware Bare-Metal do Sistema de Processamento (Cora Z7-10)

Este diretorio concentra o firmware bare-metal em C11 executado no nucleo ARM Cortex-A9 Core 0 (650 MHz, Processing System ou PS) do SoC Xilinx Zynq-7010 na placa Digilent Cora Z7-10. O firmware recebe quadros de telemetria de 1024 bytes enviados por um mestre ESP32 via SPI (Serial Peripheral Interface), executa o pipeline Compress-then-Encrypt com compressao LZSS (Lempel-Ziv-Storer-Szymanski) e cifragem AES-128-CTR (Advanced Encryption Standard em modo contador), e compara os quatro cenarios de particionamento entre PS e logica programavel (Programmable Logic ou PL) usando contadores de ciclos da PMU (Performance Monitoring Unit) do ARM.

## Fluxo de Execucao e Arquitetura

O sistema opera em ciclo continuo disparado por hardware. O PS pulsa o pino PMOD JA1 (GPIO EMIO) em nivel baixo por 250 us para iniciar uma rajada de 30 quadros no ESP32 a 2 MHz (SPI Mode 0). O controlador AXI Quad SPI na PL (`0x41E00000`) recebe os bytes pela interface M_AXI_GP0, e o Cortex-A9 drena cada quadro completo de 1035 bytes, responde com um quadro ACK de 15 bytes (`0x81`) antes do quadro seguinte e armazena a carga util em buffer estatico na RAM para avaliacao nos quatro cenarios sem perda de pacotes na FIFO.

```
ESP32-WROOM (Mestre SPI, 2 MHz, Mode 0)
  |  Quadros de 1035 B (8 B cabecalho + 1024 B carga util + 2 B CRC-16 + 1 B EOF)
  v
Zynq-7010 PL: AXI Quad SPI v3.2 (0x41E00000)
  |  Leitura/escrita MMIO de 32 bits via M_AXI_GP0
  v
Zynq-7010 PS: ARM Cortex-A9 Core 0 @ 650 MHz
  1. Ingestao SPI (axi_spi_read_frame) e resposta ACK imediata (axi_spi_stage_ack)
  2. Compressao LZSS (software em ps7_cortexa9_0 ou hardware em 0x40000000 / 0x43C00000)
  3. Cifragem AES-128-CTR (software ou hardware em 0x40010000 / 0x43C10000)
  4. Instrumentacao de ciclos via registrador CP15 PMCCNTR (650 MHz) e registradores PL (100 MHz)
```

## Inventario de Diretorios

| Caminho | Responsabilidade | Referencia |
|---|---|---|
| `src/` | Codigo-fonte C11 bare-metal organizado por dominio funcional | [src/README.md](src/README.md) |
| `test/` | Suite de testes unitarios C11 em host com modelo comportamental de hardware | [test/README.md](test/README.md) |
| `scripts/` | Automacao Vitis 2026.1 para compilacao, gravacao de bitstream e diagnostico | [scripts/README.md](scripts/README.md) |
| `vitis/` | Workspace gerenciado pelo Vitis (plataforma, BSP e componente de aplicacao) | `vitis/` |
| `test/Makefile` | Regras auxiliares de compilacao e teste em host | [test/Makefile](test/Makefile) |
| `scripts/boot.bif` | Definicao de imagem de boot Zynq | [scripts/boot.bif](scripts/boot.bif) |

## Cenarios de Particionamento PS/PL e Mapa de Memoria

O gerenciador de pipeline alterna dinamicamente a execucao de cada estagio entre software no Cortex-A9 e aceleradores na PL conectados via barramentos AXI4-Lite (registradores de controle e status, CSR) e BRAM (Block RAM) de porta dupla com capacidade de 2048 bytes por janela:

- **Caso 1 (`SW_SW`)**: compressao LZSS em software seguida de cifragem AES-128-CTR em software.
- **Caso 2 (`HW_SW`)**: compressao LZSS na PL (`0x43C00000`, BRAMs em `0x40000000` e `0x40002000`) seguida de AES-128-CTR em software.
- **Caso 3 (`SW_HW`)**: compressao LZSS em software seguida de AES-128-CTR na PL (`0x43C10000`, BRAMs em `0x40010000` e `0x40012000`).
- **Caso 4 (`HW_HW`)**: ambos os estagios executados nos aceleradores da PL a 100 MHz.

Antes de qualquer acesso MMIO (Memory-Mapped I/O) aos perifericos na PL, o firmware consulta o bit `PCFG_DONE` no registrador DEVCFG (`0xF800700C[2]`) para evitar travamento do barramento AXI caso o bitstream nao esteja carregado.

## Compilacao, Gravacao e Monitoramento

Os fluxos oficiais utilizam o Vitis 2026.1 para gerar o binario `.elf` e o `gcc` nativo para validacao em host:

```bash
# Compilar plataforma, BSP e firmware bare-metal via Vitis CLI
source .agents/env.sh
vitis -s cora7z/app/sw/scripts/build_sw.py latest

# Gravar bitstream e executar firmware na Cora Z7-10 via XSDB
vitis -s cora7z/app/sw/scripts/launch_app.py

# Monitorar saida serial UART (115200 bps)
picocom -b 115200 /dev/ttyUSB1
```
