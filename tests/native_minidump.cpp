// Deterministic format and privacy checks. No crash, Unreal runtime or external files.
#include "BlaziumMinidump.h"
#include <iostream>
#include <cstdlib>
using namespace BlaziumMinidump;
int assertions = 0;
static void Expect(bool Pass)
{
	if (!Pass) std::abort();
	++assertions;
}
template<typename T> static void Put(Bytes& V, size_t At, T Value)
{
	std::memcpy(V.data()+At,&Value,sizeof(Value));
}
int main()
{
	Image Game;
	Game.Name="Sample-Win64-Shipping.exe";
	Game.Size=0x200000;
	Game.Code.emplace_back(4096,16384);
	for (uint8_t I=0;I<20;++I) Game.CodeView[I]=I+1;
	constexpr uint64_t ImageBase=0x160040000ull, SP=0x388840;
	Bytes Source(4096,0);
	Put(Source,0,0x504d444du); Put(Source,4,0xa793u); Put(Source,8,5u); Put(Source,12,32u);
	const auto Table=[&](size_t Pos,uint32_t Type,uint32_t BytesCount,uint32_t Offset)
	{
		Put(Source,Pos,Type); Put(Source,Pos+4,BytesCount); Put(Source,Pos+8,Offset);
	};
	Table(32,7,56,128); Table(44,3,52,200); Table(56,4,112,300); Table(68,6,168,500);
	Table(80,0x47670001,42,3900);
	Put(Source,128,9u); Put(Source,200,1u); Put(Source,204,121u);
	Put(Source,228,SP); Put(Source,236,96u); Put(Source,240,3000u);
	Put(Source,300,1u); Put(Source,304,ImageBase); Put(Source,312,Game.Size);
	Put(Source,380,96u); Put(Source,384,2800u); Put(Source,2800,0x53445352u);
	std::memcpy(Source.data()+2804,Game.CodeView,20);
	Put(Source,500,121u); Put(Source,508,0xc000001du);
	Put(Source,660,1232u); Put(Source,664,1000u);
	Put(Source,1048,0x10001fu); Put(Source,1152,SP); Put(Source,1160,SP+16);
	Put(Source,1248,ImageBase+0x2051); Put(Source,3000,ImageBase+0x3000);
	Put(Source,3008,ImageBase+0x40); Put(Source,3016,SP+32);
	const std::string Identity="NeverSendThisName.log";
	for (int I:{1100,2824,3056,3900}) std::memcpy(Source.data()+I,Identity.data(),Identity.size());
	auto Out=Reduce(Source,Game);
	Expect(!Out.empty() && Out.size()<2100);
	Expect(std::search(Out.begin(),Out.end(),Identity.begin(),Identity.end())==Out.end());
	Reader R{Out};
	Expect(R.U32(8)==5 && R.U32(148)==1 && R.U32(152)==1);
	Expect(R.U64(500+248)==0x100002051ull);
	Expect(R.U64(500+152)==0x100000 && R.U64(500+160)==0x100010);
	Expect(R.U64(1732)==0x100003000ull);
	Expect(R.U64(1740)==0x200000 && R.U64(1748)==0x100020);
	auto Bad=Game;
	Bad.CodeView[0]^=1;
	Expect(Reduce(Source,Bad).empty());
	Bad=Game; Bad.Name="some/path/Game.exe";
	Expect(Reduce(Source,Bad).empty());
	for (const auto& V:std::vector<std::pair<int,uint32_t>>{
		{0,0},{4,0},{8,129},{12,0xffffffffu},{36,0},{40,0xffffffffu},{80,7},{128,12},
		{200,0},{204,13},{236,0},{240,0xffffffffu},{300,0},{312,9},{380,16},{384,0xffffffffu},
		{508,0},{660,112},{664,0xffffffffu},{1048,0},{1152,1},{1248,0},{2800,0}})
	{
		Bytes Other=Source; Put(Other,V.first,V.second); Expect(Reduce(Other,Game).empty());
	}
	for (size_t N=0;N<3096;++N) Expect(Reduce(Bytes(Source.begin(),Source.begin()+N),Game).empty());
	Expect(Reduce(Out,Game)==Out);
	std::cout<<"Passed "<<assertions<<" reduced dump checks\n";
}
