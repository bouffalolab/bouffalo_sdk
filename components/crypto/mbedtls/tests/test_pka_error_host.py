#!/usr/bin/env python3
"""Check port return contracts, without emulating PKA or MPI arithmetic.

The full production MPI helper source is compiled. Only the three public lock
wrapper bodies are selected verbatim from the production files, so their inner
operations can return controlled statuses without linking or emulating hardware.
Full target builds must separately validate the surrounding production files.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def function(source, name):
    start = re.search(r"^int\s+" + re.escape(name) + r"\s*\(", source, re.M)
    if start is None:
        raise RuntimeError("Missing production function: " + name)
    opening = source.index("{", start.start())
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start.start():end]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk-root", type=Path, default=Path(__file__).resolve().parents[4])
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--output-dir", type=Path)
    args = parser.parse_args()
    sdk = args.sdk_root.resolve()
    port = sdk / "components/crypto/mbedtls/port/hw_acc"
    test = Path(__file__).with_name("pka_error_host.c")
    temp = None
    if args.output_dir is None:
        temp = tempfile.TemporaryDirectory(prefix="pka-errors-")
        output = Path(temp.name)
    else:
        output = args.output_dir.resolve()
        output.mkdir(parents=True, exist_ok=True)
    selected = []
    for filename, names in {
        "bignum_alt.c": ["mbedtls_mpi_exp_mod"],
        "ecp_alt.c": ["mbedtls_ecp_mul_restartable", "mbedtls_ecp_muladd_restartable"],
    }.items():
        source = (port / filename).read_text()
        selected.extend(function(source, name) for name in names)
    (output / "pka_wrappers.inc").write_text("\n\n".join(selected) + "\n")
    (output / "common.h").write_text(
        '#include <stddef.h>\n#include <stdint.h>\n#include <stdio.h>\n#include <string.h>\n'
        '#ifdef CONFIG_MBEDTLS_V2\n#define MBEDTLS_PRIVATE(member) member\n#endif\n'
        'size_t strlcpy(char *, const char *, size_t);\n')
    (output / "bflb_core.h").write_text(
        '#include <stdint.h>\nstruct bflb_device_s { uintptr_t reg_base; };\n')
    (output / "pka_test_config.h").write_text(
        '#define MBEDTLS_BIGNUM_C\n#define MBEDTLS_ECP_C\n#define MBEDTLS_ECP_DP_SECP256R1_ENABLED\n')
    runs = []
    for version, directory in [("v2", "mbedtls"), ("v3", "mbedtls_v3")]:
        binary = output / ("pka-" + version)
        command = [os.environ.get("CC", "cc"), "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                   "-Wno-unused-parameter", "-Wno-format-security", "-Wno-sign-compare",
                   "-ffunction-sections", "-fdata-sections", "-DMBEDTLS_ALLOW_PRIVATE_ACCESS",
                   "-include", str(output / "bflb_core.h"), "-D_BFLB_CORE_H",
                   '-DMBEDTLS_CONFIG_FILE="pka_test_config.h"']
        if version == "v2":
            command += ["-DCONFIG_MBEDTLS_V2", "-DMBEDTLS_PRIVATE(member)=member"]
        if args.sanitize:
            command += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-pie", "-no-pie"]
        command += ["-I" + str(output), "-I" + str(sdk / "components/crypto/mbedtls" / directory / "include"),
                    "-I" + str(port), "-I" + str(sdk / "drivers/lhal/include"),
                    str(test), str(port / "bignum_ext.c"), "-Wl,--gc-sections", "-o", str(binary)]
        built = subprocess.run(command, capture_output=True, text=True)
        (output / (version + "-build.log")).write_text(built.stdout + built.stderr)
        if built.returncode:
            raise RuntimeError(built.stdout + built.stderr)
        run = subprocess.run([str(binary)], capture_output=True, text=True)
        (output / (version + "-run.log")).write_text(run.stdout + run.stderr)
        print(version, run.stdout.strip(), flush=True)
        runs.append({"version": version, "command": command, "returncode": run.returncode,
                     "stdout": run.stdout, "stderr": run.stderr})
    (output / "RESULTS.json").write_text(json.dumps({
        "scope": "Return/cleanup paths only; inner MPI/PKA operations supply statuses, no arithmetic emulation",
        "sources": {str(port / name): hashlib.sha256((port / name).read_bytes()).hexdigest()
                    for name in ["bignum_alt.c", "ecp_alt.c", "bignum_ext.c"]}, "runs": runs}, indent=2) + "\n")
    if any(run["returncode"] for run in runs):
        raise SystemExit(1)
    if temp:
        temp.cleanup()


if __name__ == "__main__":
    main()
