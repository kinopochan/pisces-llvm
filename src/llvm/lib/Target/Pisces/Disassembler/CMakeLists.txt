add_llvm_component_library(LLVMPiscesDisassembler
  PiscesDisassembler.cpp

  LINK_COMPONENTS
  MC
  MCDisassembler
  PiscesDesc
  PiscesInfo
  Support

  ADD_TO_COMPONENT
  Pisces
  )
