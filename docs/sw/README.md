# Firmware Bare-Metal e Drivers do Processing System (PS)
## ARM Cortex-A9 MPCore a 650 MHz (Digilent Cora Z7-10)

Este diretório documenta o firmware C11 bare-metal, os drivers MMIO (Memory-Mapped I/O) sobre AXI4-Lite, as rotinas de perfilamento por PMU (Performance Monitor Unit) e as suítes de autoverificação do Processing System (PS) no Zynq-7000.

---

## 1. Visão Geral dos Módulos e Papel Arquitetural

O processador ARM Cortex-A9 atua como supervisor central do SoC heterogêneo:
1. **Travamento de Segurança de Hardware (`main.c`):** verifica o bit 2 (`PCFG_DONE`) do registrador DEVCFG (`0xF800700C`) antes de emitir operações MMIO sobre `M_AXI_GP0`, evitando travamentos de barramento quando a PL (Programmable Logic) não está programada.
2. **Perfilamento Preciso por Ciclo (`main.c`):** lê o registrador `PMCCNTR` do coprocessador `CP15` via assembly inline a `650 MHz` (`XPAR_CPU_CORE_CLOCK_FREQ_HZ`), subtraindo a sobrecarga calibrada de medição (`28` ciclos de CPU).
3. **Driver de Orquestração Híbrida (`pipeline_mgr.c`):** executa o protocolo store-and-forward em 5 etapas sobre BRAMs (Block RAMs) True Dual-Port, transferindo dados pela Porta A e monitorando registradores de estado com temporizadores de guarda.
4. **Modelos de Referência em Software (`lzss_sw.c`, `aes_ctr_sw.c`):** fornecem implementações C11 puras de LZSS/Heatshrink e AES-128-CTR (NIST SP 800-38A) para linha de base e validação bit a bit contra o silício.
5. **Serviço de Ingestão SPI (`axi_spi_receiver.c`):** drena a FIFO (First-In, First-Out) de 256 bytes do IP `axi_quad_spi_0` (`0x41E00000`) para buffers em DDR3, validando preâmbulo, número de sequência, CRC-16 CCITT e delimitador EOF (`0x5A`).

---

## 2. Organização dos Arquivos

| Arquivo-Fonte | Cabeçalho | Responsabilidade Principal |
| :--- | :--- | :--- |
| [`pipeline/main.c`](../../cora7z/app/sw/src/pipeline/main.c) | --- | Banner de inicialização, calibração PMU, checagem DEVCFG, disparo de rajada via PMOD JA1 e laço SPI |
| [`pipeline/pipeline_mgr.c`](../../cora7z/app/sw/src/pipeline/pipeline_mgr.c) | [`pipeline/pipeline_mgr.h`](../../cora7z/app/sw/src/pipeline/pipeline_mgr.h) | Orquestração dos 4 cenários (Casos 1 a 4), escrita/leitura em BRAM, polling CSR e loopback reverso |
| [`utils/test_sw_pipeline.c`](../../cora7z/app/sw/src/utils/test_sw_pipeline.c) | [`utils/test_sw_pipeline.h`](../../cora7z/app/sw/src/utils/test_sw_pipeline.h) | Suíte de autoverificação 5/5 e varredura da matriz de benchmark |
| [`crypto/aes_ctr_sw.c`](../../cora7z/app/sw/src/crypto/aes_ctr_sw.c) | [`crypto/aes_ctr_sw.h`](../../cora7z/app/sw/src/crypto/aes_ctr_sw.h) | Interface de referência AES-128-CTR em software (NIST SP 800-38A) |
| [`crypto/aes_ctr.c`](../../cora7z/app/sw/src/crypto/aes_ctr.c) | [`crypto/aes_ctr.h`](../../cora7z/app/sw/src/crypto/aes_ctr.h) | Primitivas de bloco AES-128 (FIPS-197) e contexto CTR |
| [`compression/lzss_sw.c`](../../cora7z/app/sw/src/compression/lzss_sw.c) | [`compression/lzss_sw.h`](../../cora7z/app/sw/src/compression/lzss_sw.h) | Compressor e descompressor LZSS/Heatshrink em software |
| [`comms/axi_spi_receiver.c`](../../cora7z/app/sw/src/comms/axi_spi_receiver.c) | [`comms/axi_spi_receiver.h`](../../cora7z/app/sw/src/comms/axi_spi_receiver.h) | Driver `axi_quad_spi_0`, preparação de ACK (`0x81`) e validação CRC-16 |
| [`comms/spi_frame.h`](../../cora7z/app/sw/src/comms/spi_frame.h) | --- | Contrato binário compartilhado do `Telemetry Frame` (`1035 B`) com alinhamento de 32 bits |
| [`utils/axi_io.h`](../../cora7z/app/sw/src/utils/axi_io.h) | --- | Macros voláteis de leitura e escrita MMIO de 32 bits |

---

## 3. Os Quatro Cenários do Pipeline

O controlador avalia quatro configurações operacionais sobre cada `Telemetry Frame`:

```c
typedef enum {
    SCENARIO_CASE1_SW_SW = 1, // Linha de base em software puro (Cortex-A9 @ 650 MHz)
    SCENARIO_CASE2_HW_SW = 2, // Compressão PL LZSS + Cifragem SW AES-CTR
    SCENARIO_CASE3_SW_HW = 3, // Compressão SW LZSS + Cifragem PL AES-CTR (1.17x-1.24x speedup)
    SCENARIO_CASE4_HW_HW = 4  // Aceleração total em hardware (PL LZSS + PL AES-CTR)
} pipeline_scenario_t;
```

---

## 4. Segurança de Barramento e Unicidade de Nonce

### 4.1 Travamento DEVCFG
```c
static inline bool is_pl_programmed(void) {
    // Registrador de status DEVCFG em 0xF800700C, bit 2 corresponde a PCFG_DONE
    return (Xil_In32(0xF800700C) & (1U << 2)) != 0;
}
```

### 4.2 Geração Dinâmica de IV por Quadro
Para impedir reutilização de keystream entre quadros consecutivos, o identificador de sequência (`seq_id`) é inserido no vetor de inicialização `IV = [0xf0..0xf9 (10 B) || BE16(seq_id) (2 B) || 0x00000001 (4 B)]`.

---

## 5. Compilação e Execução

```bash
# Compilar BSP standalone e aplicação ELF via Vitis Unified CLI
vitis -s cora7z/app/sw/scripts/build_sw.py

# Gravar bitstream, FSBL e aplicação ELF na Cora Z7-10
vitis -s cora7z/app/sw/scripts/launch_app.py
```
