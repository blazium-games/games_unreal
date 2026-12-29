#pragma once

// Standalone so the format checks can also run without starting the editor.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace BlaziumMinidump
{
using Bytes = std::vector<uint8_t>;
constexpr size_t Limit = 64u << 20;

struct Image
{
	std::string Name;
	uint32_t Size = 0;
	uint8_t CodeView[20]{}; // PDB identity and age from the *current* executable
	std::vector<std::pair<uint32_t,uint32_t>> Code;
};

struct Reader
{
	const Bytes& Data;

	bool Fits(size_t At, size_t Length) const
	{
		return At <= Data.size() && Length <= Data.size() - At;
	}
	template<typename T> T Read(size_t At) const
	{
		T Value = 0;
		if (Fits(At, sizeof(T))) std::memcpy(&Value, Data.data() + At, sizeof(T));
		return Value;
	}
	uint32_t U32(size_t At) const { return Read<uint32_t>(At); }
	uint64_t U64(size_t At) const { return Read<uint64_t>(At); }
};

inline bool SafeLeaf(const std::string& S)
{
	if (S.size() < 5 || S.size() > 100 || S.substr(S.size()-4) != ".exe") return false;
	for (size_t I=0; I<S.size()-4; ++I)
	{
		const char C = S[I];
		if ((C<'0'||C>'9') && (C<'A'||C>'Z') && (C<'a'||C>'z') && C!='_' && C!='-') return false;
	}
	return true;
}

// Discard every original stream, including the Unreal XML stream and all
// registers except remapped instruction, frame and stack pointers.
inline Bytes Reduce(const Bytes& Raw, const Image& Game)
{
	constexpr uint64_t CodeBase = 0x100000000ull, StackBase = 0x100000;
	const Reader R{Raw};
	if (!SafeLeaf(Game.Name) || Game.Size==0 || Game.Size>0x40000000 || Raw.size()>Limit ||
		!R.Fits(0,32) || R.U32(0)!=0x504d444d || R.Read<uint16_t>(4)!=0xa793) return {};
	const size_t Count=R.U32(8), Dir=R.U32(12);
	if (Count>128 || !R.Fits(Dir,12*Count)) return {};
	size_t Offset[8]{}, Length[8]{};
	for (size_t I=Dir; I<Dir+12*Count; I+=12)
	{
		const uint32_t Kind=R.U32(I);
		if (Kind<3 || Kind>7 || Kind==5) continue;
		const size_t Begin=R.U32(I+8), N=R.U32(I+4);
		if (Offset[Kind] || Begin<32 || !R.Fits(Begin,N)) return {};
		Offset[Kind]=Begin;
		Length[Kind]=N;
	}
	if (Length[7]<56 || R.Read<uint16_t>(Offset[7])!=9 || Length[6]<168 || Length[3]<4 || Length[4]<4) return {};
	const size_t Ex=Offset[6], Ctx=R.U32(Ex+164);
	const uint32_t Reason=R.U32(Ex+8);
	switch (Reason)
	{
		case 0x80000003: case 0xc0000005: case 0xc000001d: case 0xc0000094:
		case 0xc00000fd: case 0xc0000409: case 0xe06d7363: case 0x40000015: break;
		default: return {};
	}
	if (R.U32(Ex+160)<1232 || !R.Fits(Ctx,R.U32(Ex+160)) || (R.U32(Ctx+48)&0xffffff01)!=0x100001) return {};
	const size_t Images=R.U32(Offset[4]);
	if (Images>2048 || 4+108*Images>Length[4]) return {};
	uint64_t Origin=0;
	for (size_t N=0; N<Images; ++N)
	{
		const size_t Entry=Offset[4]+4+108*N, CV=R.U32(Entry+80), Size=R.U32(Entry+76);
		if (Size<24 || !R.Fits(CV,Size) || R.U32(CV)!=0x53445352 ||
			std::memcmp(Raw.data()+CV+4,Game.CodeView,20)!=0) continue;
		if (Origin || Game.Size!=R.U32(Entry+8)) return {};
		Origin=R.U64(Entry);
		if (!Origin || Origin>UINT64_MAX-Game.Size) return {};
	}
	if (!Origin) return {};
	const auto Remap=[&](uint64_t Address)->uint64_t
	{
		if (Address<Origin || Address-Origin>=Game.Size) return 0;
		const uint64_t Relative=Address-Origin;
		for (const auto& Range:Game.Code)
			if (Relative>=Range.first && Relative<Range.second) return CodeBase+Relative;
		return 0;
	};
	const uint64_t PC=Remap(R.U64(Ctx+248)), SP=R.U64(Ctx+152);
	if (!PC || !SP || SP%8) return {};
	const size_t Threads=R.U32(Offset[3]);
	if (Threads>4096 || 4+48*Threads>Length[3]) return {};
	size_t Row=0;
	for (size_t I=0; I<Threads; ++I)
	{
		const size_t T=Offset[3]+4+48*I;
		if (R.U32(T)!=R.U32(Ex)) continue;
		if (Row) return {};
		Row=T;
	}
	if (!Row) return {};
	const uint64_t Begin=R.U64(Row+24);
	const size_t N=R.U32(Row+32), Stack=R.U32(Row+36);
	if (!R.Fits(Stack,N) || SP<Begin || SP-Begin>=N) return {};
	const size_t Skip=static_cast<size_t>(SP-Begin);
	const uint32_t Window=static_cast<uint32_t>((std::min)(N-Skip,size_t(32768))) & ~7u;
	if (!Window) return {};
	const auto Frame=[&](uint64_t Value)->uint64_t
	{
		return Value>=SP && Value-SP<Window && !(Value%8) ? StackBase+(Value-SP) : 0;
	};

	constexpr uint32_t Sys=92, Thread=Sys+56, Memory=Thread+52, Fault=Memory+20;
	constexpr uint32_t Modules=Fault+168, Context=Modules+112, Replacement=Context+1232;
	const uint32_t Name=Replacement+Window, NameBytes=static_cast<uint32_t>(2*Game.Name.size());
	const uint32_t Debug=Name+6+NameBytes, DebugSize=25+NameBytes/2;
	Bytes Out(Debug+DebugSize,0);
	const auto Put=[&](size_t At,auto Value){ std::memcpy(Out.data()+At,&Value,sizeof(Value)); };
	Put(0,0x504d444du); Put(4,0xa793u); Put(8,5u); Put(12,32u);
	const auto Stream=[&](size_t At,uint32_t Kind,uint32_t Len,uint32_t Where)
	{
		Put(At,Kind); Put(At+4,Len); Put(At+8,Where);
	};
	Stream(32,7,56,Sys); Stream(44,3,52,Thread); Stream(56,5,20,Memory);
	Stream(68,6,168,Fault); Stream(80,4,112,Modules);
	Put(Sys,9u); Put(Sys+20,2u);
	Put(Thread,1u); Put(Thread+4,1u); Put(Thread+28,StackBase); Put(Thread+36,Window);
	Put(Thread+40,Replacement); Put(Thread+44,1232u); Put(Thread+48,Context);
	Put(Memory,1u); Put(Memory+4,StackBase); Put(Memory+12,Window); Put(Memory+16,Replacement);
	Put(Fault,1u); Put(Fault+8,Reason); Put(Fault+24,PC); Put(Fault+160,1232u); Put(Fault+164,Context);
	Put(Context+48,0x100003u); Put(Context+152,StackBase); Put(Context+160,Frame(R.U64(Ctx+160))); Put(Context+248,PC);
	for (size_t I=0; I<Window; I+=8)
	{
		const uint64_t V=R.U64(Stack+Skip+I);
		uint64_t M=Remap(V);
		if (!M) M=Frame(V);
		Put(Replacement+I, M || !V ? M : uint64_t(0x200000));
	}
	Put(Modules,1u); Put(Modules+4,CodeBase); Put(Modules+12,Game.Size);
	Put(Modules+24,Name); Put(Modules+80,DebugSize); Put(Modules+84,Debug);
	Put(Name,NameBytes);
	for (size_t I=0; I<Game.Name.size(); ++I) Out[Name+4+2*I]=uint8_t(Game.Name[I]);
	Put(Debug,0x53445352u);
	std::memcpy(Out.data()+Debug+4,Game.CodeView,20);
	const std::string PDB=Game.Name.substr(0,Game.Name.size()-4)+".pdb";
	std::memcpy(Out.data()+Debug+24,PDB.data(),PDB.size());
	return Out;
}
}
