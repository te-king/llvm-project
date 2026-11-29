//===-- AEONInstrEncodings.td - AEON R2 encodings ----------*- tablegen -*-===//
//
// Made by aeon-tests/mc/gen_td.py from the measured encoding table (isa.json
// there); change that, not this.
//
// One definition per encoding of every mnemonic the vendor assembler takes
// with -maeonR2. BT_, BN_ and BG_ are its names for the two-, three- and
// four-byte encodings. A mnemonic's AEONForm records number its encodings in
// the order the vendor assembler tries them: it uses the first that holds
// the operands.
//
//===----------------------------------------------------------------------===//

// Operands: a constant or a branch distance of so many bits, signed (S)
// or not (U), and held divided by the number after X. AEONBaseInfo.h
// carries the same list.
def ImmS10 : EncImm<"ImmS10">;
def ImmS14X4 : EncImm<"ImmS14X4">;
def ImmS15X2 : EncImm<"ImmS15X2">;
def ImmS16 : EncImm<"ImmS16">;
def ImmS3 : EncImm<"ImmS3">;
def ImmS4 : EncImm<"ImmS4">;
def ImmS5 : EncImm<"ImmS5">;
def ImmS6X4 : EncImm<"ImmS6X4">;
def ImmS7X2 : EncImm<"ImmS7X2">;
def ImmS8 : EncImm<"ImmS8">;
def ImmU1 : EncImm<"ImmU1">;
def ImmU12 : EncImm<"ImmU12">;
def ImmU13 : EncImm<"ImmU13">;
def ImmU16 : EncImm<"ImmU16">;
def ImmU2 : EncImm<"ImmU2">;
def ImmU4 : EncImm<"ImmU4">;
def ImmU5 : EncImm<"ImmU5">;
def ImmU8 : EncImm<"ImmU8">;
def RelS10 : EncRel<"RelS10">;
def RelS13 : EncRel<"RelS13">;
def RelS16 : EncRel<"RelS16">;
def RelS18 : EncRel<"RelS18">;
def RelS23 : EncRel<"RelS23">;
def RelS25 : EncRel<"RelS25">;
def RelS8 : EncRel<"RelS8">;

def M_add : AEONMnemonic<"add">;
def BT_ADD : Enc16<(outs GPR:$a), (ins GPR:$b, GPR:$c),
    "b.add\t$a,$b,$c"> {
  bits<5> a;
  let Inst{9-5} = a;
  bits<5> c;
  let Inst{4-0} = c;
  let Inst{15-10} = 0x23;
  let Constraints = "$b = $a";
}
def : AEONForm<M_add, 0, BT_ADD>;
def BN_ADD : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.add\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x4;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_add, 1, BN_ADD>;

def M_addc : AEONMnemonic<"addc">;
def BN_ADDC : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.addc\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x7;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_addc, 0, BN_ADDC>;

def M_addi : AEONMnemonic<"addi">;
def BT_ADDI : Enc16<(outs GPR:$a), (ins GPR:$b, ImmS5:$c),
    "b.addi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{9-5} = a;
  bits<5> c;
  let Inst{4-0} = c;
  let Inst{15-10} = 0x27;
  let Constraints = "$b = $a";
}
def : AEONForm<M_addi, 0, BT_ADDI>;
def BN_ADDI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmS8:$c),
    "b.addi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<8> c;
  let Inst{7-0} = c;
  let Inst{23-18} = 0x7;
}
def : AEONForm<M_addi, 1, BN_ADDI>;
def BG_ADDI : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmS16:$c),
    "b.addi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<16> c;
  let Inst{15-0} = c;
  let Inst{31-26} = 0x3f;
}
def : AEONForm<M_addi, 2, BG_ADDI>;

def M_and : AEONMnemonic<"and">;
def BN_AND : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.and\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x4;
  let Inst{23-18} = 0x11;
}
def : AEONForm<M_and, 0, BN_AND>;

def M_andi : AEONMnemonic<"andi">;
def BN_ANDI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmU8:$c),
    "b.andi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<8> c;
  let Inst{7-0} = c;
  let Inst{23-18} = 0x15;
}
def : AEONForm<M_andi, 0, BN_ANDI>;
def BG_ANDI : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmU16:$c),
    "b.andi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<16> c;
  let Inst{15-0} = c;
  let Inst{31-26} = 0x31;
}
def : AEONForm<M_andi, 1, BG_ANDI>;

def M_beq : AEONMnemonic<"beq">;
def BG_BEQ : Enc32<(outs ), (ins GPR:$a, GPR:$b, RelS13:$c),
    "b.beq\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x2;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_beq, 0, BG_BEQ>;

def M_beqi : AEONMnemonic<"beqi">;
def BN_BEQI : Enc24<(outs ), (ins GPR:$a, ImmS3:$b, RelS8:$c),
    "b.beqi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<3> b;
  let Inst{12-10} = b;
  bits<8> c;
  let Inst{9-2} = c;
  let Inst{1-0} = 0x0;
  let Inst{23-18} = 0x8;
}
def : AEONForm<M_beqi, 0, BN_BEQI>;
def BG_BEQI : Enc32<(outs ), (ins GPR:$a, ImmS5:$b, RelS13:$c),
    "b.beqi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x2;
  let Inst{31-26} = 0x34;
}
def : AEONForm<M_beqi, 1, BG_BEQI>;

