# Glossário do Domínio: Plataforma de Compressão e Criptografia no Zynq-7010

Vocabulário técnico padronizado para o processamento de telemetria embarcada, aceleração em hardware e pipeline de verificação entre o SoC Zynq-7010 (Digilent Cora Z7-10) e o injetor ESP32.

## Termos Canônicos

**Telemetry Record** (Registro de Telemetria):
Amostra binária empacotada de largura fixa de 16 bytes contendo canais sincronizados de sensores físicos (carimbo de tempo `timestamp_ms`, temperatura `temp_c_x100`, vibração em 3 eixos `vib_x`, `vib_y` e `vib_z`, tensão de alimentação `vcc_mv` e máscara de bits de estado `status_flags`).
_Evitar_: pacote de sensor, leitura, linha de amostra, ponto de dados.

**Telemetry Frame** (Quadro de Telemetria):
Unidade completa de transmissão física via SPI (Serial Peripheral Interface), composta por um cabeçalho de enquadramento de 8 bytes, uma carga útil fixa de 1024 bytes (64 Telemetry Records) e um rodapé de 3 bytes com CRC-16 CCITT (Cyclic Redundancy Check) e delimitador de fim de quadro (`0x5A`).
_Evitar_: pacote SPI, mensagem, buffer, bloco de transferência.

**Entropy Profile** (Perfil de Entropia):
Regime estatístico que governa a redundância e a variância de bytes na carga útil de um Telemetry Frame, categorizado em `Quiescent` (baixa entropia), `Dynamic` (média entropia) e `Chaotic` (alta entropia).
_Evitar_: preset de compressão, modo de dados, tipo de padrão.

**Embedded Dataset** (Conjunto de Dados Embarcado):
Vetor estático pré-compilado de Telemetry Frames armazenado em memória flash não volátil imutável (`.rodata`) no microcontrolador injetor para transmissão em taxa de linha sem jitter.
_Evitar_: arquivo de vetor de teste, blob simulado, carga de firmware.
