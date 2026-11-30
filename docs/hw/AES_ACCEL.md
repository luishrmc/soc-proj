# Módulo de Hardware: `aes_accel` (Motor Criptográfico AES-128-CTR)
## Arquitetura RTL em VHDL-2008 para FPGA AMD Xilinx Artix-7 a 100 MHz

O arquivo [`aes_accel.vhdl`](../../cora7z/app/hw/src/crypto/aes_accel.vhdl) implementa o acelerador criptográfico de hardware para a cifra simétrica de bloco AES-128 operando no Modo Contador (CTR, Counter Mode), em conformidade com os padrões **NIST FIPS-197** e **NIST SP 800-38A**.

---

## 1. Visão Geral e Propósito no Sistema

O acelerador garante a confidencialidade dos quadros de telemetria processados na placa Cora Z7-10. Operando a `100 MHz` na lógica programável (PL), o núcleo transforma o texto plano em texto cifrado aplicando uma operação XOR contínua com blocos de keystream de 128 bits gerados pelo cifrador de bloco.

### Características Principais
- **Padrão VHDL:** VHDL-2008 sintetizável (`ieee.numeric_std`).
- **Tamanho de Chave e Bloco:** chave simétrica de 128 bits e blocos de cifra de 128 bits (16 bytes).
- **Pipeline Iterativo:** 10 rodadas de transformação criptográfica executadas a **1 rodada por ciclo de clock**.
- **Taxa de Processamento:** **11 ciclos de clock por bloco de 16 bytes** (1 ciclo de carregamento mais 10 ciclos de rodada), somados a 3 ciclos por palavra de 32 bits na transferência com a BRAM (Block RAM).
- **Geração de Chaves:** expansão de chaves (*Key Expansion*) executada sob demanda (*on-the-fly*) durante as rodadas.
- **Ganho sobre Software:** **1.17x a 1.24x de aceleração ponta a ponta** no Cenário 3 (`SW LZSS + PL AES-CTR`) frente à execução pura em software no ARM Cortex-A9 a `650 MHz`.

---

## 2. Diagrama de Blocos e Interface de Entidade

```text
                           aes_accel (VHDL-2008)
                     +---------------------------------+
  aclk (100 MHz)  -->| [Controle AXI4-Lite CSR]        |--> dst_len_o [15:0]
  aresetn         -->|  0x00: REG_CTRL (START, RESET)  |--> busy_o
  s_axi_*        <-->|  0x04: REG_STATUS (BUSY, DONE)  |--> done_o
                     |  0x08: REG_PAYLOAD_LEN          |--> irq_o
                     |  0x0C: REG_CYCLES (Contador PL) |
                     |  0x10-0x2C: REG_KEY e REG_IV    |
                     |                                 |
                     | [Interface Nativa BRAM Porta B] |
  bram_in_dout    -->|  - Entrada: bmg_aes_in (8 KB)   |--> bram_in_addr
                     |                                 |--> bram_in_en
  bram_out_din    <--|  - Saída:   bmg_aes_out (8 KB)  |--> bram_out_addr
                     |                                 |--> bram_out_we [3:0]
                     +---------------------------------+
```

### Tabela de Sinais Funcionais do Núcleo

| Sinal / Grupo | Direção | Largura | Descrição Funcional |
| :--- | :---: | :---: | :--- |
| `aclk` | Entrada | 1 bit | Clock do acelerador na PL (`100 MHz`, `FCLK_CLK1`) |
| `aresetn` | Entrada | 1 bit | Reset síncrono ativo em nível baixo |
| `s_axi_*` | E/S | 32 bits | Interface escrava AXI4-Lite para leitura e escrita de registradores CSR (`0x43C10000`) |
| `irq_o` | Saída | 1 bit | Pulso de interrupção emitido em `ST_DONE` quando habilitado |
| `busy_o` | Saída | 1 bit | Nível alto durante a execução das rodadas e gravação |
| `bram_in_addr` | Saída | 13 bits | Endereço de leitura de texto plano na BRAM de entrada (`bmg_aes_in`) |
| `bram_in_dout` | Entrada | 32 bits | Palavra de 32 bits lida da BRAM de entrada |
| `bram_out_addr` | Saída | 13 bits | Endereço de escrita de texto cifrado na BRAM de saída (`bmg_aes_out`) |
| `bram_out_din` | Saída | 32 bits | Palavra cifrada gravada na BRAM de saída |
| `bram_out_we` | Saída | 4 bits | Habilitação de escrita por byte (*Write Enable*) para preservar caudas não alinhadas |

---

## 3. Máquina de Estados e Datapath Criptográfico

O pipeline matemático do AES executa as quatro transformações definidas pelo padrão FIPS-197:

