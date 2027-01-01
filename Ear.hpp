#pragma once
#include "Mimo.hpp"
#include <string>
#include <cstdint>

// Precomputed differences relative to Original. Both wall surfaces share
// the same direct-sound correction. No file I/O or allocation during render.
struct EarDeltas {
    static constexpr unsigned views=81, profiles=2;
    Mimo::Sets sets;
    static unsigned index(unsigned profile,int yaw){
        return (profile-1)*views+unsigned(yaw+40);
    }
    struct File {
        std::ifstream f;
        unsigned taps;
        File(const std::string &path,unsigned rate):f(path,std::ios::binary){
            uint32_t h[4]{};
            f.read((char*)h,sizeof h);
            taps=h[2];
            if(!f || h[0]!=0x31524145 || h[1]!=rate || taps!=unsigned(std::lround(rate*.011)) || h[3]!=40)
                throw std::runtime_error("ear profile header");
            f.seekg(0,std::ios::end);
            if(f.tellg()!=std::streamoff(16+profiles*views*4*taps*sizeof(float)))
                throw std::runtime_error("ear profile length");
        }
        void read(float *dst,unsigned start,unsigned count){
            f.seekg(16+start*4*taps*sizeof(float));
            const size_t n=size_t(count)*4*taps;
            f.read((char*)dst,n*sizeof(float));
            if(!f || !std::all_of(dst,dst+n,[](float v){return std::isfinite(v);}))
                throw std::runtime_error("ear profile data");
        }
    };
    void load(Mimo &engine,const std::string &path,unsigned rate){
        File file(path,rate);
        std::vector<float> time(profiles*views*4*file.taps);
        file.read(time.data(),0,profiles*views);
        engine.prepare(sets,time.data(),profiles*views,file.taps);
    }
    void add(Mimo &engine,unsigned profile,int before,int now,float from,float to,float *out) noexcept {
        if(before==now)engine.add(sets,index(profile,now),0,from,to,out,out);
        else {
            if(from)engine.add(sets,index(profile,before),0,from,0,out,out);
            if(to)engine.add(sets,index(profile,now),0,0,to,out,out);
        }
    }
};
