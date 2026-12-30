//===-- PiscesUnalignedStream.cpp - Pisces ----------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A load that is not aligned is two aligned loads and a shuf2, with byte numbers
// that come from the address. A loop that reads on and on needs less: the second
// line of one load is the first line of the next, and the numbers stay the same.
// Read every line once, and carry the last one over to the next iteration.
//
// A line can hold bytes that are not part of the object. A load never traps, and
// shuf2 leaves them out.
//
// Stores are the same thing backwards. The bytes that do not fill a line wait for
// the next iteration, and what is left is written after the loop. Only stm writes
// the first line and the last one: the other bytes there belong to somebody else.
//
//===----------------------------------------------------------------------===//

#include "Pisces.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/SmallSet.h"
#include "llvm/Analysis/AliasAnalysis.h"
#include "llvm/Analysis/AssumptionCache.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/ScalarEvolution.h"
#include "llvm/Analysis/ScalarEvolutionExpressions.h"
#include "llvm/Analysis/VectorUtils.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/InitializePasses.h"
#include "llvm/Pass.h"
#include "llvm/Transforms/Utils/BasicBlockUtils.h"
#include "llvm/Transforms/Utils/Local.h"
#include "llvm/Transforms/Utils/ScalarEvolutionExpander.h"
using namespace llvm;

#define DEBUG_TYPE "pisces-unaligned-stream"

namespace {
struct Access {
  Instruction *I; // A load or a store.
  int64_t Line;   // Distance from the first load of the group, in lines.
  unsigned Parts; // Size in lines.
};
struct Group {
  const SCEVAddRecExpr *Base; // Address of the first access that was found.
  int64_t Step;               // In lines per iteration.
  SmallVector<Access, 8> Accs;

  int64_t firstLine() const {
    return min_element(Accs, [](const Access &A, const Access &B) {
             return A.Line < B.Line;
           })->Line;
  }
};
// What the groups that start at the same address have in common.
struct Stream {
  PHINode *Ptr;       // The line that has the address in it.
  Value *First, *Next; // The same, before the loop and for the next iteration.
  Value *Pos;         // Position of the address in the line, in every byte.
};

class PiscesUnalignedStream : public FunctionPass {
  ScalarEvolution *SE;
  DominatorTree *DT;
  LoopInfo *LI;
  AAResults *AA;
  SmallDenseMap<std::pair<const SCEV *, int64_t>, Stream, 4> Streams;

  bool runOnLoop(Loop &L);
  std::optional<int64_t> distance(Instruction &I, const Group &G, Loop &L);
  bool canMove(const Group &G, Loop &L, bool Store, bool LocalScopes);
  bool hasAllLines(const Group &G);
  Stream &getStream(const Group &G, Loop &L, SCEVExpander &Exp);
  void rewriteLoads(Group &G, Loop &L, SCEVExpander &Exp, bool LocalScopes);
  void rewriteStores(Group &G, Loop &L, SCEVExpander &Exp, bool LocalScopes);

public:
  static char ID;
  PiscesUnalignedStream() : FunctionPass(ID) {}

  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<ScalarEvolutionWrapperPass>();
    AU.addRequired<LoopInfoWrapperPass>();
    AU.addRequired<DominatorTreeWrapperPass>();
    AU.addRequired<AAResultsWrapperPass>();
    AU.addRequired<AssumptionCacheTracker>();
  }
  bool runOnFunction(Function &F) override;
};
} // namespace

char PiscesUnalignedStream::ID = 0;

INITIALIZE_PASS_BEGIN(PiscesUnalignedStream, DEBUG_TYPE,
                      "Pisces unaligned streams", false, false)
INITIALIZE_PASS_DEPENDENCY(ScalarEvolutionWrapperPass)
INITIALIZE_PASS_DEPENDENCY(LoopInfoWrapperPass)
INITIALIZE_PASS_DEPENDENCY(DominatorTreeWrapperPass)
INITIALIZE_PASS_DEPENDENCY(AAResultsWrapperPass)
INITIALIZE_PASS_DEPENDENCY(AssumptionCacheTracker)
INITIALIZE_PASS_END(PiscesUnalignedStream, DEBUG_TYPE,
                    "Pisces unaligned streams", false, false)

static Constant *byteNumbers(LLVMContext &C, unsigned First) {
  SmallVector<Constant *, 16> Num;
  for (unsigned I = 0; I < 16; ++I)
    Num.push_back(ConstantInt::get(Type::getInt8Ty(C), First + I));
  return ConstantVector::get(Num);
}

