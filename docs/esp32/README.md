# Documentação do Subsistema ESP32 (Injetor SPI)

Este diretório reúne a documentação técnica do firmware injetor de telemetria sintética executado no microcontrolador ESP32-WROOM (`240 MHz`, ESP-IDF v6.1).

## Inventário de Arquivos

| Arquivo | Responsabilidade | Descrição |
| :--- | :--- | :--- |
| [`SPI_INJECTOR.md`](SPI_INJECTOR.md) | Especificação do injetor | Mapeamento físico para Header J7 e PMOD JA1, layout de `Telemetry Record` (`16 B`), geração do `Embedded Dataset` e protocolo de rajadas |

## Pontos de Integração

- **Código-Fonte e Gerador Python:** o firmware e os scripts de síntese de dados residem em [`../../esp32/main/`](../../esp32/main/) e [`../../esp32/scripts/`](../../esp32/scripts/).
- **Contrato Binário:** os campos do `Telemetry Frame` (`1035 B`) seguem a definição compartilhada com o driver [`axi_spi_receiver`](../sw/AXI_SPI_RECEIVER.md) da Cora Z7-10.
