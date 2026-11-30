# Gerador de Telemetria Sintetica (`esp32/scripts/`)

O diretorio `esp32/scripts/` reune os scripts Python 3 que sintetizam, em tempo de compilacao, o dataset deterministico embarcado na memoria flash `.rodata` do ESP32. Cada quadro gerado contem exatamente 1024 bytes de carga util (64 registros empacotados de 16 bytes em little-endian), seguindo o contrato da [ADR-020](../../docs/adr/0020-fixed-1024b-benchmark-payload.md) para exercitar os algoritmos de compressao no SoC Cora Z7-10 sob tres regimes estatisticos distintos.

## Inventario de Arquivos

| Arquivo | Funcao |
| :--- | :--- |
| [`telemetry_profiles.py`](telemetry_profiles.py) | Define `EntropyProfile`, o empacotamento `TelemetryRecord` (`<IhhhhHH`, 16 bytes), a validacao de sobrescritas JSON e os geradores `Quiescent`, `Dynamic` e `Chaotic` |
| [`generate_telemetry.py`](generate_telemetry.py) | CLI executada pelo CMake que gera `telemetry_dataset.h` e `telemetry_dataset.c` com o vetor imutavel `g_telemetry_dataset` |
| [`test_generate_telemetry.py`](test_generate_telemetry.py) | Suite `unittest` que verifica empacotamento de 16 B, determinismo por seed, ordenacao de entropia de Shannon e tamanho `zlib`, sobrescritas JSON e compilacao C11 com `gcc -Wall -Wextra -Werror` |

## Perfis de Entropia (ADR-020)

Cada `TelemetryRecord` empacota sete campos na ordem `timestamp_ms` (`uint32`), `temp_c_x100` (`int16`), `vib_x` (`int16`), `vib_y` (`int16`), `vib_z` (`int16`), `vcc_mv` (`uint16`) e `status_flags` (`uint16`). O gerador produz, por padrao, 10 quadros por perfil com `seed=42` (30 quadros totais):

* **Quiescent (baixa entropia):** mantem temperatura (25,00 C) e tensao (3300 mV) com jitter de +/-1, vibracao em torno de zero (+/-1) e `status_flags` fixo (`0x0001`), produzindo alta redundancia de bytes.
* **Dynamic (entropia media):** aplica ondas senoidais acopladas em temperatura e nos tres eixos de vibracao, soma queda de tensao `vcc_droop_mv` proporcional a carga e alterna `status_flags` entre quatro estados com jitter moderado.
* **Chaotic (alta entropia):** amostra uniformemente temperatura (-40,00 C a 125,00 C), vibracao (`-32768` a `32767`), tensao (1800 mV a 5000 mV), `status_flags` (0 a 65535) e passos de timestamp, aproximando a entropia de Shannon do limite de 8 bits por byte.

## Integracao com CMake e Verificacao no Host

Durante `idf.py build`, o arquivo [`../main/CMakeLists.txt`](../main/CMakeLists.txt) aciona `generate_telemetry.py` passando `--seed`, `--frames-per-profile`, `--out-header` e `--out-source` para gravar os artefatos no diretorio de build antes da compilacao C11. Para validar localmente todas as invariantes sem depender da toolchain ESP-IDF, execute:

```bash
python3 -m unittest discover -s esp32/scripts -v
```
