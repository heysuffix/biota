#include <eco/journal.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <optional>

namespace {
using namespace eco::wire;
void roundtrip(std::string_view frame,Kind kind){
    std::optional<Journal> j;
    try{j=decode_journal(frame,kind);}catch(const std::invalid_argument&){return;}
    if(encode_journal(*j,kind)!=frame)std::abort();
}
}
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,std::size_t size){
    using namespace eco::wire;
    if(size>journal_limit)return 0;
    const std::string_view bytes(reinterpret_cast<const char*>(data),size);
    for(auto kind:{Kind::commands,Kind::ecosystem_commands,Kind::atlas_commands}){
        roundtrip(bytes,kind);roundtrip(encode(kind,bytes),kind);
    }
    for(auto kind:{Kind::landscape,Kind::ecosystem,Kind::commands,Kind::ecosystem_commands,Kind::atlas_commands}){
        try{
            const auto payload=decode(bytes,kind,journal_limit);
            if(encode(kind,payload)!=bytes)std::abort();
        }catch(const std::invalid_argument&){}
    }
    return 0;
}
