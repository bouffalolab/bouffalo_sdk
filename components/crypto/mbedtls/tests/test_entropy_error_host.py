#!/usr/bin/env python3
"""Check the actual entropy port's status/length and interrupt-state contract.

Only the TRNG return value and interrupt accessors are stubbed. This test does
not evaluate random output quality or cause a real hardware fault.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--source", type=Path, help="Alternative entropy port source for baseline comparison")
    parser.add_argument("--expect-baseline", action="store_true", help="Verify the old, incorrect return behavior")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    sdk = root.parents[2]
    source = args.source or root / "port/entropy_poll_alt.c"

    with tempfile.TemporaryDirectory(prefix="mbedtls-entropy-errors-") as temporary:
        directory = Path(temporary)
        (directory / "test_config.h").write_text(
            "#define MBEDTLS_ENTROPY_C\n#define MBEDTLS_ENTROPY_HARDWARE_ALT\n"
            "#define MBEDTLS_SHA256_C\n#define MBEDTLS_MD_C\n#define MBEDTLS_NO_PLATFORM_ENTROPY\n"
        )
        core = directory / "host_core.h"
        core.write_text(
            "#include <stddef.h>\n#include <stdint.h>\nstruct bflb_device_s;\n"
            "uintptr_t bflb_irq_save(void);\nvoid bflb_irq_restore(uintptr_t flags);\n"
        )
        for version, upstream in (("v2", root / "mbedtls"), ("v3", root / "mbedtls_v3")):
            executable = directory / version
            command = [os.environ.get("CC", "cc"), "-std=c11", "-O1", "-g", "-Wall", "-Wextra",
                       "-Werror", "-Wno-unused-parameter", "-D_BFLB_CORE_H", "-include", str(core),
                       '-DMBEDTLS_CONFIG_FILE="test_config.h"', "-I" + str(directory),
                       "-I" + str(upstream / "include"), "-I" + str(upstream / "library"),
                       "-I" + str(sdk / "drivers/lhal/include")]
            if version == "v2":
                command += ["-DCONFIG_MBEDTLS_V2"]
            if args.sanitize:
                command += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-no-pie"]
            command += [str(source), str(root / "tests/entropy_error_host.c"), "-o", str(executable)]
            subprocess.run(command, check=True)
            subprocess.run([str(executable)] + (["baseline"] if args.expect_baseline else []), check=True)
            print(f"PASS: {version} entropy port", flush=True)


if __name__ == "__main__":
    main()