def M_bf : AEONMnemonic<"bf">;
def BN_BF : Enc24<(outs ), (ins RelS16:$a),
    "b.bf\t$a"> {
  bits<16> a;
  let Inst{17-2} = a;
  let Inst{1-0} = 0x1;
  let Inst{23-18} = 0x8;
}
def : AEONForm<M_bf, 0, BN_BF>;
def BG_BF : Enc32<(outs ), (ins RelS23:$a),
    "b.bf\t$a"> {
  bits<23> a;
  let Inst{25-3} = a;
  let Inst{2-0} = 0x3;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bf, 1, BG_BF>;

def M_bgts : AEONMnemonic<"bgts">;
def BG_BGTS : Enc32<(outs ), (ins GPR:$a, GPR:$b, RelS13:$c),
    "b.bgts\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x4;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bgts, 0, BG_BGTS>;

def M_bgtsi : AEONMnemonic<"bgtsi">;
def BN_BGTSI : Enc24<(outs ), (ins GPR:$a, ImmS3:$b, RelS8:$c),
    "b.bgtsi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<3> b;
  let Inst{12-10} = b;
  bits<8> c;
  let Inst{9-2} = c;
  let Inst{1-0} = 0x2;
  let Inst{23-18} = 0x9;
}
def : AEONForm<M_bgtsi, 0, BN_BGTSI>;
def BG_BGTSI : Enc32<(outs ), (ins GPR:$a, ImmS5:$b, RelS13:$c),
    "b.bgtsi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x4;
  let Inst{31-26} = 0x34;
}
def : AEONForm<M_bgtsi, 1, BG_BGTSI>;

def M_bgtu : AEONMnemonic<"bgtu">;
def BG_BGTU : Enc32<(outs ), (ins GPR:$a, GPR:$b, RelS13:$c),
    "b.bgtu\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x5;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bgtu, 0, BG_BGTU>;

def M_bgtui : AEONMnemonic<"bgtui">;
def BN_BGTUI : Enc24<(outs ), (ins GPR:$a, ImmS3:$b, RelS8:$c),
    "b.bgtui\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<3> b;
  let Inst{12-10} = b;
  bits<8> c;
  let Inst{9-2} = c;
  let Inst{1-0} = 0x3;
  let Inst{23-18} = 0x9;
}
def : AEONForm<M_bgtui, 0, BN_BGTUI>;
def BG_BGTUI : Enc32<(outs ), (ins GPR:$a, ImmS5:$b, RelS13:$c),
    "b.bgtui\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x5;
  let Inst{31-26} = 0x34;
}
def : AEONForm<M_bgtui, 1, BG_BGTUI>;

def M_bles : AEONMnemonic<"bles">;
def BG_BLES : Enc32<(outs ), (ins GPR:$a, GPR:$b, RelS13:$c),
    "b.bles\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x0;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bles, 0, BG_BLES>;

def M_blesi : AEONMnemonic<"blesi">;
def BN_BLESI : Enc24<(outs ), (ins GPR:$a, ImmS3:$b, RelS8:$c),
    "b.blesi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<3> b;
  let Inst{12-10} = b;
  bits<8> c;
  let Inst{9-2} = c;
  let Inst{1-0} = 0x0;
  let Inst{23-18} = 0x9;
}
def : AEONForm<M_blesi, 0, BN_BLESI>;
def BG_BLESI : Enc32<(outs ), (ins GPR:$a, ImmS5:$b, RelS13:$c),
    "b.blesi\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x0;
  let Inst{31-26} = 0x34;
}
def : AEONForm<M_blesi, 1, BG_BLESI>;

def M_bleu : AEONMnemonic<"bleu">;
def BG_BLEU : Enc32<(outs ), (ins GPR:$a, GPR:$b, RelS13:$c),
    "b.bleu\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x1;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bleu, 0, BG_BLEU>;

def M_bleui : AEONMnemonic<"bleui">;
def BN_BLEUI : Enc24<(outs ), (ins GPR:$a, ImmS3:$b, RelS8:$c),
    "b.bleui\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<3> b;
  let Inst{12-10} = b;
  bits<8> c;
  let Inst{9-2} = c;
  let Inst{1-0} = 0x1;
  let Inst{23-18} = 0x9;
}
def : AEONForm<M_bleui, 0, BN_BLEUI>;
def BG_BLEUI : Enc32<(outs ), (ins GPR:$a, ImmS5:$b, RelS13:$c),
    "b.bleui\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x1;
  let Inst{31-26} = 0x34;
}
def : AEONForm<M_bleui, 1, BG_BLEUI>;

def M_bne : AEONMnemonic<"bne">;
def BG_BNE : Enc32<(outs ), (ins GPR:$a, GPR:$b, RelS13:$c),
    "b.bne\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x6;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bne, 0, BG_BNE>;

