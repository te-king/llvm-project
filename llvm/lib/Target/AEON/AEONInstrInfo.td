//===-- AEONInstrInfo.td - AEON R2 instructions ------------*- tablegen -*-===//
//
// Only the integer core is described. Mnemonics, operand order and immediate
// ranges were measured against the vendor assembler; "b." mnemonics let it
// choose the shortest encoding and "l.b<cc>" are its relaxing compare-and-
// branch forms.
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Target-specific DAG nodes
//===----------------------------------------------------------------------===//

def SDT_AEONCallSeqStart : SDCallSeqStart<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_AEONCallSeqEnd   : SDCallSeqEnd<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_AEONCall         : SDTypeProfile<0, -1, [SDTCisVT<0, i32>]>;
def SDT_AEONBrCC         : SDTypeProfile<0, 4, [SDTCisVT<0, OtherVT>,
                                                SDTCisVT<1, i32>,
                                                SDTCisVT<2, i32>,
                                                SDTCisVT<3, i32>]>;
def SDT_AEONSelectCC     : SDTypeProfile<1, 5, [SDTCisVT<0, i32>,
                                                SDTCisVT<1, i32>,
                                                SDTCisVT<2, i32>,
                                                SDTCisVT<3, i32>,
                                                SDTCisVT<4, i32>,
                                                SDTCisVT<5, i32>]>;

def callseq_start : SDNode<"ISD::CALLSEQ_START", SDT_AEONCallSeqStart,
                           [SDNPHasChain, SDNPOutGlue]>;
def callseq_end   : SDNode<"ISD::CALLSEQ_END", SDT_AEONCallSeqEnd,
                           [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;

def AEONcall     : SDNode<"AEONISD::CALL", SDT_AEONCall,
                          [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue,
                           SDNPVariadic]>;
def AEONret      : SDNode<"AEONISD::RET_GLUE", SDTNone,
                          [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def AEONrfe      : SDNode<"AEONISD::RFE_GLUE", SDTNone,
                          [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def AEONbrcc     : SDNode<"AEONISD::BR_CC", SDT_AEONBrCC, [SDNPHasChain]>;
def AEONselectcc : SDNode<"AEONISD::SELECT_CC", SDT_AEONSelectCC>;
def SDT_AEONMfspr : SDTypeProfile<1, 1, [SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_AEONMtspr : SDTypeProfile<0, 2, [SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def AEONmfspr    : SDNode<"AEONISD::MFSPR", SDT_AEONMfspr,
                          [SDNPHasChain, SDNPSideEffect]>;
def AEONmtspr    : SDNode<"AEONISD::MTSPR", SDT_AEONMtspr,
                          [SDNPHasChain, SDNPSideEffect]>;
// Conditional store inside an interrupt-masked compare-exchange. Keep the
// status restore on the common continuation of both paths.
// STORE_IF: *ptr = val if a == b. STORE_IF64: the two words lo and hi if
// differs == 0 (the bits in which the two 64-bit values compared differ).
def AEONstoreIf : SDNode<"AEONISD::STORE_IF",
    SDTypeProfile<0, 4, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                         SDTCisVT<2, i32>, SDTCisVT<3, i32>]>,
    [SDNPHasChain, SDNPMayStore, SDNPMemOperand]>;
def AEONstoreIf64 : SDNode<"AEONISD::STORE_IF64",
    SDTypeProfile<0, 4, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                         SDTCisVT<2, i32>, SDTCisVT<3, i32>]>,
    [SDNPHasChain, SDNPMayStore, SDNPMemOperand]>;
def AEONtailcall : SDNode<"AEONISD::TAILCALL", SDT_AEONCall,
                          [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
// 64-bit add/subtract: (lo, hi) = (alo, ahi) op (blo, bhi).
def SDT_AEONAddSub64 : SDTypeProfile<2, 4, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                                            SDTCisVT<2, i32>, SDTCisVT<3, i32>,
                                            SDTCisVT<4, i32>, SDTCisVT<5, i32>]>;
def AEONadd64    : SDNode<"AEONISD::ADD64", SDT_AEONAddSub64>;
def AEONsub64    : SDNode<"AEONISD::SUB64", SDT_AEONAddSub64>;
def AEONhi       : SDNode<"AEONISD::HI", SDTIntUnaryOp>;
def AEONlo       : SDNode<"AEONISD::LO", SDTIntUnaryOp>;
// The address of a symbol, read from its global offset table slot.
def AEONgot      : SDNode<"AEONISD::GOT", SDTIntUnaryOp>;

//===----------------------------------------------------------------------===//
// Operands and predicates
//===----------------------------------------------------------------------===//

def HasROR   : Predicate<"Subtarget->hasROR()">;
def HasCLZ   : Predicate<"Subtarget->hasCLZ()">;
def HasMul64 : Predicate<"Subtarget->hasMul64()">;
def HasMulI  : Predicate<"Subtarget->hasMulI()">;
def HasXorI  : Predicate<"Subtarget->hasXorI()">;
def HasLHS   : Predicate<"Subtarget->hasLHS()">;

def simm16 : Operand<i32>, ImmLeaf<i32, [{ return isInt<16>(Imm); }]>;
def uimm16 : Operand<i32>, ImmLeaf<i32, [{ return isUInt<16>(Imm); }]>;
def uimm5  : Operand<i32>, ImmLeaf<i32, [{ return isUInt<5>(Imm); }]>;
// b.movi and the constant operands of b.cmovri/b.cmovir/b.cmovii.
def simm5  : Operand<i32>, ImmLeaf<i32, [{ return isInt<5>(Imm); }]>;
// The constant of a fused compare-and-branch (l.b<cc>i).
def simm8  : Operand<i32>, ImmLeaf<i32, [{ return isInt<8>(Imm); }]>;

// A constant whose low 16 bits are zero: a single b.movhi.
def immhi16 : ImmLeaf<i32, [{ return (Imm & 0xffff) == 0; }]>;

def LO16 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(N->getZExtValue() & 0xffff, SDLoc(N),
                                   MVT::i32);
}]>;
def HI16 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant((N->getZExtValue() >> 16) & 0xffff,
                                   SDLoc(N), MVT::i32);
}]>;

