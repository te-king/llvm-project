//===-- AEON.td - MStar AEON R2 target description ---------*- tablegen -*-===//
//
// Assembly-only backend: instructions are printed as text for the vendor
// assembler (aeon-elf-as -maeonR2 -EL -EBinst), which picks the 2/3/4-byte
// encoding of every "b." mnemonic and relaxes branches itself.
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"
include "llvm/TableGen/SearchableTable.td"

include "AEONRegisterInfo.td"
include "AEONCallingConv.td"
// Instructions the vendor compiler can switch off one by one, or that the
// AG493 monitor firmware (MST9U4 scaler, MSB3300 input bridge) never uses.
// The vendor simulator has them all. Each was since run on that monitor's
// chip and found to give the simulator's results, so its CPU below has them
// all too; a feature can still be taken away with -mattr=-name.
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
// The AG493 monitor's chip: the instructions found in its firmware's own
// code, and the six above, measured on the chip itself.
def : ProcessorModel<"mst9u4", NoSchedModel, !listconcat(R2Features, [FeatureMul64])>;

def AEONInstPrinter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
  bit isMCAsmWriter = 1;
}

def AEON : Target {
  let InstructionSet = AEONInstrInfo;
  let AssemblyWriters = [AEONInstPrinter];
}