def M_bnei : AEONMnemonic<"bnei">;
def BN_BNEI : Enc24<(outs ), (ins GPR:$a, ImmS3:$b, RelS8:$c),
    "b.bnei\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<3> b;
  let Inst{12-10} = b;
  bits<8> c;
  let Inst{9-2} = c;
  let Inst{1-0} = 0x2;
  let Inst{23-18} = 0x8;
}
def : AEONForm<M_bnei, 0, BN_BNEI>;
def BG_BNEI : Enc32<(outs ), (ins GPR:$a, ImmS5:$b, RelS13:$c),
    "b.bnei\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<13> c;
  let Inst{15-3} = c;
  let Inst{2-0} = 0x6;
  let Inst{31-26} = 0x34;
}
def : AEONForm<M_bnei, 1, BG_BNEI>;

def M_bnf : AEONMnemonic<"bnf">;
def BN_BNF : Enc24<(outs ), (ins RelS16:$a),
    "b.bnf\t$a"> {
  bits<16> a;
  let Inst{17-2} = a;
  let Inst{1-0} = 0x3;
  let Inst{23-18} = 0x8;
}
def : AEONForm<M_bnf, 0, BN_BNF>;
def BG_BNF : Enc32<(outs ), (ins RelS23:$a),
    "b.bnf\t$a"> {
  bits<23> a;
  let Inst{25-3} = a;
  let Inst{2-0} = 0x7;
  let Inst{31-26} = 0x35;
}
def : AEONForm<M_bnf, 1, BG_BNF>;

def M_clz : AEONMnemonic<"clz">;
def BN_CLZ : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.clz\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0xe;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_clz, 0, BN_CLZ>;

def M_cmov : AEONMnemonic<"cmov">;
def BN_CMOV : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.cmov\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x0;
  let Inst{23-18} = 0x12;
}
def : AEONForm<M_cmov, 0, BN_CMOV>;

def M_cmovii : AEONMnemonic<"cmovii">;
def BN_CMOVII : Enc24<(outs ), (ins GPR:$a, ImmS5:$b, ImmS5:$c),
    "b.cmovii\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x3;
  let Inst{23-18} = 0x12;
}
def : AEONForm<M_cmovii, 0, BN_CMOVII>;

def M_cmovir : AEONMnemonic<"cmovir">;
def BN_CMOVIR : Enc24<(outs ), (ins GPR:$a, ImmS5:$b, GPR:$c),
    "b.cmovir\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x1;
  let Inst{23-18} = 0x12;
}
def : AEONForm<M_cmovir, 0, BN_CMOVIR>;

def M_cmovri : AEONMnemonic<"cmovri">;
def BN_CMOVRI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmS5:$c),
    "b.cmovri\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x2;
  let Inst{23-18} = 0x12;
}
def : AEONForm<M_cmovri, 0, BN_CMOVRI>;

def M_di : AEONMnemonic<"di">;
def BT_DI : Enc16<(outs ), (ins ),
    "b.di"> {
  let Inst{15-0} = 0x8402;
}
def : AEONForm<M_di, 0, BT_DI>;

def M_div : AEONMnemonic<"div">;
def BN_DIV : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.div\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x0;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_div, 0, BN_DIV>;

def M_divu : AEONMnemonic<"divu">;
def BN_DIVU : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.divu\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x1;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_divu, 0, BN_DIVU>;

def M_ei : AEONMnemonic<"ei">;
def BT_EI : Enc16<(outs ), (ins ),
    "b.ei"> {
  let Inst{15-0} = 0x8401;
}
def : AEONForm<M_ei, 0, BT_EI>;

def M_extbs : AEONMnemonic<"extbs">;
def BN_EXTBS : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.extbs\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x2;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_extbs, 0, BN_EXTBS>;

def M_extbz : AEONMnemonic<"extbz">;
def BN_EXTBZ : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.extbz\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x0;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_extbz, 0, BN_EXTBZ>;

def M_exths : AEONMnemonic<"exths">;
def BN_EXTHS : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.exths\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x6;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_exths, 0, BN_EXTHS>;

def M_exthz : AEONMnemonic<"exthz">;
def BN_EXTHZ : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.exthz\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x4;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_exthz, 0, BN_EXTHZ>;

def M_ff1 : AEONMnemonic<"ff1">;
def BN_FF1 : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.ff1\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x8;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_ff1, 0, BN_FF1>;

def M_fl1 : AEONMnemonic<"fl1">;
def BN_FL1 : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.fl1\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0xc;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_fl1, 0, BN_FL1>;

def M_flb : AEONMnemonic<"flb">;
def BN_FLB : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.flb\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x0;
  let Inst{23-18} = 0x11;
}
def : AEONForm<M_flb, 0, BN_FLB>;

def M_flush : AEONMnemonic<"flush">;
def BG_FLUSH : Enc32<(outs ), (ins GPR:$base, ImmS10:$disp),
    "b.flush\t$disp($base)"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  let Inst{5-0} = 0x2;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_flush, 0, BG_FLUSH>;

def M_flush_invalidate : AEONMnemonic<"flush_invalidate">;
def BG_FLUSH_INVALIDATE : Enc32<(outs ), (ins GPR:$base, ImmS10:$disp),
    "b.flush_invalidate\t$disp($base)"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  let Inst{5-0} = 0x4;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_flush_invalidate, 0, BG_FLUSH_INVALIDATE>;

