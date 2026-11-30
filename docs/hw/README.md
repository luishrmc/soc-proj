# Núcleos de Aceleração em Hardware e Interfaces BRAM (PL)
## Lógica Programável AMD Xilinx Artix-7 a 100 MHz (Digilent Cora Z7-10)

Este diretório documenta os núcleos RTL (Register-Transfer Level) sintetizáveis em VHDL-2008, as interfaces de Block RAM (BRAM) True Dual-Port e os mapas de registradores do subsistema de aceleração na lógica programável (PL).

---

## 1. Visão Geral dos Módulos e Papel Arquitetural

A PL acelera os estágios computacionais do pipeline de telemetria instanciando dois **aceleradores de hardware independentes e desacoplados**:

1. **[`lzss_accel.vhdl`](../../cora7z/app/hw/src/compression/lzss_accel.vhdl):** compressor por dicionário em janela deslizante compatível com Heatshrink (janela circular de `256 B`, buffer de antecipação de `16 B`, casamento mínimo de `3 B`), documentado em [LZSS_ACCEL.md](LZSS_ACCEL.md).
2. **[`aes_accel.vhdl`](../../cora7z/app/hw/src/crypto/aes_accel.vhdl):** motor criptográfico AES-128 no modo contador (CTR) conforme NIST FIPS-197 e NIST SP 800-38A (pipeline iterativo de 10 rodadas a `11` ciclos por bloco de `16 B`), documentado em [AES_ACCEL.md](AES_ACCEL.md).

Cada acelerador é cercado por **BRAMs True Dual-Port dedicadas (`8 KB` na entrada e `8 KB` na saída)** e controlado via registradores CSR (Control and Status Registers) em barramento **AXI4-Lite**. Os contratos formais de registradores e pinos estão detalhados em [INTERFACES.md](INTERFACES.md).

```mermaid
flowchart LR
    subgraph LZSS["Compressor LZSS (0x43C00000)"]
        IN1["bmg_lzss_in\n(BRAM Entrada 8 KB)"] -->|Porta B Nativa| CORE1["lzss_accel\n(VHDL-2008)"]
        CORE1 -->|Porta B Nativa| OUT1["bmg_lzss_out\n(BRAM Saída 8 KB)"]
    end
    subgraph AES["Cifrador AES-CTR (0x43C10000)"]
        IN2["bmg_aes_in\n(BRAM Entrada 8 KB)"] -->|Porta B Nativa| CORE2["aes_accel\n(VHDL-2008)"]
        CORE2 -->|Porta B Nativa| OUT2["bmg_aes_out\n(BRAM Saída 8 KB)"]
    end
```

---

## 2. Arquitetura de Memória BRAM True Dual-Port (ADR-012)

Em projetos baseados em AXI DMA por fluxo, compressores produzem blocos de saída com tamanho variável que não é conhecido antes da execução. Caso a contagem de bytes emitida difira do descritor DMA ou `TLAST` ocorra fora do esperado, o canal `S2MM` trava e bloqueia o barramento do processador ARM Cortex-A9.

A arquitetura com BRAM True Dual-Port elimina essa condição de falha separando os domínios de acesso:
- **Porta A (Controlador AXI do PS):** o processador grava dados brutos e lê os resultados por meio de escritas e leituras MMIO (Memory-Mapped I/O) alinhadas a 32 bits sobre `M_AXI_GP0` a `50 MHz`.
- **Porta B (Núcleo Acelerador):** conectada diretamente ao datapath RTL a `100 MHz`, operando de forma síncrona com latência de 1 ciclo de leitura sem arbitragem de barramento.

---

## 3. Especificações e Desempenho Medido

### 3.1 `lzss_accel` (Compressão por Dicionário)
- **Geometria:** janela circular de `256` bytes ($2^8$) e buffer lookahead de `16` bytes ($2^4$).
- **Formato:** cabeçalho Big-Endian de 16 bits com o comprimento original (`src_len`), seguido por blocos de 8 tokens prefixados por byte de flags (`'0'` para literal de 8 bits e `'1'` para tupla `(dist-1, len-3)` de 16 bits).
- **Ciclos na PL (`100 MHz`, carga de `1024 B`):** `193,192 a 211,667` ciclos em `Quiescent`, `570,538 a 578,440` ciclos em `Dynamic` e `742,593 a 746,048` ciclos em `Chaotic`.
- **Utilização OOC (`XC7Z010`):** `667` LUTs (`3.79%`), `457` FFs (`1.30%`), `0` DSPs e `0` latches.

### 3.2 `aes_accel` (Motor Criptográfico de 128 bits)
- **Modo de Operação:** AES-128-CTR (NIST SP 800-38A) com expansão de chaves sob demanda.
- **Datapath:** 10 rodadas iterativas executando `SubBytes`, `ShiftRows`, `MixColumns` em $GF(2^8)$ e `AddRoundKey` a 1 rodada por ciclo (`11` ciclos por bloco de 16 bytes mais `3` ciclos por palavra de 32 bits na BRAM).
- **Ciclos Médios na PL (`100 MHz`, ADR-020):** `668` ciclos (`6.68 us`) em `Quiescent`, `1,452` ciclos (`14.52 us`) em `Dynamic` e `1,679` ciclos (`16.79 us`) em `Chaotic` (`1,680` ciclos para `1154 B`).
- **Utilização OOC (`XC7Z010`):** `2,764` LUTs (`15.70%`), `2,274` FFs (`6.46%`), `0` DSPs e `0` latches.

---

## 4. Verificação e Simulação RTL

Os testbenches em [`cora7z/app/hw/test/`](../../cora7z/app/hw/test/) verificam paridade bit a bit contra vetores de referência (`12/12 PASS` em VUnit e GHDL):
```bash
# Executar regressão RTL completa (GHDL + VUnit)
make -C cora7z/app/hw test

# Abrir formas de onda no GTKWave
make -C cora7z/app/hw view TB=aes
```
