#pragma once
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// Ear fit and Front cue filters from ear.py, applied to the front speaker's mono input.
struct Ear {
    static constexpr int fits=41,cues=11,neutral=20*cues;
    static int index(float fit,float cue){ // -20..20 %, 0..100 %
        return std::clamp((int)lroundf(fit)+20,0,fits-1)*cues+std::clamp((int)lroundf(cue/10),0,cues-1);
    }
    std::atomic<int> choice{neutral};
    unsigned taps=0;
    std::vector<float> bank;
    void load(const char *path,unsigned rate,unsigned block=0){
        std::ifstream f(path,std::ios::binary);
        uint32_t info[4]{};
        f.read((char*)info,sizeof info);
        if(!f || info[0]!=0x31524145 || info[1]!=rate || !info[2] || info[2]>rate || info[3]!=fits*cues)
            throw std::runtime_error("ear bank header");
        taps=info[2];
        bank.resize(size_t(taps)*fits*cues);
        f.read((char*)bank.data(),bank.size()*4);
        if(!f || f.peek()!=EOF)throw std::runtime_error("ear bank length");
        B=block;past.assign(taps-1+B,0);fresh.assign(B,0);old.assign(B,0);
    }
    // x is interleaved with equal channels. A new choice fades in over one block.
    void process(float *x) noexcept {
        memmove(past.data(),past.data()+B,(taps-1)*sizeof(float));
        for(unsigned i=0;i<B;i++)past[taps-1+i]=x[2*i];
        int want=std::clamp(choice.load(),0,fits*cues-1);
        run(want,fresh.data());
        if(want!=used){
            run(used,old.data());
            for(unsigned i=0;i<B;i++)fresh[i]=old[i]+(fresh[i]-old[i])*float(i+1)/B;
            used=want;
        }
        for(unsigned i=0;i<B;i++)x[2*i]=x[2*i+1]=fresh[i];
    }
    std::vector<float> applied(const std::vector<float> &in,int which) const {
        std::vector<float> pad(in.size()+2*(taps-1)),out(in.size()+taps-1);
        std::copy(in.begin(),in.end(),pad.begin()+taps-1);
        vDSP_conv(pad.data(),1,bank.data()+size_t(which+1)*taps-1,-1,out.data(),1,out.size(),taps);
        return out;
    }
private:
    unsigned B=0;
    int used=neutral;
    std::vector<float> past,fresh,old;
    void run(int which,float *out) noexcept {
        vDSP_conv(past.data(),1,bank.data()+size_t(which+1)*taps-1,-1,out,1,B,taps);
    }
};
