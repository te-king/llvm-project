add_llvm_component_library(LLVMAEONInfo
  AEONTargetInfo.cpp

  LINK_COMPONENTS
  MC
  Support

  ADD_TO_COMPONENT
  AEON
  )
