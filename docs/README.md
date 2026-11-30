# Documentação Técnica da Plataforma Zynq-7010 + ESP32

Este diretório concentra a especificação arquitetural, os contratos de interface hardware/software, os registros de decisão arquitetural (ADRs) e a documentação de cada módulo de RTL, firmware e injeção SPI.

## Navegação por Domínio

| Caminho | Escopo | Documentos Principais |
| :--- | :--- | :--- |
| Arquitetura Global | Topologia PS/PL, domínios de clock e cifra AES-CTR | [`SYSTEM_ARCHITECTURE.md`](SYSTEM_ARCHITECTURE.md), [`AES_CTR_ALGORITHM.md`](AES_CTR_ALGORITHM.md) |
| [`adr/`](adr/README.md) | Decisões arquiteturais formais | [`0020-fixed-1024b-benchmark-payload.md`](adr/0020-fixed-1024b-benchmark-payload.md) |
| [`hw/`](hw/README.md) | Núcleos VHDL-2008, mapa CSR e interface SPI física | [`INTERFACES.md`](hw/INTERFACES.md), [`LZSS_ACCEL.md`](hw/LZSS_ACCEL.md), [`AES_ACCEL.md`](hw/AES_ACCEL.md) |
| [`sw/`](sw/README.md) | Drivers C11 bare-metal no ARM Cortex-A9 (`650 MHz`) | [`PIPELINE_MGR.md`](sw/PIPELINE_MGR.md), [`LZSS_SW.md`](sw/LZSS_SW.md), [`AES_CTR_SW.md`](sw/AES_CTR_SW.md), [`AXI_SPI_RECEIVER.md`](sw/AXI_SPI_RECEIVER.md) |
| [`esp32/`](esp32/README.md) | Firmware VSPI Master e gerador de telemetria | [`SPI_INJECTOR.md`](esp32/SPI_INJECTOR.md) |
| [`cora7z/`](cora7z/README.md) | Índice de navegação para os módulos da Cora Z7-10 | [`cora7z/README.md`](cora7z/README.md) |
| [`diagrams/`](diagrams/README.md) | Diagramas em alta resolução e script PyCairo | [`cora7z_top.png`](diagrams/cora7z_top.png), [`generate_soc_diagram.py`](diagrams/generate_soc_diagram.py) |
