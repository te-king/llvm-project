# AEON R2 firmware ABI

The target uses little-endian data and big-endian instruction fields. The
vendor assembler options are `-maeonR2 -EL -EBinst`. Use the vendor linker
without `--relax` for objects containing debug or unwind information.

## Entering compiled code

Ordinary functions expect an eight-byte aligned stack pointer in r1. Rounding
the frame size up preserves the caller's alignment. It cannot repair an
unaligned incoming stack. Check the stack at each firmware entry point,
including interrupt callbacks.

For a word-aligned caller, mark the LLVM IR entry function `"stackrealign"`
or use a wrapper that saves the incoming r1, aligns it before calling compiled
code and restores it on return. This does not change where the caller put
stack arguments. The backend disables tail jumps from functions with this
attribute so the callee receives the aligned stack. It keeps r1 usable at
every instruction of the alignment sequence because interrupts can use the
interrupted stack.

Arguments occupy consecutive words in r3 through r8 and then on the stack.
The low word of a 64-bit argument can be in r8 with its high word on the
stack. LLVM IR `va_arg` walks this packed sequence. A frontend that expands
`va_arg` itself must implement the same rule.

## Interrupts and atomics

The stock MST9U4 interrupt entry does not save SPR 0x2808. The default
`mst9u4` CPU therefore leaves widening multiplication disabled. Enable
`+mul64` only if the high product survives an interrupt between the multiply
and the SPR read. Adjacency in the instruction stream does not prevent an
interrupt. The LLVM `"interrupt"` attribute saves modified GPRs and returns
with `b.rfe`. It does not preserve SPR 0x2808.

Aligned atomic accesses through 32 bits use native loads and stores.
Read-modify-write operations and 64-bit accesses require supervisor mode
and mask the timer and external interrupts in SPR 17. This assumes a single
core with no competing access from DMA or other bus masters. Fences are
compiler barriers only. Use the platform's device-specific synchronization
for MMIO.

## Testing

Configure LLVM with `-DLLVM_EXPERIMENTAL_TARGETS_TO_BUILD=AEON`. In a
configured build tree, build `llc llvm-mc FileCheck count not llvm-config`
and run `bin/llvm-lit -sv /path/to/llvm/test/{CodeGen,MC}/AEON`.
The [monitor test suite](https://github.com/te-king/monitor-fixer/tree/2d04c91e58acfc356b62257a64caed73b9e89aa6/aeon-tests)
contains the measured encoding table and its generator, vendor assembler
comparisons, and simulator tests.
