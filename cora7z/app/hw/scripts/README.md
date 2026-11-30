# Scripts de Automacao Vivado e Geracao de Vetores

Este diretorio centraliza os scripts Tcl, Bash e Python que constroem o Block Design do Zynq-7010, executam sintese e implementacao nao interativas no Vivado 2026.1, exportam a plataforma de hardware (`cora7z_top.xsa`) e geram vetores de simulacao para o VUnit.

## Inventario de arquivos

| Arquivo | Linguagem | Funcao |
|---|---|---|
| [run_vivado.sh](run_vivado.sh) | Bash | Wrapper de execucao batch do Vivado que salva logs e journals em `out/vivado/<contexto>/` e falha em erros ou `CRITICAL WARNING` |
| [recreate_project.tcl](recreate_project.tcl) | Tcl | Recria o projeto `soc-final.xpr` para `xc7z010clg400-1`, configura o Block Design, aplica o XDC, gera o bitstream e exporta `cora7z_top.xsa` |
| [configure_block_design.tcl](configure_block_design.tcl) | Tcl | Instancia o `processing_system7_0`, `axi_quad_spi_0`, slice EMIO GPIO, `lzss_accel_0`, `aes_accel_0` e 4 subsistemas BRAM Dual-Port |
| [build_bitstream.tcl](build_bitstream.tcl) | Tcl | Atualiza referencias de modulos RTL, valida o Block Design, roda `synth_1` e `impl_1`, gera relatorios de utilizacao/temporizacao (WNS) e exporta o XSA |
| [export_schematic.tcl](export_schematic.tcl) | Tcl | Abre `impl_1` e exporta o esquematico implementado em PDF e SVG para [../../../../docs/diagrams/](../../../../docs/diagrams/) |
| [gen_vunit_vectors.py](gen_vunit_vectors.py) | Python | Gera [../test/tb_adr020_vectors_pkg.vhdl](../test/tb_adr020_vectors_pkg.vhdl) com saidas douradas LZSS e AES-128-CTR sobre os perfis ADR-020 |

## Fluxo de uso tipico

Para reconstruir apenas o bitstream apos alteracoes nos arquivos `.vhdl` ou `.xdc`, execute a partir da raiz do repositorio:

```bash
bash cora7z/app/hw/scripts/run_vivado.sh cora7z/app/hw/scripts/build_bitstream.tcl bitstream
```

Caso o projeto `cora7z/app/hw/vivado/soc-final.xpr` ainda nao exista em uma maquina limpa, execute [recreate_project.tcl](recreate_project.tcl) por meio de [run_vivado.sh](run_vivado.sh) para reconstituir toda a arvore do Vivado e copiar o bitstream para o workspace do Vitis.
