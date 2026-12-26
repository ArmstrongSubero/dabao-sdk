# slh_verify

SLH-DSA (FIPS 205) signature verification on the Dabao with SLH-DSA-SHA2-128f and SLH-DSA-SHA2-128s, checked against NIST's test vectors and timed.

Armstrong Subero, RV Embedded

## Building

    bao_flash build slh_verify
    bao_flash flash COM27 slh_verify

Output is on UART2 at 115200 baud.

Part 1 verifies 20 NIST ACVP cases, eight good signatures and twelve bad ones. Part 2 verifies each good signature 25 times and prints the cycles, the mean time and the stack used.

## Speed ups

The switches are at the top of main.c, 1 for on and 0 for off.

- SLH_SHA256_ASM, SHA-256 in RV32 assembly
- SLH_SCE_SHA256, SHA-256 on the SCE hash engine
- SLH_PARALLEL, the WOTS+ chains on the engine and the CPU together
- SLH_BIO, adds the four BIO cores to the chains, needs SLH_PARALLEL
- SLH_FAST_MEM, word at a time memcpy and memset
- SLH_LIB_OPT, the optimisation level of the library

If the engine does not answer, that work is done on the CPU.

## Known answers

host/gen_vectors.py downloads the files from NIST's ACVP-Server, release v1.1.0.40, and writes slh_vectors.h.

## Limits

- Only the SHA2 parameter sets, without pre-hash.
- SLH_BIO calls bio_init once at startup, which sets the BIO clock.
- Do not call the SDK's SHA functions while a library call is running.

## Credits

slhdsa-c by the slhdsa-c project authors, originally by Markku-Juhani O. Saarinen, Apache-2.0 OR ISC OR MIT. THIRD_PARTY_NOTICES.txt lists the commit and the changes, which are marked ROVARI.

The test cases come from NIST's ACVP-Server.
