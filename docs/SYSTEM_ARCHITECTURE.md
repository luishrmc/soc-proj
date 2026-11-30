# Especificação da Arquitetura do Sistema: Co-Projeto Heterogêneo no Zynq-7010

Este documento estabelece a especificação arquitetural em nível de sistema para a plataforma de co-projeto hardware/software na placa Digilent Cora Z7-10 (`XC7Z010-1CLG400C`). Ele define o particionamento entre Processing System (PS) e Programmable Logic (PL), a topologia de barramento AXI, os quatro cenários de execução, os domínios de clock e reset e o fluxo de ferramentas de construção.

---

## 1. Visão Geral e Objetivos do Sistema

A plataforma avalia compromissos de desempenho e área entre execução em software (ARM Cortex-A9) e aceleração em hardware (Artix-7 FPGA) em dois estágios computacionais encadeados no formato *Compress-then-Encrypt*:

1. **Compressão Sem Perdas:** algoritmo LZSS (Lempel-Ziv-Storer-Szymanski) compatível com Heatshrink, utilizando janela deslizante circular de 256 bytes e buffer de antecipação (*lookahead*) de 16 bytes.
2. **Criptografia Simétrica:** cifra de bloco AES-128 operando no Modo Contador (CTR, Counter Mode) conforme as normas NIST FIPS-197 e NIST SP 800-38A.

### Objetivos Primários de Engenharia
- **Quatro Cenários Arquiteturais:**
  - **Cenário 1 (SW Puro):** compressão LZSS e cifragem AES-128-CTR executadas integralmente em software C11 no ARM Cortex-A9 a `650 MHz`.
  - **Cenário 2 (Offload de Compressão):** compressão executada por `lzss_accel` na PL a `100 MHz` combinada com cifragem AES-128-CTR em software no PS.
  - **Cenário 3 (Offload de Cifragem):** compressão LZSS executada em software no PS combinada com cifragem em hardware por `aes_accel` na PL a `100 MHz`.
  - **Cenário 4 (Aceleração Total em Hardware):** ambos os estágios executados em sequência pelos aceleradores `lzss_accel` e `aes_accel` na PL, orquestrados pelo PS via BRAMs (Block RAMs) True Dual-Port.
- **Ingestão Externa via SPI:** recepção de `Telemetry Frame`s fixos de `1035 B` (carga útil de `1024 B` conforme ADR-020) enviados por um microcontrolador ESP32-WROOM sobre barramento SPI (Serial Peripheral Interface) Modo 0 até `25 MHz` (`2 MHz` na bancada HIL).
- **Perfilamento Preciso por Ciclo:** medição da latência em ciclos de CPU por meio da unidade PMU (Performance Monitor Unit) do ARM (`PMCCNTR`, calibrada em `28` ciclos de sobrecarga), contagem exata de ciclos em silício na PL a `100 MHz` e levantamento de utilização de células na FPGA (LUTs, FFs, BRAMs e DSPs).

---

## 2. Arquitetura Global do SoC

O sistema divide responsabilidades entre o Processing System (PS7) e a Programmable Logic (PL), interligados pelo barramento mestre `M_AXI_GP0` de 32 bits a `50 MHz`.

```mermaid
flowchart TD
    subgraph ESP32_External["Fonte Externa de Dados (ESP32-WROOM)"]
        ESP32["ESP32 @ 240 MHz\nSPI Master Modo 0 (2 MHz HIL)\nEmbedded Dataset (30 Quadros)"]
    end

    subgraph CoraZ7_Board["Plataforma Digilent Cora Z7-10 (XC7Z010)"]

        subgraph PS7["Zynq-7000 Processing System (PS7)"]
            CPU0["ARM Cortex-A9 Core 0\n@ 650 MHz (Bare-Metal C11)"]
            CPU1["ARM Cortex-A9 Core 1\n(Inativo)"]
            PMU["ARM PMU (CP15 PMCCNTR)\nPerfilamento por Ciclo"]
            SCU["Snoop Control Unit (SCU)\n+ Caches L1/L2"]
            DDRC["Controlador DDR3"]
            DDR3["512 MB DDR3 SDRAM"]

            CPU0 <--> SCU
            CPU1 <--> SCU
            CPU0 --- PMU
            SCU <--> DDRC
            DDRC <--> DDR3
        end

        subgraph Interconnect["Subsistema de Interconexão AXI"]
            GP0_IC["AXI Interconnect + Clock Converter\n(M_AXI_GP0: 32 bits @ 50 MHz)"]
        end

        subgraph PL_Fabric["Programmable Logic (Artix-7 Fabric @ 100 MHz)"]
            SPI_IP["axi_quad_spi_0 (Escravo)\nFIFO 256 B @ 0x41E00000"]

            subgraph LZSS_Sub["Subsistema de Compressão (ADR-012)"]
                BRAM_LZSS_IN["bmg_lzss_in (8 KB Dual-Port)\nPorta A: 0x40000000"]
                LZSS_CORE["lzss_accel_0 (VHDL-2008)\nCSR: 0x43C00000"]
                BRAM_LZSS_OUT["bmg_lzss_out (8 KB Dual-Port)\nPorta A: 0x40002000"]
            end

            subgraph AES_Sub["Subsistema Criptográfico (ADR-012)"]
                BRAM_AES_IN["bmg_aes_in (8 KB Dual-Port)\nPorta A: 0x40010000"]
                AES_CORE["aes_accel_0 (VHDL-2008)\nCSR: 0x43C10000"]
                BRAM_AES_OUT["bmg_aes_out (8 KB Dual-Port)\nPorta A: 0x40012000"]
            end
        end
    end

    ESP32 -->|"SPI (SCLK, MOSI, MISO, CS0)\nHeader J7"| SPI_IP
    PS7 <-->|"PMOD JA1 (Y18) -> GPIO 32\nPulso 250 us"| ESP32

    PS7 -->|"M_AXI_GP0 (50 MHz)"| GP0_IC
    GP0_IC -->|"AXI4-Lite"| SPI_IP
    GP0_IC -->|"Porta A (50 MHz)"| BRAM_LZSS_IN
    GP0_IC -->|"Porta A (50 MHz)"| BRAM_LZSS_OUT
    GP0_IC -->|"AXI4-Lite CSR"| LZSS_CORE
    GP0_IC -->|"Porta A (50 MHz)"| BRAM_AES_IN
    GP0_IC -->|"Porta A (50 MHz)"| BRAM_AES_OUT
    GP0_IC -->|"AXI4-Lite CSR"| AES_CORE

    BRAM_LZSS_IN -->|"Porta B (100 MHz)"| LZSS_CORE
    LZSS_CORE -->|"Porta B (100 MHz)"| BRAM_LZSS_OUT
    BRAM_AES_IN -->|"Porta B (100 MHz)"| AES_CORE
    AES_CORE -->|"Porta B (100 MHz)"| BRAM_AES_OUT
```

