// Offline regression harness for synthetic input only.
#include "Mimo.hpp"
#include <cstdio>
int main(int argc,char** argv){
    if(argc!=4) return 2;
    unsigned b=std::stoul(argv[3]);
    Mimo conv(argv[1],std::stoul(argv[2]),b);
    std::vector<float> x(2*b),y(2*b);
    while(fread(x.data(),4,x.size(),stdin)==x.size()){
        conv.render(x.data(),y.data());
        if(fwrite(y.data(),4,y.size(),stdout)!=y.size()) return 1;
    }
}