def brtarget   : Operand<OtherVT>;
def calltarget : Operand<i32>;

// A constant can fit simm16 even when the equivalent strict comparison
// against C-1 does not (e.g. x >= -32768). Keep GES/GEU register-only.
def immcc : TImmLeaf<i32, [{
  return Imm != AEONCC::GES && Imm != AEONCC::GEU;
}]>;

def ccop : Operand<i32> {
  let PrintMethod = "printCCOperand";
}

// base register + signed 16-bit displacement, printed "disp(base)". The
// assembler requires the displacement of halfword/word accesses to be a
// multiple of the access size, hence one selector per size.
def memri : Operand<i32> {
  let PrintMethod = "printMemOperand";
  let MIOperandInfo = (ops GPR:$base, i32imm:$disp);
}
def addr8  : ComplexPattern<i32, 2, "selectAddr8">;
def addr16 : ComplexPattern<i32, 2, "selectAddr16">;
def addr32 : ComplexPattern<i32, 2, "selectAddr32">;

//===----------------------------------------------------------------------===//
// Instruction classes
//===----------------------------------------------------------------------===//

class AEONInst<dag outs, dag ins, string asmstr, list<dag> pattern>
    : Instruction {
  let Namespace = "AEON";
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asmstr;
  let Pattern = pattern;
  // Encodings are 2, 3 or 4 bytes and are chosen by the assembler.
  let Size = 4;
  // These are never encoded themselves: each becomes one or more of the
  // encodings at the end of this file (see AEONMCInstLower).
  field bits<32> Inst = 0;
  field bits<32> SoftFail = 0;
}

class Pseudo<dag outs, dag ins, list<dag> pattern>
    : AEONInst<outs, ins, "", pattern> {
  let isPseudo = 1;
  let isCodeGenOnly = 1;
}

class ALU_rr<string mnemonic, SDPatternOperator op>
    : AEONInst<(outs GPR:$rd), (ins GPR:$ra, GPR:$rb),
               !strconcat(mnemonic, "\t$rd,$ra,$rb"),
               [(set GPR:$rd, (op GPR:$ra, GPR:$rb))]>;

