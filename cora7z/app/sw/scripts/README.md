# Scripts de Automacao Vitis e XSDB (`scripts/`)

Este diretorio agrupa os scripts Python executados dentro do ambiente Vitis 2026.1 Unified para compilar o firmware bare-metal, programar a FPGA e depurar registradores do sistema de processamento via JTAG (XSDB).

## Inventario de Scripts

| Script | Responsabilidade | Dependencias |
|---|---|---|
| [build_sw.py](build_sw.py) | Cria ou atualiza a plataforma `cora7z_platform` a partir de `cora7z/app/hw/vivado/cora7z_top.xsa`, compila o BSP standalone, sincroniza `cora7z/app/sw/src/` para `cora7z_firmware`, atualiza `UserConfig.cmake`, gera `cora7z_firmware.elf` e arquiva o binario em `out/vitis/<contexto>/`. | `vitis`, `cora7z_top.xsa` |
| [launch_app.py](launch_app.py) | Conecta ao `hw_server` via `xsdb`, reinicia o sistema, grava `cora7z_top.bit` na FPGA (alvo 4), executa `fsbl.elf` no Cortex-A9 #0 (alvo 2) para inicializar DDR e clocks, carrega `cora7z_firmware.elf` e retoma a execucao da CPU. | `xsdb`, `hw_server`, artefatos compilados em `vitis/` |
| [spi_diag.py](spi_diag.py) | Le diretamente via XSDB os registradores `SPICR` (`0x41E00060`), `SPISR` (`0x41E00064`) e `RX_FIFO_OCY` (`0x41E00078`) do nucleo AXI Quad SPI para inspecao de estado em placa. | `xsdb`, `hw_server` |

## Uso Tipico

Carregue o ambiente Vitis antes de invocar qualquer script pelo interpretador embutido `vitis -s`:

```bash
source .agents/env.sh
vitis -s cora7z/app/sw/scripts/build_sw.py latest
vitis -s cora7z/app/sw/scripts/launch_app.py
vitis -s cora7z/app/sw/scripts/spi_diag.py
```
