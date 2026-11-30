#!/usr/bin/env python3
"""
build_sw.py: Automacao de compilacao da plataforma e firmware bare-metal no Vitis 2026.1
=======================================================================================
Configura o workspace de software no ARM Cortex-A9 (ps7_cortexa9_0) via API Python do Vitis:
  1. Cria ou atualiza o componente de plataforma a partir de cora7z_top.xsa.
  2. Gera e compila o Board Support Package (BSP) standalone.
  3. Cria ou atualiza o componente de aplicacao embarcada (cora7z_firmware).
  4. Sincroniza os arquivos-fonte de cora7z/app/sw/src/ e atualiza UserConfig.cmake.
  5. Compila e vincula o aplicativo com ARM GCC, gerando o binario .elf.
=======================================================================================
"""

import re
import sys
import os
import shutil
from pathlib import Path

# Localiza a raiz do repositorio
script_dir = Path(__file__).resolve().parent
repo_root = script_dir.parents[3]

# Caminhos do workspace e dos artefatos de hardware
workspace_dir = repo_root / "cora7z" / "app" / "sw" / "vitis"
xsa_path = repo_root / "cora7z" / "app" / "hw" / "vivado" / "cora7z_top.xsa"
src_dir = repo_root / "cora7z" / "app" / "sw" / "src"
context = sys.argv[1] if len(sys.argv) > 1 else "latest"
out_dir = repo_root / "out" / "vitis" / context
out_dir.mkdir(parents=True, exist_ok=True)
workspace_dir.mkdir(parents=True, exist_ok=True)

# Remove arquivo de trava residual do workspace se houver processo anterior interrompido
lock_file = workspace_dir / "_ide" / ".wsdata" / ".lock"
if lock_file.is_file():
    try:
        lock_file.unlink()
        print("[VITIS] Removed stale workspace lock file.")
    except Exception as lock_err:
        print(f"[NOTE] Could not remove lock file: {lock_err}")

if not xsa_path.is_file():
    print(f"[FATAL] Hardware platform container '{xsa_path}' not found.", file=sys.stderr)
    sys.exit(1)

print("=" * 80)
print("[VITIS BUILD] Starting Automated Software Build Workflow")
print(f"[VITIS BUILD] Workspace:  {workspace_dir}")
print(f"[VITIS BUILD] XSA File:   {xsa_path}")
print(f"[VITIS BUILD] Source Dir: {src_dir}")
print("=" * 80)

try:
    import vitis
except ImportError as err:
    print(f"[FATAL] Failed to import 'vitis' module: {err}", file=sys.stderr)
    print("Ensure this script is executed via: vitis -s cora7z/app/sw/scripts/build_sw.py", file=sys.stderr)
    sys.exit(1)

# Inicializa o cliente Vitis
client = vitis.create_client()
client.set_workspace(path=str(workspace_dir))
print("[VITIS] Workspace initialized successfully.")

# -----------------------------------------------------------------------------
# 1. Gerenciamento do componente de plataforma (BSP)
# -----------------------------------------------------------------------------
platform_name = "cora7z_platform"
platform = None

try:
    platform = client.get_component(name=platform_name)
    print(f"[VITIS] Found existing platform component '{platform_name}'.")
    try:
        platform.update_hw(hw_design=str(xsa_path))
        print("[VITIS] Platform hardware updated with latest XSA container.")
    except Exception as hw_err:
        print(f"[NOTE] Platform hardware update: {hw_err}")
except Exception:
    print(f"[VITIS] Creating new platform component '{platform_name}'...")
    platform = client.create_platform_component(
        name=platform_name,
        hw_design=str(xsa_path),
        os="standalone",
        cpu="ps7_cortexa9_0",
        domain_name="standalone_ps7_cortexa9_0",
        compiler="gcc"
    )
    print(f"[VITIS] Platform component '{platform_name}' created.")

print("[VITIS] Building platform component (compiling BSP and generating xparameters.h)...")
platform.build()
print("[VITIS] Platform component built successfully.")

