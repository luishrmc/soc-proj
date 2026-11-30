# Metodologia de Benchmark, Resultados Empíricos e Achados de Engenharia (ADR-020)

**Plataforma Alvo:** Digilent Cora Z7-10 (`XC7Z010-1CLG400C`: ARM Cortex-A9 PS a `650 MHz`, Artix-7 PL a `100 MHz`)  
**Injetor de Dados:** ESP32-WROOM (`240 MHz`, ESP-IDF v6.1, VSPI Master Modo 0 a `2 MHz`)  
**Conjunto de Dados e Enquadramento:** Carga útil fixa de `1024 B` conforme ADR-020 (`64 × 16 B` registros, quadro físico de `1035 B`, `--seed 42`)  
**Rastro Capturado:** [`latest_uart.log`](latest_uart.log) (`2 × 30/30` rajadas sem perdas, `N = 20` por perfil, `Seq 6840..6899`)  
**Matriz Consolidada:** [`benchmark_matrix_consolidated.csv`](benchmark_matrix_consolidated.csv) e [`Matriz_de_Testes_e_Métricas.csv`](../../utils/plan/Matriz_de_Testes_e_Métricas.csv)

---

## 1. Sumário Executivo (Principais Conclusões)

1. **Ponto Ótimo de Operação: Cenário 3 (Híbrido `SW LZSS + PL AES-128-CTR`):** O descarregamento apenas da cifragem AES-128-CTR para a lógica programável (PL) Artix-7 (`668 a 1,679` ciclos a `100 MHz`, equivalente a `6.68 a 16.79 us`) supera consistentemente a execução pura em software em todos os regimes de entropia, entregando acelerações ponta a ponta de **`1.24x` (`Quiescent`)**, **`1.19x` (`Dynamic`)** e **`1.17x` (`Chaotic`)** (redução de `14.5% a 19.2%` nos ciclos de CPU).
2. **Risco Arquitetural R9 Confirmado Empiricamente (`PL LZSS` vs. `PS LZSS`):** A execução sequencial da busca em janela deslizante LZSS sobre Block RAM (BRAM) Dual-Port a `100 MHz` (`201k a 745k` ciclos na PL), somada à sobrecarga de transferência MMIO e polling via `M_AXI_GP0` a `50 MHz`, é **`~1.58x` mais lenta** do que a execução em software na cache L1 do Cortex-A9 a `650 MHz` (`Cenário 2: 0.63x`, `Cenário 4: 0.69x a 0.72x`).
3. **A Entropia dos Dados Governa Compressão e Custo do Pipeline:** Em cargas úteis idênticas de `1024 B`, o algoritmo LZSS produz **`+55.74%` de economia de espaço** em `Quiescent` (`453.2 B`), **`+2.54%`** em `Dynamic` (`998.0 B`) e **`-12.64%` de expansão** em `Chaotic` (`1153.4 B`, contida com margem dentro da janela de `2048 B` da BRAM).
4. **Validação HIL em Tempo Real Sem Perdas:** O desacoplamento da recepção SPI (`< 50 us` de preparação de ACK, buffer de 30 quadros em RAM e pulso de disparo de `250 us` em `PMOD JA1`) eliminou as perdas de `40%` dentro da rajada causadas pelo perfilamento síncrono de múltiplos cenários, alcançando **`60/60` quadros (`0` erros de CRC, `0` erros de quadro, `0` erros de comprimento e `100%` de paridade bit a bit nos Casos 1 a 4 e no loopback reverso)**.

---

## 2. Metodologia de Teste e Configuração Experimental

### 2.1 Bancada Física e Topologia de Interconexão

| Sinal / Barramento | Pino ESP32 | Pino / Conector Cora Z7 | Domínio Elétrico / Clock | Papel |
| :--- | :--- | :--- | :--- | :--- |
| **VSPI SCLK** | `GPIO 18` | `H15` (`J7.3`) | `2 MHz` SPI Modo 0 (`3.3 V`) | Clock serial gerado pelo mestre (`CPOL=0, CPHA=0`) |
| **VSPI MOSI** | `GPIO 23` | `T12` (`J7.4`) | `2 MHz` (`3.3 V`) | Quadros de telemetria (`1035 B`) do ESP32 para `axi_quad_spi_0` no Zynq |
| **VSPI MISO** | `GPIO 19` | `W15` (`J7.1`) | `2 MHz` (`3.3 V`) | Pacotes ACK `0x81` preparados (`15 B`) do Zynq para o ESP32 |
| **VSPI CS0** | `GPIO 5` | `F16` (`J7.5`) | `2 MHz` Ativo em Nível Baixo | Seleção de escravo por hardware |
| **Burst Trigger** | `GPIO 32` | `Y18` (`PMOD JA1`) | EMIO GPIO Bank 2.0 (`3.3 V`) | Pulso ativo em nível baixo de `250 us` (`GPIO_INTR_NEGEDGE`, bloqueio de `50 ms`) |

