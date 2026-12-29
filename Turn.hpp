#pragma once
#include "Mimo.hpp"
#include <atomic>
#include <cstring>

// Head direction shared by all speakers, advanced once per audio block.
struct Heading {
    std::atomic<float> yaw{0};    // degrees, positive when the head turns left
    std::atomic<int> angle{0};    // measured set in use
    static constexpr int most=40;
    int before=0,now=0;
    Heading(unsigned rate,unsigned block):glide(1-exp(-double(block)/rate/.03)){}
    void step() noexcept {
        // Ease toward the tracker's 30 Hz updates. Hysteresis stops chatter between two angles.
        smooth+=(std::clamp(yaw.load(),-float(most),float(most))-smooth)*glide;
        before=angle;
        now=fabs(smooth-before)>.6?(int)lround(smooth):before;
        angle=now;
    }
private:
    float smooth=0,glide;
};
// For each measured degree, the change of an engine's early response from straight ahead.
struct Turns {
    void load(Mimo &engine,const char *path,unsigned rate){
        std::ifstream file(path,std::ios::binary);
        uint32_t info[4]{};
        file.read((char*)info,sizeof info);
        if(!file || info[0]!=0x324e5254 || info[1]!=rate || !info[2] || info[2]>rate || info[3]!=Heading::most)
            throw std::runtime_error("head tracking bank header");
        std::vector<__fp16> half(size_t(2*Heading::most+1)*4*info[2]);
        file.read((char*)half.data(),half.size()*2);
        if(!file || file.peek()!=EOF)throw std::runtime_error("head tracking bank length");
        std::vector<float> data(half.begin(),half.end());
        engine.prepare(sets,data.data(),2*Heading::most+1,info[2]);
    }
    void add(Mimo &engine,int before,int now,unsigned back,float *same,float *far) noexcept {
        if(!sets.count)return;
        auto one=[&](int degrees,float from,float to){
            if(degrees)engine.add(sets,degrees+Heading::most,back,from,to,same,far);
        };
        if(before==now)one(now,1,1);
        else {one(before,1,0);one(now,0,1);}
    }
private:
    Mimo::Sets sets;
};

