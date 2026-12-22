#!/usr/bin/env python3
"""
Orbiter Mobile — Extreme Pre-Release Android Asset, Scenario & Mali Shader Integrity Gate.
Runs in CI right after staging assets/orbiter/ and jniLibs/arm64-v8a/.
Fails the build immediately if ANY runtime dependency referenced by Sol.cfg,
Quick Play/Career scenarios, vessel configs, meshes, native .so modules,
XRSound.cfg, or Mali-G76 shaders is missing or unsafe.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
ASSETS = ROOT / "android" / "app" / "src" / "main" / "assets" / "orbiter"
JNILIBS = ROOT / "android" / "app" / "src" / "main" / "jniLibs" / "arm64-v8a"

errors = []
warnings = []


def fail(msg: str) -> None:
    errors.append(msg)
    print(f"::error::{msg}")


def check_file_ci(base: pathlib.Path, rel_path: str, context: str) -> pathlib.Path | None:
    """Case-insensitive path check (Orbiter configs sometimes vary case, Android FS is case-sensitive)."""
    rel_clean = rel_path.replace("\\", "/").lstrip("./")
    exact = base / rel_clean
    if exact.is_file():
        return exact
    # Check case-insensitive match to catch case mismatches on Linux/Android
    parts = rel_clean.split("/")
    cur = base
    for part in parts:
        if not cur.is_dir():
            fail(f"MISSING ({context}): {rel_clean}")
            return None
        matches = [p for p in cur.iterdir() if p.name.lower() == part.lower()]
        if not matches:
            fail(f"MISSING ({context}): {rel_clean}")
            return None
        cur = matches[0]
    if cur.is_file():
        fail(f"CASE MISMATCH ({context}): referenced '{rel_clean}' but staged '{cur.relative_to(base)}'")
        return cur
    fail(f"MISSING ({context}): {rel_clean}")
    return None


def parse_kv(path: pathlib.Path) -> dict[str, str]:
    kv = {}
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.split(";", 1)[0].strip()
        if "=" in line:
            k, v = line.split("=", 1)
            kv[k.strip().lower()] = v.strip()
    return kv


def check_boot_files() -> None:
    mandatory = [
        "Star.bin",
        "Constell.bin",
        "Constell2.bin",
        "Config/Sol.cfg",
        "Config/Base.cfg",
        "XRSound.cfg",
        "Modules/OGLClient/Tile.vs",
        "Modules/OGLClient/Tile.fs",
        "Modules/OGLClient/Mesh.vs",
        "Modules/OGLClient/Mesh.fs",
    ]
    for m in mandatory:
        check_file_ci(ASSETS, m, "mandatory boot asset")


def check_sol_graph() -> set[str]:
    sol_cfg = ASSETS / "Config" / "Sol.cfg"
    if not sol_cfg.is_file():
        fail("Config/Sol.cfg missing")
        return set()

    bodies = []
    for raw in sol_cfg.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.split(";", 1)[0].strip()
        m = re.match(r"^(?:Star|Planet|[A-Za-z0-9_]+:Moon)\d+\s*=\s*(.+)$", line, re.IGNORECASE)
        if m:
            bodies.append(m.group(1).strip())

    if len(bodies) < 20:
        fail(f"Sol.cfg parsed unexpectedly few bodies ({len(bodies)})")

    available_bases: set[str] = set()
    for body in bodies:
        cfg_path = check_file_ci(ASSETS, f"Config/{body}.cfg", "Sol.cfg body")
        if not cfg_path:
            continue
        kv = parse_kv(cfg_path)
        mod = kv.get("module", "")
        if mod:
            so_name = f"lib{mod}.so"
            if not (JNILIBS / so_name).is_file():
                fail(f"MISSING .SO (Sol.cfg -> Config/{body}.cfg Module={mod}): {so_name}")
        # Check bases directory if present
        base_dir = ASSETS / "Config" / body / "Base"
        if base_dir.is_dir():
            for bcfg in base_dir.glob("*.cfg"):
                bkv = parse_kv(bcfg)
                if "name" in bkv:
                    available_bases.add(bkv["name"].lower())
                available_bases.add(bcfg.stem.lower())

    print(f"[OK] Checked {len(bodies)} Sol.cfg celestial bodies and {len(available_bases)} surface bases.")
    return available_bases


def extract_ui_scenarios() -> list[str]:
    scenarios = set()
    for hdr in [
        ROOT / "android" / "src" / "MissionDirectorLogic.hpp",
        ROOT / "android" / "src" / "CareerAndAutopilotLogic.hpp",
    ]:
        if not hdr.is_file():
            fail(f"Missing logic header: {hdr.relative_to(ROOT)}")
            continue
        txt = hdr.read_text(encoding="utf-8", errors="ignore")
        for m in re.finditer(r'"((?:Delta-glider|Challenges|Checklists|2016 Edition|Demo)/[^"]+)"', txt):
            scenarios.add(m.group(1))
    # Also always verify core Delta-glider & Checklist scenarios
    scenarios.update([
        "Delta-glider/Cape Canaveral",
        "Delta-glider/DG Mk4 in orbit",
        "Delta-glider/Brighton Beach",
        "Checklists/Mission 1 - DG to ISS",
        "Checklists/Mission 3 - Deorbit",
        "Checklists/Quickstart",
        "Challenges/Challenge 4 - Entry and landing",
    ])
    return sorted(scenarios)


def check_scenarios(available_bases: set[str]) -> None:
    scns = extract_ui_scenarios()
    checked_vessels: set[str] = set()
    for rel in scns:
        scn_path = check_file_ci(ASSETS, f"Scenarios/{rel}.scn", "UI/QuickPlay/Career scenario")
        if not scn_path:
            continue
        in_ships = False
        for raw in scn_path.read_text(encoding="utf-8", errors="ignore").splitlines():
            s = raw.strip()
            if s == "BEGIN_SHIPS":
                in_ships = True
                continue
            if s == "END_SHIPS":
                in_ships = False
                continue
            if not in_ships or not s:
                continue
            # Vessel header lines are unindented "VesselName:ClassName"
            if not raw[0].isspace() and ":" in s:
                vclass = s.split(":", 1)[1].strip()
                if vclass and vclass not in checked_vessels:
                    checked_vessels.add(vclass)
                    vcfg = check_file_ci(ASSETS, f"Config/Vessels/{vclass}.cfg", f"scenario {rel}")
                    if vcfg:
                        vkv = parse_kv(vcfg)
                        vmod = vkv.get("module", "")
                        if vmod and not (JNILIBS / f"lib{vmod}.so").is_file():
                            fail(f"MISSING .SO (vessel {vclass} Module={vmod}): lib{vmod}.so")
                        vmesh = vkv.get("meshname", "")
                        if vmesh:
                            mfile = vmesh if vmesh.lower().endswith(".msh") else f"{vmesh}.msh"
                            check_file_ci(ASSETS, f"Meshes/{mfile}", f"vessel {vclass} MeshName")
            elif s.upper().startswith("BASE "):
                bname = s[5:].split(":", 1)[0].strip().lower()
                if bname and bname not in available_bases:
                    fail(f"MISSING BASE (scenario {rel}): '{bname}' not found in any Config/<Body>/Base/*.cfg")

    print(f"[OK] Verified {len(scns)} scenarios and {len(checked_vessels)} unique vessel classes: {sorted(checked_vessels)}")


def check_mali_shaders() -> None:
    shader_dir = ASSETS / "Modules" / "OGLClient"
    if not shader_dir.is_dir():
        fail("Modules/OGLClient shader dir missing")
        return
    vs_files = sorted(shader_dir.glob("*.vs"))
    if len(vs_files) < 10:
        fail(f"Expected >=10 vertex shaders, found {len(vs_files)}")
    for vs in vs_files:
        txt = vs.read_text(encoding="utf-8", errors="ignore")
        # Strip comments
        code = re.sub(r"//.*", "", txt)
        if "VS_LOGZ(" in code or "gl_Position.w" in code:
            fail(f"MALI-G76 REGRESSION in {vs.name}: reads back gl_Position.w / VS_LOGZ() (triggers cmpbe_v2 SIGSEGV)")
        if "transpose(inverse(" in code:
            fail(f"MALI-G76 REGRESSION in {vs.name}: uses transpose(inverse(...)) in vertex shader")
    print(f"[OK] Verified {len(vs_files)} vertex shaders are Mali-G76 cmpbe_v2 safe.")


def check_xrsound_assets() -> None:
    cfg = ASSETS / "XRSound.cfg"
    if not cfg.is_file():
        fail("XRSound.cfg missing")
        return
    checked = 0
    for raw in cfg.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.split("#", 1)[0].split(";", 1)[0].strip()
        if "=" not in line:
            continue
        _, val = line.split("=", 1)
        val = val.strip()
        if val.lower().endswith(".mp3"):
            check_file_ci(ASSETS, val, "XRSound.cfg audio")
            checked += 1
    print(f"[OK] Verified {checked} XRSound.cfg audio entries.")


def main() -> int:
    print("=== Orbiter Mobile Extreme Asset & Scenario Dependency Gate ===")
    check_boot_files()
    bases = check_sol_graph()
    check_scenarios(bases)
    check_mali_shaders()
    check_xrsound_assets()
    if errors:
        print(f"\nFAILED with {len(errors)} critical asset/scenario integrity error(s)!")
        return 1
    print("\nALL ASSET, SCENARIO, MODULE & MALI SHADER GATES PASSED (0 errors)!")
    return 0


if __name__ == "__main__":
    sys.exit(main())
