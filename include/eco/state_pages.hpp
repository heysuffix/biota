#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace eco::streaming {

enum class StatePageKind : unsigned { global, fauna, aquatic, pathogen };
struct StatePageKey {
    StatePageKind kind=StatePageKind::global;
    std::int64_t x=0,y=0;
    friend bool operator<(StatePageKey a,StatePageKey b) noexcept;
    friend bool operator==(StatePageKey a,StatePageKey b) noexcept;
};
struct StateFragment { std::uint64_t offset=0; std::string bytes; };

// Immutable, selectively readable pages of a canonical ECO-SYSTEM checkpoint.
// Fauna and pathogen keys are 16-cell chunk coordinates; aquatic x is body ID/256.
// Opening validates the index; reading validates the selected pages. Restoring
// reconstructs the original bytes, which still require Ecosystem::load validation.
class StatePages {
public:
    static StatePages write(const std::filesystem::path& directory,const std::string& checkpoint);
    static StatePages open(const std::filesystem::path& directory);
    std::vector<StatePageKey> keys() const;
    std::vector<StateFragment> read(StatePageKey key) const;
    std::string restore() const;
    StatePageKey page_key(std::size_t index) const{return pages_.at(index).key;}
    std::vector<StateFragment> read_page(std::size_t index) const;
    std::size_t page_count() const noexcept{return pages_.size();}
private:
    StatePages()=default;
    struct Page {StatePageKey key;std::uint64_t size=0,hash=0;};
    std::filesystem::path directory_;
    std::uint64_t size_=0,hash_=0;
    std::vector<Page> pages_;
    std::string manifest() const;
};
}
