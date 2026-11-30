# Registros de Decisão Arquitetural (ADRs)

Este diretório registra as decisões técnicas formais que fixam contratos de memória, dimensionamento de carga útil e interfaces entre o ESP32 e a placa Digilent Cora Z7-10.

## Inventário de ADRs

| Identificador | Título | Status | Arquivo |
| :--- | :--- | :---: | :--- |
| **ADR-020** | Padronização de Carga Útil Fixa de 1024 Bytes para Benchmarking HIL | Aceito | [`0020-fixed-1024b-benchmark-payload.md`](0020-fixed-1024b-benchmark-payload.md) |

## Pontos de Integração

- **Impacto no Enquadramento SPI:** a ADR-020 fixa `payload_len = 0x0400` (`1024 B`, `64 × 16 B` `Telemetry Record`s) e quadro físico de `1035 B` em [`esp32/main/spi_frame.h`](../../esp32/main/spi_frame.h) e [`cora7z/app/sw/src/comms/spi_frame.h`](../../cora7z/app/sw/src/comms/spi_frame.h).
- **Impacto nos Resultados:** todas as medições em [`cora7z/test_results/BENCHMARK_RESULTS.md`](../../cora7z/test_results/BENCHMARK_RESULTS.md) variam exclusivamente pelos três perfis de entropia (`Quiescent`, `Dynamic`, `Chaotic`).
