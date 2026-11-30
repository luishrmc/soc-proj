# Módulo de Software: `pipeline_mgr` (Gerenciador do Pipeline Híbrido)
## Driver de Orquestração Heterogênea para ARM Cortex-A9 (Bare-Metal C11)

Os arquivos [`pipeline_mgr.c`](../../cora7z/app/sw/src/pipeline/pipeline_mgr.c) e [`pipeline_mgr.h`](../../cora7z/app/sw/src/pipeline/pipeline_mgr.h) implementam o núcleo de co-projeto hardware/software do sistema, gerenciando a execução dos quatro cenários e a movimentação de dados entre DDR3 e as Block RAMs (BRAMs) da lógica programável (PL).

---

## 1. Visão Geral e Responsabilidades

O gerenciador de pipeline atua como camada de abstração de hardware e controlador de fluxo:
1. **Seleção de Cenários Operacionais:** alterna dinamicamente entre execução em software puro (`C1`), offload de compressão (`C2`), offload de cifragem (`C3`) ou aceleração total em hardware (`C4`).
2. **Gerenciamento de BRAM Dual-Port (Store-and-Forward):** executa cópias alinhadas de 32 bits entre buffers em DDR3 e as portas A dos controladores `axi_bram_ctrl` (`0x40000000` e `0x40010000`).
3. **Controle de Registradores AXI4-Lite:** programa comprimentos de carga útil, chave AES e vetor IV, dispara `START` e monitora `STATUS_DONE` com temporizadores de guarda.
4. **Calibração PMU (`calc_calibrated_cycles`):** subtrai a sobrecarga calibrada de leitura de `PMCCNTR` (`28` ciclos a `650 MHz`) dos contadores `comp_cycles` e `crypt_cycles`.
5. **Segurança de Barramento e Nonce:** valida `PCFG_DONE` (`0xF800700C` bit 2) antes de acessar `M_AXI_GP0` e vincula `seq_id` ao IV para impedir reutilização de keystream.

---

## 2. Definição dos Cenários de Avaliação

```c
typedef enum {
    SCENARIO_CASE1_SW_SW = 1, // Cenário 1: SW LZSS + SW AES-CTR (Linha de Base)
    SCENARIO_CASE2_HW_SW = 2, // Cenário 2: PL LZSS + SW AES-CTR (Offload Compressão)
    SCENARIO_CASE3_SW_HW = 3, // Cenário 3: SW LZSS + PL AES-CTR (Offload Cifragem: 1.17x-1.24x)
    SCENARIO_CASE4_HW_HW = 4  // Cenário 4: PL LZSS + PL AES-CTR (Aceleração Total em HW)
} pipeline_scenario_t;
```

---

## 3. Protocolo Store-and-Forward com a BRAM Dual-Port

Para eliminar travamentos comuns em canais `AXI DMA` com saídas comprimidas de tamanho variável (ADR-012), o driver aplica um contrato determinístico de 5 etapas:

```mermaid
sequenceDiagram
    participant Driver as pipeline_mgr (Cortex-A9)
    participant BRAM as BRAM Dual-Port (Porta A @ 50 MHz)
    participant RTL as Acelerador HW (PL @ 100 MHz)

    Driver->>BRAM: 1. Estágio de Entrada: Escrita MMIO alinhada de 32 bits
    Driver->>RTL: 2. Disparo: Grava REG_PAYLOAD_LEN (e Key/IV) e pulsa START
    Note over RTL: 3. Execução Autônoma: Leitura/Escrita na Porta B sem contenção
    RTL-->>Driver: 4. Conclusão: Ativa STATUS_DONE e trava REG_CYCLES
    Driver->>BRAM: 5. Coleta: Leitura MMIO do comprimento exato retornado
```

---

## 4. Endereçamento e Constantes de Hardware

```c
// Endereços Base dos Controladores AXI BRAM (Porta A - 50 MHz)
#define LZSS_BRAM_IN_BASE    0x40000000U
#define LZSS_BRAM_OUT_BASE   0x40002000U
#define AES_BRAM_IN_BASE     0x40010000U
#define AES_BRAM_OUT_BASE    0x40012000U

// Endereços Base dos Registradores CSR dos Aceleradores (AXI4-Lite)
#define LZSS_ACCEL_BASE      0x43C00000U
#define AES_ACCEL_BASE       0x43C10000U

// Offsets de Registradores Padronizados
#define REG_CTRL             0x00U  // Bit 0: START, Bit 1: RESET
#define REG_STATUS           0x04U  // Bit 0: BUSY,  Bit 1: DONE, Bit 2: ERR
#define REG_PAYLOAD_LEN      0x08U  // Comprimento da carga útil em bytes
#define REG_CYCLES           0x0CU  // Contador de ciclos de hardware na PL (100 MHz)
```
