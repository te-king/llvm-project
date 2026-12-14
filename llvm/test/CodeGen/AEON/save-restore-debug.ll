; Debug information must not change the code. Frame rows are needed for it
; too, but only an unwind table keeps a function from the shared save and
; restore routines; with them the rows take effect after the save call.
; RUN: llc -mtriple=aeon -mattr=+save-restore -verify-machineinstrs < %s | FileCheck %s --check-prefixes=CHECK,DEBUG
; RUN: opt -S -passes=strip < %s | llc -mtriple=aeon -mattr=+save-restore -verify-machineinstrs | FileCheck %s --check-prefixes=CHECK,PLAIN
; RUN: llc -mtriple=aeon -mattr=+save-restore -verify-machineinstrs -filetype=obj < %s -o /dev/null

declare void @ext(i32) nounwind

; CHECK-LABEL: shared:
; CHECK:       b.mov r24,r1
; CHECK-NEXT:  b.addi r1,r1,-24
; DEBUG-NEXT:  .cfi_def_cfa_offset 24
; CHECK-NEXT:  b.mov r23,r9
; CHECK-NEXT:  b.jal __aeon_save_5
; DEBUG-NEXT:  .cfi_offset r9, -4
; DEBUG-NEXT:  .cfi_offset r10, -8
; DEBUG-NEXT:  .cfi_offset r11, -12
; DEBUG-NEXT:  .cfi_offset r12, -16
; DEBUG-NEXT:  .cfi_offset r13, -20
; PLAIN-NOT:   .cfi
; CHECK:       b.j __aeon_restore_5
define i32 @shared(i32 %a, i32 %b, i32 %c, i32 %d) nounwind !dbg !4 {
  call void @ext(i32 %a)
  call void @ext(i32 %b)
  call void @ext(i32 %c)
  call void @ext(i32 %d)
  %s = add i32 %a, %b
  %t = add i32 %s, %c
  %u = add i32 %t, %d
  ret i32 %u
}

; An unwind table still gets stores the rows can follow one by one.
; CHECK-LABEL: unwound:
; CHECK-NOT:   __aeon_save
; CHECK:       b.sw 20(r1),r9
; CHECK-NEXT:  .cfi_offset r9, -4
define i32 @unwound(i32 %a, i32 %b, i32 %c, i32 %d) nounwind uwtable {
  call void @ext(i32 %a)
  call void @ext(i32 %b)
  call void @ext(i32 %c)
  call void @ext(i32 %d)
  %s = add i32 %a, %b
  %t = add i32 %s, %c
  %u = add i32 %t, %d
  ret i32 %u
}

!llvm.dbg.cu = !{!0}
!llvm.module.flags = !{!2, !3}
!0 = distinct !DICompileUnit(language: DW_LANG_C99, file: !1, producer: "test", isOptimized: true, runtimeVersion: 0, emissionKind: FullDebug)
!1 = !DIFile(filename: "t.c", directory: "/")
!2 = !{i32 2, !"Dwarf Version", i32 2}
!3 = !{i32 2, !"Debug Info Version", i32 3}
!4 = distinct !DISubprogram(name: "shared", scope: !1, file: !1, line: 1, type: !5, unit: !0, spFlags: DISPFlagDefinition)
!5 = !DISubroutineType(types: !6)
!6 = !{}
