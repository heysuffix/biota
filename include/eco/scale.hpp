#pragma once
#include <eco/chunks.hpp>
#include <eco/ecosystem.hpp>
#include <array>
#include <functional>
#include <map>
#include <vector>

namespace eco::scaling {
struct Cohort {
    std::uint32_t species=0,age_band=0;
    bool female=false;
    fauna::Tile tile;
    std::uint64_t count=0,carbon=0,nitrogen=0,energy=0,age_sum=0;
    std::array<std::array<std::uint64_t,2>,6> alleles{};
    static Cohort aggregate(const std::vector<fauna::Animal>& animals);
    void merge(const Cohort& other);
    Cohort split(std::uint64_t count);
    std::vector<fauna::Animal> materialize()const;
};
struct Freshness {std::uint64_t day=0,target=0;landscape::Totals last_known,upper_bound;};
class Scheduler {
public:
    void add(unsigned id,streaming::Atlas atlas,bool priority=false);
    void set_priority(unsigned id,bool priority);
    std::uint64_t advance(std::uint64_t target,std::uint64_t cell_day_budget,unsigned workers=1);
    Freshness freshness(unsigned id)const;
    const streaming::Atlas& region(unsigned id)const{return regions_.at(id).atlas;}
private:
    struct Region {streaming::Atlas atlas;bool priority;};
    std::map<unsigned,Region> regions_;
    std::uint64_t target_=0;
};
struct Distribution {double mean=0,standard_deviation=0,minimum=0,maximum=0,p05=0,p95=0;};
struct Sensitivity {std::vector<double> baseline,variant,delta;Distribution effects;};
using Factory=std::function<ecosystem::Ecosystem(std::uint64_t,double)>;
using Metric=std::function<double(const ecosystem::Ecosystem&)>;
Sensitivity sensitivity(const Factory&,const Metric&,std::uint64_t seed,unsigned samples,unsigned days,double baseline,double variant,unsigned workers=1);
struct Fit {double parameter=0,rmse=0;};
Fit calibrate(const Factory&,const Metric&,std::uint64_t seed,unsigned samples,unsigned days,const std::vector<double>& candidates,double observation,unsigned workers=1);
}