- **Domínio PS (`XPAR_CPU_CORE_CLOCK_FREQ_HZ`):** ARM Cortex-A9 Core 0 a **`650 MHz`**, firmware C11 bare-metal (`-Wall -Wextra -Werror`, sem alocação dinâmica em heap, `512 MB` DDR3).
- **Interconexão AXI (`FCLK_CLK0`):** `M_AXI_GP0` a **`50 MHz`** conectando o PS ao `axi_quad_spi_0` (`0x41E00000`, FIFO de `256 B`), às janelas Porta A dos `axi_bram_ctrl` e aos registradores CSR (Control and Status Registers) dos aceleradores (`0x43C00000`, `0x43C10000`).
- **Domínio dos Aceleradores na PL (`FCLK_CLK1`):** `lzss_accel_0` e `aes_accel_0` operando a **`100 MHz`**, desacoplados por quatro BRAMs True Dual-Port de `8 KB` (`bmg_*`, capacidade ativa de `2048 B` por abertura conforme ADR-012) para evitar travamentos do canal S2MM do AXI DMA com saídas de comprimento variável.

### 2.2 Carga de Trabalho Sintética Padronizada ADR-020 (`seed=42`)

Cada rajada SPI transmite **30 `TelemetryFrame`s sequenciais** (`10` por Perfil de Entropia, intervalo de `30 ms` entre quadros, período aproximado de `35.2 ms`):
- **Formato do Quadro (`1035 B`):** `[0] Preâmbulo 0xA5` | `[1] Tipo 0x02` | `[2..3] BE16 seq_id` | `[4..5] BE16 payload_len (1024)` | `[6..7] reserved_align (0x0000)` | `[8..1031] Carga Útil (1024 B)` | `[1032..1033] BE16 CRC-16-CCITT (0x1021)` | `[1034] EOF 0x5A`.
- **Estrutura da Carga Útil:** `64 × 16 B` `TelemetryRecord`s little-endian (`timestamp_ms`, `temp_c_x100`, `vib_x/y/z`, `vcc_mv`, `status_flags`):
  1. **`Quiescent`** (`seq % 30 = 0..9`): linha de base estacionária (jitter de `±1` LSB, flags constantes) para avaliar alta redundância de dicionário.
  2. **`Dynamic`** (`seq % 30 = 10..19`): vibração senoidal multifrequência, rampas térmicas e variação de tensão para avaliar redundância moderada.
  3. **`Chaotic`** (`seq % 30 = 20..29`): transientes uniformes de ampla faixa em todos os campos de sensor para estressar o pior caso de expansão do LZSS.

### 2.3 Quatro Cenários de Execução e Invariantes de Verificação

| Cenário | Estágio de Compressão | Estágio de Cifragem | Requisito de Verificação |
| :--- | :--- | :--- | :--- |
| **Cenário 1: SW Puro (`C1`)** | SW LZSS (`window=256, max_match=258`) | SW AES-128-CTR (`aes_ctr.c`) | Vetor NIST F.5.1 e loopback reverso (`pipeline_reverse_frame == raw_in`) |
| **Cenário 2: Offload Compressão (`C2`)** | PL `lzss_accel` (`window=256, lookahead=16`) | SW AES-128-CTR | Fluxo Heatshrink válido e texto cifrado `C2` igual a `C4` após AES |
| **Cenário 3: Offload Cifragem (`C3`)** | SW LZSS | PL `aes_accel` (`0x43C10000`) | Igualdade bit a bit do texto cifrado com a linha de base (`Case 3 == Case 1`) |
| **Cenário 4: Aceleração HW Total (`C4`)** | PL `lzss_accel` (`0x43C00000`) | PL `aes_accel` (`0x43C10000`) | Igualdade bit a bit `Case 4 == Case 2` e decifragem/descompressão reversa igual a `raw_in` |

