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
include "AEONInstrInfo.td"

defm : RemapAllTargetPseudoPointerOperands<GPR>;

def AEONInstrInfo : InstrInfo;

def : ProcessorModel<"generic", NoSchedModel, []>;
def : ProcessorModel<"r2", NoSchedModel, []>;

def AEONInstPrinter : AsmWriter {
  string AsmWriterClassName = "InstPrinter";
  bit isMCAsmWriter = 1;
}

def AEON : Target {
  let InstructionSet = AEONInstrInfo;
  let AssemblyWriters = [AEONInstPrinter];
}