static Value *shuf2(IRBuilder<> &B, Value *Lo, Value *Hi, Value *Idx) {
  Type *Ty = Idx->getType();
  auto *Asm = InlineAsm::get(FunctionType::get(Ty, {Ty, Ty, Ty}, false),
                             "shuf2 $0, $2, $3", "=r,0,r,r", false);
  CallInst *S = B.CreateCall(Asm, {Lo, Hi, Idx});
  S->setDoesNotAccessMemory();
  S->setDoesNotThrow();
  return S;
}

// Metadata for all of the accesses. A scope that is declared in the loop is a new
// one in every iteration.
static AAMDNodes getTags(const Group &G, bool LocalScopes) {
  AAMDNodes Tags = G.Accs.front().I->getAAMetadata();
  for (const Access &A : G.Accs)
    Tags = Tags.merge(A.I->getAAMetadata());
  if (LocalScopes)
    Tags.Scope = Tags.NoAlias = nullptr;
  return Tags;
}

// From the address of the group to that of a load or a store, if it is always the
// same.
std::optional<int64_t> PiscesUnalignedStream::distance(Instruction &I,
                                                       const Group &G,
                                                       Loop &L) {
  Value *P = getLoadStorePointerOperand(&I);
  if (!P || I.isVolatile() || I.isAtomic() || LI->getLoopFor(I.getParent()) != &L)
    return std::nullopt;
  auto *D = dyn_cast<SCEVConstant>(SE->getMinusSCEV(SE->getSCEV(P), G.Base));
  if (!D || D->getAPInt().getSignificantBits() > 32)
    return std::nullopt;
  return D->getAPInt().getSExtValue();
}

// Lines are read earlier than the loads that they are for, up to one iteration,
// so nothing may write there. Bytes are written later than the stores that they
// come from, so nothing may touch them.
//
// Something that goes along with the group is fine if it is on the safe side: a
// store that comes after the loads, and does not reach what the next iteration
// reads; or a load that comes before the stores, from there on upwards.
bool PiscesUnalignedStream::canMove(const Group &G, Loop &L, bool Store,
                                    bool LocalScopes) {
  auto *Obj = dyn_cast<SCEVUnknown>(SE->getPointerBase(G.Base));
  if (!Obj)
    return false;
  const DataLayout &DL = L.getHeader()->getDataLayout();
  int64_t First = G.firstLine();
  auto IsSafe = [&](Instruction &I) {
    if (Store ? !isa<LoadInst>(I) : !isa<StoreInst>(I))
      return false;
    std::optional<int64_t> D = distance(I, G, L);
    if (!D)
      return false;
    if (Store)
      return *D >= First * 16 &&
             all_of(G.Accs, [&](auto &A) { return DT->dominates(&I, A.I); });
    TypeSize Size = DL.getTypeStoreSize(getLoadStoreType(&I));
    return !Size.isScalable() &&
           *D + int64_t(Size.getFixedValue()) <= (First + G.Step) * 16 &&
           all_of(G.Accs, [&](auto &A) { return DT->dominates(A.I, &I); });
  };
  auto Loc = MemoryLocation::getBeforeOrAfter(Obj->getValue(),
                                              getTags(G, LocalScopes));
  for (BasicBlock *BB : L.blocks())
    for (Instruction &I : *BB) {
      if (!I.mayReadOrWriteMemory() ||
          any_of(G.Accs, [&](auto &A) { return A.I == &I; }))
        continue;
      ModRefInfo MR = AA->getModRefInfo(&I, Loc);
      if ((Store ? isModOrRefSet(MR) : isModSet(MR)) && !IsSafe(I))
        return false;
    }
  return true;
}

// Are the stores of an iteration one piece, that goes on in the next one?
bool PiscesUnalignedStream::hasAllLines(const Group &G) {
  int64_t First = G.firstLine();
  SmallSet<int64_t, 8> Seen;
  for (const Access &A : G.Accs)
    for (unsigned I = 0; I < A.Parts; ++I)
      if (A.Line + I >= First + G.Step || !Seen.insert(A.Line + I).second)
        return false;
  return int64_t(Seen.size()) == G.Step;
}

