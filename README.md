# Plataforma Heterogênea de Compressão e Criptografia em SoC (Cora Z7-10 + ESP32)
## UFMG (DELT): Tópicos em Engenharia da Computação (Sistemas em Silício)

[![Alvo: Zynq-7000](https://img.shields.io/badge/Target-Xilinx_Zynq--7000_(XC7Z010)-red.svg)](#)
[![Toolchain: Vivado & Vitis 2026.1](https://img.shields.io/badge/Toolchain-Vivado_%26_Vitis_2026.1-blue.svg)](#)
[![HDL: VHDL-2008](https://img.shields.io/badge/HDL-VHDL--2008-purple.svg)](#)
[![Firmware: C11 Bare-Metal](https://img.shields.io/badge/Firmware-C11_Bare--Metal_(Cortex--A9)-green.svg)](#)
[![Injetor: ESP-IDF v6.1](https://img.shields.io/badge/Injector-ESP--IDF_v6.1_(ESP32)-orange.svg)](#)
[![Instituição: UFMG DELT](https://img.shields.io/badge/UFMG-Engenharia_Eletr%C3%B4nica_(DELT)-darkred.svg)](https://www.ufmg.br/)
[![Status: Verificado em HIL (ADR-020)](https://img.shields.io/badge/Status-HIL_Verified_(ADR--020)-brightgreen.svg)](#)

Esta plataforma executa e compara quatro particionamentos hardware/software do pipeline *Compress-then-Encrypt* (`LZSS` seguido de `AES-128-CTR`) no SoC (System-on-Chip) Xilinx Zynq-7010 da placa Digilent Cora Z7-10 (`650 MHz` ARM Cortex-A9 PS / `100 MHz` Artix-7 PL) integrado a um injetor SPI (Serial Peripheral Interface) no ESP32-WROOM (`240 MHz`).

> [!NOTE]
> **Status de Verificação HIL (`N = 20` por Perfil de Entropia em `1024 B`, ADR-020):**  
> A execução ponta a ponta Hardware-in-the-Loop (HIL) entre o mestre VSPI no ESP32 (`2 MHz`, disparo em `GPIO 32`, `seed=42`) e a Cora Z7-10 foi validada em duas rajadas sem perdas de `30/30` quadros (`60/60` no total), com paridade bit a bit nos quatro cenários (`Case 3 == Case 1`, `Case 4 == Case 2` e loopback reverso).
>
> - **Pipeline de Telemetria Sintética ([`telemetry_profiles.py`](esp32/scripts/telemetry_profiles.py)):** gera cargas úteis fixas de `1024 B` (`64 × 16 B` registros) nos perfis `Quiescent`, `Dynamic` e `Chaotic` ([`spi_frame.h`](esp32/main/spi_frame.h), quadro físico de `1035 B` com CRC-16 CCITT).
> - **Arquitetura em Hardware:** coprocessadores sintetizáveis em VHDL-2008 `lzss_accel` (`256/16`) e `aes_accel` (`AES-128-CTR`) acoplados por Block RAMs (BRAMs) True Dual-Port (ADR-012) e registradores AXI4-Lite.

---

## Navegação da Documentação (Arquitetura -> Hardware -> Firmware -> ESP32 -> Resultados)

| Etapa | Escopo | Documento Principal |
| :--- | :--- | :--- |
| **1. Arquitetura e Glossário** | Topologia PS/PL, domínios de clock, BRAMs, algoritmo AES-CTR e vocabulário canônico | [Arquitetura do Sistema](docs/SYSTEM_ARCHITECTURE.md), [AES-CTR](docs/AES_CTR_ALGORITHM.md), [Glossário](GLOSSARY.md), [ADR-020](docs/adr/0020-fixed-1024b-benchmark-payload.md) |
| **2. Hardware (PL)** | Núcleos RTL VHDL-2008 (`lzss_accel`, `aes_accel`), pinagem e mapa de registradores | [Visão Geral PL](docs/hw/README.md), [Interfaces HW/SW](docs/hw/INTERFACES.md), [LZSS HW](docs/hw/LZSS_ACCEL.md), [AES HW](docs/hw/AES_ACCEL.md) |
| **3. Firmware (PS)** | Drivers C11 bare-metal, PMU a `650 MHz`, `pipeline_mgr` e modelos de referência | [Visão Geral PS](docs/sw/README.md), [Pipeline Mgr](docs/sw/PIPELINE_MGR.md), [SPI Receiver](docs/sw/AXI_SPI_RECEIVER.md), [LZSS SW](docs/sw/LZSS_SW.md), [AES SW](docs/sw/AES_CTR_SW.md) |
| **4. Injetor ESP32** | Firmware VSPI Master (ESP-IDF v6.1), disparo `GPIO 32` e `Embedded Dataset` | [Especificação do Injetor](docs/esp32/SPI_INJECTOR.md), [Firmware ESP32](esp32/README.md) |
| **5. Resultados HIL** | Plano de verificação, matriz de 12 células (`N = 20`), modelos de ciclos e Risco R9 | [Resultados de Benchmark](cora7z/test_results/BENCHMARK_RESULTS.md), [Plano de Testes](cora7z/test_results/TEST_PLAN.md), [CSV Consolidado](cora7z/test_results/benchmark_matrix_consolidated.csv) |

---

## Especificações do Sistema e Parâmetros Físicos

Os parâmetros abaixo definem a bancada física na placa Digilent Cora Z7-10 (`XC7Z010-1CLG400C`):

| Parâmetro / Grandeza | Símbolo | Valor | Unidade | Detalhes de Implementação |
| :--- | :---: | :---: | :---: | :--- |
| **Clock da CPU (PS)** | $f_{\text{cpu}}$ | **650** | MHz | ARM Cortex-A9 MPCore (Core 0, BSP `APU_FREQ`) |
| **Clock dos Aceleradores (PL)** | $f_{\text{accel}}$ | **100** | MHz | Domínio de clock `FCLK_CLK1` (Artix-7 fabric) |
| **Clock do Barramento AXI** | $f_{\text{axi}}$ | **50** | MHz | Domínio de clock `FCLK_CLK0` (`M_AXI_GP0`) |
| **Capacidade DDR3** | $M_{\text{ddr}}$ | **512** | MB | Barramento de 16 bits DDR3 SDRAM |
| **BRAM True Dual-Port** | $M_{\text{bram}}$ | **4 × 8 (32)** | KB | 4 buffers independentes (Porta A no PS, Porta B na PL) |
| **Clock SPI Externo** | $f_{\text{spi}}$ | **Até 25** | MHz | SPI Modo 0 (`CPOL=0`, `CPHA=0`, MSB-First, `2 MHz` na bancada HIL) |
| **Tamanho da Carga Útil** | $L_{\text{pay}}$ | **1024** | Bytes | Carga fixa ADR-020 (`64 × 16 B` registros, CRC-16 e EOF `0x5A`) |
| **Geometria da Janela LZSS** | $W$ / $L$ | **256 / 16** | Bytes | Janela deslizante circular ($2^8$) e buffer lookahead ($2^4$) |
| **Primitiva Criptográfica** | --- | **AES-128-CTR** | Bits/Modo | NIST SP 800-38A (10 rodadas iterativas, 11 ciclos/bloco) |
| **Orçamento Lógico da FPGA** | --- | **17,600 LUT / 35,200 FF** | Células | AMD Xilinx Zynq `XC7Z010-1CLG400C` |
| **Sobrecarga da PMU ARM** | $C_{\text{pmu}}$ | **28** | Ciclos | Leitura direta `CP15` (`PMCCNTR`), subtraída em software |

---

## Mapa de Módulos e Status de Verificação

| Subsistema / Módulo | Arquivos-Fonte | Especificação | Papel Arquitetural | Status de Verificação |
|---|---|:---:|---|---|
| **1. Gerador de Telemetria (Host)** | [`esp32/scripts/`](esp32/scripts/) | [Arquitetura §6](docs/SYSTEM_ARCHITECTURE.md#6-estratégia-de-construção-e-ferramentas) | Telemetria sintética de `1024 B` (`Quiescent`, `Dynamic`, `Chaotic`) | `unittest` 7/7 PASS (`seed=42`) |
| **2. Injetor SPI (ESP32)** | [`spi_injector_master.c`](esp32/main/spi_injector_master.c) | [SPI_INJECTOR.md](docs/esp32/SPI_INJECTOR.md) | Mestre VSPI físico para `Embedded Dataset` de 30 quadros | Modo 0 a `2 MHz` + `GPIO 32` verificado em HIL |
| **3. Receptor SPI (PS/PL)** | [`axi_spi_receiver.c`](cora7z/app/sw/src/comms/axi_spi_receiver.c) | [AXI_SPI_RECEIVER.md](docs/sw/AXI_SPI_RECEIVER.md) | Drenagem da FIFO de `256 B` e alinhamento de palavras de 32 bits | `0` erros de CRC/quadro/tamanho em `60/60` quadros |
| **4. Acelerador LZSS (PL)** | [`lzss_accel.vhdl`](cora7z/app/hw/src/compression/lzss_accel.vhdl) | [LZSS_ACCEL.md](docs/hw/LZSS_ACCEL.md) | Compressor em janela deslizante (`256 B / 16 B`) | VUnit `7/7` + HIL verificado (Risco R9 confirmado) |
| **5. Compressão Base (PS)** | [`lzss_sw.c`](cora7z/app/sw/src/compression/lzss_sw.c) | [LZSS_SW.md](docs/sw/LZSS_SW.md) | Referência C11 compatível com Heatshrink no Cortex-A9 | Execução em cache L1/L2, paridade bit a bit com HW |
| **6. Acelerador AES (PL)** | [`aes_accel.vhdl`](cora7z/app/hw/src/crypto/aes_accel.vhdl) | [AES_ACCEL.md](docs/hw/AES_ACCEL.md) | Motor iterativo AES-128-CTR de 10 rodadas | VUnit `5/5` + HIL verificado (`1.17x–1.24x` speedup) |
| **7. Cifragem Base (PS)** | [`aes_ctr_sw.c`](cora7z/app/sw/src/crypto/aes_ctr_sw.c) | [AES_CTR_SW.md](docs/sw/AES_CTR_SW.md) | Modelo de referência NIST SP 800-38A em C11 | Vetor de ouro validado, alvo de linha de base |
| **8. Gerenciador do Pipeline** | [`pipeline_mgr.c`](cora7z/app/sw/src/pipeline/pipeline_mgr.c) | [PIPELINE_MGR.md](docs/sw/PIPELINE_MGR.md) | Orquestração dos 4 cenários e travamento DEVCFG | Interlock `PCFG_DONE` + PMU calibrada (`650 MHz`) |
| **9. Diagramas Arquiteturais** | [`cora7z_top.png`](docs/diagrams/cora7z_top.png) | [Diagrams README](docs/diagrams/README.md) | Diagrama de blocos `3200 × 1800` | Mapa de memória, barramentos AXI e pinagem |

---

## 1. Subsistema de Ingestão de Dados: Gerador Python e AXI Quad SPI

A ingestão combina um gerador sintético em Python executado na compilação com uma ponte **ESP32-WROOM** a `240 MHz` (ESP-IDF v6.1). O mestre VSPI opera em **Modo 0** (`CPOL=0`, `CPHA=0`, MSB-First) até `25 MHz` (`2 MHz` na bancada HIL).

Na Cora Z7-10, os sinais conectam-se ao IP Xilinx LogiCORE **`axi_quad_spi_0`** em modo escravo (endereço base `0x41E00000`) com FIFO (First-In, First-Out) de `256` bytes pelo conector J7:
- `SCLK` -> Pino `H15` (Header `J7.3`)
- `MOSI` -> Pino `T12` (Header `J7.4`)
- `MISO` -> Pino `W15` (Header `J7.1`)
- `SS_N` -> Pino `F16` (Header `J7.5`)

```text
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
| Preâmbulo 0xA5| Tipo 0x02     |       Sequence ID (15:0)      | [0..3]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|   Payload Length (0x0400)     |   Reserved Padding (0x0000)   | [4..7]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|         64 x Telemetry Records de 16 B (1024 B alinhados)     | [8..1031]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|       CRC-16-CCITT (15:0)     | EOF Delim 0x5A|                 [1032..1034]
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
```

Os 2 bytes de preenchimento `reserved_align` garantem que `payload[0]` inicie no deslocamento 8, permitindo leituras nativas de 32 bits pelo ARM Cortex-A9. Para iniciar uma rajada, a Cora Z7 emite um pulso ativo em nível baixo de `250 us` em **PMOD JA1** (`Y18`) conectado ao **GPIO 32** do ESP32, que transmite os 30 quadros sequenciais com intervalo de `30 ms` enquanto [`axi_spi_receiver.c`](cora7z/app/sw/src/comms/axi_spi_receiver.c) prepara o ACK (`0x81`), drena a FIFO e valida o CRC-16 CCITT.

---

## 2. Arquitetura de Memória e Desacoplamento por BRAM (ADR-012)

Para eliminar travamentos associados a fluxos comprimidos de comprimento variável em canais AXI DMA tradicionais, a plataforma instancia quatro **BRAMs True Dual-Port** de `8 KB` cada (`2048 B` de janela útil de carga por abertura):
- **`bmg_lzss_in`** (`0x40000000`) e **`bmg_lzss_out`** (`0x40002000`)
- **`bmg_aes_in`** (`0x40010000`) e **`bmg_aes_out`** (`0x40012000`)

A **Porta A** conecta-se aos controladores AXI BRAM no espaço de endereçamento da CPU (`M_AXI_GP0` a `50 MHz`), enquanto a **Porta B** conecta-se diretamente aos aceleradores na PL (`100 MHz`).

```mermaid
sequenceDiagram
    participant CPU as ARM Cortex-A9 (PS)
    participant BRAM_IN as BRAM Entrada (Porta A/B)
    participant ACCEL as Acelerador HW (PL)
    participant BRAM_OUT as BRAM Saída (Porta A/B)

    CPU->>BRAM_IN: 1. Escrita MMIO da carga de entrada (Porta A @ 50 MHz)
    CPU->>ACCEL: 2. Grava REG_PAYLOAD_LEN e pulsa START em REG_CTRL
    Note over ACCEL: 3. Execução autônoma: leitura e escrita pela Porta B (100 MHz)
    ACCEL->>BRAM_OUT: Grava fluxo comprimido ou texto cifrado (Porta B)
    ACCEL-->>CPU: 4. Ativa STATUS_DONE e trava REG_CYCLES
    CPU->>BRAM_OUT: 5. Leitura MMIO do comprimento exato retornado (Porta A @ 50 MHz)
```

---

## 3. Subsistemas de Compressão, Criptografia e Supervisão PS

- **Compressão (`lzss_accel` e `lzss_sw`):** janela deslizante circular de `256` bytes ($W = 8$), buffer lookahead de `16` bytes ($L = 4$) e casamento mínimo de `3` bytes (`c_min_match = 3`). Literais usam bit `'0'` e tuplas `(dist-1, len-3)` usam bit `'1'` em blocos de 8 tokens precedidos por cabeçalho Big-Endian de 16 bits.
- **Criptografia (`aes_accel` e `aes_ctr_sw`):** AES-128 no modo CTR conforme NIST FIPS-197 e NIST SP 800-38A. O datapath iterativo executa 1 rodada por ciclo com expansão de chaves sob demanda, cifrando blocos de 16 bytes em **11 ciclos de clock a `100 MHz`** (mais 3 ciclos por palavra de 32 bits na BRAM). O `seq_id` compõe o IV de cada quadro para impedir reutilização de keystream.
- **Firmware Supervisor ([`cora7z/app/sw/src/`](cora7z/app/sw/src/)):** valida `PCFG_DONE` (bit 2 de `0xF800700C`) antes de acessar `M_AXI_GP0`, calibra a leitura de `PMCCNTR` (`28` ciclos de sobrecarga a `650 MHz`) e utiliza alocação exclusivamente estática.

---

## 4. Resultados Empíricos de Benchmark HIL (ADR-020)

Todas as medições abaixo foram obtidas em hardware na Digilent Cora Z7-10 (`650 MHz` Cortex-A9 PS / `100 MHz` PL) com carga fixa de **1024 bytes** em duas rajadas SPI sem perdas de `30/30` quadros do ESP32 (`N = 20` amostras balanceadas por perfil de entropia, sobrecarga de `28` ciclos da PMU subtraída). Detalhes estatísticos completos residem em [BENCHMARK_RESULTS.md](cora7z/test_results/BENCHMARK_RESULTS.md).

| Cenário | Descrição do Pipeline | Carga Útil | Perfil de Entropia | Latência (ms) | Ciclos PMU (Média ± Desvio) | Ciclos PL (Média) | Economia CR (%) | Vazão (MB/s) | Speedup |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Cenário 1: SW Puro** | SW LZSS + SW AES-CTR | 1024 B | Quiescent | 3.796 | 2,467,688 ± 57,741 | 0 | +55.7% | 0.270 | 1.000x |
| **Cenário 1: SW Puro** | SW LZSS + SW AES-CTR | 1024 B | Dynamic | 10.188 | 6,621,969 ± 20,324 | 0 | +2.5% | 0.101 | 1.000x |
| **Cenário 1: SW Puro** | SW LZSS + SW AES-CTR | 1024 B | Chaotic | 12.907 | 8,389,708 ± 15,135 | 0 | -12.6% | 0.079 | 1.000x |
| **Cenário 2: Offload Comp** | PL LZSS + SW AES-CTR | 1024 B | Quiescent | 5.990 | 3,893,369 ± 89,334 | 200,972 | +55.7% | 0.171 | 0.634x |
| **Cenário 2: Offload Comp** | PL LZSS + SW AES-CTR | 1024 B | Dynamic | 16.112 | 10,473,009 ± 36,864 | 573,622 | +2.5% | 0.064 | 0.632x |
| **Cenário 2: Offload Comp** | PL LZSS + SW AES-CTR | 1024 B | Chaotic | 20.563 | 13,366,113 ± 21,824 | 744,661 | -12.6% | 0.050 | 0.628x |
| **Cenário 3: Offload Crypto** | SW LZSS + PL AES-CTR | 1024 B | Quiescent | **3.068** | **1,994,017 ± 53,850** | 668 | +55.7% | **0.334** | **1.238x** |
| **Cenário 3: Offload Crypto** | SW LZSS + PL AES-CTR | 1024 B | Dynamic | **8.579** | **5,576,620 ± 22,043** | 1,452 | +2.5% | **0.119** | **1.188x** |
| **Cenário 3: Offload Crypto** | SW LZSS + PL AES-CTR | 1024 B | Chaotic | **11.039** | **7,175,201 ± 10,382** | 1,679 | -12.6% | **0.093** | **1.169x** |
| **Cenário 4: Total HW** | PL LZSS + PL AES-CTR | 1024 B | Quiescent | 5.260 | 3,419,303 ± 85,605 | 201,639 | +55.7% | 0.195 | 0.722x |
| **Cenário 4: Total HW** | PL LZSS + PL AES-CTR | 1024 B | Dynamic | 14.503 | 9,427,015 ± 37,116 | 575,075 | +2.5% | 0.071 | 0.702x |
| **Cenário 4: Total HW** | PL LZSS + PL AES-CTR | 1024 B | Chaotic | 18.694 | 12,150,877 ± 17,163 | 746,340 | -12.6% | 0.055 | 0.691x |

### Síntese dos Achados e Utilização na FPGA (`XC7Z010-1CLG400C`)
- **Risco Arquitetural R9 Confirmado:** a busca sequencial de 1 porta em BRAM na PL (`201k a 745k` ciclos a `100 MHz` somados ao acesso MMIO via `M_AXI_GP0` a `50 MHz`) é `~1.58x` mais lenta do que o LZSS em cache L1 do Cortex-A9 a `650 MHz`. Em contrapartida, o **Cenário 3 (`SW LZSS + PL AES-CTR`)** alcança **`1.17x a 1.24x` de aceleração** em todos os perfis (`668 a 1,679` ciclos na PL).
- **Orçamento de Silício Pós-Implementação:** `8,810` LUTs (`50.06%` de `17,600`), `12,048` FFs (`34.23%` de `35,200`), `9` BRAMs (`15.00%` de `60`), `0` DSP48E1, `0` latches e `0` endpoints reprovados (`WNS = +0.551 ns`, `WHS = +0.008 ns` a `100 MHz`).

---

## 5. Roteiro de Compilação, Simulação e Execução

1. **Ambiente:** Ubuntu Linux 22.04/24.04 LTS, AMD Xilinx Vivado e Vitis 2026.1, GHDL 4.1+ com VUnit e Espressif ESP-IDF v6.1+:
   ```bash
   source .agents/env.sh
   ```
2. **Simulação RTL (VUnit + GHDL, 12/12 PASS):**
   ```bash
   make -C cora7z/app/hw venv
   make -C cora7z/app/hw test
   ```
3. **Síntese e Bitstream (Vivado Batch):**
   ```bash
   bash cora7z/app/hw/scripts/run_vivado.sh cora7z/app/hw/scripts/build_bitstream.tcl
   ```
4. **Firmware Bare-Metal (Vitis Python CLI):**
   ```bash
   vitis -s cora7z/app/sw/scripts/build_sw.py
   ```
5. **Gravação do Injetor ESP32:**
   ```bash
   cd esp32 && idf.py build && idf.py -p /dev/ttyACM0 flash monitor
   ```
6. **Gravação e Execução na Cora Z7-10:**
   ```bash
   # Terminal 1: console UART
   picocom -b 115200 /dev/ttyUSB1

   # Terminal 2: bitstream, FSBL e ELF
   vitis -s cora7z/app/sw/scripts/launch_app.py
   ```

---

## 6. Estrutura do Repositório

```text
soc-proj/
├── cora7z/
│   ├── README.md               # Visão geral da plataforma Cora Z7-10
│   ├── app/
│   │   ├── README.md           # Inventário HW (PL) e SW (PS)
│   │   ├── hw/                 # VHDL-2008 RTL, testbenches VUnit e scripts Vivado
│   │   └── sw/                 # Firmware C11 bare-metal, testes host e scripts Vitis
│   └── test_results/           # BENCHMARK_RESULTS.md, TEST_PLAN.md, CSVs e logs UART
├── esp32/                      # Injetor VSPI (ESP-IDF v6.1) e gerador Python
├── docs/                       # Arquitetura, ADRs, módulos HW/SW/ESP32 e diagramas
├── utils/plan/                 # Cronograma, matriz de métricas e checklists
├── GLOSSARY.md                 # Vocabulário canônico do domínio
└── README.md                   # Documentação principal do projeto
```
