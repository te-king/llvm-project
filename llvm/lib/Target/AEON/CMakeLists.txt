add_llvm_component_group(AEON)

set(LLVM_TARGET_DEFINITIONS AEON.td)

tablegen(LLVM AEONGenAsmWriter.inc -gen-asm-writer)
tablegen(LLVM AEONGenCallingConv.inc -gen-callingconv)
tablegen(LLVM AEONGenDAGISel.inc -gen-dag-isel)
tablegen(LLVM AEONGenInstrInfo.inc -gen-instr-info)
tablegen(LLVM AEONGenMCCodeEmitter.inc -gen-emitter)
tablegen(LLVM AEONGenRegisterInfo.inc -gen-register-info)
tablegen(LLVM AEONGenSDNodeInfo.inc -gen-sd-node-info)
tablegen(LLVM AEONGenSearchableTables.inc -gen-searchable-tables)
tablegen(LLVM AEONGenSubtargetInfo.inc -gen-subtarget)

add_public_tablegen_target(AEONCommonTableGen)

add_llvm_target(AEONCodeGen
  AEONAsmPrinter.cpp
  AEONCompact.cpp
  AEONFrameLowering.cpp
  AEONInstrInfo.cpp
  AEONISelDAGToDAG.cpp
  AEONISelLowering.cpp
  AEONRegisterInfo.cpp
  AEONSelectionDAGInfo.cpp
  AEONSubtarget.cpp
  AEONTargetMachine.cpp
  AEONTargetTransformInfo.cpp

  LINK_COMPONENTS
  Analysis
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  AEONDesc
  AEONInfo
  MC
  MCParser
  SelectionDAG
  Support
  Target
  TargetParser

  ADD_TO_COMPONENT
  AEON
  )

add_subdirectory(AsmParser)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
