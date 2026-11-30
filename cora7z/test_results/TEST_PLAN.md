# Plano de Verificação do Sistema e Benchmark HIL (ADR-012 / ADR-017 / ADR-020)

Este documento define os procedimentos unificados de verificação estática, simulação RTL (Register-Transfer Level) e benchmark Hardware-in-the-Loop (HIL) para avaliar as arquiteturas de compressão seguida de cifragem (`LZSS` + `AES-128-CTR`) na placa Digilent Cora Z7-10 (`XC7Z010-1CLG400C`) integrada ao injetor SPI (Serial Peripheral Interface) no ESP32.

---

## 1. Objetivos de Teste e Definições Canônicas

1. **Equivalência Funcional e Fidelidade:**
   - **SW LZSS** (`lzss_sw`, `window=256`, `max_match=258`) e **PL LZSS** (`lzss_accel`, `window=256`, `lookahead=16`) emitem fluxos de bits compatíveis com Heatshrink/LZSS (cabeçalho Big-Endian de 16 bits com o tamanho descomprimido seguido por blocos de 8 tokens com byte de flags), reconstruindo os bytes originais bit a bit por meio de `lzss_decompress`.
   - **SW AES-128-CTR** (`aes_ctr_sw`) e **PL AES-128-CTR** (`aes_accel`) produzem textos cifrados idênticos bit a bit nos vetores da Seção F.5.1 do padrão NIST SP 800-38A, em cargas úteis multibloco de `1024 B` e em comprimentos não alinhados a palavras de 32 bits (incluindo o pior caso de expansão no perfil `Chaotic` com `1154 B`).
2. **Carga Útil Padronizada e Perfis de Entropia (ADR-020):**
   - **Tamanho Fixo de Carga Útil:** **1024 bytes** (`64` `Telemetry Record`s empacotados de 16 bytes por quadro, totalizando um `Telemetry Frame` físico de `1035 B` no barramento SPI com `pkt_type = 0x02`).
   - **Três Perfis Canônicos de Entropia (`--seed 42`):**
     - `Quiescent`: telemetria quase estacionária com jitter pequeno (alta compressibilidade em LZSS, tamanho comprimido de referência na PL de `447 B`).
     - `Dynamic`: variação senoidal de movimento e rampa térmica com ruído moderado (compressibilidade intermediária, tamanho comprimido de referência na PL de `1000 B`).
     - `Chaotic`: transientes uniformemente distribuídos em todos os campos (pior caso incompressível com expansão no LZSS, tamanho comprimido de referência na PL de `1154 B <= 2048 B` da capacidade da BRAM).
3. **Métricas Canônicas:**
   - **Razão de Compressão (Economia de Espaço %):** $\text{CR} = \left(1 - \frac{L_{\text{comp}}}{L_{\text{raw}}}\right) \times 100\%$. Valores positivos indicam redução de tamanho (`Quiescent`, `Dynamic`), enquanto valores negativos indicam expansão pelo enquadramento em cargas de alta entropia (`Chaotic`, por exemplo `-12.7%`).
   - **Latência ($T_{\text{lat}}$):** medida pelo contador `PMCCNTR` da PMU (Performance Monitor Unit) do ARM Cortex-A9 a `650 MHz` (`XPAR_CPU_CORE_CLOCK_FREQ_HZ`, com sobrecarga calibrada de 28 ciclos subtraída), reportada com média amostral e desvio padrão em $N \ge 10$ quadros por par `(Cenário, Perfil)`.
   - **Ciclos de Hardware na PL ($C_{\text{PL}}$):** amostrados nos registradores de `0x43C00010` (`lzss_accel` a `100 MHz`) e `0x43C10010` (`aes_accel` a `100 MHz`).
   - **Vazão (Throughput):** $\frac{\text{Tamanho da Carga Útil (1024 B)}}{T_{\text{lat}}}$.

---

## 2. Quatro Cenários de Execução (Matriz de Benchmark de 12 Linhas)

| Cenário | Configuração do Pipeline | Utilização na FPGA (`XC7Z010`) |
| :--- | :--- | :--- |
| **Cenário 1: SW Puro** | SW LZSS + SW AES-CTR | N/A |
| **Cenário 2: Offload Compressão** | PL LZSS + SW AES-CTR | Isolamento por síntese OOC |
| **Cenário 3: Offload Cifragem** | SW LZSS + PL AES-CTR | Isolamento por síntese OOC |
| **Cenário 4: Aceleração HW Total** | PL LZSS + PL AES-CTR | `8,810 LUTs / 12,048 FFs / 9 BRAMs` |