def M_flush_invalidate_line : AEONMnemonic<"flush_invalidate_line">;
def BG_FLUSH_INVALIDATE_LINE : Enc32<(outs ), (ins ImmU2:$a, GPR:$base, ImmS10:$disp),
    "b.flush_invalidate_line\t$disp($base),$a"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  bits<2> a;
  let Inst{5-4} = a;
  let Inst{3-0} = 0x9;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_flush_invalidate_line, 0, BG_FLUSH_INVALIDATE_LINE>;

def M_flush_line : AEONMnemonic<"flush_line">;
def BG_FLUSH_LINE : Enc32<(outs ), (ins ImmU2:$a, GPR:$base, ImmS10:$disp),
    "b.flush_line\t$disp($base),$a"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  bits<2> a;
  let Inst{5-4} = a;
  let Inst{3-0} = 0x6;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_flush_line, 0, BG_FLUSH_LINE>;

def M_invalidate : AEONMnemonic<"invalidate">;
def BG_INVALIDATE : Enc32<(outs ), (ins GPR:$base, ImmS10:$disp),
    "b.invalidate\t$disp($base)"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  let Inst{5-0} = 0x3;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_invalidate, 0, BG_INVALIDATE>;

def M_invalidate_line : AEONMnemonic<"invalidate_line">;
def BG_INVALIDATE_LINE : Enc32<(outs ), (ins ImmU2:$a, GPR:$base, ImmS10:$disp),
    "b.invalidate_line\t$disp($base),$a"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  bits<2> a;
  let Inst{5-4} = a;
  let Inst{3-0} = 0x7;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_invalidate_line, 0, BG_INVALIDATE_LINE>;

def M_j : AEONMnemonic<"j">;
def BT_J : Enc16<(outs ), (ins RelS10:$a),
    "b.j\t$a"> {
  bits<10> a;
  let Inst{9-0} = a;
  let Inst{15-10} = 0x24;
}
def : AEONForm<M_j, 0, BT_J>;
def BN_J : Enc24<(outs ), (ins RelS18:$a),
    "b.j\t$a"> {
  bits<18> a;
  let Inst{17-0} = a;
  let Inst{23-18} = 0xb;
}
def : AEONForm<M_j, 1, BN_J>;
def BG_J : Enc32<(outs ), (ins RelS25:$a),
    "b.j\t$a"> {
  bits<25> a;
  let Inst{25-1} = a;
  let Inst{0} = 0x1;
  let Inst{31-26} = 0x39;
}
def : AEONForm<M_j, 2, BG_J>;

def M_jal : AEONMnemonic<"jal">;
def BN_JAL : Enc24<(outs ), (ins RelS18:$a),
    "b.jal\t$a"> {
  bits<18> a;
  let Inst{17-0} = a;
  let Inst{23-18} = 0xa;
}
def : AEONForm<M_jal, 0, BN_JAL>;
def BG_JAL : Enc32<(outs ), (ins RelS25:$a),
    "b.jal\t$a"> {
  bits<25> a;
  let Inst{25-1} = a;
  let Inst{0} = 0x0;
  let Inst{31-26} = 0x39;
}
def : AEONForm<M_jal, 1, BG_JAL>;

def M_jalr : AEONMnemonic<"jalr">;
def BT_JALR : Enc16<(outs ), (ins GPR:$a),
    "b.jalr\t$a"> {
  bits<5> a;
  let Inst{9-5} = a;
  let Inst{4-0} = 0x8;
  let Inst{15-10} = 0x21;
}
def : AEONForm<M_jalr, 0, BT_JALR>;

def M_jr : AEONMnemonic<"jr">;
def BT_JR : Enc16<(outs ), (ins GPR:$a),
    "b.jr\t$a"> {
  bits<5> a;
  let Inst{9-5} = a;
  let Inst{4-0} = 0x9;
  let Inst{15-10} = 0x21;
}
def : AEONForm<M_jr, 0, BT_JR>;

def M_lbs : AEONMnemonic<"lbs">;
def BN_LBS : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS8:$disp),
    "b.lbs\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> base;
  let Inst{12-8} = base;
  bits<8> disp;
  let Inst{7-0} = disp;
  let Inst{23-18} = 0x5;
}
def : AEONForm<M_lbs, 0, BN_LBS>;
def BG_LBS : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS16:$disp),
    "b.lbs\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> base;
  let Inst{20-16} = base;
  bits<16> disp;
  let Inst{15-0} = disp;
  let Inst{31-26} = 0x3d;
}
def : AEONForm<M_lbs, 1, BG_LBS>;

def M_lbz : AEONMnemonic<"lbz">;
def BN_LBZ : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS8:$disp),
    "b.lbz\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> base;
  let Inst{12-8} = base;
  bits<8> disp;
  let Inst{7-0} = disp;
  let Inst{23-18} = 0x4;
}
def : AEONForm<M_lbz, 0, BN_LBZ>;
def BG_LBZ : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS16:$disp),
    "b.lbz\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> base;
  let Inst{20-16} = base;
  bits<16> disp;
  let Inst{15-0} = disp;
  let Inst{31-26} = 0x3c;
}
def : AEONForm<M_lbz, 1, BG_LBZ>;

