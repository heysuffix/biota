#pragma once
#include <eco/frame.hpp>
#include <limits>
#include <vector>

namespace eco::wire {
constexpr std::size_t journal_limit=4u*1024u*1024u;
constexpr std::size_t record_limit=4096, command_limit=65536;
enum class Operation : std::uint32_t { batch=1, step=2 };
struct Command {
    std::uint32_t kind=0;
    std::int32_t x=0,y=0;
    std::uint32_t species=0;
    std::uint64_t carbon=0,nitrogen=0;
};
struct Record {
    std::uint64_t day=0;
    Operation operation=Operation::batch;
    std::vector<Command> commands;
};
struct Journal {
    std::uint64_t initial_digest=0, initial_day=0;
    std::vector<Record> records;
};
inline void need(bool condition,const char* message){if(!condition)throw std::invalid_argument(message);}
inline void validate(const Command& c){
    need(c.kind<=7&&c.carbon<=1000000000u&&c.nitrogen<=1000000000u,"invalid command fields");
    if(c.kind==0||c.kind==1)need(c.species==0&&c.nitrogen==0,"noncanonical resource command");
    if(c.kind==2||c.kind==3)need(c.species&&c.carbon,"empty plant or seed");
    if(c.kind==4||c.kind==7)need(c.species&&c.nitrogen==0,"noncanonical species command");
    if(c.kind==5||c.kind==6)need(c.species==0&&c.carbon==0&&c.nitrogen==0,"noncanonical fire command");
    if(c.kind==7)need(c.carbon<=1000,"infection limit");
}
inline void validate(const Journal& j){
    need(!j.records.empty()&&j.records.size()<=record_limit,"journal record limit");
    auto day=j.initial_day;std::size_t commands=0;
    for(const auto& r:j.records){
        need(r.day==day,"journal day mismatch");
        if(r.operation==Operation::step){
            need(r.commands.empty()&&day!=std::numeric_limits<std::uint64_t>::max(),"invalid step");++day;
        }else{
            need(r.operation==Operation::batch&&!r.commands.empty()&&r.commands.size()<=command_limit-commands,"journal command limit or operation");
            commands+=r.commands.size();for(const auto& c:r.commands)validate(c);
        }
    }
}
inline bool journal_kind(Kind k)noexcept{return k==Kind::commands||k==Kind::ecosystem_commands||k==Kind::atlas_commands;}
inline std::string encode_journal(const Journal& j,Kind kind=Kind::commands){
    need(journal_kind(kind),"journal kind");
    validate(j);std::string out;append_le(out,j.initial_digest,8);append_le(out,j.initial_day,8);
    append_le(out,j.records.size(),4);append_le(out,0,4);
    for(const auto& r:j.records){
        append_le(out,r.day,8);append_le(out,static_cast<std::uint32_t>(r.operation),4);append_le(out,r.commands.size(),4);
        for(const auto& c:r.commands){
            append_le(out,c.kind,4);append_le(out,static_cast<std::uint32_t>(c.x),4);append_le(out,static_cast<std::uint32_t>(c.y),4);
            append_le(out,c.species,4);append_le(out,c.carbon,8);append_le(out,c.nitrogen,8);
        }
    }
    need(out.size()<=journal_limit,"journal byte limit");return encode(kind,out);
}
inline std::int32_t signed_coordinate(std::uint64_t x){
    return static_cast<std::int32_t>(x<=0x7fffffffu?static_cast<std::int64_t>(x):static_cast<std::int64_t>(x)-0x100000000ll);
}
inline Journal decode_journal(std::string_view frame,Kind kind=Kind::commands){
    need(journal_kind(kind),"journal kind");
    const auto in=decode(frame,kind,journal_limit);std::size_t pos=0;
    auto take=[&](unsigned n){const auto v=read_le(in,pos,n);pos+=n;return v;};
    Journal j;j.initial_digest=take(8);j.initial_day=take(8);const auto count=take(4);
    need(take(4)==0&&count&&count<=record_limit&&count<=(in.size()-pos)/16,"journal header");
    j.records.reserve(static_cast<std::size_t>(count));std::size_t commands=0;
    for(std::uint64_t i=0;i<count;++i){
        Record r;r.day=take(8);r.operation=static_cast<Operation>(take(4));const auto n=take(4);
        need(n<=command_limit-commands&&n<=(in.size()-pos)/32,"journal command length");
        need((r.operation==Operation::step&&n==0)||(r.operation==Operation::batch&&n>0),"journal operation");
        commands+=static_cast<std::size_t>(n);r.commands.reserve(static_cast<std::size_t>(n));
        for(std::uint64_t k=0;k<n;++k){
            Command c;c.kind=static_cast<std::uint32_t>(take(4));c.x=signed_coordinate(take(4));c.y=signed_coordinate(take(4));
            c.species=static_cast<std::uint32_t>(take(4));c.carbon=take(8);c.nitrogen=take(8);validate(c);r.commands.push_back(c);
        }
        j.records.push_back(std::move(r));
    }
    need(pos==in.size(),"journal trailing data");validate(j);return j;
}
}
