# slh_bench

SLH-DSA (FIPS 205) on the Dabao with SLH-DSA-SHA2-128f and SLH-DSA-SHA2-128s, checked against NIST's test vectors and timed.

Armstrong Subero, RV Embedded

## Building

    bao_flash build slh_bench
    bao_flash flash COM27 slh_bench

Output is on UART2 at 115200 baud.

Part 1 checks key generation and signing against NIST ACVP cases. Part 2 times key generation, signing and verification, 20 times for 128f and 5 times for 128s. The whole run takes a little over a minute.

## Speed ups

The switches are at the top of main.c, 1 for on and 0 for off.

- SLH_SHA256_ASM, SHA-256 in RV32 assembly
- SLH_SCE_SHA256, SHA-256 on the SCE hash engine
- SLH_PARALLEL, the WOTS+ chains on the engine and the CPU together
- SLH_FAST_MEM, word at a time memcpy and memset
- SLH_LIB_OPT, the optimisation level of the library

If the engine does not answer, that work is done on the CPU.

## Known answers

host/gen_vectors.py downloads the files from NIST's ACVP-Server, release v1.1.0.40, and writes slh_vectors.h.

## Limits

- For benchmarks only. A product needs an SP 800-90A DRBG and SP 800-90B health tests in front of the TRNG.
- Only the SHA2 parameter sets, without pre-hash.
- Do not call the SDK's SHA functions while a library call is running.

## Credits

slhdsa-c by the slhdsa-c project authors, originally by Markku-Juhani O. Saarinen, Apache-2.0 OR ISC OR MIT. THIRD_PARTY_NOTICES.txt lists the commit and the changes, which are marked ROVARI.

The test cases come from NIST's ACVP-Server.