def M_lhs : AEONMnemonic<"lhs">;
def BN_LHS : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS7X2:$disp),
    "b.lhs\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> base;
  let Inst{12-8} = base;
  bits<7> disp;
  let Inst{7-1} = disp;
  let Inst{0} = 0x0;
  let Inst{23-18} = 0x2;
}
def : AEONForm<M_lhs, 0, BN_LHS>;
def BG_LHS : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS15X2:$disp),
    "b.lhs\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> base;
  let Inst{20-16} = base;
  bits<15> disp;
  let Inst{15-1} = disp;
  let Inst{0} = 0x0;
  let Inst{31-26} = 0x3a;
}
def : AEONForm<M_lhs, 1, BG_LHS>;

def M_lhz : AEONMnemonic<"lhz">;
def BN_LHZ : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS7X2:$disp),
    "b.lhz\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> base;
  let Inst{12-8} = base;
  bits<7> disp;
  let Inst{7-1} = disp;
  let Inst{0} = 0x1;
  let Inst{23-18} = 0x2;
}
def : AEONForm<M_lhz, 0, BN_LHZ>;
def BG_LHZ : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS15X2:$disp),
    "b.lhz\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> base;
  let Inst{20-16} = base;
  bits<15> disp;
  let Inst{15-1} = disp;
  let Inst{0} = 0x1;
  let Inst{31-26} = 0x3a;
}
def : AEONForm<M_lhz, 1, BG_LHZ>;

def M_lwz : AEONMnemonic<"lwz">;
def BN_LWZ : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS6X4:$disp),
    "b.lwz\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> base;
  let Inst{12-8} = base;
  bits<6> disp;
  let Inst{7-2} = disp;
  let Inst{1-0} = 0x2;
  let Inst{23-18} = 0x3;
}
def : AEONForm<M_lwz, 0, BN_LWZ>;
def BG_LWZ : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS14X4:$disp),
    "b.lwz\t$a,$disp($base)"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> base;
  let Inst{20-16} = base;
  bits<14> disp;
  let Inst{15-2} = disp;
  let Inst{1-0} = 0x2;
  let Inst{31-26} = 0x3b;
}
def : AEONForm<M_lwz, 1, BG_LWZ>;

def M_mfspr : AEONMnemonic<"mfspr">;
def BG_MFSPR : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmU12:$c),
    "b.mfspr\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<12> c;
  let Inst{15-4} = c;
  let Inst{3-0} = 0xf;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_mfspr, 0, BG_MFSPR>;

def M_mfspri : AEONMnemonic<"mfspri">;
def BG_MFSPRI : Enc32<(outs ), (ins GPR:$a, ImmU16:$b),
    "b.mfspri\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0x7;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_mfspri, 0, BG_MFSPRI>;

def M_mov : AEONMnemonic<"mov">;
def BT_MOV : Enc16<(outs ), (ins GPR:$a, GPR:$b),
    "b.mov\t$a,$b"> {
  bits<5> a;
  let Inst{9-5} = a;
  bits<5> b;
  let Inst{4-0} = b;
  let Inst{15-10} = 0x22;
}
def : AEONForm<M_mov, 0, BT_MOV>;

def M_movhi : AEONMnemonic<"movhi">;
def BT_MOVHI : Enc16<(outs ), (ins GPR:$a, ImmU5:$b),
    "b.movhi\t$a,$b"> {
  bits<5> a;
  let Inst{9-5} = a;
  bits<5> b;
  let Inst{4-0} = b;
  let Inst{15-10} = 0x25;
}
def : AEONForm<M_movhi, 0, BT_MOVHI>;
def BN_MOVHI : Enc24<(outs ), (ins GPR:$a, ImmU13:$b),
    "b.movhi\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<13> b;
  let Inst{12-0} = b;
  let Inst{23-18} = 0x1;
}
def : AEONForm<M_movhi, 1, BN_MOVHI>;
def BG_MOVHI : Enc32<(outs ), (ins GPR:$a, ImmU16:$b),
    "b.movhi\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0x1;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_movhi, 2, BG_MOVHI>;

def M_movi : AEONMnemonic<"movi">;
def BT_MOVI : Enc16<(outs ), (ins GPR:$a, ImmS5:$b),
    "b.movi\t$a,$b"> {
  bits<5> a;
  let Inst{9-5} = a;
  bits<5> b;
  let Inst{4-0} = b;
  let Inst{15-10} = 0x26;
}
def : AEONForm<M_movi, 0, BT_MOVI>;

def M_mtspr : AEONMnemonic<"mtspr">;
def BG_MTSPR : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmU12:$c),
    "b.mtspr\t$a,$b,$c"> {
  bits<5> a;
  let Inst{20-16} = a;
  bits<5> b;
  let Inst{25-21} = b;
  bits<12> c;
  let Inst{15-4} = c;
  let Inst{3-0} = 0xd;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_mtspr, 0, BG_MTSPR>;

def M_mtspri : AEONMnemonic<"mtspri">;
def BG_MTSPRI : Enc32<(outs ), (ins GPR:$a, ImmU16:$b),
    "b.mtspri\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0x5;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_mtspri, 0, BG_MTSPRI>;

def M_mul : AEONMnemonic<"mul">;
def BN_MUL : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.mul\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x3;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_mul, 0, BN_MUL>;

def M_muli : AEONMnemonic<"muli">;
def BG_MULI : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmS16:$c),
    "b.muli\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<16> c;
  let Inst{15-0} = c;
  let Inst{31-26} = 0x33;
}
def : AEONForm<M_muli, 0, BG_MULI>;