class ALU_ri<string mnemonic, SDPatternOperator op, Operand immty>
    : AEONInst<(outs GPR:$rd), (ins GPR:$ra, immty:$imm),
               !strconcat(mnemonic, "\t$rd,$ra,$imm"),
               [(set GPR:$rd, (op GPR:$ra, immty:$imm))]>;

class Ext<string mnemonic, ValueType vt>
    : AEONInst<(outs GPR:$rd), (ins GPR:$ra),
               !strconcat(mnemonic, "\t$rd,$ra"),
               [(set GPR:$rd, (sext_inreg GPR:$ra, vt))]>;

class Load<string mnemonic, PatFrag op, ComplexPattern addr>
    : AEONInst<(outs GPR:$rd), (ins memri:$addr),
               !strconcat(mnemonic, "\t$rd,$addr"),
               [(set GPR:$rd, (op addr:$addr))]> {
  let canFoldAsLoad = 1;
  let mayLoad = 1;
}

class Store<string mnemonic, PatFrag op, ComplexPattern addr>
    : AEONInst<(outs), (ins GPR:$rs, memri:$addr),
               !strconcat(mnemonic, "\t$addr,$rs"),
               [(op GPR:$rs, addr:$addr)]> {
  let mayStore = 1;
}

//===----------------------------------------------------------------------===//
// Arithmetic and logic
//===----------------------------------------------------------------------===//

let isCommutable = 1 in {
  def ADD : ALU_rr<"b.add", add>;
  def AND : ALU_rr<"b.and", and>;
  def OR  : ALU_rr<"b.or", or>;
  def XOR : ALU_rr<"b.xor", xor>;
  def MUL : ALU_rr<"b.mul", mul>;
}
def SUB  : ALU_rr<"b.sub", sub>;
def SLL  : ALU_rr<"b.sll", shl>;
def SRL  : ALU_rr<"b.srl", srl>;
def SRA  : ALU_rr<"b.sra", sra>;
def DIV  : ALU_rr<"b.div", sdiv>;
def DIVU : ALU_rr<"b.divu", udiv>;

let isReMaterializable = 1 in {
  def ADDI : ALU_ri<"b.addi", add, simm16>;
  def ORI  : ALU_ri<"b.ori", or, uimm16>;
}
def ANDI : ALU_ri<"b.andi", and, uimm16>;
// Without these two the constant goes into a register first.
let Predicates = [HasXorI] in
def XORI : ALU_ri<"b.xori", xor, simm16>;
let Predicates = [HasMulI] in
def MULI : ALU_ri<"b.muli", mul, simm16>;
def SLLI : ALU_ri<"b.slli", shl, uimm5>;
def SRLI : ALU_ri<"b.srli", srl, uimm5>;
def SRAI : ALU_ri<"b.srai", sra, uimm5>;

def EXTBS : Ext<"b.extbs", i8>;
def EXTHS : Ext<"b.exths", i16>;

// Zero extension: never longer than the equivalent b.andi.
let AddedComplexity = 2 in {
  def EXTBZ : AEONInst<(outs GPR:$rd), (ins GPR:$ra), "b.extbz\t$rd,$ra",
                       [(set GPR:$rd, (and GPR:$ra, 0xff))]>;
  def EXTHZ : AEONInst<(outs GPR:$rd), (ins GPR:$ra), "b.exthz\t$rd,$ra",
                       [(set GPR:$rd, (and GPR:$ra, 0xffff))]>;
}

// Rotate right. Rotate left is turned into this by the legalizer.
let Predicates = [HasROR] in {
  def ROR  : ALU_rr<"b.ror", rotr>;
  def RORI : ALU_ri<"b.rori", rotr, uimm5>;
}

// b.clz of zero gives -1 and b.ff1 (1-based index of the lowest set bit)
// gives 0, so only the zero-undefined forms map onto them directly.
let Predicates = [HasCLZ] in
def CLZ : AEONInst<(outs GPR:$rd), (ins GPR:$ra), "b.clz\t$rd,$ra",
                   [(set GPR:$rd, (ctlz_zero_poison GPR:$ra))]>;
