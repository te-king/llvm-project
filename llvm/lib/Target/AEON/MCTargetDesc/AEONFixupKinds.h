//===-- AEONFixupKinds.h - AEON fixups ---------------------------*- C++ -*-===//
//
// One fixup kind per relocation the vendor assembler uses for a symbol in an
// instruction (measured: aeon-tests/mc in the monitor-fixer repository).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONFIXUPKINDS_H
#define LLVM_LIB_TARGET_AEON_MCTARGETDESC_AEONFIXUPKINDS_H

#include "llvm/MC/MCFixup.h"

namespace llvm {
namespace AEON {

// X(name, relocation number, lowest bit of the field counted from the end of
//   the instruction, bits in the field, bytes from the fixup's place to the
//   end of the instruction, how the value goes into the field)
// A fixup sits at the byte the field starts in, as the vendor assembler's
// relocations do. For a distance the value is counted from the start of the
// instruction.
#define AEON_FIXUPS(X)                                                         \
  X(fixup_const, 0x04, 0, 16, 2, Low16)             /* _lo(), lo() */          \
  X(fixup_consth_bitpos5_s, 0x95, 5, 16, 3, HighAdjusted) /* _hi() */          \
  X(fixup_consth_bitpos5, 0x94, 5, 16, 3, High)     /* hi() */                 \
  X(fixup_16, 0x2f, 0, 16, 2, Low16)                /* a bare symbol */        \
  X(fixup_16_s1_bitpos1, 0x8a, 1, 15, 2, Shift1)    /* halfword access */      \
  X(fixup_16_s2_bitpos2, 0x8f, 2, 14, 2, Shift2)    /* word access */          \
  X(fixup_gotoff16_s2_bitpos2, 0x8c, 2, 14, 2, Linker) /* gotoff() */          \
  X(fixup_gp_minus_lo, 0x63, 0, 16, 2, Linker)      /* gp_minus_lo() */        \
  X(fixup_gp_minus_hi, 0x62, 5, 16, 3, Linker)      /* gp_minus_hi() */        \
  X(fixup_10_pcrel, 0x1e, 0, 10, 2, Distance)                                  \
  X(fixup_18_pcrel, 0x20, 0, 18, 3, Distance)                                  \
  X(fixup_8_pcrel_bitpos2, 0x96, 2, 8, 2, Distance)                            \
  X(fixup_13_pcrel_bitpos3, 0x9e, 3, 13, 2, Distance)                          \
  X(fixup_16_pcrel_bitpos2, 0xa0, 2, 16, 3, Distance)                          \
  X(fixup_23_pcrel_bitpos3, 0xa6, 3, 23, 4, Distance)                          \
  X(fixup_25_pcrel_bitpos1, 0xa8, 1, 25, 4, Distance)                          \
  X(fixup_25_plt_bitpos1, 0xa9, 1, 25, 4, Linker)   /* plt() */                \
  X(fixup_18_plt, 0x54, 0, 18, 3, Distance)         /* plt(), near */          \
  /* The difference of two labels in code, in data: the vendor linker */       \
  /* corrects it if it shortens instructions between them (--relax). */        \
  X(fixup_32_diff, 0x11, 0, 32, 4, Data)                                       \
  X(fixup_16_diff, 0x12, 0, 16, 2, Data)                                       \
  X(fixup_8_diff, 0x13, 0, 8, 1, Data)

enum Fixups {
  FirstFixup = FirstTargetFixupKind,
  LastGenericFixup = FirstFixup - 1,
#define X(Name, Reloc, LowBit, Bits, Bytes, How) Name,
  AEON_FIXUPS(X)
#undef X
  LastTargetFixupKind,
  NumTargetFixupKinds = LastTargetFixupKind - FirstTargetFixupKind
};

// Relocations of data.
enum : unsigned { R_AEON_32 = 0x01, R_AEON_ALIGN = 0x32 };

// The ELF machine number and header flags of AEON R2 objects.
enum : unsigned { EM_AEON = 0x8466, EF_AEON_R2 = 0x2 };

} // namespace AEON
} // namespace llvm

#endif
