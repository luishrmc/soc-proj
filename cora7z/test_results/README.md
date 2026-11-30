# Resultados de Benchmark HIL e Plano de Verificação (ADR-020)

Este diretório armazena o plano de testes, os logs brutos capturados via UART (Universal Asynchronous Receiver-Transmitter) e as matrizes empíricas de desempenho da plataforma Cora Z7-10 com o injetor ESP32.

## Inventário de Arquivos

| Arquivo | Papel | Descrição |
| :--- | :--- | :--- |
| [`BENCHMARK_RESULTS.md`](BENCHMARK_RESULTS.md) | Relatório empírico | Metodologia, matriz de 12 células (`N = 20` por perfil), modelos de ciclos na PL e análise do Risco R9 |
| [`TEST_PLAN.md`](TEST_PLAN.md) | Plano de verificação | Critérios funcionais, suítes pré-HIL (Python, VUnit/GHDL, C11 host) e procedimento físico HIL |
| [`benchmark_matrix_consolidated.csv`](benchmark_matrix_consolidated.csv) | Dados consolidados | Tabela CSV com médias, desvios padrão PMU (`650 MHz`), ciclos PL (`100 MHz`), CR e vazão |
| [`latest_uart.log`](latest_uart.log) | Rastro de hardware | Captura UART de `2 × 30/30` rajadas sem perdas (`Seq 6840..6899`) |

## Pontos de Integração

- **Sincronização do Projeto:** os dados de `benchmark_matrix_consolidated.csv` alimentam [`Matriz_de_Testes_e_Métricas.csv`](../../utils/plan/Matriz_de_Testes_e_Métricas.csv).
- **Resumo Executivo:** o Cenário 3 (`SW LZSS + PL AES-CTR`) obtém aceleração de `1.17x` a `1.24x` nos perfis `Quiescent`, `Dynamic` e `Chaotic`.