Stream &PiscesUnalignedStream::getStream(const Group &G, Loop &L,
                                         SCEVExpander &Exp) {
  Stream &S = Streams[{G.Base->getStart(), G.Step}];
  if (S.Ptr)
    return S;
  LLVMContext &C = L.getHeader()->getContext();
  BasicBlock *Pre = L.getLoopPreheader(), *Latch = L.getLoopLatch();
  Type *I8 = Type::getInt8Ty(C), *I64 = Type::getInt64Ty(C);
  Type *PtrTy = PointerType::getUnqual(C);
  Value *Start =
      Exp.expandCodeFor(G.Base->getStart(), PtrTy, Pre->getTerminator());
  IRBuilder<> P(Pre->getTerminator());
  S.Pos = P.CreateVectorSplat(
      16, P.CreateTrunc(P.CreateAnd(P.CreatePtrToInt(Start, I64), 15), I8),
      "stream.pos");
  S.First = P.CreateIntrinsic(
      Intrinsic::ptrmask, {PtrTy, I64},
      {Start, ConstantInt::getSigned(I64, -16)}, nullptr, "stream.start");
  IRBuilder<> H(L.getHeader(), L.getHeader()->begin());
  S.Ptr = H.CreatePHI(PtrTy, 2, "stream.ptr");
  IRBuilder<> E(Latch->getTerminator());
  S.Next = E.CreateConstGEP1_64(I8, S.Ptr, G.Step * 16, "stream.next");
  S.Ptr->addIncoming(S.First, Pre);
  S.Ptr->addIncoming(S.Next, Latch);
  return S;
}

void PiscesUnalignedStream::rewriteLoads(Group &G, Loop &L, SCEVExpander &Exp,
                                         bool LocalScopes) {
  LLVMContext &C = L.getHeader()->getContext();
  BasicBlock *Pre = L.getLoopPreheader(), *Latch = L.getLoopLatch();
  Type *I8 = Type::getInt8Ty(C);
  auto *VTy = FixedVectorType::get(I8, 16);
  sort(G.Accs, [&](const Access &A, const Access &B) {
    return A.I != B.I && DT->dominates(A.I, B.I);
  });
  Stream &S = getStream(G, L, Exp);
  IRBuilder<> P(Pre->getTerminator());
  Value *Idx = P.CreateAdd(S.Pos, byteNumbers(C, 0), "stream.idx");

  SmallSet<int64_t, 8> Need;
  for (const Access &A : G.Accs)
    for (unsigned I = 0; I <= A.Parts; ++I)
      Need.insert(A.Line + I);
  auto Read = [&](IRBuilder<> &B, Value *From, int64_t Line) {
    return B.CreateAlignedLoad(VTy, B.CreateConstGEP1_64(I8, From, Line * 16),
                               Align(16), "stream");
  };
  AAMDNodes Tags = getTags(G, LocalScopes);
  DenseMap<int64_t, Value *> Lines;
  SmallVector<std::pair<int64_t, PHINode *>, 4> Carried;
  IRBuilder<> H(L.getHeader(), L.getHeader()->begin());
  for (int64_t N : Need)
    if (Need.count(N + G.Step)) {
      PHINode *Phi = H.CreatePHI(VTy, 2, "stream.carry");
      Phi->addIncoming(Read(P, S.First, N), Pre);
      Carried.push_back({N, Phi});
      Lines[N] = Phi;
    }
  for (const Access &A : G.Accs) {
    IRBuilder<> B(A.I);
    auto Get = [&](int64_t N) {
      Value *&V = Lines[N];
      if (!V) {
        LoadInst *R = Read(B, S.Ptr, N);
        R->setAAMetadata(Tags);
        V = R;
      }
      return V;
    };
    SmallVector<Value *, 4> Parts;
    for (unsigned I = 0; I < A.Parts; ++I) {
      Value *Lo = Get(A.Line + I), *Hi = Get(A.Line + I + 1);
      Parts.push_back(shuf2(B, Lo, Hi, Idx));
    }
    Value *V = Parts.size() == 1 ? Parts[0] : concatenateVectors(B, Parts);
    V = B.CreateBitCast(V, A.I->getType());
    V->takeName(A.I);
    SE->forgetValue(A.I);
    A.I->replaceAllUsesWith(V);
    A.I->eraseFromParent();
  }
  for (auto &[N, Phi] : Carried)
    Phi->addIncoming(Lines[N + G.Step], Latch);
}

