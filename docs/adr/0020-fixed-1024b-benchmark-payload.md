# ADR-020: Padronização de Carga Útil Fixa de 1024 Bytes para Benchmarking HIL

**Status**: aceito

O tamanho da carga útil (payload) nas execuções de benchmark Hardware-in-the-Loop (HIL) entre o injetor ESP32 e a placa Digilent Cora Z7-10 é padronizado estritamente em **1024 bytes**, eliminando da matriz de testes as varreduras anteriores de múltiplos tamanhos (64 B, 256 B e 512 B). Essa decisão simplifica o dimensionamento dos buffers em hardware, o alinhamento em memória BRAM (Block RAM) e a comparação estatística entre cenários.

## Contexto e Compromissos Arquiteturais

Documentos iniciais de planejamento e testbenches preliminares avaliavam quatro comprimentos discretos de carga útil: 64 B, 256 B, 512 B e 1024 B. A análise do caminho de dados revelou três restrições práticas que motivaram a unificação em 1024 bytes:

1. Cargas menores (64 B e 256 B) subutilizam os buffers de Block RAM True Dual-Port de 1024+ bytes instanciados para os aceleradores em lógica programável (`lzss_accel` e `aes_accel`), mascarando o custo real de transferência AXI4-Lite e MMIO (Memory-Mapped I/O).
2. A fixação em 1024 bytes alinha a carga útil exatamente a 64 estruturas `Telemetry Record` empacotadas de 16 bytes e a 256 palavras de 32 bits, removendo a necessidade de lógica de cauda desalinhada na entrada da BRAM e casos de contorno em fronteiras de FIFO.
3. Varreduras em múltiplos tamanhos adicionam sobrecarga substancial de captura e análise sem produzir informações arquiteturais novas sobre a vazão de pico dos coprocessadores ou a eficiência por ciclo de clock.

## Consequências

- Todas as transmissões SPI de `Telemetry Frame` impõem o campo `payload_len` igual a `0x0400` (1024 bytes), resultando em um quadro físico fixo de 1035 bytes no barramento (8 bytes de cabeçalho, 1024 bytes de carga útil, 2 bytes de CRC-16 CCITT e 1 byte de delimitador EOF `0x5A`).
- As variações de taxa de compressão, latência e vazão passam a ser governadas exclusivamente pelos três regimes de `Entropy Profile` (`Quiescent`, `Dynamic` e `Chaotic`), mantendo o volume de entrada constante em todos os experimentos.