Cada cenário é medido nos 3 Perfis de Entropia (`Quiescent`, `Dynamic`, `Chaotic`) em `1024 B`, formando a matriz de 12 linhas rastreada em [Matriz_de_Testes_e_Métricas.csv](../../utils/plan/Matriz_de_Testes_e_Métricas.csv) e documentada com metodologia completa e achados estatísticos em [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md).

---

## 3. Suítes de Verificação Estática Pré-HIL

### A. Testes do Gerador de Telemetria em Python
```bash
python3 -m unittest discover -s esp32/scripts -p "test_*.py" -v
```
Verifica o empacotamento de registros de 16 bytes, a síntese de quadros de 1024 B, o determinismo entre sementes, a ordenação estrita de entropia e compressibilidade (`Quiescent < Dynamic < Chaotic`) e a compilação dos arquivos C gerados (`gcc -c`).

### B. Simulação RTL VHDL-2008 (VUnit + GHDL)
```bash
source .agents/env.sh && make -C cora7z/app/hw test
```
Executa 12 casos de teste autoverificáveis entre `tb_lzss_accel` e `tb_aes_accel`:
- Leitura e escrita em registradores CSR (Control and Status Registers) e reset síncrono por software.
- **Vetores de Perfil `1024 B` (ADR-020):** (`test_adr020_quiescent_1024b` -> `447 B`, `test_adr020_dynamic_1024b` -> `1000 B`, `test_adr020_chaotic_1024b` -> `1154 B`) conferidos byte a byte contra as referências de ouro em Python.
- **Verificações Multibloco e de Cauda do AES-128-CTR:** (`test_nist_sp800_38a_vector`, `test_adr020_1024b_blocks`, `test_adr020_1154b_unaligned_tail` validando a preservação de meia palavra com `bram_out_we = "0011"`).

### C. Verificação C11 no Host e Suíte com Mock Comportamental de Hardware
```bash
make -C cora7z/app/sw/test run   # ou gcc -std=c11 -Wall -Wextra -Werror ...
```
Valida `test_sw_pipeline_run_all()`, `test_sw_pipeline_benchmark_sweep()`, todos os **30** quadros do `Embedded Dataset` (`seed=42`) nos 4 cenários (via mocks comportamentais de MMIO) e o analisador de `axi_spi_receiver` no nível de fio para `TelemetryFrame` de `1035 B` e `ACK` de `15 B`.

---

## 4. Procedimento Físico de Execução HIL (ESP32 <-> Cora Z7-10)

1. **Conexão Física (`3.3 V` LVCMOS):**
   - `VSPI SCLK` (ESP32 `GPIO 18`) <-> Cora `H15` (`J7.3`)
   - `VSPI MOSI` (ESP32 `GPIO 23`) <-> Cora `T12` (`J7.4`)
   - `VSPI MISO` (ESP32 `GPIO 19`) <-> Cora `W15` (`J7.1`)
   - `VSPI CS0`  (ESP32 `GPIO 5`)  <-> Cora `F16` (`J7.5`)
   - `TRIGGER`   (ESP32 `GPIO 32`) <-  Cora `Y18` (`PMOD JA1`, pulso ativo em nível baixo de `250 us` por borda de descida)
2. **Execução de Rajadas e Consolidação:**
   - A placa Cora Z7 executa `test_sw_pipeline_run_all()`, `test_sw_pipeline_benchmark_sweep()`, emite o pulso de disparo ativo em nível baixo de `250 us` em `PMOD JA1` e armazena em buffer os 30 quadros SPI recebidos (`10 Quiescent`, `10 Dynamic`, `10 Chaotic`, intervalo de `30 ms` entre quadros) com preparação imediata de ACK antes de rodar a avaliação dos 4 cenários.
   - Para cada quadro SPI válido, a Cora Z7 prepara o ACK `0x81` imediatamente, avalia os 4 cenários (`Case 1..4`) com verificação de loopback e imprime um registro compacto `[HIL_BENCH]` (~11 ms de orçamento UART).
   - A consolidação dos logs UART capturados nas matrizes CSV é executada com:
     ```bash
     python3 .agents/hooks/test_matrix_sync.py --input <uart_log> --apply
     python3 .agents/hooks/bench-sanity.py
     ```