*Unicidade Dinâmica de Keystream por Quadro:* cada quadro deriva `IV = [0xf0..0xf9 (10 B) || BE16(seq_id) (2 B) || 0x00000001 (4 B)]` combinado à chave de teste NIST de 128 bits (`2b7e1516...09cf4f3c`).

### 2.4 Instrumentação e Protocolo de Rajada Sem Perdas

- **Calibração da PMU (`main.c`):** a sobrecarga de leitura de `PMCCNTR` é calibrada na inicialização (**`28` ciclos de CPU**) e subtraída de `comp_cycles` e `crypt_cycles` dentro de `calc_calibrated_cycles()` (`pipeline_mgr.c`).
- **Equações das Métricas (`N = 20` amostras balanceadas por perfil, excluindo as linhas iniciais de cache frio `[VERIFY]`):**
  - $\text{Latency (ms)} = \frac{\overline{C_{\text{PMU}}}}{650{,}000}$
  - $\text{Compression Ratio (Space Savings \%)} = \left(1 - \frac{L_{\text{comp}}}{1024}\right) \times 100\%$
  - $\text{Throughput (MiB/s)} = \frac{1024 / 1048576}{\text{Latency (ms)} / 1000}$ (onde $1\text{ MiB/s} = 1.048576\text{ MB/s}$)
  - $\text{Speedup vs. C1} = \frac{\overline{C_{\text{PMU, C1}}}}{\overline{C_{\text{PMU, Ck}}}}$
- **Protocolo de Captura Sem Perdas:** a avaliação síncrona dos 4 cenários com impressão UART consumia `~23 a 73 ms/quadro`, descartando originalmente o Quadro 0 durante o atraso de `30 ms` do disparo e causando perdas com passo `stride=2` (`Dynamic`) e `stride=3` (`Chaotic`) frente ao período de `35.2 ms` do ESP32. A adoção de um **pulso JA1 de `250 us`** e do **armazenamento estático offline de 30 quadros (`s_burst_buf[30]`)** com preparação imediata de ACK eliminou todas as perdas de pacotes e removeu o viés amostral anterior (`0.00 B` de viés frente a `g_telemetry_dataset`).

---

## 3. Resultados Empíricos (`N = 20` Balanceado por Perfil de Entropia)

### 3.1 Fidelidade de Compressão e Limites de Saída (Entrada de `1024 B`)

| Perfil de Entropia | Carga Bruta | Mín / Máx Comprimido | Média ± Desvio (Bytes) | Economia de Espaço CR (%) | Maior Casamento (`30` quadros) | Caudas `mod 4` Testadas | Folga na BRAM (`2048 B`) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **Quiescent** | 1024 B | `440 – 469 B` | `453.20 ± 8.58 B` | **`+55.74%`** (`+54.2%`..`+57.0%`) | `15 B` (`<= 16 B`) | `{0, 1, 2, 3}` | `1,579 B` |
| **Dynamic** | 1024 B | `994 – 1005 B` | `998.00 ± 3.24 B` | **`+2.54%`** (`+1.9%`..`+2.9%`) | `5 B` (`<= 16 B`) | `{0, 1, 2, 3}` | `1,043 B` |
| **Chaotic** | 1024 B | `1152 – 1154 B` | `1153.40 ± 0.68 B` | **`-12.64%`** (`-12.7%`..`-12.5%`) | `3 B` (`<= 16 B`) | `{0, 1, 2}` | `894 B` |

> Todos os quadros do conjunto de 30 quadros apresentaram comprimento máximo de casamento `<= 15 B <= c_max_lookahead (16 B)`, tornando as saídas de SW (`LZSS_MAX_MATCH=258`) e PL (`c_max_lookahead=16`) idênticas bit a bit em todas as `60/60` execuções HIL.

### 3.2 Matriz Completa de Desempenho de 12 Células (`650 MHz` PS / `100 MHz` PL)

