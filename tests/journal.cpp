#include <eco/journal.hpp>
#include <iostream>
#include <limits>
using namespace eco::wire;
void check(bool b){if(!b)throw std::runtime_error("journal regression");}
template<class F> void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("accepted invalid journal");}
int main(){
    Journal j{42,7,{{7,Operation::batch,{{2,INT32_MIN,INT32_MAX,3,100,10}}},{7,Operation::step,{}},{8,Operation::batch,{{0,-5,9,0,123,0}}}}};
    auto f=encode_journal(j);auto got=decode_journal(f);
    check(encode_journal(got)==f&&got.records[0].commands[0].x==INT32_MIN&&got.records[0].commands[0].y==INT32_MAX);
    for(auto kind:{Kind::ecosystem_commands,Kind::atlas_commands}){
        const auto coupled=encode_journal(j,kind);
        check(encode_journal(decode_journal(coupled,kind),kind)==coupled);
        reject([&]{decode_journal(coupled);});
        reject([&]{decode_journal(f,kind);});
    }
    reject([&]{encode_journal(j,Kind::ecosystem);});
    const std::string payload(decode(f,Kind::commands));
    for(std::size_t i=0;i<payload.size();++i)reject([&]{decode_journal(encode(Kind::commands,std::string_view(payload).substr(0,i)));});
    auto bad=payload;bad[20]=1;reject([&]{decode_journal(encode(Kind::commands,bad));});
    bad=payload;bad[36]=char(255);reject([&]{decode_journal(encode(Kind::commands,bad));});
    bad=payload;bad[40]=8;reject([&]{decode_journal(encode(Kind::commands,bad));});
    reject([&]{decode_journal(encode(Kind::commands,payload+"x"));});
    auto invalid=j;invalid.records[2].day=7;reject([&]{encode_journal(invalid);});
    invalid=j;invalid.records[2].commands[0].species=1;reject([&]{encode_journal(invalid);});
    invalid={0,std::numeric_limits<std::uint64_t>::max(),{{std::numeric_limits<std::uint64_t>::max(),Operation::step,{}}}};reject([&]{encode_journal(invalid);});
    for(unsigned char c:f){static constexpr char hex[]="0123456789abcdef";std::cout<<hex[c>>4]<<hex[c&15];}std::cout<<'\n';
}
