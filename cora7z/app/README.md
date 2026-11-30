# Aplicação Embarcada Cora Z7-10: Hardware (PL) e Firmware (PS)

Este diretório reúne os códigos-fonte sintetizáveis da Programmable Logic (PL) e o firmware C11 bare-metal do Processing System (PS) que implementam o pipeline *Compress-then-Encrypt* (`LZSS` + `AES-128-CTR`).

## Inventário de Subdiretórios

| Subdiretório | Domínio | Conteúdo Principal |
| :--- | :--- | :--- |
| `hw/` | Artix-7 PL (`100 MHz`) | Fontes VHDL-2008 (`lzss_accel.vhdl`, `aes_accel.vhdl`), testbenches VUnit/GHDL, scripts Vivado (`build_bitstream.tcl`) e relatórios em `hw/vivado/` |
| [`sw/`](sw/README.md) | ARM Cortex-A9 PS (`650 MHz`) | Firmware C11 (`pipeline_mgr.c`, `lzss_sw.c`, `aes_ctr_sw.c`, `axi_spi_receiver.c`), suíte host com mocks e scripts Vitis (`build_sw.py`, `launch_app.py`) |

## Pontos de Integração

- **Desacoplamento por BRAM (ADR-012):** o PS transfere blocos pela Porta A (`50 MHz`, `M_AXI_GP0`) para quatro Block RAMs True Dual-Port de `8 KB` (`0x40000000`, `0x40002000`, `0x40010000`, `0x40012000`), enquanto `lzss_accel` (`0x43C00000`) e `aes_accel` (`0x43C10000`) operam pela Porta B (`100 MHz`).
- **Resultados e Verificação:** os ensaios em hardware estão consolidados em [`../test_results/BENCHMARK_RESULTS.md`](../test_results/BENCHMARK_RESULTS.md).