### 2.1 Configuração do Processing System (PS7)
- **Núcleo Processador:** ARM Cortex-A9 MPCore executando em modo single-core bare-metal no Core 0 a `650 MHz` (`XPAR_CPU_CORE_CLOCK_FREQ_HZ`), mantendo o Core 1 inativo para evitar interferência de coerência de cache.
- **Memória Cache L1:** 32 KB de cache de instruções associativa de 4 vias e 32 KB de cache de dados write-back associativa de 4 vias.
- **Memória Cache L2:** 512 KB unificada associativa de 8 vias gerenciada pela SCU (Snoop Control Unit).
- **Memória Principal:** 512 MB DDR3 SDRAM com barramento físico de 16 bits.
- **Unidade de Monitoramento de Desempenho (PMU):** acesso direto via instruções do coprocessador `CP15` (`PMCCNTR`), com sobrecarga calibrada em `28` ciclos de CPU na inicialização.

### 2.2 Orçamento de Recursos na PL (`XC7Z010-1CLG400C`)
O dispositivo `XC7Z010` disponibiliza 17.600 LUTs (Look-Up Tables), 35.200 FFs (Flip-Flops), 60 blocos BRAM (`RAMB36`) e 80 fatias `DSP48E1`. A arquitetura mantém meta de utilização abaixo de 85% para fechamento temporal em `100 MHz`, alcançando pós-implementação `8,810 LUTs (50.06%)`, `12,048 FFs (34.23%)`, `9 BRAMs (15.00%)` e `0 DSPs` com slack positivo (`WNS = +0.551 ns`).

---

## 3. Cenários Operacionais de Execução

O controlador [`pipeline_mgr.c`](../cora7z/app/sw/src/pipeline/pipeline_mgr.c) avalia quatro cenários sobre cada quadro recebido:

```mermaid
sequenceDiagram
    autonumber
    participant ESP as ESP32 (SPI Master)
    participant PS as ARM Cortex-A9 (PS @ 650 MHz)
    participant BRAM as BRAM Dual-Port (8 KB)
    participant PL as Acelerador PL (@ 100 MHz)

    Note over ESP,PL: Cenário 1: SW Puro (C1)
    ESP->>PS: Envia Telemetry Frame (1035 B) via axi_quad_spi_0
    Note over PS: PMU Start -> lzss_sw_compress -> aes_ctr_sw -> PMU Stop

    Note over ESP,PL: Cenários 2, 3 e 4: Offload via BRAM (ADR-012)
    PS->>BRAM: Escrita MMIO alinhada 32 bits na Porta A (50 MHz)
    PS->>PL: Configura REG_PAYLOAD_LEN (e Key/IV no AES) e pulsa START
    Note over PL: Leitura na Porta B -> Processamento -> Escrita na Porta B (100 MHz)
    PL-->>PS: Ativa STATUS_DONE e trava REG_CYCLES
    PS->>BRAM: Leitura MMIO na Porta A do comprimento exato retornado
```