| Cenário | Perfil de Entropia | N | Ciclos PMU (Média ± Desvio) | PMU Mín – Máx | Latência (ms) | Ciclos PL (Média) | CR (%) | Vazão (MiB/s / MB/s) | Speedup vs. C1 |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **C1: SW/SW** | Quiescent | 20 | `2,467,688 ± 57,741` | `2,378,362 – 2,561,513` | `3.796` | `0` | `+55.7%` | `0.257 / 0.270` | `1.000x` |
| **C1: SW/SW** | Dynamic | 20 | `6,621,969 ± 20,324` | `6,591,574 – 6,663,222` | `10.188` | `0` | `+2.5%` | `0.096 / 0.101` | `1.000x` |
| **C1: SW/SW** | Chaotic | 20 | `8,389,708 ± 15,135` | `8,350,672 – 8,411,598` | `12.907` | `0` | `-12.6%` | `0.076 / 0.079` | `1.000x` |
| **C2: HW/SW** | Quiescent | 20 | `3,893,369 ± 89,334` | `3,752,828 – 4,043,591` | `5.990` | `200,972` | `+55.7%` | `0.163 / 0.171` | `0.634x` |
| **C2: HW/SW** | Dynamic | 20 | `10,473,009 ± 36,864` | `10,422,416 – 10,555,781` | `16.112` | `573,622` | `+2.5%` | `0.061 / 0.064` | `0.632x` |
| **C2: HW/SW** | Chaotic | 20 | `13,366,113 ± 21,824` | `13,311,528 – 13,393,508` | `20.563` | `744,661` | `-12.6%` | `0.047 / 0.050` | `0.628x` |
| **C3: SW/HW** | Quiescent | 20 | **`1,994,017 ± 53,850`** | `1,916,923 – 2,099,405` | **`3.068`** | `668` | `+55.7%` | **`0.318 / 0.334`** | **`1.238x`** |
| **C3: SW/HW** | Dynamic | 20 | **`5,576,620 ± 22,043`** | `5,546,615 – 5,621,633` | **`8.579`** | `1,452` | `+2.5%` | **`0.114 / 0.119`** | **`1.188x`** |
| **C3: SW/HW** | Chaotic | 20 | **`7,175,201 ± 10,382`** | `7,155,744 – 7,190,803` | **`11.039`** | `1,679` | `-12.6%` | **`0.088 / 0.093`** | **`1.169x`** |
| **C4: HW/HW** | Quiescent | 20 | `3,419,303 ± 85,605` | `3,292,497 – 3,583,937` | `5.260` | `201,639` | `+55.7%` | `0.186 / 0.195` | `0.722x` |
| **C4: HW/HW** | Dynamic | 20 | `9,427,015 ± 37,116` | `9,377,983 – 9,505,186` | `14.503` | `575,075` | `+2.5%` | `0.067 / 0.071` | `0.702x` |
| **C4: HW/HW** | Chaotic | 20 | `12,150,877 ± 17,163` | `12,117,371 – 12,172,667` | `18.694` | `746,340` | `-12.6%` | `0.052 / 0.055` | `0.691x` |

### 3.3 Modelos de Ciclos na PL e Decomposição por Estágio (`TEST 4/5`)

- **PL AES-128-CTR (`aes_accel`):** latência determinística exata em forma fechada correspondendo ao hardware ao nível de ciclo único:
  $$C_{\text{PL, AES}}(N) = 10 + 11 \cdot \left\lceil \frac{N}{16} \right\rceil + 3 \cdot \left\lceil \frac{N}{4} \right\rceil$$
  Médias observadas: **`667.6` ciclos (`6.68 us`)** em Quiescent, **`1,452.4` ciclos (`14.52 us`)** em Dynamic e **`1,678.6` ciclos (`16.79 us`)** em Chaotic (`1154 B` -> `1,680` ciclos).
- **PL LZSS (`lzss_accel`):** `200,971.7 ± 5,363.4` ciclos (`2.010 ms`, `193,192 a 211,667`) em Quiescent, `573,622.4 ± 2,298.2` ciclos (`5.736 ms`, `570,538 a 578,440`) em Dynamic e `744,661.4 ± 1,081.8` ciclos (`7.447 ms`, `742,593 a 746,048`) em Chaotic.
- **Isolamento por Estágio (`TEST 4/5`, quadro 0 de `Quiescent` -> `447 B` no Cenário 4):** o estágio de compressão consumiu **`3,477,406` ciclos de CPU (`5.350 ms`)**, enquanto o estágio de cifragem consumiu **`117,575` ciclos de CPU (`0.181 ms`)** (`211,667` vs. `654` ciclos na PL), confirmando que a compressão domina `> 96%` da latência total do pipeline.

