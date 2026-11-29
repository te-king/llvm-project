//===-- AEON.td - MStar AEON R2 target description ---------*- tablegen -*-===//
//
// Assembly-only backend: instructions are printed as text for the vendor
// assembler (aeon-elf-as -maeonR2 -EL -EBinst), which picks the 2/3/4-byte
// encoding of every "b." mnemonic and relaxes branches itself.
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"

include "AEONRegisterInfo.td"
include "AEONCallingConv.td"
// Instructions the vendor compiler can switch off one by one, or that the
// AG493 monitor firmware (MST9U4) never uses. The vendor simulator has them
// all; whether that chip does is unknown, so its CPU below has none of them.
def FeatureROR : SubtargetFeature<"ror", "HasROR", "true",
                                  "Rotate right (b.ror, b.rori)">;
def FeatureCLZ : SubtargetFeature<"clz", "HasCLZ", "true",
                                  "Count leading zeros (b.clz)">;
def FeatureMul64
    : SubtargetFeature<"mul64", "HasMul64", "true",
                       "32x32->64 multiply (high half read from SPR 0x2808)">;

def FeatureMulI : SubtargetFeature<"muli", "HasMulI", "true",
                                   "Multiply by a constant (b.muli)">;
def FeatureXorI : SubtargetFeature<"xori", "HasXorI", "true",
                                   "Exclusive or with a constant (b.xori)">;
def FeatureLHS : SubtargetFeature<"lhs", "HasLHS", "true",
                                  "Sign-extending 16-bit load (b.lhs)">;

// Code size: functions that save three or more registers call shared
// routines to save and restore them (see AEONFrameLowering.cpp).
def FeatureSaveRestore
    : SubtargetFeature<"save-restore", "HasSaveRestore", "true",
                       "Save and restore registers through shared routines">;

include "AEONInstrInfo.td"

defm : RemapAllTargetPseudoPointerOperands<GPR>;

def AEONInstrInfo : InstrInfo;

defvar R2Features = [FeatureROR, FeatureCLZ, FeatureMulI, FeatureXorI,
                     FeatureLHS];
def : ProcessorModel<"generic", NoSchedModel, R2Features>;
def : ProcessorModel<"r2", NoSchedModel, R2Features>;
// Only instructions found in the AG493 firmware's own code.
def : ProcessorModel<"mst9u4", NoSchedModel, []>;

def AEONInstPrinter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
  bit isMCAsmWriter = 1;
}

def AEON : Target {
  let InstructionSet = AEONInstrInfo;
  let AssemblyWriters = [AEONInstPrinter];
}