void PiscesUnalignedStream::rewriteStores(Group &G, Loop &L, SCEVExpander &Exp,
                                          bool LocalScopes) {
  LLVMContext &C = L.getHeader()->getContext();
  BasicBlock *Pre = L.getLoopPreheader(), *Latch = L.getLoopLatch();
  Type *I8 = Type::getInt8Ty(C);
  auto *VTy = FixedVectorType::get(I8, 16);
  sort(G.Accs, [&](const Access &A, const Access &B) {
    return A.I != B.I && DT->dominates(A.I, B.I);
  });
  int64_t First = G.firstLine();
  AAMDNodes Tags = getTags(G, LocalScopes);
  Stream &S = getStream(G, L, Exp);

  // The bytes of a line begin in the vector before.
  IRBuilder<> P(Pre->getTerminator());
  Value *Idx = P.CreateSub(byteNumbers(C, 16), S.Pos, "stream.idx");
  Value *Rest = P.CreateSExt(P.CreateICmpUGT(S.Pos, byteNumbers(C, 0)), VTy,
                             "stream.rest");
  IRBuilder<> H(L.getHeader(), L.getHeader()->begin());
  PHINode *Carry = H.CreatePHI(VTy, 2, "stream.carry");
  PHINode *Mask = H.CreatePHI(VTy, 2, "stream.mask");
  Carry->addIncoming(PoisonValue::get(VTy), Pre);
  Mask->addIncoming(P.CreateNot(Rest), Pre);
  Mask->addIncoming(Constant::getAllOnesValue(VTy), Latch);

  // All of them where the last one is.
  IRBuilder<> B(G.Accs.back().I);
  SmallVector<Value *, 8> Vals(G.Step);
  for (const Access &A : G.Accs) {
    Value *V = cast<StoreInst>(A.I)->getValueOperand();
    V = B.CreateBitCast(V, FixedVectorType::get(I8, A.Parts * 16));
    for (unsigned I = 0; I < A.Parts; ++I)
      Vals[A.Line - First + I] =
          A.Parts == 1 ? V
                       : B.CreateShuffleVector(
                             V, createSequentialMask(I * 16, 16, 0));
  }
  Value *Prev = Carry;
  Constant *Zero = Constant::getNullValue(VTy);
  for (int64_t N = 0; N < G.Step; ++N) {
    Value *V = shuf2(B, Prev, Vals[N], Idx);
    Value *To = B.CreateConstGEP1_64(I8, S.Ptr, (First + N) * 16);
    Instruction *W;
    if (N == 0)
      W = B.CreateMaskedStore(V, To, Align(16), B.CreateICmpSLT(Mask, Zero));
    else
      W = B.CreateAlignedStore(V, To, Align(16));
    W->setAAMetadata(Tags);
    Prev = Vals[N];
  }
  Carry->addIncoming(Prev, Latch);

  // The rest.
  BasicBlock *Exit = L.getExitBlock();
  if (!Exit->getSinglePredecessor())
    Exit = SplitEdge(Latch, Exit, DT, LI);
  IRBuilder<> X(Exit, Exit->getFirstInsertionPt());
  X.CreateMaskedStore(shuf2(X, Prev, Prev, Idx),
                      X.CreateConstGEP1_64(I8, S.Next, First * 16), Align(16),
                      X.CreateICmpSLT(Rest, Zero));
  for (const Access &A : G.Accs)
    A.I->eraseFromParent();
}

