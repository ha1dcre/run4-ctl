#!/usr/bin/env python3
"""Build a standalone RUN4 Field pack with an existing Open Field toolchain."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def run(*args, cwd):
    subprocess.run(args, cwd=cwd, check=True)


def tool(open_field, name, *args):
    run(sys.executable, "-I", str(open_field / "tools" / name), *map(str, args), cwd=open_field)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--open-field", required=True, type=Path)
    parser.add_argument("--sdk", type=Path, help="root of the extracted RUN4 CTL SDK 0.2.1 release")
    parser.add_argument("--out", default=Path("RUN4 FIELD.pack"), type=Path)
    args = parser.parse_args()
    open_field = args.open_field.resolve()
    out = args.out.resolve()
    if out.exists():
        parser.error(f"output already exists: {out}")
    if not (open_field / "open-xy/local/toolchain/bin").is_dir():
        parser.error("install the Blackfin toolchain in the Open Field checkout first")
    source = Path(__file__).resolve().parent
    sdk_files = {
        "r4p.c": "src/r4p.c",
        "r4p.h": "src/r4p.h",
        "run4ctl.c": "sdk/src/run4ctl.c",
        "run4ctl.h": "sdk/include/run4ctl.h",
        "run4ctl_transport.c": "sdk/src/run4ctl_transport.c",
        "run4ctl_transport.h": "sdk/include/run4ctl_transport.h",
    }
    sdk = args.sdk.resolve() if args.sdk else source / "vendor"
    inputs = {name: sdk / (path if args.sdk else name) for name, path in sdk_files.items()}
    for path in inputs.values():
        if not path.is_file():
            parser.error(f"SDK file missing: {path}. Pass --sdk with the extracted SDK 0.2.1 release.")

    with tempfile.TemporaryDirectory(prefix="run4-field-build-") as work:
        stage = Path(work)
        shutil.copytree(source / "src", stage / "src")
        vendor = stage / "vendor"
        vendor.mkdir()
        for name, path in inputs.items():
            shutil.copyfile(path, vendor / name)
        generated = stage / "generated"
        generated.mkdir()
        for name, vendor in (("codec", "r4p"), ("session", "run4ctl"), ("transport", "run4ctl_transport")):
            (generated / f"{name}.cpp").write_text(
                f'#include "../src/string.h"\n#include "../vendor/{vendor}.c"\n', encoding="utf-8"
            )
        # The SDK preserves its own include spelling. Supply the minimal C header
        # through the freestanding compiler include path without editing SDK sources.
        recipe = json.loads((source / "recipe.json").read_text())
        profile = json.loads((source / "profile.json").read_text())
        recipe["sources"] = [str(stage / path) for path in recipe["sources"]]
        for table in profile["tables"]:
            table["file"] = str(stage / table["file"])
        recipe_path = stage / "recipe.json"
        profile_path = stage / "profile.json"
        recipe_path.write_text(json.dumps(recipe), encoding="utf-8")
        profile_path.write_text(json.dumps(profile), encoding="utf-8")

        # Compile the two SDK sources that include <string.h> with the pack shim.
        # All other files are compiled by the Open Field recipe builder.
        bin_dir = open_field / "open-xy/local/toolchain/bin"
        for index, file in enumerate(recipe["sources"]):
            if Path(file).parent != generated or Path(file).suffix != ".cpp":
                continue
            assembly = Path(file).with_suffix(".s.tmp")
            obj = Path(file).with_suffix(".o")
            run(str(bin_dir / "bfin-elf-g++"), "-mcpu=bf707", "-std=gnu++11", "-O2",
                "-ffreestanding", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
                "-fno-use-cxa-atexit", "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
                "-fno-common", "-fno-tree-loop-distribute-patterns", "-fomit-frame-pointer",
                "-nostdinc++", "-I" + str(stage / "src"), "-S", file, "-o", str(assembly), cwd=stage)
            run(str(bin_dir / "bfin-elf-as"), "-mcpu=bf707", "-o", str(obj), str(assembly), cwd=stage)
            recipe["sources"][index] = str(obj)
        recipe_path.write_text(json.dumps(recipe), encoding="utf-8")

        tool(open_field, "pack_build.py", "card", "--recipe", recipe_path, "--out", generated / "card.s")
        tool(open_field, "table_build.py", "--profile", profile_path, "--all")
        candidate = stage / "RUN4 FIELD.pack"
        tool(open_field, "pack_build.py", "build3", "--recipe", recipe_path, "--profile", profile_path,
             "--build-dir", stage / "build", "--out", candidate)
        tool(open_field, "pack_build.py", "check", "--pack", candidate)
        out.parent.mkdir(parents=True, exist_ok=True)
        with out.open("xb") as file:
            file.write(candidate.read_bytes())
        print(out)


if __name__ == "__main__":
    main()
