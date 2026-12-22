#!/usr/bin/env python3
"""
Validates all OVP/OGLClient GLSL shaders against OpenGL ES 3.00 (GLES 3.2 target)
using the exact #include expansion (Shadinclude.hpp) and #version 330 -> 300 es
runtime translation used by OVP/OGLClient/Shader.cpp on Android.
"""
import os
import sys
import glob
import tempfile
import subprocess
from pathlib import Path

SHADERS_DIR = Path(__file__).resolve().parent.parent / "OVP" / "OGLClient" / "shaders"


def load_with_includes(path: Path) -> str:
    out = []
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            stripped = line.strip()
            if stripped.startswith("#include "):
                inc_name = stripped[len("#include "):].strip().strip('"')
                inc_path = path.parent / inc_name
                if not inc_path.exists():
                    raise FileNotFoundError(f"Missing shader include: {inc_path} (from {path})")
                out.append(load_with_includes(inc_path))
            else:
                out.append(line)
    return "".join(out)


def translate_to_gles300(src: str) -> str:
    header = "#version 300 es\nprecision highp float;\nprecision highp int;\n"
    if "#version 330 core" in src:
        return src.replace("#version 330 core", header, 1)
    if "#version 330" in src:
        return src.replace("#version 330", header, 1)
    return header + src


def main() -> int:
    shader_files = sorted(
        list(SHADERS_DIR.glob("*.vs")) + list(SHADERS_DIR.glob("*.fs"))
    )
    if not shader_files:
        print(f"ERROR: No shaders found in {SHADERS_DIR}", file=sys.stderr)
        return 1

    passed = 0
    failed = []
    with tempfile.TemporaryDirectory() as tmpdir:
        for sf in shader_files:
            stage = "vert" if sf.suffix == ".vs" else "frag"
            expanded = load_with_includes(sf)
            translated = translate_to_gles300(expanded)
            tmp_path = Path(tmpdir) / f"{sf.stem}.{stage}"
            tmp_path.write_text(translated, encoding="utf-8")

            proc = subprocess.run(
                ["glslangValidator", "-S", stage, str(tmp_path)],
                capture_output=True,
                text=True,
            )
            if proc.returncode == 0:
                passed += 1
            else:
                failed.append((sf.name, (proc.stdout + "\n" + proc.stderr).strip()))

    print(f"GLES 3.00 Shader Validation: {passed}/{len(shader_files)} passed.")
    if failed:
        print("\n=== FAILED SHADERS ===", file=sys.stderr)
        for name, err in failed:
            print(f"\n--- {name} ---\n{err}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