1. **Cenário 1 (`SCENARIO_CASE1_SW_SW`):** todo o pipeline executa em C11 (`-O2`) sobre buffers em DDR3 e cache L1/L2 do Cortex-A9. Serve como linha de base e referência funcional.
2. **Cenário 2 (`SCENARIO_CASE2_HW_SW`):** o PS grava a carga útil de `1024 B` em `bmg_lzss_in`, dispara `lzss_accel`, lê o fluxo comprimido variável de `bmg_lzss_out` e executa `aes_ctr_sw` na CPU.
3. **Cenário 3 (`SCENARIO_CASE3_SW_HW`):** o PS comprime com `lzss_sw_compress` diretamente na cache L1 e transfere o resultado para `bmg_aes_in`, onde `aes_accel` executa o AES-128-CTR a 11 ciclos por bloco de 16 bytes. É o ponto de operação mais rápido do sistema (`1.17x a 1.24x` sobre C1).
4. **Cenário 4 (`SCENARIO_CASE4_HW_HW`):** encadeia `lzss_accel` e `aes_accel` na PL, transferindo os dados intermediários pela Porta A via PS para preservar o desacoplamento sem DMA.

---

## 4. Domínios de Clock, Reset e Travessia de Domínio (CDC)

A separação em três domínios de clock evita metaestabilidade entre a interface SPI externa, o barramento de controle AXI4-Lite e a lógica de aceleração:

1. **Domínio 1 (`FCLK_CLK0` a `50 MHz`):** gerado pelo PLL do PS e distribuído para `M_AXI_GP0`, controladores `axi_bram_ctrl_*`, interface AXI de `axi_quad_spi_0` e registradores CSR dos aceleradores.
2. **Domínio 2 (`FCLK_CLK1` a `100 MHz`):** alimenta `lzss_accel_0`, `aes_accel_0`, as portas B das quatro BRAMs `bmg_*` e a porta `ext_spi_clk` de `axi_quad_spi_0` para sobre-amostragem do barramento SPI.
3. **Domínio 3 (`spi_sclk_i` assíncrono até `25 MHz`):** clock externo gerado pelo ESP32. A sincronização e o cruzamento de domínio são tratados internamente pelo IP `axi_quad_spi_0` e pelas pontes `axi_clock_converter` entre `50 MHz` e `100 MHz`.

Para proteção do barramento `M_AXI_GP0`, o firmware consulta o bit 2 (`PCFG_DONE`) do registrador `DEVCFG` (`0xF800700C`) antes de qualquer acesso MMIO à PL, impedindo travamentos de barramento caso a FPGA não esteja programada.

---

## 5. Desacoplamento de Memória por BRAM Dual-Port (ADR-012)

Em arquiteturas baseadas em `AXI DMA` por fluxo (`AXI4-Stream`), um compressor de taxa variável pode emitir menos bytes do que o esperado pelo descritor `S2MM`, deixando o canal bloqueado à espera de `TLAST`. Para eliminar essa classe de falha e simplificar a coerência com a cache do Cortex-A9, o sistema adota quatro Block RAMs True Dual-Port de `8 KB` (`2048 B` de janela útil de carga por abertura):

| Instância BRAM | Endereço Base (Porta A) | Capacidade | Produtor / Consumidor |
| :--- | :---: | :---: | :--- |
| `bmg_lzss_in` | `0x40000000` | 8 KB | PS escreve carga bruta (Porta A) / `lzss_accel` lê (Porta B) |
| `bmg_lzss_out` | `0x40002000` | 8 KB | `lzss_accel` escreve fluxo comprimido (Porta B) / PS lê (Porta A) |
| `bmg_aes_in` | `0x40010000` | 8 KB | PS escreve carga comprimida (Porta A) / `aes_accel` lê (Porta B) |
| `bmg_aes_out` | `0x40012000` | 8 KB | `aes_accel` escreve texto cifrado (Porta B) / PS lê (Porta A) |

Ao término da operação, cada acelerador trava o comprimento exato produzido em `REG_DST_LEN`, permitindo que o driver leia exatamente os bytes válidos sem necessidade de `Xil_DCacheFlushRange` ou descritores DMA.

---

## 6. Estratégia de Construção e Ferramentas

O fluxo de compilação e verificação é automatizado por scripts reproduzíveis:

- **Simulação RTL (VUnit + GHDL):** `make -C cora7z/app/hw test` executa os 12 testbenches autoverificáveis de `lzss_accel` e `aes_accel`.
- **Síntese e Bitstream (Vivado 2026.1):** `bash cora7z/app/hw/scripts/run_vivado.sh cora7z/app/hw/scripts/build_bitstream.tcl` gera o container de hardware `cora7z/app/hw/vivado/cora7z_top.xsa` com relatórios pós-implementação.
- **Firmware Bare-Metal (Vitis 2026.1):** `vitis -s cora7z/app/sw/scripts/build_sw.py` compila a aplicação C11 (`-Wall -Wextra -Werror -O2 -std=c11`, sem alocação dinâmica) em `cora7z_firmware.elf`.
- **Injetor ESP32 (ESP-IDF v6.1):** `idf.py build` executa `esp32/scripts/generate_telemetry.py` para gerar `telemetry_dataset.{h,c}` e compila o firmware VSPI Master para o ESP32-WROOM.
