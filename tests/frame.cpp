#include <eco/frame.hpp>
#include <iostream>
#include <stdexcept>
using namespace eco::wire;
void check(bool b){if(!b)throw std::runtime_error("frame regression");}
template<class F> void reject(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("accepted invalid frame");}
int main(){
    check(crc32c("123456789")==0xe3069283u);
    const std::string payload("abc\0xyz",7);
    const auto f=encode(Kind::landscape,payload);
    check(f.size()==header_size+payload.size()&&decode(f,Kind::landscape)==payload);
    check(decode(encode(Kind::commands,""),Kind::commands).empty());
    reject([&]{decode(f,Kind::ecosystem);});
    reject([&]{decode(f,Kind::landscape,6);});
    reject([&]{decode(f+"x",Kind::landscape);});
    for(std::size_t i=0;i<f.size();++i){
        reject([&]{decode(std::string_view(f).substr(0,i),Kind::landscape);});
        for(unsigned bit=0;bit<8;++bit){auto bad=f;bad[i]^=static_cast<char>(1u<<bit);reject([&]{decode(bad,Kind::landscape);});}
    }
    std::string large(1024*1024,'z');check(decode(encode(Kind::ecosystem,large),Kind::ecosystem)==large);
    std::cout<<"frame regression passed\n";
}