### 3.4 Utilização de Recursos na FPGA e Fechamento Temporal (`XC7Z010-1CLG400C`)

Extraído dos relatórios pós-implementação do Vivado [`utilization.rpt`](../app/hw/vivado/utilization.rpt), [`timing_summary.rpt`](../app/hw/vivado/timing_summary.rpt) e das sínteses out-of-context (OOC) por IP:

| Escopo / Bloco IP | Slice LUTs (% / 17,600) | Flip-Flops (% / 35,200) | Blocos BRAM (% / 60) | DSP48E1 (% / 80) | Temporização (`WNS` / `WHS`) |
| :--- | :---: | :---: | :---: | :---: | :--- |
| **Sistema Completo Roteado (`soc_final_bd_1_wrapper`)** | **8,810 (50.06%)** | **12,048 (34.23%)** | **9 (15.00%)** | **0 (0.00%)** | `clk_fpga_1 (100M): +0.551 ns / +0.008 ns`<br>`clk_fpga_0 (50M): +8.299 ns / +0.024 ns` |
| `aes_accel_0` (síntese OOC) | 2,764 (15.70%) | 2,274 (6.46%) | 0 (0.00%) | 0 | `0` Latches |
| `lzss_accel_0` (síntese OOC) | 667 (3.79%) | 457 (1.30%) | 0 (0.00%) | 0 | `0` Latches |
| `axi_quad_spi_0` (síntese OOC) | 558 (3.17%) | 857 (2.43%) | 1 (1.67%) | 0 | FIFO de `256 B` |
| `bmg_*` (`4 × 8 KB` Dual-Port BRAM) | `4 × 10 = 40` | `4 × 12 = 48` | `4 × 2 = 8` (13.33%) | 0 | `8 RAMB36E1 + 2 RAMB18E1` no chip |
| `axi_bram_ctrl_*` (`4×`) + `axi_periph` (`xbar/cc/pc`) | Restante (~4,781) | Restante (~8,412) | 0 | 0 | `0` endpoints reprovados (`33,838` verificados) |

---

## 4. Análise Detalhada e Compromissos Arquiteturais

1. **Por que o Híbrido `SW + PL AES` Supera o Software Puro (`1.17x a 1.24x`), Mas Fica Abaixo do Máximo Teórico:**
   - A execução em software do AES-CTR consome aproximadamente `590k a 1,330k` ciclos de CPU (`~0.91 a 2.05 ms`), enquanto o núcleo `aes_accel` na PL calcula todo o XOR de keystream de `1154 B` em apenas `1,680` ciclos (`16.79 us`), economizando `474k a 1,215k` ciclos líquidos de CPU (`14.5% a 19.2%`).
   - O tempo restante de CPU no Estágio 2 (`117,575` ciclos = `0.181 ms` em `447 B`) decorre das transferências MMIO palavra por palavra sobre a interconexão `M_AXI_GP0` a `50 MHz` (`13` clocks de CPU por ciclo AXI de `50 MHz`, além da latência de `axi_clock_converter`) e do polling de CSR. Migrar para `AXI4-Stream` com `AXI DMA` em `S_AXI_HP0` reduziria drasticamente essa sobrecarga de cópia em cargas maiores.
2. **Por que o PL LZSS Ficou Abaixo do Software no PS (Risco Arquitetural R9):**
   - O módulo `lzss_accel.vhdl` varre até `256` posições do dicionário sequencialmente por meio de uma única porta síncrona de leitura na Porta B da BRAM (`3` ciclos de clock da PL por comparação de byte e recarga de `48` ciclos de `lookahead_r` após cada token emitido) a `100 MHz`.
   - Enquanto isso, o Cortex-A9 opera a `650 MHz` (clock `6.5x` maior) diretamente sobre sua cache de dados L1 de `32 KB`, sem estados de espera MMIO.
   - A razão medida `ΔCPU / ΔPL` (`~15.5x a 15.7x` contra o nominal `6.5x`) evidencia o custo pesado de cópia e polling síncrono por MMIO através da ponte AXI com travessia de clock `50 MHz -> 100 MHz`.
   - **Caminho de Reprojeto RTL (Trabalho Futuro):** paralelizar a comparação com memória associativa (CAM) em bancos ou tabela de encadeamento por hash, manter `lookahead_r` como registrador de deslocamento (eliminando a recarga de `48` ciclos) e transmitir via DMA em `HP0` inverteria o Risco R9.
