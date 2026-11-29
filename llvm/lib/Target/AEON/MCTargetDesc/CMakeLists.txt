add_llvm_component_library(LLVMAEONDesc
  AEONForms.cpp
  AEONInstPrinter.cpp
  AEONMCAsmInfo.cpp
  AEONMCTargetDesc.cpp

  LINK_COMPONENTS
  AEONInfo
  MC
  Support
  TargetParser

  ADD_TO_COMPONENT
  AEON
  )
