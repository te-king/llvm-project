//===-- AEON.td - MStar AEON R2 target description ---------*- tablegen -*-===//
//
// Instructions are 2, 3 or 4 bytes: most mnemonics have several encodings
// and get the shortest that holds their operands. The backend prints
// assembly for the vendor assembler (aeon-elf-as -maeonR2 -EL -EBinst),
// which makes that choice itself, or writes object files, making the same
// choice (MCTargetDesc/AEONForms).
//
//===----------------------------------------------------------------------===//

include "llvm/Target/Target.td"
include "llvm/TableGen/SearchableTable.td"

include "AEONRegisterInfo.td"
include "AEONCallingConv.td"
// Instructions the vendor compiler can switch off one by one, or that the
// AG493 monitor firmware (MST9U4 scaler, MSB3300 input bridge) never uses.
// The vendor simulator has them all. Each was since run on that monitor's
// chip and found to give the simulator's results, so the CPU below enables
// the ones safe under the stock interrupt ABI.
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
// MST9U4 has the widening multiply, but the stock interrupt entry does
// not save SPR 0x2808. Opt in with +mul64 only in an environment where
// the high product survives interrupts (or interrupts are disabled).
def : ProcessorModel<"mst9u4", NoSchedModel, R2Features>;

def AEONInstPrinter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
  bit isMCAsmWriter = 1;
}

def AEON : Target {
  let InstructionSet = AEONInstrInfo;
  let AssemblyWriters = [AEONInstPrinter];
}