def FF1 : AEONInst<(outs GPR:$rd), (ins GPR:$ra), "b.ff1\t$rd,$ra", []>;
def : Pat<(cttz_zero_poison GPR:$ra), (ADDI (FF1 GPR:$ra), -1)>;

// 64-bit add and subtract through the carry bit. The two instructions are
// kept as one unit so that nothing that changes the carry can be placed
// between them, and $lo is written before $ah/$bh are read.
class AddSub64<string lo, string hi, SDNode op>
    : AEONInst<(outs GPR:$lo, GPR:$hi),
               (ins GPR:$al, GPR:$ah, GPR:$bl, GPR:$bh),
               !strconcat(lo, "\t$lo,$al,$bl\n\t", hi, "\t$hi,$ah,$bh"),
               [(set GPR:$lo, GPR:$hi,
                     (op GPR:$al, GPR:$ah, GPR:$bl, GPR:$bh))]> {
  let Size = 8;
  let Constraints = "@earlyclobber $lo";
}
def ADD64 : AddSub64<"b.add", "b.addc", AEONadd64>;
def SUB64 : AddSub64<"b.sub", "b.subb", AEONsub64>;

// Widening multiply: b.mul/b.mulu leave the high half of the product in
// SPR 0x2808, and every later multiply overwrites it, so the read is kept
// with the multiply as one unit.
class Mul64<string mnemonic, SDNode op>
    : AEONInst<(outs GPR:$lo, GPR:$hi), (ins GPR:$a, GPR:$b),
               !strconcat(mnemonic, "\t$lo,$a,$b\n\tb.mfspri\t$hi,0x2808"),
               [(set GPR:$lo, GPR:$hi, (op GPR:$a, GPR:$b))]> {
  let Size = 7;
  let Predicates = [HasMul64];
}
def UMUL64 : Mul64<"b.mulu", umullohi>;
def SMUL64 : Mul64<"b.mul", smullohi>;

let isMoveReg = 1 in
def MOV : AEONInst<(outs GPR:$rd), (ins GPR:$ra), "b.mov\t$rd,$ra", []>;

// rd = imm << 16. The operand is either a 16-bit constant or _hi(symbol).
let isReMaterializable = 1, isAsCheapAsAMove = 1 in
def MOVHI : AEONInst<(outs GPR:$rd), (ins i32imm:$imm), "b.movhi\t$rd,$imm",
                     []>;

//===----------------------------------------------------------------------===//
// Constants
//===----------------------------------------------------------------------===//

// -16..15 is a two-byte b.movi.
let isReMaterializable = 1, isAsCheapAsAMove = 1, isMoveImm = 1,
    AddedComplexity = 2 in
def MOVI : AEONInst<(outs GPR:$rd), (ins simm5:$imm), "b.movi\t$rd,$imm",
                    [(set GPR:$rd, simm5:$imm)]>;

def : Pat<(i32 simm16:$imm), (ADDI (i32 R0), simm16:$imm)>;
def : Pat<(i32 uimm16:$imm), (ORI (i32 R0), uimm16:$imm)>;
def : Pat<(i32 immhi16:$imm), (MOVHI (HI16 imm:$imm))>;
def : Pat<(i32 imm:$imm), (ORI (MOVHI (HI16 imm:$imm)), (LO16 imm:$imm))>;

//===----------------------------------------------------------------------===//
// Symbol addresses: b.movhi rd,_hi(sym) ; b.addi rd,rd,_lo(sym)
//===----------------------------------------------------------------------===//

multiclass SymbolAddr<SDNode kind> {
  def : Pat<(AEONhi kind:$sym), (MOVHI kind:$sym)>;
  def : Pat<(add GPR:$hi, (AEONlo kind:$sym)), (ADDI GPR:$hi, kind:$sym)>;
}
defm : SymbolAddr<tglobaladdr>;
defm : SymbolAddr<texternalsym>;
defm : SymbolAddr<tblockaddress>;
defm : SymbolAddr<tjumptable>;
defm : SymbolAddr<tconstpool>;

// Position-independent code: b.lwz rd,gotoff(sym)(r2). r2 is set by the
// prologue and never changes inside a function.
let Uses = [R2], isReMaterializable = 1 in
def LWZGOT : AEONInst<(outs GPR:$rd), (ins i32imm:$sym),
                      "b.lwz\t$rd,$sym(r2)", []>;