def M_mulu : AEONMnemonic<"mulu">;
def BN_MULU : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.mulu\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x2;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_mulu, 0, BN_MULU>;

def M_nand : AEONMnemonic<"nand">;
def BN_NAND : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.nand\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x7;
  let Inst{23-18} = 0x11;
}
def : AEONForm<M_nand, 0, BN_NAND>;

def M_nop : AEONMnemonic<"nop">;
def BT_NOP : Enc16<(outs ), (ins ImmS4:$a),
    "b.nop\t$a"> {
  bits<4> a;
  let Inst{4-1} = a;
  let Inst{0} = 0x1;
  let Inst{15-5} = 0x400;
}
def : AEONForm<M_nop, 0, BT_NOP>;
def BN_NOP : Enc24<(outs ), (ins ImmU16:$a),
    "b.nop\t$a"> {
  bits<16> a;
  let Inst{15-0} = a;
  let Inst{23-16} = 0x0;
}
def : AEONForm<M_nop, 1, BN_NOP>;

def M_or : AEONMnemonic<"or">;
def BN_OR : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.or\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x5;
  let Inst{23-18} = 0x11;
}
def : AEONForm<M_or, 0, BN_OR>;

def M_ori : AEONMnemonic<"ori">;
def BN_ORI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmU8:$c),
    "b.ori\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<8> c;
  let Inst{7-0} = c;
  let Inst{23-18} = 0x14;
}
def : AEONForm<M_ori, 0, BN_ORI>;
def BG_ORI : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmU16:$c),
    "b.ori\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<16> c;
  let Inst{15-0} = c;
  let Inst{31-26} = 0x32;
}
def : AEONForm<M_ori, 1, BG_ORI>;

def M_pclwz : AEONMnemonic<"pclwz">;
def BN_PCLWZ : Enc24<(outs ), (ins GPR:$base, ImmS8:$disp),
    "b.pclwz\t$disp($base)"> {
  bits<5> base;
  let Inst{12-8} = base;
  bits<8> disp;
  let Inst{7-0} = disp;
  let Inst{23-13} = 0x80;
}
def : AEONForm<M_pclwz, 0, BN_PCLWZ>;
def BG_PCLWZ : Enc32<(outs ), (ins GPR:$base, ImmS16:$disp),
    "b.pclwz\t$disp($base)"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<16> disp;
  let Inst{15-0} = disp;
  let Inst{31-21} = 0x780;
}
def : AEONForm<M_pclwz, 1, BG_PCLWZ>;

def M_prefetch : AEONMnemonic<"prefetch">;
def BG_PREFETCH : Enc32<(outs ), (ins GPR:$base, ImmS10:$disp),
    "b.prefetch\t$disp($base)"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<10> disp;
  let Inst{15-6} = disp;
  let Inst{5-0} = 0x1;
  let Inst{31-21} = 0x7a0;
}
def : AEONForm<M_prefetch, 0, BG_PREFETCH>;

def M_rfe : AEONMnemonic<"rfe">;
def BT_RFE : Enc16<(outs ), (ins ),
    "b.rfe"> {
  let Inst{15-0} = 0x8400;
}
def : AEONForm<M_rfe, 0, BT_RFE>;

def M_ror : AEONMnemonic<"ror">;
def BN_ROR : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.ror\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x7;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_ror, 0, BN_ROR>;

def M_rori : AEONMnemonic<"rori">;
def BN_RORI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmU5:$c),
    "b.rori\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x3;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_rori, 0, BN_RORI>;

def M_sb : AEONMnemonic<"sb">;
def BN_SB : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS8:$disp),
    "b.sb\t$disp($base),$a"> {
  bits<5> base;
  let Inst{12-8} = base;
  bits<8> disp;
  let Inst{7-0} = disp;
  bits<5> a;
  let Inst{17-13} = a;
  let Inst{23-18} = 0x6;
}
def : AEONForm<M_sb, 0, BN_SB>;
def BG_SB : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS16:$disp),
    "b.sb\t$disp($base),$a"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<16> disp;
  let Inst{15-0} = disp;
  bits<5> a;
  let Inst{25-21} = a;
  let Inst{31-26} = 0x3e;
}
def : AEONForm<M_sb, 1, BG_SB>;

def M_sfeq : AEONMnemonic<"sfeq">;
def BN_SFEQ : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.sfeq\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x5;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfeq, 0, BN_SFEQ>;

def M_sfeqi : AEONMnemonic<"sfeqi">;
def BN_SFEQI : Enc24<(outs ), (ins GPR:$a, ImmS8:$b),
    "b.sfeqi\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<8> b;
  let Inst{12-5} = b;
  let Inst{4-0} = 0x1;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfeqi, 0, BN_SFEQI>;
