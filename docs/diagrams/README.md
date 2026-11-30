# Diagramas Arquiteturais e Esquemáticos do Sistema
## Plataforma Heterogênea PS/PL (Digilent Cora Z7-10 + ESP32)

Este diretório reúne os diagramas de blocos em alta resolução e o script gerador vetorial em Python para a arquitetura do SoC (System-on-Chip) Zynq-7010 (`XC7Z010-1CLG400C`).

---

## 1. Inventário de Artefatos

| Arquivo | Formato | Dimensões / Papel | Descrição |
| :--- | :---: | :---: | :--- |
| [`cora7z_top.png`](cora7z_top.png) | PNG (RGB 24 bits) | **3200 × 1800** | **Diagrama Arquitetural Principal:** topologia completa com injetor ESP32, PS (Processing System) Cortex-A9, barramento AXI, hierarquia de BRAMs e aceleradores RTL na PL (Programmable Logic). |
| [`cora7z_top.jpg`](cora7z_top.jpg) | JPEG (95%) | **3200 × 1800** | Versão rasterizada para apresentações e visualização rápida. |
| [`cora7z_soc_architecture.pdf`](cora7z_soc_architecture.pdf) | PDF Vetorial | Escala infinita | Versão vetorial para impressão e inclusão no relatório final. |
| [`generate_soc_diagram.py`](generate_soc_diagram.py) | Python (`pycairo`) | Gerador 2D | Script que renderiza programaticamente os diagramas em PNG, JPG e PDF. |

---

## 2. Topologia Representada

O diagrama principal organiza o fluxo de dados entre quatro domínios físicos e lógicos:

1. **Estímulo Externo (ESP32-WROOM):** mestre SPI operando em Modo 0 (`SCLK`, `MOSI`, `MISO`, `CS0`) conectado ao conector J7 da Cora Z7 e recebendo o pulso de disparo em `GPIO 32` a partir de `PMOD JA1` (`Y18`).
2. **Processing System (PS, ARM Cortex-A9 a `650 MHz`):** Core 0 em execução bare-metal, controlador DDR3 (`512 MB`), travamento de segurança DEVCFG (`PCFG_DONE`), EMIO GPIO e barramento mestre `M_AXI_GP0` a `50 MHz`.
3. **Programmable Logic (PL, Artix-7 a `100 MHz`):**
   - **Ingresso `axi_quad_spi_0` (`0x41E00000`):** controlador SPI escravo com FIFO de 256 bytes.
   - **Compressor `lzss_accel` (`0x43C00000`):** BRAM de entrada de 8 KB (`0x40000000`) e BRAM de saída de 8 KB (`0x40002000`).
   - **Cifrador `aes_accel` (`0x43C10000`):** BRAM de entrada de 8 KB (`0x40010000`) e BRAM de saída de 8 KB (`0x40012000`).

```text
[Gerador Python] ---> [ESP32 Mestre] --(SPI Header J7)--> [AXI Quad SPI] --(M_AXI_GP0)--> [DDR3 RAM]
                                                                                              |
[Cortex-A9 PS] <=====================(Estagiamento Porta A via M_AXI_GP0)=====================+
      |
      +---> [BRAM In LZSS] ---> [lzss_accel (PL)] ---> [BRAM Out LZSS]
      |
      +---> [BRAM In AES]  ---> [aes_accel (PL)]  ---> [BRAM Out AES]
```

---

## 3. Regeração dos Diagramas

Para gerar novamente os arquivos PNG, JPG e PDF a partir do código-fonte usando `pycairo`:
```bash
python3 docs/diagrams/generate_soc_diagram.py
```
Os artefatos são gravados diretamente dentro de `docs/diagrams/`.
