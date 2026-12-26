# pq_bench

ML-KEM-512, 768 and 1024 (FIPS 203) and ML-DSA-44, 65 and 87 (FIPS 204) on the Dabao, checked against known answers and timed.

Armstrong Subero, RV Embedded

## Building

    bao_flash build pq_bench
    bao_flash flash COM4 pq_bench

Output is on UART2 at 115200 baud.

Part 1 checks known answers. Part 2 runs each operation 20 times and prints the cycles, the mean time and the stack used.

## Speed ups

The switches are at the top of main.c, 1 for on and 0 for off.

- PQ_KECCAK_ASM, Keccak in RV32 assembly
- PQ_SCE_KECCAK, one Keccak state in four on the SCE hash engine
- PQ_NTT_ASM, mldsa-native's RV32IM NTT
- PQ_KEM_NTT_ASM, an RV32IM NTT for ML-KEM
- PQ_FAST_MEM, word at a time memcpy and memset
- PQ_BIO, the public matrix on the four BIO cores, the SCE and the CPU together
- PQ_LIB_OPT, the optimisation level of the two libraries

If the SCE or a BIO core does not answer, that work is done on the CPU.

## Known answers

host/gen_vectors.py builds the same sources on a PC, checks the outputs against OpenSSL and kyber-py, and writes pq_vectors.h.

## Limits

- For benchmarks only. A product needs an SP 800-90A DRBG and SP 800-90B health tests in front of the TRNG.
- PQ_BIO calls bio_init once at startup, which sets the BIO clock.
- Library calls run on a 192 KB stack in .bss.

## Credits

mlkem-native and mldsa-native by the mlkem-native and mldsa-native project authors, Apache-2.0 OR ISC OR MIT. THIRD_PARTY_NOTICES.txt lists the commits and the changes, which are marked ROVARI.

The Keccak round comes from XKCP by the Keccak team, CC0. The SCE tables come from bunnie's bao1x-api in xous-core, Apache-2.0.
