add_llvm_component_library(LLVMPiscesAsmParser
  PiscesAsmParser.cpp

  LINK_COMPONENTS
  MC
  MCParser
  PiscesDesc
  PiscesInfo
  Support

  ADD_TO_COMPONENT
  Pisces
  )
