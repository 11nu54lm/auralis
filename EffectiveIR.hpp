#pragma once
#include "Focus.hpp"
#include "Ear.hpp"
#include <array>
#include <string>

// Steady-state linear part before the safety clamp. Never touch the audio
// engine's live FFT history. Read the same rate-specific banks it loaded.
struct EffectiveIR {
    using Vec=std::vector<float>;
    std::array<Vec,4> path;
    float trim=1;
    unsigned rate;
    EffectiveIR(const std::string &root,unsigned hz,int mode,float shift=0,float middle=0,int voicing=Ear::neutral):rate(hz){
        if(mode==0){
            for(int i=0;i<4;i++)path[i]={float(i==0 || i==3)};
            return;
        }
        auto load=[&](const char *name){
            std::ifstream f(root+"/"+name+"-"+std::to_string(hz)+".fir",std::ios::binary);
            uint32_t info[3]{};
            float level;
            f.read((char*)info,12); f.read((char*)&level,4);
            if(!f || info[0]!=0x32495242 || info[1]!=hz || !info[2] || info[2]>4*hz)
                throw std::runtime_error("IR bank header");
            if(std::string(name)=="8030A")trim=level;
            std::array<Vec,4> result;
            for(auto &v:result){
                v.resize(info[2]); f.read((char*)v.data(),v.size()*4);
                if(!f)throw std::runtime_error("IR bank truncated");
            }
            return result;
        };
        path=load("8030A");
        if(mode==6){
            float h[Focus::taps];
            Focus::kernel(shift,hz,h);
            path=load("Focus");
            for(int p=0;p<4;p++){
                Vec v(path[p].size()+Focus::taps);
                bool far=p==1 || p==2;
                for(size_t i=0;i<path[p].size();i++){
                    if(!far)v[i+Focus::lead]=path[p][i];
                    else for(unsigned k=0;k<Focus::taps;k++)v[i+k]+=h[k]*path[p][i];
                }
                path[p]=std::move(v);
            }
            if(middle>0){ // (L+R)/2 moves from the pair to the front speaker
                auto front=load("Center");
                if(voicing!=Ear::neutral){
                    Ear ear;
                    ear.load((root+"/Ear-"+std::to_string(hz)+".fir").c_str(),hz);
                    for(auto &p:front)p=ear.applied(p,voicing);
                }
                size_t size=std::max(path[0].size(),front[0].size());
                for(auto &p:path)p.resize(size);
                for(int e=0;e<2;e++)for(size_t i=0;i<size;i++){
                    float real=i<front[e].size()?front[e][i]+front[2+e][i]:0;
                    float change=middle/2*(real-path[e][i]-path[2+e][i]);
                    path[e][i]+=change;path[2+e][i]+=change;
                }
            }
            return;
        }
        if(mode==4 || mode==5)path=load(mode==4?"Space":"Depth");
        if(mode!=2 && mode!=3)return;
        auto hp=load(mode==2?"XM6":"Warm");
        unsigned length=path[0].size()+hp[0].size()-1;
        unsigned log=0;
        while((1u<<log)<length)++log;
        unsigned n=1u<<log;
        Vec a(n),b(n),c(n),d(n),e(n),g(n);
        auto plan=vDSP_create_fftsetup(log,kFFTRadix2);
        if(!plan)throw std::runtime_error("IR FFT plan");
        // XM6 and Warm are diagonal. Sum both contributions for each output
        // so that this still works if the compensation matrix changes.
        for(int src=0;src<2;src++){
            Vec out[2]={Vec(length),Vec(length)};
            for(int ear=0;ear<2;ear++)for(int mid=0;mid<2;mid++){
                auto &kernel=hp[mid*2+ear];
                if(std::all_of(kernel.begin(),kernel.end(),[](float x){return x==0;}))continue;
                a=path[src*2+mid];a.resize(n);c=kernel;c.resize(n);
                std::fill(b.begin(),b.end(),0);std::fill(d.begin(),d.end(),0);
                DSPSplitComplex x{a.data(),b.data()},h{c.data(),d.data()},y{e.data(),g.data()};
                vDSP_fft_zip(plan,&x,1,log,FFT_FORWARD);
                vDSP_fft_zip(plan,&h,1,log,FFT_FORWARD);
                vDSP_zvmul(&x,1,&h,1,&y,1,n,1);
                vDSP_fft_zip(plan,&y,1,log,FFT_INVERSE);
                for(unsigned i=0;i<length;i++)out[ear][i]+=e[i]/n;
            }
            for(int ear=0;ear<2;ear++)path[2*src+ear]=std::move(out[ear]);
        }
        vDSP_destroy_fftsetup(plan);
    }
    // The added room at straight ahead. gain 1 is the bank level.
    void furnish(const std::string &root,float gain){
        std::ifstream f(root+"/Room-"+std::to_string(rate)+".fir",std::ios::binary);
        uint32_t info[4]{};
        f.read((char*)info,16);
        if(!f || info[0]!=0x32495242 || info[1]!=rate || !info[2] || info[2]>4*rate)
            throw std::runtime_error("room bank header");
        Vec v(info[2]);
        for(auto &p:path){
            f.read((char*)v.data(),v.size()*4);
            if(!f)throw std::runtime_error("room bank truncated");
            if(p.size()<v.size())p.resize(v.size());
            for(size_t i=0;i<v.size();i++)p[i]+=gain*v[i];
        }
    }
};
