#pragma once
#include "Calypso.hpp"
#include <array>
#include <string>

// Steady-state linear part, straight ahead, before level matching and the safety clamp.
// Never touches the audio engine's live FFT history. Reads the same banks it loaded.
struct EffectiveIR {
    using Vec=std::vector<float>;
    using Bank=std::array<Vec,4>;
    Bank path;
    float trim=1;
    unsigned rate;
    static Bank load(const std::string &root,const std::string &name,unsigned hz,float *level=nullptr){
        std::ifstream f(Calypso::file(root,name,hz),std::ios::binary);
        uint32_t info[3]{};
        float gain;
        f.read((char*)info,12);f.read((char*)&gain,4);
        if(!f || info[0]!=0x32495242 || info[1]!=hz || !info[2] || info[2]>4*hz)
            throw std::runtime_error("IR bank header");
        if(level)*level=gain;
        Bank result;
        for(auto &v:result){
            v.resize(info[2]);f.read((char*)v.data(),v.size()*4);
            if(!f)throw std::runtime_error("IR bank truncated");
        }
        return result;
    }
    static void add(Vec &a,const Vec &b,float gain){
        if(a.size()<b.size())a.resize(b.size());
        for(size_t i=0;i<b.size();i++)a[i]+=gain*b[i];
    }
    EffectiveIR(const std::string &root,unsigned hz,const Mapping &m):rate(hz){
        if(!m.on){
            for(int i=0;i<4;i++)path[i]={float(i==0 || i==3)};
            return;
        }
        std::string wall=Mapping::suffix(m.surface);
        path=load(root,"Pair"+wall,hz,&trim);
        auto correct=[&](Bank &bank,const char *name){
            if(m.ear<=0 || m.ear>int(EarDeltas::profiles))return;
            EarDeltas::File file(Calypso::file(root,name,hz),hz);
            Vec time(4*file.taps);
            file.read(time.data(),EarDeltas::index(m.ear,0),1);
            for(int p=0;p<4;p++){
                if(bank[p].size()<file.taps)throw std::runtime_error("ear correction too long");
                for(unsigned j=0;j<file.taps;j++)bank[p][j]+=time[p*file.taps+j];
            }
        };
        correct(path,"EarPair");
        if(m.center>0){ // (L+R)/2 moves from the pair to the front speaker
            auto front=load(root,"Center"+wall,hz);
            correct(front,"EarCenter");
            for(int e=0;e<2;e++){
                Vec change;
                for(int s=0;s<2;s++){
                    add(change,front[2*s+e],m.center/2);
                    add(change,path[2*s+e],-m.center/2);
                }
                for(int s=0;s<2;s++)add(path[2*s+e],change,1);
            }
        }
        if(m.room>0){
            auto room=load(root,"Room"+wall,hz);
            for(int p=0;p<4;p++)add(path[p],room[p],m.room);
        }
        if(m.placement==2){
            auto sub=load(root,"Sub",hz);
            for(int p=0;p<4;p++)add(path[p],sub[p],1);
        }
        filter(path,load(root,"EQ"+std::to_string(m.tone()),hz)[0]);
    }
    // Convolve all paths with one filter.
    static void filter(Bank &paths,const Vec &h){
        size_t longest=0;
        for(auto &p:paths)longest=std::max(longest,p.size());
        const size_t length=longest+h.size()-1;
        unsigned log=0;
        while((size_t(1)<<log)<length)++log;
        const size_t n=size_t(1)<<log;
        auto plan=vDSP_create_fftsetup(log,kFFTRadix2);
        if(!plan)throw std::runtime_error("IR FFT plan");
        Vec hr(h),hi(n);
        hr.resize(n);
        DSPSplitComplex k{hr.data(),hi.data()};
        vDSP_fft_zip(plan,&k,1,log,FFT_FORWARD);
        // Two real paths per transform, one in the imaginary part. The filter is real.
        for(int p=0;p<4;p+=2){
            Vec a(paths[p]),b(paths[p+1]);
            a.resize(n);b.resize(n);
            DSPSplitComplex x{a.data(),b.data()};
            vDSP_fft_zip(plan,&x,1,log,FFT_FORWARD);
            vDSP_zvmul(&x,1,&k,1,&x,1,n,1);
            vDSP_fft_zip(plan,&x,1,log,FFT_INVERSE);
            for(auto *v:{&a,&b}){for(auto &s:*v)s/=n;v->resize(length);}
            paths[p]=std::move(a);paths[p+1]=std::move(b);
        }
        vDSP_destroy_fftsetup(plan);
    }
};
