# Documentação da Plataforma Digilent Cora Z7-10

Este diretório indexa a documentação de hardware, firmware e verificação específica da placa Digilent Cora Z7-10 (`XC7Z010-1CLG400C`) dentro da árvore [`docs/`](../README.md).

## Módulos Documentados

| Área | Conteúdo | Localização |
| :--- | :--- | :--- |
| Contratos HW/SW | Mapa de endereços AXI4-Lite, pinos J7/JA1 e protocolo SPI | [`../hw/INTERFACES.md`](../hw/INTERFACES.md) |
| Aceleradores PL | Especificação RTL de `lzss_accel` e `aes_accel` (`100 MHz`) | [`../hw/README.md`](../hw/README.md) |
| Firmware PS | Orquestração C11, modelos de referência e recepção SPI (`650 MHz`) | [`../sw/README.md`](../sw/README.md) |
| Resultados HIL | Metodologia de benchmark e matriz empírica (ADR-020) | [`../../cora7z/test_results/BENCHMARK_RESULTS.md`](../../cora7z/test_results/BENCHMARK_RESULTS.md) |