bool PiscesUnalignedStream::runOnLoop(Loop &L) {
  BasicBlock *Pre = L.getLoopPreheader(), *Latch = L.getLoopLatch();
  if (!Pre || !Latch)
    return false;
  const DataLayout &DL = Pre->getDataLayout();
  SmallVector<Group, 4> Loads, Stores;
  // What waits has to be written in the end, wherever the loop is left.
  bool OneExit = L.getExitingBlock() == Latch && L.getExitBlock() &&
                 !L.getExitBlock()->isEHPad();
  bool LocalScopes = false;
  for (BasicBlock *BB : L.blocks())
    for (Instruction &I : *BB) {
      LocalScopes |= isa<NoAliasScopeDeclInst>(I);
      bool Store = isa<StoreInst>(I);
      if ((!Store && !isa<LoadInst>(I)) || I.isVolatile() || I.isAtomic() ||
          getLoadStoreAlignment(&I) >= Align(16) || !DT->dominates(BB, Latch))
        continue;
      if (Store && (!OneExit || LI->getLoopFor(BB) != &L))
        continue;
      Type *Ty = getLoadStoreType(&I);
      if (!isa<FixedVectorType>(Ty))
        continue;
      uint64_t Bits = DL.getTypeSizeInBits(Ty).getFixedValue();
      if (Bits % 128 || Bits > 1024 || Ty->getScalarSizeInBits() < 8 ||
          Bits != DL.getTypeStoreSizeInBits(Ty).getFixedValue() ||
          Ty->isPtrOrPtrVectorTy())
        continue;
      auto *AR = dyn_cast<SCEVAddRecExpr>(
          SE->getSCEV(getLoadStorePointerOperand(&I)));
      if (!AR || AR->getLoop() != &L || !AR->isAffine())
        continue;
      auto *Step = dyn_cast<SCEVConstant>(AR->getStepRecurrence(*SE));
      if (!Step || Step->getAPInt().getSignificantBits() > 12)
        continue;
      int64_t S = Step->getAPInt().getSExtValue();
      if (S <= 0 || S % 16)
        continue;
      bool Found = false;
      auto &Groups = Store ? Stores : Loads;
      for (Group &G : Groups) {
        auto *D = dyn_cast<SCEVConstant>(SE->getMinusSCEV(AR, G.Base));
        if (G.Step * 16 != S || !D || D->getAPInt().getSignificantBits() > 16 ||
            D->getAPInt().getSExtValue() % 16)
          continue;
        G.Accs.push_back(
            {&I, D->getAPInt().getSExtValue() / 16, unsigned(Bits / 128)});
        Found = true;
        break;
      }
      if (!Found)
        Groups.push_back({AR, S / 16, {{&I, 0, unsigned(Bits / 128)}}});
    }
  SCEVExpander Exp(*SE, "stream");
  auto CanExpand = [&](const Group &G) {
    return Exp.isSafeToExpandAt(G.Base->getStart(), Pre->getTerminator());
  };
  // Look at all of them before anything changes.
  erase_if(Loads, [&](const Group &G) {
    // Worth it if a line is used twice.
    SmallSet<int64_t, 8> Need;
    unsigned Uses = 0;
    for (const Access &A : G.Accs) {
      Uses += A.Parts + 1;
      for (unsigned I = 0; I <= A.Parts; ++I)
        Need.insert(A.Line + I);
    }
    bool Carry = any_of(Need, [&](int64_t N) { return Need.count(N + G.Step); });
    return (!Carry && Uses == Need.size()) || !CanExpand(G) ||
           !canMove(G, L, false, LocalScopes);
  });
  erase_if(Stores, [&](const Group &G) {
    return !hasAllLines(G) || !CanExpand(G) || !canMove(G, L, true, LocalScopes);
  });
  Streams.clear();
  for (Group &G : Loads)
    rewriteLoads(G, L, Exp, LocalScopes);
  for (Group &G : Stores)
    rewriteStores(G, L, Exp, LocalScopes);
  return !Loads.empty() || !Stores.empty();
}

// What is known about an address gets lost on the way when it is a long chain of
// additions, as in a loop that has been unrolled. The chains are short by now.
static bool inferAlignment(Function &F, AssumptionCache &AC, DominatorTree &DT) {
  const DataLayout &DL = F.getDataLayout();
  bool Changed = false;
  for (Instruction &I : instructions(F)) {
    if (auto *II = dyn_cast<IntrinsicInst>(&I)) {
      bool Store = II->getIntrinsicID() == Intrinsic::masked_store;
      if (!Store && II->getIntrinsicID() != Intrinsic::masked_load)
        continue;
      Align A = getKnownAlignment(II->getArgOperand(Store), DL, II, &AC, &DT);
      if (A <= II->getParamAlign(Store).valueOrOne())
        continue;
      II->removeParamAttr(Store, Attribute::Alignment);
      II->addParamAttr(Store, Attribute::getWithAlignment(F.getContext(), A));
      Changed = true;
      continue;
    }
    Value *P = getLoadStorePointerOperand(&I);
    if (!P || !getLoadStoreType(&I)->isVectorTy())
      continue;
    Align A = getKnownAlignment(P, DL, &I, &AC, &DT);
    if (A <= getLoadStoreAlignment(&I))
      continue;
    setLoadStoreAlignment(&I, A);
    Changed = true;
  }
  return Changed;
}

bool PiscesUnalignedStream::runOnFunction(Function &F) {
  if (skipFunction(F))
    return false;
  SE = &getAnalysis<ScalarEvolutionWrapperPass>().getSE();
  DT = &getAnalysis<DominatorTreeWrapperPass>().getDomTree();
  AA = &getAnalysis<AAResultsWrapperPass>().getAAResults();
  LI = &getAnalysis<LoopInfoWrapperPass>().getLoopInfo();
  bool Changed = inferAlignment(
      F, getAnalysis<AssumptionCacheTracker>().getAssumptionCache(F), *DT);
  for (Loop *L : LI->getLoopsInPreorder())
    Changed |= runOnLoop(*L);
  return Changed;
}

FunctionPass *llvm::createPiscesUnalignedStreamPass() {
  return new PiscesUnalignedStream();
}
