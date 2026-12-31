#!/usr/bin/env python3
"""Exercise the production AES return/state paths using a functional C HAL model."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parent
CASES = ['ecb_encrypt_timeout', 'ecb_decrypt_timeout', 'cbc_encrypt_timeout_first',
         'cbc_decrypt_timeout_first', 'cbc_encrypt_timeout_second', 'cbc_decrypt_timeout_second',
         'ctr_timeout_first', 'ctr_timeout_second', 'ecb_encrypt_take_failure', 'cbc_encrypt_take_failure',
         'ctr_take_failure', 'ecb_encrypt_give_failure', 'cbc_encrypt_give_failure', 'ctr_give_failure',
         'ctr_zero_take_failure', 'ecb_control', 'cbc_control', 'ctr_control']
PREFETCH_CASES = ['prefetch_timeout', 'prefetch_take_failure', 'prefetch_give_failure', 'prefetch_control']
CORE_HEADER = '''#ifndef MODEL_BFLB_CORE_H
#define MODEL_BFLB_CORE_H
#define _BFLB_CORE_H
#include <stdint.h>
#include <stddef.h>
#include <errno.h>
#define ATTR_NOCACHE_NOINIT_RAM_SECTION
#define BFLB_NAME_SEC_AES "sec_aes"
struct bflb_device_s {
    uint32_t reg_base;
};
struct bflb_device_s *bflb_device_get_by_name(const char *name);
uint32_t getreg32(uintptr_t address);
void putreg32(uint32_t value, uintptr_t address);
uint64_t bflb_mtimer_get_time_ms(void);
#endif
'''


def run_variant(args, output, version, prefetch, np):
    sdk = args.sdk.resolve()
    port = sdk / 'components/crypto/mbedtls/port/hw_acc'
    upstream = sdk / 'components/crypto/mbedtls' / ('mbedtls_v3' if version == 3 else 'mbedtls')
    tag = f'{args.expect}-v{version}-' + ('np' if np else 'ap') + ('-prefetch' if prefetch else '')
    directory = output / tag
    stubs = directory / 'stubs'
    stubs.mkdir(parents=True)
    (stubs / 'bflb_core.h').write_text(CORE_HEADER)
    (stubs / 'bl618dg_glb.h').write_text('#define GLB_CORE_ID_NP 1\n'
                                       'static inline int GLB_Get_Core_Type(void)\n'
                                       '{\n' + f'    return {int(np)};\n' + '}\n')
    config = stubs / 'config.h'
    config.write_text('#define MBEDTLS_AES_C\n#define MBEDTLS_AES_ALT\n'
                      '#define MBEDTLS_CIPHER_MODE_CTR\n#define MBEDTLS_CIPHER_MODE_CBC\n')
    sources = [port / 'aes_alt.c', sdk / 'drivers/lhal/src/bflb_sec_aes.c',
               upstream / 'library/platform_util.c', ROOT / 'aes_error_host.c']
    # Static descriptor/DMA addresses must fit the production port's RV32 casts.
    flags = [os.environ.get('CC', 'cc'), '-O1', '-g', '-Wall', '-Wextra', '-Werror',
             '-Wno-pointer-to-int-cast', '-fno-pie', '-no-pie', '-ffunction-sections', '-fdata-sections',
             '-Wl,--gc-sections', '-Wl,--wrap=bflb_aes_link_update', '-DBL618DG=1',
             '-include', str(stubs / 'bflb_core.h'), '-I' + str(stubs), '-I' + str(port),
             '-I' + str(upstream / 'include'), '-I' + str(upstream / 'library'),
             '-I' + str(sdk / 'drivers/lhal/include'), '-DMBEDTLS_CONFIG_FILE="' + str(config) + '"']
    if version == 2:
        flags += ['-DCONFIG_MBEDTLS_V2=1']
    if prefetch:
        flags += ['-DCONFIG_MBEDTLS_GCM_HW_PREFETCH=1']
    if args.expect == 'fixed':
        flags += ['-DEXPECT_FIXED=1']
    if args.sanitize:
        flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
    binary = directory / 'aes_error_host'
    command = flags + [str(source) for source in sources] + ['-o', str(binary)]
    (directory / 'build-command.json').write_text(json.dumps(command, indent=2) + '\n')
    build = subprocess.run(command, capture_output=True, text=True)
    (directory / 'build.log').write_text(build.stdout + build.stderr)
    if build.returncode:
        raise RuntimeError(build.stdout + build.stderr)
    rows = []
    for case in CASES + (PREFETCH_CASES if prefetch else []):
        run = subprocess.run([str(binary), case], capture_output=True, text=True)
        (directory / (case + '.log')).write_text(run.stdout + run.stderr)
        if run.returncode:
            raise RuntimeError(f'{tag}/{case}\n{run.stdout}{run.stderr}')
        rows.append(dict(part.split('=', 1) for part in run.stdout.split()[1:]))
    result = {'boundary': 'Actual port and C LHAL; register/timer/DMA markers are modeled. '
                          'No encryption oracle, physical fault, cache timing or ROM dispatch is tested.',
              'expectation': args.expect, 'version': version, 'prefetch': prefetch,
              'cpu_group': int(np), 'sanitizers': args.sanitize,
              'source_sha256': {str(source): hashlib.sha256(source.read_bytes()).hexdigest()
                                for source in sources}, 'cases': rows}
    (directory / 'RESULTS.json').write_text(json.dumps(result, indent=2) + '\n')
    print(f'PASS: {tag}, {len(rows)} independent processes')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sdk', type=Path, default=ROOT.parents[3])
    parser.add_argument('--expect', choices=['fixed', 'baseline'], default='fixed',
                        help='baseline explicitly checks the old incorrect return behavior')
    parser.add_argument('--version', choices=['2', '3', 'all'], default='all')
    parser.add_argument('--sanitize', action='store_true')
    parser.add_argument('--output', type=Path, help='preserve evidence in a new directory')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='mbedtls-aes-error-') as temporary:
        output = args.output.resolve() if args.output else Path(temporary)
        output.mkdir(parents=True, exist_ok=True)
        for version in (2, 3):
            if args.version != 'all' and int(args.version) != version:
                continue
            for prefetch in ((False, True) if version == 3 else (False,)):
                for np in (False, True):
                    run_variant(args, output, version, prefetch, np)


if __name__ == '__main__':
    main()
