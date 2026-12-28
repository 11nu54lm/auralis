#pragma once
#include <array>
#include <random>
struct Tint {
    double r,g,b;
    Tint operator+(Tint c)const{return {r+c.r,g+c.g,b+c.b};}
    Tint operator*(double k)const{return {r*k,g*k,b*k};}
    double distance(Tint c)const{return hypot(hypot(r-c.r,g-c.g),b-c.b);}
};
constexpr int tints=5;
using Palette=std::array<Tint,tints>;
static Palette fallback={Tint{.80,.20,.52},Tint{.33,.32,.80},Tint{.62,.36,.86},Tint{.16,.55,.72},Tint{.93,.50,.56}};
static Palette colorsOf(NSImage *image){
    if(!image)return fallback;
    CGImageRef source=[image CGImageForProposedRect:nullptr context:nil hints:nil];
    if(!source)return fallback;
    constexpr int n=48;
    uint8_t px[n*n*4]{};
    auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto ctx=CGBitmapContextCreate(px,n,n,8,n*4,space,kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(space);
    if(!ctx)return fallback;
    CGContextDrawImage(ctx,CGRectMake(0,0,n,n),source);
    CGContextRelease(ctx);
    struct Bin {int count=0;Tint sum{};double score=0;};
    Bin bins[512]{};
    for(int i=0;i<n*n;i++){
        auto p=px+4*i;
        if(p[3]<180)continue;
        auto &bin=bins[(p[0]>>5)*64+(p[1]>>5)*8+(p[2]>>5)];
        bin.sum=bin.sum+Tint{p[0]/255.,p[1]/255.,p[2]/255.};
        ++bin.count;
    }
    Palette palette{};
    for(auto &bin:bins)if(bin.count){
        Tint c=bin.sum*(1./bin.count);
        double hi=std::max({c.r,c.g,c.b}),lo=std::min({c.r,c.g,c.b});
        bin.score=sqrt(bin.count)*(.11+hi-lo)*(.25+hi);
        // Lift very dark covers while keeping neutral covers neutral.
        // Averaging washes colors out, so widen chroma in proportion to what is there.
        double gray=(c.r+c.g+c.b)/3;
        auto wide=[&](double v){return std::max(0.,gray+(v-gray)*1.7);};
        c={wide(c.r),wide(c.g),wide(c.b)};
        hi=std::max({c.r,c.g,c.b});
        bin.sum=c*(1./std::max(.48,hi));
    }
    for(int j=0;j<tints;j++){
        auto &color=palette[j];
        auto best=std::max_element(bins,bins+512,[](auto &a,auto &b){return a.score<b.score;});
        if(best->score<1e-6){ // fewer distinct colors than slots
            if(!j)return fallback;
            color=palette[0]*(1-.17*j);
            continue;
        }
        color=best->sum;
        for(auto &bin:bins)bin.score*=std::min(1.,bin.sum.distance(color)*1.4);
    }
    return palette;
}
static NSBitmapImageRep *bitmap(int w,int h){
    return [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:w pixelsHigh:h bitsPerSample:8
         samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:w*4 bitsPerPixel:32];
}
// The page is portrait. The glow field is tiny and upsampled; the grain is one texel per Retina pixel.
constexpr int pageW=430,pageH=932;
struct Ambience {
    static constexpr int fw=86,fh=186;
    NSBitmapImageRep *__strong field=bitmap(fw,fh), *__strong grain=bitmap(pageW*2,pageH*2);
    Palette from=fallback,to=fallback;
    double changed=-5,last=-5;
    Ambience(){
        // One immutable monochrome grain texture. Motion is confined to the glows.
        std::mt19937 rng(582);
        std::normal_distribution<double> noise(0,1);
        for(int y=0;y<pageH*2;y++){
            auto p=grain.bitmapData+y*grain.bytesPerRow;
            for(int x=0;x<pageW*2;x++,p+=4){
                double v=noise(rng);
                int a=(int)std::min(120.,fabs(v)*(v<0?24:15));
                p[0]=p[1]=p[2]=v>0?a:0;p[3]=a;
            }
        }
    }
    Palette current(double now){
        double k=std::clamp((now-changed)/1.6,0.,1.);
        k=k*k*(3-2*k);
        Palette p;
        for(int j=0;j<tints;j++)p[j]=from[j]*(1-k)+to[j]*k;
        return p;
    }
    void set(NSImage *image,double now){
        from=current(now);to=colorsOf(image);changed=now;last=-5;
    }
    bool update(double now,bool reduce){
        if(last>0 && (reduce || now-last<1./20))return false;
        last=now;
        double t=reduce?0:now*.32;
        auto p=reduce?to:current(now);
        const double xs[]={.42+.30*sin(t*.61),.92+.22*cos(t*.53),.10+.24*sin(t*.47+1),.80+.26*sin(t*.58+4),.38+.34*cos(t*.43+2)};
        const double ys[]={.20+.11*cos(t*.52),.44+.16*sin(t*.66),.52+.17*cos(t*.57+3),.86+.13*sin(t*.49+1),.60+.15*sin(t*.63+5)};
        const Tint shade{.10,.08,.15};
        for(int y=0;y<fh;y++){
            auto d=field.bitmapData+y*field.bytesPerRow;
            double v=y/(fh-1.);
            // White text sits on this field, so compress luminance, more strongly below the cover.
            double k=std::clamp((v-.25)/.4,0.,1.);
            double cap=.40-.23*k*k*(3-2*k);
            for(int x=0;x<fw;x++,d+=4){
                double u=x/(fw-1.);
                double uu=u+.09*sin(v*7+t*.9)+.04*sin(v*15-t*.7);
                double vv=v+.05*sin(u*5-t*.8);
                double dark=.22+.75*k*exp(-7*pow(uu-.22-.2*sin(t*.37),2)-9*pow(vv-.80,2));
                double sum=dark*.35;
                Tint c=shade*sum;
                for(int j=0;j<tints;j++){
                    double dx=uu-xs[j],dy=(vv-ys[j])*1.5;
                    double w=exp(-(dx*dx+dy*dy)*10)+.002;
                    c=c+p[j]*w;sum+=w;
                }
                c=c*(1/sum);
                double lum=.2126*c.r*c.r+.7152*c.g*c.g+.0722*c.b*c.b;
                double q=255*sqrt(cap/(lum+cap));
                d[0]=c.r*q;d[1]=c.g*q;d[2]=c.b*q;d[3]=255;
            }
        }
        return true;
    }
    void draw(NSRect bounds){
        [NSGraphicsContext saveGraphicsState];
        NSGraphicsContext.currentContext.imageInterpolation=NSImageInterpolationHigh;
        [field drawInRect:bounds fromRect:NSZeroRect operation:NSCompositingOperationCopy fraction:1 respectFlipped:YES hints:nil];
        NSGraphicsContext.currentContext.imageInterpolation=NSImageInterpolationNone;
        for(double x=0;x<bounds.size.width;x+=pageW) // tiled, stretching would coarsen the grain
            [grain drawInRect:NSMakeRect(x,0,pageW,pageH) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1 respectFlipped:YES hints:nil];
        [NSGraphicsContext restoreGraphicsState];
    }
};
// Cover, aspect-filled into a square, with its shadow baked in. Built once per song.
constexpr double coverSide=287,coverMargin=40;
static NSBitmapImageRep *coverCard(NSImage *cover){
    constexpr double full=coverSide+2*coverMargin;
    auto rep=bitmap(full*2,full*2);
    [NSGraphicsContext saveGraphicsState];
    auto g=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    NSGraphicsContext.currentContext=g;
    g.imageInterpolation=NSImageInterpolationHigh;
    CGContextScaleCTM(g.CGContext,2,2);
    NSRect box=NSMakeRect(coverMargin,coverMargin,coverSide,coverSide);
    [NSGraphicsContext saveGraphicsState];
    NSShadow *shadow=[NSShadow new];
    shadow.shadowColor=[NSColor colorWithWhite:0 alpha:.42];
    shadow.shadowBlurRadius=44;shadow.shadowOffset=NSMakeSize(0,-14);
    [shadow set];
    [[NSColor colorWithSRGBRed:.13 green:.10 blue:.20 alpha:1] setFill];NSRectFill(box);
    [NSGraphicsContext restoreGraphicsState];
    NSRectClip(box);
    if(cover && cover.size.width>0 && cover.size.height>0){
        double k=std::max(coverSide/cover.size.width,coverSide/cover.size.height);
        double w=cover.size.width*k,h=cover.size.height*k;
        [cover drawInRect:NSMakeRect(NSMidX(box)-w/2,NSMidY(box)-h/2,w,h) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
    }else [NSApp.applicationIconImage drawInRect:NSInsetRect(box,72,72) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:.9];
    // Keeps the overlapping title readable on pale covers.
    auto fade=[[NSGradient alloc] initWithStartingColor:[NSColor colorWithWhite:0 alpha:.50] endingColor:[NSColor colorWithWhite:0 alpha:0]];
    [fade drawInRect:NSMakeRect(coverMargin,coverMargin,coverSide,110) angle:90];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}
