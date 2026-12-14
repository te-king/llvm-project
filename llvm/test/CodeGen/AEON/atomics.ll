; RUN: llc -mtriple=aeon -verify-machineinstrs -O2 < %s | FileCheck %s
; RUN: llc -mtriple=aeon -verify-machineinstrs -O2 -stop-after=finalize-isel < %s | FileCheck %s --check-prefix=MIR
; RUN: llc -mtriple=aeon -verify-machineinstrs -filetype=obj < %s -o /dev/null
; RUN: llc -mtriple=aeon -verify-machineinstrs -O0 -filetype=obj < %s -o /dev/null

; MIR-LABEL: name: ordered
; MIR: LWZ {{.*}}volatile load acquire
; MIR: MEMBARRIER
; MIR: SH {{.*}}volatile store release
; MIR: MEMBARRIER
; MIR: LBZ {{.*}}volatile load syncscope("singlethread") seq_cst
; CHECK-LABEL: ordered:
; CHECK: b.lwz
; CHECK: b.sh
; CHECK: b.lbz
define void @ordered(ptr %p, ptr %q, ptr %s) {
  %v = load atomic volatile i32, ptr %p acquire, align 4
  fence seq_cst
  store atomic volatile i16 2, ptr %q release, align 2
  fence syncscope("singlethread") acq_rel
  %b = load atomic volatile i8, ptr %s syncscope("singlethread") seq_cst, align 1
  ret void
}

; CHECK-LABEL: read_wide:
; CHECK: b.mfspr [[SR:r[0-9]+]],r0,17
; CHECK: b.mtspr
; CHECK: b.lwz
; CHECK: b.lwz
; CHECK: b.mtspr r0,[[SR]],17
define void @read_wide(ptr %p) {
  %v = load atomic volatile i64, ptr %p seq_cst, align 8
  ret void
}

; CHECK-LABEL: exchange8:
; CHECK: b.mfspr [[SR:r[0-9]+]],r0,17
; CHECK: b.mtspr
; CHECK: b.lbz
; The store is branched round on the comparison itself.
; CHECK-NOT: b.cmov
; CHECK: l.bne {{r[0-9]+}},{{r[0-9]+}},[[DONE:[.A-Za-z0-9_]+]]
; CHECK: b.sb
; CHECK: [[DONE]]:
; CHECK: b.mtspr r0,[[SR]],17
define i8 @exchange8(ptr %p, i8 %old, i8 %new) {
  %pair = cmpxchg volatile ptr %p, i8 %old, i8 %new acq_rel acquire
  %v = extractvalue {i8,i1} %pair, 0
  ret i8 %v
}

; CHECK-LABEL: exchange32:
; CHECK: b.mtspr
; CHECK: b.lwz
; CHECK-NOT: b.cmov
; CHECK: l.bne {{r[0-9]+}},{{r[0-9]+}},[[DONE:[.A-Za-z0-9_]+]]
; CHECK: b.sw
; CHECK: [[DONE]]:
; CHECK: b.mtspr
define i1 @exchange32(ptr %p, i32 %old, i32 %new) {
  %pair = cmpxchg ptr %p, i32 %old, i32 %new seq_cst seq_cst
  %ok = extractvalue {i32,i1} %pair, 1
  ret i1 %ok
}

; CHECK-LABEL: exchange64:
; CHECK: b.mtspr
; CHECK: b.lwz
; CHECK: b.lwz
; CHECK: b.or [[DIFFERS:r[0-9]+]],
; CHECK-NOT: b.cmov
; CHECK: l.bnei [[DIFFERS]],0,[[DONE:[.A-Za-z0-9_]+]]
; CHECK: b.sw
; CHECK: b.sw
; CHECK: [[DONE]]:
; CHECK: b.mtspr
define i64 @exchange64(ptr %p, i64 %old, i64 %new) {
  %pair = cmpxchg ptr %p, i64 %old, i64 %new seq_cst acquire
  %v = extractvalue {i64,i1} %pair, 0
  ret i64 %v
}

; CHECK-LABEL: add16:
; CHECK: b.mtspr
; CHECK: b.lhz
; CHECK: b.sh
; CHECK: b.mtspr
define void @add16(ptr %p) {
  %v = atomicrmw add ptr %p, i16 1 monotonic
  ret void
}

; A retry loop tests the exchange's success, which is the comparison the
; store was branched round on: neither is made into a 0 or 1 first.
; CHECK-LABEL: retry:
; CHECK-NOT: b.cmov
; CHECK: b.mtspr
; CHECK-NEXT: l.beq [[SEEN:r[0-9]+]],[[WANTED:r[0-9]+]],
; CHECK-NOT: b.cmov
; CHECK: l.bne [[SEEN]],[[WANTED]],
; CHECK-NOT: b.cmov
; CHECK: b.sw
; CHECK-NOT: b.cmov
; CHECK: b.jr r9
define i32 @retry(ptr %p, i32 %mul) nounwind {
entry:
  %first = load atomic i32, ptr %p seq_cst, align 4
  br label %again
again:
  %old = phi i32 [ %first, %entry ], [ %seen, %again ]
  %m = mul i32 %old, %mul
  %new = add i32 %m, 1
  %pair = cmpxchg weak ptr %p, i32 %old, i32 %new seq_cst seq_cst
  %seen = extractvalue { i32, i1 } %pair, 0
  %ok = extractvalue { i32, i1 } %pair, 1
  br i1 %ok, label %done, label %again
done:
  ret i32 %old
}