# -----------------------------------------------------------------------------
# 2. Gerenciamento do componente de aplicacao
# -----------------------------------------------------------------------------
app_name = "cora7z_firmware"
app = None
xpfm_path = workspace_dir / platform_name / "export" / platform_name / f"{platform_name}.xpfm"

try:
    app = client.get_component(name=app_name)
    print(f"[VITIS] Found existing application component '{app_name}'.")
except Exception:
    print(f"[VITIS] Creating new application component '{app_name}'...")
    target_platform = str(xpfm_path) if xpfm_path.is_file() else platform_name
    app = client.create_app_component(
        name=app_name,
        platform=target_platform,
        domain="standalone_ps7_cortexa9_0"
    )
    print(f"[VITIS] Application component '{app_name}' created.")

# Sincroniza arquivos-fonte recursivamente para dentro do componente de aplicacao
app_src_dir = workspace_dir / app_name / "src"
app_src_dir.mkdir(parents=True, exist_ok=True)

# Remove arquivos .c/.h antigos preservando os metadados CMake do Vitis
for old_file in list(app_src_dir.rglob("*.[ch]")):
    old_file.unlink()
for sub in sorted([d for d in app_src_dir.iterdir() if d.is_dir() and not d.name.startswith(".")]):
    if not any(sub.rglob("*")):
        sub.rmdir()

copied_c_relpaths = []
include_subdirs = set()
for src_file in sorted(src_dir.rglob("*.[ch]")):
    rel_path = src_file.relative_to(src_dir)
    dest_file = app_src_dir / rel_path
    dest_file.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src_file, dest_file)
    if src_file.suffix == ".c" and rel_path.parent != Path("."):
        copied_c_relpaths.append(rel_path.as_posix())
    if rel_path.parent != Path("."):
        include_subdirs.add(rel_path.parent.as_posix())
    print(f"[VITIS] Copied '{rel_path.as_posix()}' -> {dest_file}")

# Atualiza UserConfig.cmake para compilar subdiretorios .c e resolver cabecalhos
user_cfg = app_src_dir / "UserConfig.cmake"
if user_cfg.is_file():
    cfg_text = user_cfg.read_text(encoding="utf-8")
    inc_entries = "\n".join(
        f"${{CMAKE_CURRENT_SOURCE_DIR}}/{d}" for d in sorted(include_subdirs)
    )
    src_entries = "\n".join(
        f"${{CMAKE_CURRENT_SOURCE_DIR}}/{p}" for p in sorted(copied_c_relpaths)
    )
    cfg_text = re.sub(
        r"set\(USER_INCLUDE_DIRECTORIES\b.*?\)",
        f"set(USER_INCLUDE_DIRECTORIES\n{inc_entries}\n)",
        cfg_text,
        flags=re.DOTALL,
    )
    cfg_text = re.sub(
        r"set\(USER_COMPILE_SOURCES\b.*?\)",
        f"set(USER_COMPILE_SOURCES\n{src_entries}\n)",
        cfg_text,
        flags=re.DOTALL,
    )
    user_cfg.write_text(cfg_text, encoding="utf-8")
    print(f"[VITIS] Updated UserConfig.cmake ({len(copied_c_relpaths)} subdirectory sources).")

# -----------------------------------------------------------------------------
# 3. Compilacao da aplicacao
# -----------------------------------------------------------------------------
print(f"[VITIS] Compiling application component '{app_name}'...")
try:
    app.build()
    print(f"[VITIS] Application '{app_name}' compiled successfully.")
except Exception as build_err:
    print(f"[FATAL] Application build failed: {build_err}", file=sys.stderr)
    client.close()
    sys.exit(1)

# Verifica o binario .elf gerado e copia para out/vitis/
elf_candidates = list((workspace_dir / app_name).glob("**/*.elf"))
if elf_candidates:
    print(f"[SUCCESS] Generated executable binary: {elf_candidates[0]}")
    shutil.copy2(elf_candidates[0], out_dir / f"{app_name}.elf")
else:
    print("[WARNING] Build reported success, but no .elf file was detected.")

client.close()
print("=" * 80)
print("[VITIS BUILD] Workflow Completed Cleanly (Exit Code 0)")
print("=" * 80)
sys.exit(0)
