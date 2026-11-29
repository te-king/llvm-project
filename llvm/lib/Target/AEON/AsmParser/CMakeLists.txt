add_llvm_component_library(LLVMAEONAsmParser
  AEONAsmParser.cpp

  LINK_COMPONENTS
  CodeGenTypes
  MC
  MCParser
  AEONDesc
  AEONInfo
  Support

  ADD_TO_COMPONENT
  AEON
  )
