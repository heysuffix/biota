#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace eco::wire {
constexpr std::size_t header_size=24;
constexpr std::size_t max_payload=256u*1024u*1024u;
enum class Kind : std::uint16_t { landscape=1, ecosystem=2, commands=3, ecosystem_commands=4, atlas_commands=5 };
inline bool valid(Kind k) noexcept {
    return k==Kind::landscape||k==Kind::ecosystem||k==Kind::commands||k==Kind::ecosystem_commands||k==Kind::atlas_commands;
}
inline std::uint64_t fnv1a64(std::string_view data,std::uint64_t value=UINT64_C(14695981039346656037))noexcept{
    for(unsigned char c:data){value^=c;value*=UINT64_C(1099511628211);}return value;
}
inline void append_le(std::string& out,std::uint64_t v,unsigned bytes) {
    for(unsigned i=0;i<bytes;++i){out.push_back(static_cast<char>(v&255));v>>=8;}
}
inline std::uint64_t read_le(std::string_view in,std::size_t offset,unsigned bytes) {
    if(bytes>8||offset>in.size()||bytes>in.size()-offset)throw std::invalid_argument("truncated integer");
    std::uint64_t value=0;
    for(unsigned i=0;i<bytes;++i)value|=std::uint64_t(static_cast<unsigned char>(in[offset+i]))<<(8*i);
    return value;
}
inline std::uint32_t crc32c(std::string_view bytes) noexcept {
    std::uint32_t crc=~std::uint32_t{0};
    for(unsigned char c:bytes){crc^=c;for(int i=0;i<8;++i)crc=(crc>>1)^(0x82f63b78u&(0u-(crc&1u)));}
    return ~crc;
}
inline std::string encode(Kind kind,std::string_view payload) {
    if(!valid(kind)||payload.size()>max_payload)throw std::invalid_argument("frame limit or kind");
    std::string out;out.reserve(header_size+payload.size());out.append("ECOFRAME",8);
    append_le(out,1,2);append_le(out,static_cast<std::uint16_t>(kind),2);
    append_le(out,payload.size(),8);append_le(out,crc32c(payload),4);out.append(payload);
    return out;
}
inline std::string_view decode(std::string_view frame,Kind expected,std::size_t limit=max_payload) {
    if(!valid(expected)||frame.size()<header_size||frame.substr(0,8)!="ECOFRAME"||read_le(frame,8,2)!=1||read_le(frame,10,2)!=static_cast<std::uint16_t>(expected))
        throw std::invalid_argument("frame header");
    const auto size=read_le(frame,12,8);
    if(size>max_payload||size>limit||size!=frame.size()-header_size)throw std::invalid_argument("frame length");
    const auto payload=frame.substr(header_size);
    if(crc32c(payload)!=read_le(frame,20,4))throw std::invalid_argument("frame checksum");
    return payload;
}
}
