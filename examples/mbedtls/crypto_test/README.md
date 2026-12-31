# Mbed TLS API regression test

This firmware checks the SDK's public Mbed TLS APIs and reports machine-readable
functional results and optional API latency measurements. It does not establish
a network connection or use application keys.

## Build profiles

| `CONFIG_CRYPTO_TEST_PROFILE` | Library | Public API | Backend |
| --- | --- | --- | --- |
| 0 | v3 | Mbed TLS | Software |
| 1 | v3 | Mbed TLS | Hardware AES, ECC and SHA |
| 2 | v2 | Mbed TLS | Software |
| 3 | v2 | Mbed TLS | Hardware AES, ECC and SHA |
| 4 | v3 | PSA | Software |
| 5 | v3 | PSA | Hardware AES, ECC and SHA |
| 6 | v3 | Mbed TLS | Software GCM; hardware for other AES modes, ECC and SHA |

The Makefile derives the library and hardware configuration from the profile.
Use a separate build directory for each profile. For example:

```sh
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap CONFIG_STRICT=y \
    CONFIG_CRYPTO_TEST_PROFILE=1 BUILD_DIR=build-hw
make CHIP=bl618dg BOARD=bl618dgdk CPU_ID=ap CONFIG_STRICT=y \
    CONFIG_CRYPTO_TEST_PROFILE=5 CONFIG_CRYPTO_TEST_BENCH=y \
    CONFIG_PSRAM=y CONFIG_PSRAM_COPY_CODE=y BUILD_DIR=build-psa
```

Single-core targets use their corresponding `CHIP` and `BOARD` without `CPU_ID`.
Run the resulting firmware with the board console at 2000000 baud. The test
starts once after boot and finishes with a `CRYPTO` JSON summary.

## Functional coverage

- AES ECB, CBC and CTR with 128-, 192- and 256-bit keys; XTS with total key sizes
  of 256 and 512 bits.
- AES GCM and CCM with all three AES key sizes; ChaCha20-Poly1305.
- ECDH shared-secret known answers and ECDSA known-signature verification,
  generated signatures and verification, using P-256 and P-384.
- SHA-1, SHA-224, SHA-256, SHA-384, SHA-512 and HMAC-SHA256 known answers.
- Stateful, in-place, partial-length and expected error cases where the public
  API supports them. Rejected tags and signatures must return the expected code.

The checked-out PSA cipher implementation does not implement XTS. Profiles 4
and 5 explicitly verify `PSA_ERROR_NOT_SUPPORTED` and report one declared XTS
skip. They do not call a legacy function and report it as PSA coverage. XTS
remains required through the Mbed TLS API in the other profiles.

Route probes count actual AES, PKA and SHA driver calls during functional tests.
Software profiles require zero calls; hardware profiles require the applicable
engine to be used. Counter collection is inactive during latency measurements;
the thin driver wrappers remain linked. Compare results from the same test
binary and profile conditions. Normal entropy, random generation and ECC
blinding remain enabled.

## Performance measurements

The registered functional cases use ordinary Flash XIP. The dedicated AP
performance cases enable `CONFIG_PSRAM=y` and `CONFIG_PSRAM_COPY_CODE=y`, placing
ordinary code and read-only data in PSRAM through the standard startup copy
path. This is a qualified API-latency measurement condition, not a general
acceleration: CCM was slower in the placement comparison. It does not establish
that a Flash execution problem has been fixed. Performance comparisons require
the same code placement and fresh calibration for that condition.
References apply to the full standard PSRAM-enabled, code-copy memory
configuration, including PSRAM heap availability. Although the three I/O buffers
remain in internal RAM, this is not an isolated instruction-fetch experiment.
These API-latency results do not guarantee application throughput.

With `CONFIG_CRYPTO_TEST_BENCH=y`, each supported symmetric mode measures
encryption and decryption with reused and fresh contexts. Fresh PSA measurements
include key import and destruction. Payload sizes are 16, 1024, 1200 and 16384
bytes; the single-block ECB API uses 16 bytes. ECC measures key generation,
ECDH derivation, ECDSA signing and verification. SHA and HMAC are functional
checks in this test.

PSA key generation measures `psa_generate_key` and key destruction; it does not
export the public key inside that measurement. The direct Mbed TLS key-pair API
also computes the public point. Compare key-generation results within the same
API profile rather than treating those two measurements as equivalent work.
Functional PSA checks separately export and verify the public key.

Each operation is warmed up, batched to at least 2 ms when possible, then sampled
seven times. Reported `p50_ns` and `p95_ns` are normalized batch averages using a
microsecond timer; they do not indicate nanosecond timer resolution. UART output
occurs outside the timed region. All operation return values are checked.

Batch calibration and measured rounds call the same out-of-line helper, separate
from statistics and output. The metadata identifies this measurement condition as
`timing: "out_of_line_batch_us_v1"`. This fixes the measurement call frame; it
does not accelerate ordinary public API calls or establish a cache or other
microarchitecture root cause. Existing measurements from a different timing
policy require fresh calibration before performance-gate comparisons. Old logs
must retain their original metadata.

The metadata records the runtime profile, library, clocks, full compiler banner,
Flash JEDEC ID and clock, image offset, optimization, code placement and buffer layout.
`code_memory` is `psram_xip` when `CONFIG_PSRAM_XIP` is enabled,
`psram_copy` when only `CONFIG_PSRAM_COPY_CODE` is enabled, and `flash_xip` otherwise. A bare
GCC version does not distinguish toolchain distributions or runtime libraries;
different Flash and boot conditions also require their own baseline.
Dedicated software GCM uses the SDK component's optimization
settings, which may differ from the application optimization. Performance limits
belong to reviewed CI baselines with matching fingerprints. Missing baselines
must fail a registered performance case; a CI run must never update its own
acceptance limits.

## Result records

Every record starts with `CRYPTO ` followed by one JSON object. The stream has
one `meta`, functional `check` and `route` records, optional `metric` records,
and one final `summary`. A consumer must verify required algorithm coverage and
record counts as well as the summary status. Missing records, duplicate
identities, unexpected skips, explicit failures or invalid JSON are failures.

Buffers and keys in this firmware are public test data. The deterministic
IV/nonce inputs permit reproducible known-answer and latency tests and must not
be used as an application encryption pattern.
