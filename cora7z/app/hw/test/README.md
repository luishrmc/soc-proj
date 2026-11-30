# Testbenches VUnit e Vetores Dourados

Este diretorio contem os testbenches autoverificaveis em VHDL-2008 executados pelo VUnit com o simulador GHDL, alem do pacote de vetores dourados ADR-020. Os testes emulam modelos comportamentais de BRAM True Dual-Port de 2 KB (512 palavras de 32 bits) com latencia sincrona de 1 ciclo a 100 MHz e transacoes completas de leitura e escrita AXI4-Lite.

## Inventario de arquivos

| Arquivo | Entidade / Pacote | Cobertura |
|---|---|---|
| [tb_lzss_accel.vhdl](tb_lzss_accel.vhdl) | `tb_lzss_accel` | Acesso CSR, padrao repetitivo, payload 64 B, vetores ADR-020 (Quiescent, Dynamic, Chaotic) e reset sincrono |
| [tb_aes_accel.vhdl](tb_aes_accel.vhdl) | `tb_aes_accel` | Acesso CSR, vetor NIST SP 800-38A F.5.1, quadros de 1024 B e 1154 B (cauda desalinhada) e reset sincrono |
| [tb_adr020_vectors_pkg.vhdl](tb_adr020_vectors_pkg.vhdl) | `tb_adr020_vectors_pkg` | Constantes de entrada e saida esperada para os perfis de telemetria de 1024 B (`seed=42`) |

## Integracao com o fluxo de verificacao

O pacote [tb_adr020_vectors_pkg.vhdl](tb_adr020_vectors_pkg.vhdl) e gerado automaticamente por [../scripts/gen_vunit_vectors.py](../scripts/gen_vunit_vectors.py) a partir do mesmo gerador de telemetria usado no ESP32, garantindo equivalencia exata por bit entre o software de referencia, o firmware C e os nucleos RTL. Para executar a suite completa ou um alvo especifico a partir da raiz do repositorio:

```bash
source .agents/env.sh
make -C cora7z/app/hw test
make -C cora7z/app/hw test TB=lzss
```