multiclass GotAddr<SDNode kind> {
  def : Pat<(AEONgot kind:$sym), (LWZGOT kind:$sym)>;
}
defm : GotAddr<tglobaladdr>;
defm : GotAddr<texternalsym>;
defm : GotAddr<tblockaddress>;
defm : GotAddr<tjumptable>;
defm : GotAddr<tconstpool>;

//===----------------------------------------------------------------------===//
// Memory
//===----------------------------------------------------------------------===//

def : Pat<(atomic_fence (timm), (timm)), (MEMBARRIER)>;

let usesCustomInserter = 1, mayStore = 1 in {
  def STORE_IF : Pseudo<(outs), (ins GPR:$a, GPR:$b, GPR:$ptr, GPR:$val),
      [(AEONstoreIf GPR:$a, GPR:$b, GPR:$ptr, GPR:$val)]>;
  def STORE_IF64
      : Pseudo<(outs), (ins GPR:$differs, GPR:$ptr, GPR:$lo, GPR:$hi),
               [(AEONstoreIf64 GPR:$differs, GPR:$ptr, GPR:$lo, GPR:$hi)]>;
}

def LWZ : Load<"b.lwz", load, addr32>;
def LHZ : Load<"b.lhz", zextloadi16, addr16>;
let Predicates = [HasLHS] in
def LHS : Load<"b.lhs", sextloadi16, addr16>;
def LBZ : Load<"b.lbz", zextloadi8, addr8>;
def LBS : Load<"b.lbs", sextloadi8, addr8>;

def : Pat<(extloadi16 addr16:$addr), (LHZ addr16:$addr)>;
def : Pat<(extloadi8 addr8:$addr), (LBZ addr8:$addr)>;

def SW : Store<"b.sw", store, addr32>;
def SH : Store<"b.sh", truncstorei16, addr16>;
def SB : Store<"b.sb", truncstorei8, addr8>;

//===----------------------------------------------------------------------===//
// Control flow
//===----------------------------------------------------------------------===//

let isBranch = 1, isTerminator = 1 in {
  let isBarrier = 1 in
  def J : AEONInst<(outs), (ins brtarget:$target), "b.j\t$target",
                   [(br bb:$target)]>;

  // Compare-and-branch. The assembler turns this into a fused compare-branch
  // when the target is near and into "b.sf<cc>; b.bf" otherwise, so the
  // condition flag must be treated as clobbered.
  def BCC : AEONInst<(outs),
                     (ins ccop:$cc, GPR:$ra, GPR:$rb, brtarget:$target),
                     "l.b${cc}\t$ra,$rb,$target",
                     [(AEONbrcc bb:$target, timm:$cc, GPR:$ra, GPR:$rb)]>;

  // Compare against a constant and branch. With a constant that fits 8 bits
  // the assembler has a fused, relaxing form; otherwise the compare takes a
  // 16-bit constant and is followed by a branch on the flag.
  let AddedComplexity = 2 in
  def BCCI : AEONInst<(outs),
                      (ins ccop:$cc, GPR:$ra, simm8:$imm, brtarget:$target),
                      "l.b${cc}i\t$ra,$imm,$target",
                      [(AEONbrcc bb:$target, immcc:$cc, GPR:$ra, simm8:$imm)]>;
  let AddedComplexity = 1, Size = 8 in
  def BCCIW : AEONInst<(outs),
                       (ins ccop:$cc, GPR:$ra, simm16:$imm, brtarget:$target),
                       "b.sf${cc}i\t$ra,$imm\n\tb.bf\t$target",
                       [(AEONbrcc bb:$target, immcc:$cc, GPR:$ra,
                         simm16:$imm)]>;

  let isBarrier = 1, isIndirectBranch = 1 in
  def JR : AEONInst<(outs), (ins GPR:$ra), "b.jr\t$ra", [(brind GPR:$ra)]>;
}