3. **Expansão de Pior Caso (`Chaotic`: `+130 B` -> `1154 B`) e Dimensionamento:**
   - Sem desvio condicional de compressão, rajadas incompressíveis sofrem `12.64%` de expansão de banda (`128` bytes de flags e `2 B` de cabeçalho) somada a `~12.9 a 20.6 ms` de latência total (`12.9 ms` mesmo em C1 contra `0.21 ms` apenas de AES em C3). Uma porta adaptativa de compressibilidade (ignorando LZSS quando a entropia é alta) melhoraria latência e banda no regime `Chaotic`.

---

## 5. Registro de Verificação Estática e Simulação

Todas as suítes automatizadas executaram sem falhas no estado final do branch (`main`):
- **Simulações RTL VUnit + GHDL (`make -C cora7z/app/hw test`):** **`12 / 12` PASS** (`tb_lzss_accel` `7/7` incluindo verificações de ouro `Quiescent/Dynamic/Chaotic` em `1024 B`; `tb_aes_accel` `5/5` incluindo NIST SP 800-38A, 64 blocos de `1024 B` e proteção de cauda `bram_out_we="0011"` em `1154 B`).
- **Suíte C11 no Host com Mock de Hardware (`make -C cora7z/app/sw/test clean run`):** **PASS** (`-std=c11 -Wall -Wextra -Werror`, todos os 30 quadros do `Embedded Dataset`, `TelemetryFrame` de `1035 B` no nível de fio, `ACK` de `15 B` e proteção `-4` contra comprimento excedente).
- **Testes do Gerador Python do ESP32 (`esp32/scripts` `unittest`):** **`7 / 7` PASS**.
- **Portões de Ferramentas e Governança:** `c-lint.sh` (`17` arquivos), `vhdl-lint.sh` (`2` arquivos), `vitis-gate.sh`, `bench-sanity.py` (`12` linhas), `plan-sync.py check`, `deliverable-audit.sh` e `memory-check.py` aprovados integralmente.

---

## 6. Estrutura Recomendada para Apresentação

1. **Título e Motivação:** compressão e cifragem em SoC heterogêneo Zynq-7010 (`PS @ 650 MHz` vs `PL @ 100 MHz`) para telemetria industrial e IoT.
2. **Arquitetura de Hardware e Desacoplamento por BRAM (ADR-012):** diagrama de blocos (`cora7z_top.png`), ingresso `axi_quad_spi_0`, `4 × 8 KB` BRAMs True Dual-Port evitando travamentos de DMA e `8,810 LUTs / 12,048 FFs / 9 BRAMs` com slack de `+0.551 ns`.
3. **Metodologia de Teste e Carga ADR-020:** mestre SPI no ESP32 (`2 MHz`, disparo `JA1` de `250 us`), quadro fixo de `1024 B` em `Quiescent / Dynamic / Chaotic`, 4 cenários de execução e PMU a `650 MHz` (calibrada em `28` ciclos).
4. **Correção de Confiabilidade HIL em Tempo Real:** causa raiz da perda inicial de `40%` (`30 ms` de espera no disparo e perdas síncronas `stride=2/3`) resolvida com buffer de rajada de 30 quadros em RAM (`60/60` capturas sem perdas, `0` erros de CRC ou quadro).
5. **Compressão nos Regimes de Entropia:** `Quiescent (+55.7%)` vs `Dynamic (+2.5%)` vs `Chaotic (-12.6% / 1154 B)` e paridade bit a bit SW/PL (`casamento máximo <= 15 B`).
6. **Matriz de Desempenho Ponta a Ponta (`C1..C4`):** gráfico de latência e aceleração (`Cenário 3 = 1.24x / 1.19x / 1.17x` vencedor; `Cenário 2/4 = 0.63x / 0.69 a 0.72x`).
7. **Análise de Compromissos (Por que o AES Vence e o LZSS Atingiu o Risco R9):** AES iterativo de `11` ciclos/bloco vs varredura sequencial em BRAM de `3` ciclos/byte e sobrecarga de cópia em `M_AXI_GP0`.
8. **Conclusões e Lições de Engenharia:** superioridade do híbrido PS-Compressão com PL-Cifragem, desvio adaptativo por entropia e caminho futuro com CAM/hash paralelo e DMA.
