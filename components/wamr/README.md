# WAMR integration

The `upstream/` sources are from
[WebAssembly Micro Runtime (WAMR)](https://github.com/wasm-micro-runtime/wasm-micro-runtime),
tag [`WAMR-2.4.4`](https://github.com/wasm-micro-runtime/wasm-micro-runtime/tree/WAMR-2.4.4)
(commit `8c18e3f68b16c4bcaf05996b2636f6ed2b4cf629`), licensed under
[Apache-2.0 WITH LLVM-exception](upstream/LICENSE).
The build includes only the core interpreter,
AOT loader, built-in libc, allocator, and shared utilities. The `platform/`
directory adapts WAMR to the Bouffalo SDK's FreeRTOS, heap and cache APIs.

`CONFIG_WAMR_INTERP` and `CONFIG_WAMR_AOT` can be enabled separately. AOT
currently targets the BL616 and BL616CL ILP32F ABI and needs executable SRAM.
It does not support loading AOT code into non-executable PSRAM. No JIT or WASI
APIs are enabled. The interpreter can run architecture-independent `.wasm`
modules.

## Local patches

The vendored tree currently carries one local fix while waiting for an
upstream release:

- RISC-V AOT PC-relative relocations: `R_RISCV_PCREL_HI20` and
  `R_RISCV_PCREL_LO12_I/S` are paired by the AUIPC address instead of assuming
  the LO12 instruction immediately follows the AUIPC at +4. The approach
  follows upstream WAMR issue
  [#4765](https://github.com/wasm-micro-runtime/wasm-micro-runtime/issues/4765)
  and PR
  [#4951](https://github.com/bytecodealliance/wasm-micro-runtime/pull/4951),
  with a growable per-relocation-group cache instead of a fixed-size cache;
  the relocation-group cache reset hook follows PR
  [#4777](https://github.com/bytecodealliance/wasm-micro-runtime/pull/4777).
  Files: `upstream/core/iwasm/aot/arch/aot_reloc_riscv.c`,
  `upstream/core/iwasm/aot/aot_reloc.h`,
  `upstream/core/iwasm/aot/aot_loader.c`.

Remove this patch and sync with upstream once a release contains the fix.