// rd = (ra <cc> rb) ? rt : rf, as a compare that sets the flag followed by a
// conditional move.
// The compared value and either selected value can also be a constant
// (16 bits for the compare, 5 bits for the conditional move).
class SelectCC<string cmp, string mov, DAGOperand rbty, DAGOperand rtty,
               DAGOperand rfty>
    : AEONInst<(outs GPR:$rd),
               (ins ccop:$cc, GPR:$ra, rbty:$rb, rtty:$rt, rfty:$rf),
               !strconcat(cmp, "\t$ra,$rb\n\t", mov, "\t$rd,$rt,$rf"),
               [(set GPR:$rd,
                     (AEONselectcc !if(!eq(rbty, GPR), timm, immcc):$cc,
                                   GPR:$ra, rbty:$rb, rtty:$rt, rfty:$rf))]> {
  let Size = 8;
}
multiclass SelectCCForms<string cmp, DAGOperand rbty> {
  def "" : SelectCC<cmp, "b.cmov", rbty, GPR, GPR>;
  def _RI : SelectCC<cmp, "b.cmovri", rbty, GPR, simm5>;
  def _IR : SelectCC<cmp, "b.cmovir", rbty, simm5, GPR>;
  def _II : SelectCC<cmp, "b.cmovii", rbty, simm5, simm5>;
}
defm SELECT_CC  : SelectCCForms<"b.sf${cc}", GPR>;
defm SELECT_CCI : SelectCCForms<"b.sf${cc}i", simm16>;

let isCall = 1, Defs = [R9] in {
  def JAL  : AEONInst<(outs), (ins calltarget:$target), "b.jal\t$target", []>;
  def JALR : AEONInst<(outs), (ins GPR:$ra), "b.jalr\t$ra",
                      [(AEONcall GPR:$ra)]>;
}
def : Pat<(AEONcall tglobaladdr:$dst), (JAL tglobaladdr:$dst)>;
def : Pat<(AEONcall texternalsym:$dst), (JAL texternalsym:$dst)>;

// Tail calls: the epilogue runs first, then a plain jump.
let isCall = 1, isTerminator = 1, isReturn = 1, isBarrier = 1 in {
  def TAILJ  : AEONInst<(outs), (ins calltarget:$target), "b.j\t$target", []>;
  def TAILJR : AEONInst<(outs), (ins TGPR:$ra), "b.jr\t$ra",
                        [(AEONtailcall TGPR:$ra)]>;
}
def : Pat<(AEONtailcall tglobaladdr:$dst), (TAILJ tglobaladdr:$dst)>;
def : Pat<(AEONtailcall texternalsym:$dst), (TAILJ texternalsym:$dst)>;

//===----------------------------------------------------------------------===//
// Special-purpose registers. Used to mask interrupts around atomic
// read-modify-write sequences (SPR 17 is the supervision register).
//===----------------------------------------------------------------------===//

let hasSideEffects = 1 in {
  def MFSPR : AEONInst<(outs GPR:$rd), (ins i32imm:$spr),
                       "b.mfspr\t$rd,r0,$spr",
                       [(set GPR:$rd, (AEONmfspr timm:$spr))]>;
  def MTSPR : AEONInst<(outs), (ins GPR:$rs, i32imm:$spr),
                       "b.mtspr\tr0,$rs,$spr",
                       [(AEONmtspr GPR:$rs, timm:$spr)]>;
}

let isReturn = 1, isTerminator = 1, isBarrier = 1 in
def RET : AEONInst<(outs), (ins), "b.jr\tr9", [(AEONret)]>;

// Return from an interrupt handler: pc and the supervision register come
// back from the exception save registers.
let isReturn = 1, isTerminator = 1, isBarrier = 1 in
def RFE : AEONInst<(outs), (ins), "b.rfe", [(AEONrfe)]>;

def TRAP : AEONInst<(outs), (ins), "b.trap\t0", [(debugtrap)]>;

let Defs = [R1], Uses = [R1] in {
  def ADJCALLSTACKDOWN : Pseudo<(outs), (ins i32imm:$amt1, i32imm:$amt2),
                                [(callseq_start timm:$amt1, timm:$amt2)]>;
  def ADJCALLSTACKUP   : Pseudo<(outs), (ins i32imm:$amt1, i32imm:$amt2),
                                [(callseq_end timm:$amt1, timm:$amt2)]>;
}

