# Plataforma Digilent Cora Z7-10 (`XC7Z010-1CLG400C`)

Este diretório concentra os artefatos de hardware (VHDL-2008), firmware bare-metal (C11) e resultados empíricos de benchmark Hardware-in-the-Loop (HIL) da placa Digilent Cora Z7-10 no sistema heterogêneo Zynq-7010.

## Inventário de Diretórios

| Diretório | Responsabilidade | Referência Principal |
| :--- | :--- | :--- |
| [`app/`](app/README.md) | Núcleos RTL em VHDL-2008 na PL (`100 MHz`) e firmware C11 no PS (`650 MHz`) | [`app/README.md`](app/README.md) |
| [`test_results/`](test_results/README.md) | Plano de verificação, logs UART capturados e matriz consolidada de benchmark (ADR-020) | [`test_results/BENCHMARK_RESULTS.md`](test_results/BENCHMARK_RESULTS.md) |

## Pontos de Integração

- **Ingestão SPI Externa:** recebe `Telemetry Frame`s de `1035 B` enviados pelo ESP32 pelo conector J7 (`axi_quad_spi_0` em `0x41E00000`) e emite pulsos de disparo de `250 us` em `PMOD JA1` (`Y18`).
- **Documentação Técnica:** especificações de hardware, software e registradores residem em [`docs/hw/`](../docs/hw/README.md) e [`docs/sw/`](../docs/sw/README.md).