def BG_SFEQI : Enc32<(outs ), (ins GPR:$a, ImmS16:$b),
    "b.sfeqi\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0x0;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_sfeqi, 1, BG_SFEQI>;

def M_sfgts : AEONMnemonic<"sfgts">;
def BN_SFGTS : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.sfgts\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x1d;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfgts, 0, BN_SFGTS>;

def M_sfgtsi : AEONMnemonic<"sfgtsi">;
def BN_SFGTSI : Enc24<(outs ), (ins GPR:$a, ImmS8:$b),
    "b.sfgtsi\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<8> b;
  let Inst{12-5} = b;
  let Inst{4-0} = 0x19;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfgtsi, 0, BN_SFGTSI>;
def BG_SFGTSI : Enc32<(outs ), (ins GPR:$a, ImmS16:$b),
    "b.sfgtsi\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0xc;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_sfgtsi, 1, BG_SFGTSI>;

def M_sfgtu : AEONMnemonic<"sfgtu">;
def BN_SFGTU : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.sfgtu\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x1f;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfgtu, 0, BN_SFGTU>;

def M_sfgtui : AEONMnemonic<"sfgtui">;
def BN_SFGTUI : Enc24<(outs ), (ins GPR:$a, ImmS8:$b),
    "b.sfgtui\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<8> b;
  let Inst{12-5} = b;
  let Inst{4-0} = 0x1b;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfgtui, 0, BN_SFGTUI>;
def BG_SFGTUI : Enc32<(outs ), (ins GPR:$a, ImmS16:$b),
    "b.sfgtui\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0xe;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_sfgtui, 1, BG_SFGTUI>;

def M_sfles : AEONMnemonic<"sfles">;
def BN_SFLES : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.sfles\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x15;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfles, 0, BN_SFLES>;

def M_sflesi : AEONMnemonic<"sflesi">;
def BN_SFLESI : Enc24<(outs ), (ins GPR:$a, ImmS8:$b),
    "b.sflesi\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<8> b;
  let Inst{12-5} = b;
  let Inst{4-0} = 0x11;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sflesi, 0, BN_SFLESI>;
def BG_SFLESI : Enc32<(outs ), (ins GPR:$a, ImmS16:$b),
    "b.sflesi\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0x8;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_sflesi, 1, BG_SFLESI>;

def M_sfleu : AEONMnemonic<"sfleu">;
def BN_SFLEU : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.sfleu\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0x17;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfleu, 0, BN_SFLEU>;

def M_sfleui : AEONMnemonic<"sfleui">;
def BN_SFLEUI : Enc24<(outs ), (ins GPR:$a, ImmS8:$b),
    "b.sfleui\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<8> b;
  let Inst{12-5} = b;
  let Inst{4-0} = 0x13;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfleui, 0, BN_SFLEUI>;
def BG_SFLEUI : Enc32<(outs ), (ins GPR:$a, ImmS16:$b),
    "b.sfleui\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0xa;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_sfleui, 1, BG_SFLEUI>;

def M_sfne : AEONMnemonic<"sfne">;
def BN_SFNE : Enc24<(outs ), (ins GPR:$a, GPR:$b),
    "b.sfne\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  let Inst{7-0} = 0xd;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfne, 0, BN_SFNE>;

def M_sfnei : AEONMnemonic<"sfnei">;
def BN_SFNEI : Enc24<(outs ), (ins GPR:$a, ImmS8:$b),
    "b.sfnei\t$a,$b"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<8> b;
  let Inst{12-5} = b;
  let Inst{4-0} = 0x9;
  let Inst{23-18} = 0x17;
}
def : AEONForm<M_sfnei, 0, BN_SFNEI>;
def BG_SFNEI : Enc32<(outs ), (ins GPR:$a, ImmS16:$b),
    "b.sfnei\t$a,$b"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<16> b;
  let Inst{20-5} = b;
  let Inst{4-0} = 0x4;
  let Inst{31-26} = 0x30;
}
def : AEONForm<M_sfnei, 1, BG_SFNEI>;

def M_sh : AEONMnemonic<"sh">;
def BN_SH : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS7X2:$disp),
    "b.sh\t$disp($base),$a"> {
  bits<5> base;
  let Inst{12-8} = base;
  bits<7> disp;
  let Inst{7-1} = disp;
  bits<5> a;
  let Inst{17-13} = a;
  let Inst{0} = 0x1;
  let Inst{23-18} = 0x3;
}
def : AEONForm<M_sh, 0, BN_SH>;
def BG_SH : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS15X2:$disp),
    "b.sh\t$disp($base),$a"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<15> disp;
  let Inst{15-1} = disp;
  bits<5> a;
  let Inst{25-21} = a;
  let Inst{0} = 0x1;
  let Inst{31-26} = 0x3b;
}
def : AEONForm<M_sh, 1, BG_SH>;

def M_sll : AEONMnemonic<"sll">;
def BN_SLL : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.sll\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x4;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_sll, 0, BN_SLL>;

def M_slli : AEONMnemonic<"slli">;
def BN_SLLI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmU5:$c),
    "b.slli\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x0;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_slli, 0, BN_SLLI>;

