#!/usr/bin/env python3
"""Compile the actual SHA port and public headers; model only HAL return values."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


CORE_STUB = """\
#ifndef SHA_TEST_CORE_H
#define SHA_TEST_CORE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
struct bflb_device_s { uintptr_t reg_base; };
#define ATTR_NOCACHE_NOINIT_RAM_SECTION
#define BFLB_NAME_SEC_SHA "sha"
struct bflb_device_s *bflb_device_get_by_name(const char *name);
void bflb_l1c_dcache_clean_range(void *buffer, size_t length);
static inline int bflb_check_cache_addr_aligned(uintptr_t address) { return !(address & 31); }
static inline void *bflb_get_no_cache_addr(const void *buffer) { return (void *)buffer; }
#endif
"""
CONFIG_STUB = """\
#define MBEDTLS_SHA1_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA512_C
#define MBEDTLS_SHA1_ALT
#define MBEDTLS_SHA256_ALT
#define MBEDTLS_SHA512_ALT
#define MBEDTLS_INTERNAL_VALIDATE_RET(cond, error) do { if (!(cond)) return (error); } while (0)
#define MBEDTLS_INTERNAL_VALIDATE(cond) do { if (!(cond)) return; } while (0)
"""


def run(sdk, source_sdk, destination, sanitize, baseline):
    destination.mkdir(parents=True, exist_ok=True)
    stubs = destination / "stubs"
    (stubs / "mbedtls").mkdir(parents=True, exist_ok=True)
    for filename, text in {
        "bflb_core.h": CORE_STUB,
        "sha_error_config.h": CONFIG_STUB,
        "common.h": '#include "sha_error_config.h"\n',
        "mbedtls/build_info.h": '#include "sha_error_config.h"\n',
        "mbedtls/platform_util.h": "#include <stddef.h>\nvoid mbedtls_platform_zeroize(void *, size_t);\n",
    }.items():
        (stubs / filename).write_text(text)

    records = []
    source_dir = source_sdk / "components/crypto/mbedtls/port/hw_acc"
    for version, upstream in (("v2", "mbedtls"), ("v3", "mbedtls_v3")):
        executable = destination / ("sha-error-" + version)
        command = [os.environ.get("CC", "cc"), "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror",
                   "-ffunction-sections", "-fdata-sections", '-DMBEDTLS_CONFIG_FILE="sha_error_config.h"',
                   "-include", str(stubs / "bflb_core.h"), "-D_BFLB_CORE_H"]
        if version == "v2":
            command += ["-DCONFIG_MBEDTLS_V2"]
        if sanitize:
            command += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-pie", "-no-pie"]
        command += ["-I" + str(stubs), "-I" + str(sdk / "components/crypto/mbedtls" / upstream / "include"),
                    "-I" + str(source_dir), "-I" + str(sdk / "drivers/lhal/include")]
        command += [str(source_dir / (name + "_alt.c")) for name in ("sha1", "sha256", "sha512")]
        command += [str(Path(__file__).with_name("sha_error_host.c")), "-Wl,--gc-sections", "-o", str(executable)]
        compiled = subprocess.run(command, text=True, capture_output=True)
        (destination / (version + "-build.log")).write_text(compiled.stdout + compiled.stderr)
        if compiled.returncode:
            raise RuntimeError(compiled.stdout + compiled.stderr)
        arguments = [str(executable)] + (["finish-error"] if baseline else [])
        completed = subprocess.run(arguments, text=True, capture_output=True)
        (destination / (version + "-run.log")).write_text(completed.stdout + completed.stderr)
        if baseline:
            if completed.returncode != 1 or completed.stdout.count("SHA finish mismatch algorithm=") != 3:
                raise RuntimeError("Baseline did not reproduce the finish return-contract failure")
            print(version + ": old source reproduces missing finish error")
        else:
            if completed.returncode:
                raise RuntimeError(completed.stdout + completed.stderr)
            print(version + ": " + completed.stdout.strip())
        records.append({"version": version, "compile_command": command, "run_command": arguments,
                        "returncode": completed.returncode, "output": completed.stdout + completed.stderr})
    (destination / "RESULTS.json").write_text(json.dumps({"source_sdk": str(source_sdk), "sanitize": sanitize,
                                                          "baseline_reproduction": baseline, "runs": records}, indent=2) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-sdk", type=Path, help="Alternate source tree for baseline reproduction")
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--expect-baseline", action="store_true")
    args = parser.parse_args()
    sdk = Path(__file__).resolve().parents[4]
    source_sdk = args.source_sdk.resolve() if args.source_sdk else sdk
    if args.output_dir:
        run(sdk, source_sdk, args.output_dir.resolve(), args.sanitize, args.expect_baseline)
    else:
        with tempfile.TemporaryDirectory(prefix="sha-port-errors-") as temporary:
            run(sdk, source_sdk, Path(temporary), args.sanitize, args.expect_baseline)


if __name__ == "__main__":
    main()
