add_llvm_component_group(Pisces)

set(LLVM_TARGET_DEFINITIONS Pisces.td)

tablegen(LLVM PiscesGenAsmMatcher.inc -gen-asm-matcher)
tablegen(LLVM PiscesGenAsmWriter.inc -gen-asm-writer)
tablegen(LLVM PiscesGenCallingConv.inc -gen-callingconv)
tablegen(LLVM PiscesGenDAGISel.inc -gen-dag-isel)
tablegen(LLVM PiscesGenDisassemblerTables.inc -gen-disassembler)
tablegen(LLVM PiscesGenInstrInfo.inc -gen-instr-info)
tablegen(LLVM PiscesGenMCCodeEmitter.inc -gen-emitter)
tablegen(LLVM PiscesGenRegisterInfo.inc -gen-register-info)
tablegen(LLVM PiscesGenSDNodeInfo.inc -gen-sd-node-info)
tablegen(LLVM PiscesGenSubtargetInfo.inc -gen-subtarget)

add_public_tablegen_target(PiscesCommonTableGen)

add_llvm_target(PiscesCodeGen
  PiscesAsmPrinter.cpp
  PiscesBranchStubs.cpp
  PiscesFrameLowering.cpp
  PiscesISelDAGToDAG.cpp
  PiscesISelLowering.cpp
  PiscesInstrInfo.cpp
  PiscesNarrowIntToFP.cpp
  PiscesRegisterInfo.cpp
  PiscesSelectionDAGInfo.cpp
  PiscesSubtarget.cpp
  PiscesTargetMachine.cpp
  PiscesTargetTransformInfo.cpp
  PiscesUnalignedStream.cpp

  LINK_COMPONENTS
  Analysis
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  MC
  PiscesDesc
  PiscesInfo
  SelectionDAG
  Support
  Target
  TargetParser

  ADD_TO_COMPONENT
  Pisces
  )

add_subdirectory(AsmParser)
add_subdirectory(Disassembler)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
