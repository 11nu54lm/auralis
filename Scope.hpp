#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>

// Single producer and consumer. Publish only signed extrema, never PCM blocks.
struct Extrema {
    float lo[2]={1,1}, hi[2]={-1,-1};
    void add(int ch,float value){
        lo[ch]=std::min(lo[ch],value);
        hi[ch]=std::max(hi[ch],value);
    }
};
struct Scope {
    static constexpr unsigned capacity=4096;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    Extrema queue[capacity],partial;
    std::atomic<unsigned> head{0},tail{0};
    unsigned frames=0,step=64;
    void reset(unsigned rate){ // only while stopped
        head=tail=frames=0;
        partial={};
        step=std::max(1u,rate/800);
    }
    void push(const float* stereo,unsigned n) noexcept {
        for(unsigned i=0;i<n;i++){
            for(int c=0;c<2;c++){
                float v=stereo[2*i+c];
                partial.add(c,std::isfinite(v)?v:0);
            }
            if(++frames==step){
                unsigned h=head.load(std::memory_order_relaxed);
                if(h-tail.load(std::memory_order_acquire)<capacity){
                    queue[h%capacity]=partial;
                    head.store(h+1,std::memory_order_release);
                }
                partial={}; frames=0;
            }
        }
    }
    bool pop(Extrema &v){
        unsigned t=tail.load(std::memory_order_relaxed);
        if(t==head.load(std::memory_order_acquire)) return false;
        v=queue[t%capacity];
        tail.store(t+1,std::memory_order_release);
        return true;
    }
};
