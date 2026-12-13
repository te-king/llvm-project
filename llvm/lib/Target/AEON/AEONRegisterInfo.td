class AEONReg<bits<5> num, string n> : Register<n> {
  let HWEncoding{4-0} = num;
  let Namespace = "AEON";
}

// r0 = hardwired zero, r1 = stack pointer, r9 = link register,
// r22 = frame pointer when one is needed. r2 is never used by the vendor
// compiler's output, so it is kept reserved.
let isConstant = true in
def R0 : AEONReg<0, "r0">, DwarfRegNum<[0]>;
foreach i = 1-31 in {
  def R#i : AEONReg<i, "r"#i>, DwarfRegNum<[i]>;
}

def GPR : RegisterClass<"AEON", [i32], 32,
    (add (sequence "R%i", 3, 8),    // arguments / return, caller-saved
         (sequence "R%i", 23, 31),  // caller-saved temporaries
         (sequence "R%i", 10, 21),  // callee-saved
         R22,                       // callee-saved / frame pointer
         R9,                        // link register
         R2, R1, R0)>;

// Registers that can hold the target of an indirect tail call: caller-saved
// (so the epilogue does not reload them), excluding argument registers
// and r23, which adjustStack may overwrite before the jump.
def TGPR : RegisterClass<"AEON", [i32], 32, (add (sequence "R%i", 24, 31))>;
