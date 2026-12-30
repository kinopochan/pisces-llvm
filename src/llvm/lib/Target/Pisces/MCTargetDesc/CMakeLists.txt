add_llvm_component_library(LLVMPiscesDesc
  PiscesAsmBackend.cpp
  PiscesELFObjectWriter.cpp
  PiscesInstPrinter.cpp
  PiscesMCAsmInfo.cpp
  PiscesMCCodeEmitter.cpp
  PiscesMCTargetDesc.cpp

  LINK_COMPONENTS
  MC
  PiscesInfo
  Support

  ADD_TO_COMPONENT
  Pisces
  )