def M_sra : AEONMnemonic<"sra">;
def BN_SRA : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.sra\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x6;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_sra, 0, BN_SRA>;

def M_srai : AEONMnemonic<"srai">;
def BN_SRAI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmU5:$c),
    "b.srai\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x2;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_srai, 0, BN_SRAI>;

def M_srl : AEONMnemonic<"srl">;
def BN_SRL : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.srl\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x5;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_srl, 0, BN_SRL>;

def M_srli : AEONMnemonic<"srli">;
def BN_SRLI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmU5:$c),
    "b.srli\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x1;
  let Inst{23-18} = 0x13;
}
def : AEONForm<M_srli, 0, BN_SRLI>;

def M_stack : AEONMnemonic<"stack">;
def BT_STACK : Enc16<(outs ), (ins GPR:$a, ImmU4:$b, ImmU1:$c),
    "b.stack\t$a,$b,$c"> {
  bits<5> a;
  let Inst{9-5} = a;
  bits<4> b;
  let Inst{4-1} = b;
  bits<1> c;
  let Inst{0-0} = c;
  let Inst{15-10} = 0x20;
}
def : AEONForm<M_stack, 0, BT_STACK>;

def M_sub : AEONMnemonic<"sub">;
def BN_SUB : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.sub\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x5;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_sub, 0, BN_SUB>;

def M_subb : AEONMnemonic<"subb">;
def BN_SUBB : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.subb\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x6;
  let Inst{23-18} = 0x10;
}
def : AEONForm<M_subb, 0, BN_SUBB>;

def M_sw : AEONMnemonic<"sw">;
def BN_SW : Enc24<(outs ), (ins GPR:$a, GPR:$base, ImmS6X4:$disp),
    "b.sw\t$disp($base),$a"> {
  bits<5> base;
  let Inst{12-8} = base;
  bits<6> disp;
  let Inst{7-2} = disp;
  bits<5> a;
  let Inst{17-13} = a;
  let Inst{1-0} = 0x0;
  let Inst{23-18} = 0x3;
}
def : AEONForm<M_sw, 0, BN_SW>;
def BG_SW : Enc32<(outs ), (ins GPR:$a, GPR:$base, ImmS14X4:$disp),
    "b.sw\t$disp($base),$a"> {
  bits<5> base;
  let Inst{20-16} = base;
  bits<14> disp;
  let Inst{15-2} = disp;
  bits<5> a;
  let Inst{25-21} = a;
  let Inst{1-0} = 0x0;
  let Inst{31-26} = 0x3b;
}
def : AEONForm<M_sw, 1, BG_SW>;

def M_syncwritebuffer : AEONMnemonic<"syncwritebuffer">;
def BG_SYNCWRITEBUFFER : Enc32<(outs ), (ins ),
    "b.syncwritebuffer"> {
  let Inst{31-0} = 0xf4000005;
}
def : AEONForm<M_syncwritebuffer, 0, BG_SYNCWRITEBUFFER>;

def M_sys : AEONMnemonic<"sys">;
def BT_SYS : Enc16<(outs ), (ins ),
    "b.sys"> {
  let Inst{15-0} = 0x8403;
}
def : AEONForm<M_sys, 0, BT_SYS>;

def M_trap : AEONMnemonic<"trap">;
def BT_TRAP : Enc16<(outs ), (ins ImmS4:$a),
    "b.trap\t$a"> {
  bits<4> a;
  let Inst{4-1} = a;
  let Inst{0} = 0x0;
  let Inst{15-5} = 0x400;
}
def : AEONForm<M_trap, 0, BT_TRAP>;

def M_wait : AEONMnemonic<"wait">;
def BT_WAIT : Enc16<(outs ), (ins ),
    "b.wait"> {
  let Inst{15-0} = 0x8404;
}
def : AEONForm<M_wait, 0, BT_WAIT>;

def M_xor : AEONMnemonic<"xor">;
def BN_XOR : Enc24<(outs ), (ins GPR:$a, GPR:$b, GPR:$c),
    "b.xor\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<5> c;
  let Inst{7-3} = c;
  let Inst{2-0} = 0x6;
  let Inst{23-18} = 0x11;
}
def : AEONForm<M_xor, 0, BN_XOR>;

def M_xori : AEONMnemonic<"xori">;
def BN_XORI : Enc24<(outs ), (ins GPR:$a, GPR:$b, ImmS8:$c),
    "b.xori\t$a,$b,$c"> {
  bits<5> a;
  let Inst{17-13} = a;
  bits<5> b;
  let Inst{12-8} = b;
  bits<8> c;
  let Inst{7-0} = c;
  let Inst{23-18} = 0x16;
}
def : AEONForm<M_xori, 0, BN_XORI>;
def BG_XORI : Enc32<(outs ), (ins GPR:$a, GPR:$b, ImmS16:$c),
    "b.xori\t$a,$b,$c"> {
  bits<5> a;
  let Inst{25-21} = a;
  bits<5> b;
  let Inst{20-16} = b;
  bits<16> c;
  let Inst{15-0} = c;
  let Inst{31-26} = 0x36;
}
def : AEONForm<M_xori, 1, BG_XORI>;
