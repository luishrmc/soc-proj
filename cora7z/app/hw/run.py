from pathlib import Path

from vunit import VUnit

# Inicializa o executor VUnit com os argumentos de linha de comando
VU = VUnit.from_argv(compile_builtins=False)

# Adiciona as bibliotecas padrao do VUnit (OSVVM, utilitarios de verificacao)
VU.add_vhdl_builtins()

# Biblioteca unica de projeto para RTL e testbenches
LIB = VU.add_library("lib")

# Registra todas as fontes VHDL-2008 de hardware e verificacao
ROOT = Path(__file__).parent
LIB.add_source_files(ROOT / "src" / "**" / "*.vhdl")
LIB.add_source_files(ROOT / "test" / "**" / "*.vhdl")

# Executa a suite de simulacao
VU.main()