//===----------------------------------------------------------------------===//
// Encodings
//
// Everything above is what code generation works with: one instruction per
// mnemonic, of whatever length. The definitions below are the machine code:
// one per encoding. AEONForms (MCTargetDesc) picks the encoding for a
// mnemonic and its operands the way the vendor assembler does.
//===----------------------------------------------------------------------===//

// A mnemonic, without its "b.".
class AEONMnemonic<string name> {
  string Name = "M_" # name;
  string Text = name;
}
def AEONMnemonics : GenericEnum {
  let FilterClass = "AEONMnemonic";
  let NameField = "Name";
}

// The Order-th encoding the vendor assembler tries for a mnemonic.
class AEONForm<AEONMnemonic mnemonic, int order, Instruction encoding> {
  AEONMnemonic Mnemonic = mnemonic;
  bits<8> Order = order;
  Instruction Encoding = encoding;
  string Text = mnemonic.Text;
}
def AEONFormTable : GenericTable {
  let FilterClass = "AEONForm";
  let CppTypeName = "AEONFormEntry";
  let Fields = ["Mnemonic", "Order", "Encoding", "Text"];
  string TypeOf_Mnemonic = "AEONMnemonics";
  let PrimaryKey = ["Mnemonic", "Order"];
  let PrimaryKeyName = "lookupAEONForm";
}
// The mnemonic an encoding belongs to, and a mnemonic by its text.
def lookupAEONFormByEncoding : SearchIndex {
  let Table = AEONFormTable;
  let Key = ["Encoding"];
}
def lookupAEONFormByText : SearchIndex {
  let Table = AEONFormTable;
  let Key = ["Text", "Order"];
}

// A compare and a branch on its result, as the machine code layer holds it
// until the distance to the target is known: (cc, ra, rb or constant,
// target). The vendor assembler's "l.b<cc>" is the same thing. From the
// shortest to the longest:
//   CB_F3  one three-byte compare-and-branch (constant of 3 bits, near)
//   CB_F4  one four-byte compare-and-branch (constant of 5 bits)
//   CB_SN  a compare that sets the flag, and a three-byte b.bf
//   CB_SF  the same with a four-byte b.bf
let isBranch = 1, isTerminator = 1 in {
  def CB_F3 : Pseudo<(outs), (ins ccop:$cc, GPR:$ra, GPR:$rb, brtarget:$t), []>
      { let Size = 3; }
  def CB_F4 : Pseudo<(outs), (ins ccop:$cc, GPR:$ra, GPR:$rb, brtarget:$t), []>
      { let Size = 4; }
  def CB_SN : Pseudo<(outs), (ins ccop:$cc, GPR:$ra, GPR:$rb, brtarget:$t), []>
      { let Size = 7; }
  def CB_SF : Pseudo<(outs), (ins ccop:$cc, GPR:$ra, GPR:$rb, brtarget:$t), []>
      { let Size = 8; }
}

// A constant operand and a branch distance. The shape (see AEONBaseInfo.h)
// says which values the encoding has room for.
class EncImm<string shape> : Operand<i32> {
  let OperandNamespace = "AEONOp";
  let OperandType = "OPERAND_" # shape;
}
class EncRel<string shape> : Operand<OtherVT> {
  let OperandNamespace = "AEONOp";
  let OperandType = "OPERAND_" # shape;
}

class Enc<int bytes, dag outs, dag ins, string asmstr> : Instruction {
  let Namespace = "AEON";
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asmstr;
  let Pattern = [];
  let Size = bytes;
  // What these do is not described: code generation never sees them.
  let hasSideEffects = 1;
}
class Enc16<dag outs, dag ins, string asmstr> : Enc<2, outs, ins, asmstr> {
  field bits<16> Inst;
  field bits<16> SoftFail = 0;
}
class Enc24<dag outs, dag ins, string asmstr> : Enc<3, outs, ins, asmstr> {
  field bits<24> Inst;
  field bits<24> SoftFail = 0;
}
class Enc32<dag outs, dag ins, string asmstr> : Enc<4, outs, ins, asmstr> {
  field bits<32> Inst;
  field bits<32> SoftFail = 0;
}

include "AEONInstrEncodings.td"
