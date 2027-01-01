#pragma once
#include <cmath>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// One filter bank file: four paths LL LR RL RR for one sample rate, see filters/common.py.
struct FilterBank {
    unsigned taps=0;
    float trim=1;             // playback gain, not applied to the samples
    std::vector<float> data;  // [path][tap]
    FilterBank(const std::string &path,unsigned rate){
        std::ifstream file(path,std::ios::binary);
        uint32_t info[3]{};
        file.read((char*)info,sizeof info);
        file.read((char*)&trim,4);
        taps=info[2];
        if(!file || info[0]!=0x32495242 || info[1]!=rate || !taps || taps>rate*4 ||
           !(trim>0 && trim<1000)) throw std::runtime_error("invalid BRIR or sample rate");
        data.resize(size_t(4)*taps);
        file.read((char*)data.data(),data.size()*4);
        if(!file || file.peek()!=EOF) throw std::runtime_error("BRIR length");
        for(float v:data) if(!std::isfinite(v)) throw std::runtime_error("BRIR value");
    }
};