```mermaid
flowchart TD
    STATE_IN["Estado Inicial (Contador CTR de 128 bits)"] --> ARK0["AddRoundKey 0 (Chave Inicial)"]
    ARK0 --> R1["Rodadas 1 a 9 (Iterativas, 1 ciclo por rodada)"]
    subgraph ROUND["Transformação de Rodada AES"]
        SB["SubBytes: Substituição não linear via 16 S-Boxes ROM"]
        SR["ShiftRows: Permutação cíclica das 4 linhas da matriz"]
        MC["MixColumns: Multiplicação no campo de Galois GF(2^8) via xtime"]
        ARK["AddRoundKey: XOR bit a bit com a subchave expandida da rodada"]
        SB --> SR --> MC --> ARK
    end
    R1 --> ROUND
    ROUND --> R10["Rodada 10 Final (SubBytes -> ShiftRows -> AddRoundKey 10)"]
    R10 --> KEYSTREAM["Bloco de Keystream (128 bits)"]
    PLAINTEXT["Texto Plano (Lido da BRAM Entrada)"] --> XOR_OP["Operação XOR de Fluxo"]
    KEYSTREAM --> XOR_OP
    XOR_OP --> CIPHERTEXT["Texto Cifrado Gravado na BRAM Saída"]
```

### Detalhamento das Etapas de Transformação
1. **`SubBytes`:** mapeamento não linear de cada um dos 16 bytes da matriz de estado por meio de tabelas S-Box implementadas em lógica ROM sintetizada diretamente em LUTs (Look-Up Tables).
2. **`ShiftRows`:** rotação circular à esquerda das linhas da matriz de estado (linha 0: 0 deslocamentos, linha 1: 1 deslocamento, linha 2: 2 deslocamentos, linha 3: 3 deslocamentos).
3. **`MixColumns`:** multiplicação polinomial de matrizes no campo finito $\text{GF}(2^8)$ com polinômio irredutível $m(x) = x^8 + x^4 + x^3 + x + 1$. A multiplicação por 2 é executada de forma puramente combinacional pela função `xtime`.
4. **`AddRoundKey`:** operação XOR de 128 bits entre o estado intermediário e a subchave da rodada correspondente.

---

## 4. Modo Contador (CTR) e Segurança de Keystream

No modo CTR, o algoritmo AES cifra uma sequência de blocos de contador em vez de cifrar o texto plano diretamente:

$$T_j = \text{Nonce} \parallel \text{Contador}_j, \quad j = 0, 1, \dots, N-1$$
$$O_j = \text{AES}_{K}(T_j) \quad (\text{Bloco de Keystream de 128 bits})$$
$$C_j = P_j \oplus O_j \quad (\text{Texto Cifrado})$$

### Prevenção de Reutilização de Keystream
Caso o mesmo par (Chave, IV) seja reutilizado em dois blocos distintos, tem-se $C_A \oplus C_B = P_A \oplus P_B$, comprometendo a confidencialidade. Para impedir essa condição, o sistema vincula o identificador de sequência monotônico do quadro (`seq_id`) ao vetor de inicialização (`IV = [0xf0..0xf9 || BE16(seq_id) || 0x00000001]`), garantindo um keystream único por quadro transmitido.

---

## 5. Resultados Empíricos e Recursos de Silício

### Latência Determinística na Cora Z7-10 (ADR-020, `1024 B` Entrada)

A contagem de ciclos na PL a `100 MHz` segue a equação exata $C_{\text{PL, AES}}(N) = 10 + 11 \cdot \lceil N / 16 \rceil + 3 \cdot \lceil N / 4 \rceil$:

| Perfil de Entropia | Tamanho Pós-LZSS (Média) | Ciclos PL Médios (`100 MHz`) | Latência PL | Speedup Ponta a Ponta (Cenário 3 vs. C1) |
| :--- | :---: | :---: | :---: | :---: |
| **Quiescent** | `453.20 B` | **`668` ciclos** | **`6.68 us`** | **`1.238x`** (`1,994,017` vs `2,467,688` ciclos CPU) |
| **Dynamic** | `998.00 B` | **`1,452` ciclos** | **`14.52 us`** | **`1.188x`** (`5,576,620` vs `6,621,969` ciclos CPU) |
| **Chaotic** | `1153.40 B` | **`1,679` ciclos** | **`16.79 us`** | **`1.169x`** (`7,175,201` vs `8,389,708` ciclos CPU) |

### Recursos de Silício Consumidos (`aes_accel_0`, Síntese OOC no `XC7Z010`)
- **Slice LUTs:** `2,764` (`15.70%` das `17,600` disponíveis no XC7Z010).
- **Slice Registers (FFs):** `2,274` (`6.46%` dos `35,200` disponíveis).
- **Block RAMs:** `0` internas no núcleo (`bmg_aes_in` e `bmg_aes_out` instanciadas externamente no Block Design).
- **DSP48E1:** `0` (multiplicações em $\text{GF}(2^8)$ implementadas em lógica combinacional) e `0` latches.
- **Fechamento Temporal do Sistema Roteado:** `WNS = +0.551 ns` e `WHS = +0.008 ns` no domínio `clk_fpga_1` (`100 MHz`).
