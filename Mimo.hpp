#pragma once
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <fstream>
#include <stdexcept>

// Uniform partitioned overlap-add. One input FFT per channel, one inverse per ear.
// Complex transforms keep DC/Nyquist independent. All storage allocated before I/O.
class Mimo {
    using Vec=std::vector<float>;
    struct Spectrum {
        Vec re,im;
        explicit Spectrum(unsigned n):re(n),im(n){}
        DSPSplitComplex split(){return {re.data(),im.data()};}
        void clear(){
            std::fill(re.begin(),re.end(),0);
            std::fill(im.begin(),im.end(),0);
        }
    };
    unsigned B,N,logN,P=0,H=0,head=0; // H keeps two blocks beyond the filter length
    std::vector<Spectrum> filters,history;
    Spectrum sum;
    Vec tail,tailFar;
    FFTSetup fft=nullptr;
    void transform(Spectrum &z,FFTDirection dir){
        auto data=z.split();
        vDSP_fft_zip(fft,&data,1,logN,dir);
    }
public:
    float trim=1;
    Mimo(const Mimo&)=delete;
    Mimo& operator=(const Mimo&)=delete;
    Mimo(const char *path,unsigned rate,unsigned block):
        B(block),N(2*B),logN(0),sum(N),tail(N),tailFar(N){
        if(B<32 || B>4096 || (B&(B-1))) throw std::runtime_error("unsupported block");
        while((1u<<logN)<N) ++logN;
        std::ifstream file(path,std::ios::binary);
        uint32_t hdr[3]{};
        file.read((char*)hdr,sizeof hdr);
        file.read((char*)&trim,4);
        auto taps=hdr[2];
        if(!file || hdr[0]!=0x32495242 || hdr[1]!=rate || !taps || taps>rate*4 ||
           !(trim>0 && trim<1000)) throw std::runtime_error("invalid BRIR or sample rate");
        Vec data(4*taps);
        file.read((char*)data.data(),data.size()*4);
        if(!file || file.peek()!=EOF) throw std::runtime_error("BRIR length");
        for(float v:data) if(!std::isfinite(v)) throw std::runtime_error("BRIR value");
        P=(taps+B-1)/B;H=P+2;
        filters.assign(4*P,Spectrum(N));
        history.assign(2*H,Spectrum(N));
        fft=vDSP_create_fftsetup(logN,kFFTRadix2);
        if(!fft) throw std::runtime_error("FFT setup");
        for(unsigned pathIndex=0;pathIndex<4;pathIndex++)
            for(unsigned p=0;p<P;p++){
                auto &z=filters[pathIndex*P+p];
                std::copy_n(data.data()+pathIndex*taps+p*B,std::min(B,taps-p*B),z.re.data());
                transform(z,FFT_FORWARD);
            }
    }
    ~Mimo(){if(fft) vDSP_destroy_fftsetup(fft);}
    // Keep input history current without producing output.
    void feed(const float *in) noexcept {
        for(unsigned src=0;src<2;src++){
            auto &z=history[src*H+head];
            z.clear();
            for(unsigned j=0;j<B;j++) z.re[j]=in[2*j+src];
            transform(z,FFT_FORWARD);
        }
        head=(head+1)%H;
    }
    // Output for the block fed `back` blocks ago (0 is the newest, up to 2).
    // A null out only rebuilds the overlap that the following block needs.
    // With far, opposite-side paths (LR, RL) go there instead of being mixed into out.
    void output(unsigned back,float *out,float *far=nullptr,bool split=false) noexcept {
        split|=far!=nullptr;
        for(unsigned part=0;part<(split?2u:1u);part++)for(unsigned ear=0;ear<2;ear++){
            float *dest=part?far:out;
            Vec &rest=part?tailFar:tail;
            sum.clear();
            auto acc=sum.split();
            for(unsigned src=0;src<2;src++){
                if(split && (src!=ear)!=(part==1))continue;
                unsigned slot=(head+H-1-back)%H;
                for(unsigned p=0;p<P;p++){
                    auto x=history[src*H+slot].split();
                    auto h=filters[(2*src+ear)*P+p].split();
                    vDSP_zvma(&x,1,&h,1,&acc,1,&acc,1,N);
                    slot=slot?slot-1:H-1;
                }
            }
            transform(sum,FFT_INVERSE);
            for(unsigned j=0;j<B;j++){
                if(dest)dest[2*j+ear]=sum.re[j]/N+rest[2*j+ear];
                rest[2*j+ear]=sum.re[B+j]/N;
            }
        }
    }
    void render(const float *in,float *out) noexcept {feed(in);output(0,out);}
    // Feed always, convolve only while audible. Resuming is sample exact.
    void render(const float *in,float *out,bool active) noexcept {
        feed(in);
        if(active){
            if(!running)output(1,nullptr);
            output(0,out);
        }else if(running)std::fill_n(out,2*B,0.f);
        running=active;
    }
    bool running=false;

    // Short alternative filter sets that share this engine's input history.
    struct Sets {
        unsigned count=0,parts=0;
        Vec re,im; // [set][path][part][bin]
    };
    void prepare(Sets &s,const float *data,unsigned count,unsigned taps){
        s.count=count;s.parts=(taps+B-1)/B;
        if(s.parts>P)throw std::runtime_error("turn length");
        s.re.assign(size_t(count)*4*s.parts*N,0);s.im=s.re;
        for(size_t i=0;i<size_t(count)*4;i++)for(unsigned p=0;p<s.parts;p++){
            size_t at=(i*s.parts+p)*N;
            std::copy_n(data+i*taps+p*B,std::min(B,taps-p*B),s.re.data()+at);
            DSPSplitComplex z{s.re.data()+at,s.im.data()+at};
            vDSP_fft_zip(fft,&z,1,logN,FFT_FORWARD);
        }
    }
    // Add one set's contribution to the block fed `back` blocks ago, with a linear
    // gain ramp. Stateless: the previous block is included by a half-frame rotation,
    // which is a sign flip on odd bins, so sets can change on any block.
    void add(const Sets &s,unsigned set,unsigned back,float from,float to,float *same,float *far) noexcept {
        for(unsigned src=0;src<2;src++)for(unsigned ear=0;ear<2;ear++){
            sum.clear();
            auto acc=sum.split();
            for(unsigned older=0;older<2;older++){
                unsigned slot=(head+2*H-1-back-older)%H;
                if(older)flip();
                for(unsigned p=0;p<s.parts;p++){
                    size_t at=((size_t(set)*4+2*src+ear)*s.parts+p)*N;
                    auto x=history[src*H+slot].split();
                    DSPSplitComplex h{const_cast<float*>(s.re.data())+at,const_cast<float*>(s.im.data())+at};
                    vDSP_zvma(&x,1,&h,1,&acc,1,&acc,1,N);
                    slot=slot?slot-1:H-1;
                }
                if(older)flip();
            }
            transform(sum,FFT_INVERSE);
            float *out=src==ear?same:far;
            for(unsigned j=0;j<B;j++)out[2*j+ear]+=sum.re[j]/N*(from+(to-from)*float(j+1)/B);
        }
    }
private:
    void flip() noexcept {for(unsigned k=1;k<N;k+=2){sum.re[k]=-sum.re[k];sum.im[k]=-sum.im[k];}}
};
