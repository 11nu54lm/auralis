#pragma once
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <vector>
#include <map>
// Full screen view: cover, song, ribbons and grain. Three layouts take turns.
// The page is 932 units high like the player's, and as wide as the screen allows.
// Metal draws the background and the ribbons, Core Animation the cover and the letters.
constexpr double moveTime=1.7,goneTime=.75;
constexpr double textOrder[4]={0,.45,.7,.9}; // title, artist, album, output device
enum Effect {scrambled,traced,effects};
// Typefaces for the visualizer: part of macOS, or in fonts/, which Info.plist makes available to the app.
// The order is stored in the preferences: add new ones at the end.
struct Type {
    const char *label,*name; // no name: the system font
    double weight,width;     // of the system font
    bool round;
    const char *japanese;    // of a matching weight, null for the one macOS picks
};
static const Type fonts[]={
    {"Futura Condensed",nullptr,0,0,false,nullptr}, // the player's own, face()
    {"DIN Condensed","DINCondensed-Bold",0,0,false,"HiraginoSans-W7"},
    {"Avenir Next Condensed","AvenirNextCondensed-DemiBold",0,0,false,"HiraginoSans-W6"},
    {"SF Compressed",nullptr,.4,-.4,false,"HiraginoSans-W7"},
    {"SF Expanded",nullptr,.4,.2,false,"HiraginoSans-W7"},
    {"SF Rounded",nullptr,.3,0,true,"HiraMaruProN-W4"},
    {"Didot","Didot",0,0,false,"HiraMinProN-W6"},
    {"Bodoni 72","BodoniSvtyTwoITCTT-Bold",0,0,false,"HiraMinProN-W6"},
    {"Cormorant Garamond","CormorantGaramond-SemiBold",0,0,false,"ShipporiMincho-SemiBold"},
    {"Instrument Serif Italic","InstrumentSerif-Italic",0,0,false,"ShipporiMincho-SemiBold"},
    {"DM Serif Display","DMSerifDisplay-Regular",0,0,false,"KaiseiDecol-Bold"},
    {"Italiana","Italiana-Regular",0,0,false,"ShipporiMincho-SemiBold"},
    {"Great Vibes","GreatVibes-Regular",0,0,false,"YujiSyuku-Regular"},
    {"Caveat","CaveatRoman-Bold",0,0,false,"KleeOne-SemiBold"},
};
constexpr int fontCount=sizeof(fonts)/sizeof(Type);
static NSFont *typeface(int i,double size){
    if(i<=0 || i>=fontCount)return face(size);
    auto &t=fonts[i];
    NSFont *f=t.name?[NSFont fontWithName:@(t.name) size:size]:[NSFont systemFontOfSize:size weight:t.weight width:t.width];
    if(t.round)f=[NSFont fontWithDescriptor:[f.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignRounded]?:f.fontDescriptor size:size];
    if(!f)return face(size);
    NSFontDescriptor *kanji=[NSFontDescriptor fontDescriptorWithName:@(t.japanese) size:size];
    return [NSFont fontWithDescriptor:[f.fontDescriptor fontDescriptorByAddingAttributes:@{NSFontCascadeListAttribute:@[kanji]}] size:size]?:f;
}
struct Choices { // chosen in the settings panel
    int layouts=7;       // one bit each
    double hold=45;      // seconds per layout
    int effect=-1;       // -1 for a random one
    bool scroll=true;    // long titles move, else they wrap
    bool device=false;   // name of the output device
    int font=0;          // index into fonts
    bool beat=false;     // the title grows and glows with the kick
    void load(){
        NSDictionary *d=[NSUserDefaults.standardUserDefaults dictionaryForKey:@"visualizer"];
        if(!d)return;
        layouts=[d[@"layouts"] intValue]&7;if(!layouts)layouts=7;
        hold=std::clamp([d[@"hold"] doubleValue],15.,120.);
        effect=std::clamp([d[@"effect"] intValue],-1,effects-1);
        scroll=[d[@"scroll"] boolValue];device=[d[@"device"] boolValue];
        font=std::clamp([d[@"font"] intValue],0,fontCount-1);beat=[d[@"beat"] boolValue];
    }
    void save(){
        [NSUserDefaults.standardUserDefaults setObject:@{@"layouts":@(layouts),@"hold":@(hold),@"effect":@(effect),
            @"scroll":@(scroll),@"device":@(device),@"font":@(font),@"beat":@(beat)} forKey:@"visualizer"];
    }
};
static Choices style;
static NSFont *lettering(double size){return typeface(style.font,size);}
static double span(NSString *str,double size){return widthOf(str,size,lettering);}
// How far a long line has moved after t seconds: rest at the start, one round, rest again.
static double slide(double t,double round,double speed){
    constexpr double rest=2;
    return std::max(0.,fmod(std::max(0.,t),rest+round/speed)-rest)*speed;
}

struct Feed { // what the player hands over each frame
    double now,kick,air,level,phase;
    Palette color;
    const double (*envelope)[48];
    const double *pulse;
    NSImage *cover;
    NSArray<NSString*> *words; // title, artist, album, output device or empty
    BOOL reduced,playing;
};
struct Shot { // everything that travels between two layouts, plain numbers so it can be blended
    double S,line,oy,amp,ox;       // ribbon scale, line weight, middle, height, where beats start
    double x,y,side;               // cover
    double front;                  // share of the second ribbon that passes over the letters
    double calm,rise,from,over;    // luminance limit: constant part, and a ramp down the page
    double dx,dy,dw,dh;            // dark area behind the text
};
constexpr int layouts=3;
static Shot shotAt(int i,double W){
    if(i==0)return {1.7,1.5,392,330,W/2+71, W/2-214,118,570, 0, 0,1,.3,.45, .5,.92,.30,.30};
    if(i==1)return {2.0,1.6,372,330,W-466, W-pageH,0,pageH, 0, 0,1,.35,.45, .12,.92,.32,.30};
    return {2.7,1.8,500,400,W/2, 84,76,204, 1, .55,0,.35,.45, .2,.15,.35,.35};
}
static Shot blend(Shot a,Shot b,double k){
    constexpr int n=sizeof(Shot)/sizeof(double);
    double x[n],y[n];
    memcpy(x,&a,sizeof a);memcpy(y,&b,sizeof b);
    for(int i=0;i<n;i++)x[i]+=(y[i]-x[i])*k;
    memcpy(&a,x,sizeof a);
    return a;
}
struct Slot {double x,base,size,limit;bool right=false;}; // one text line; size 0 leaves it out
static Slot slotAt(int i,int row,double W){
    if(row==3)return i==2?Slot{W-84,100,28,W*.4,true}:Slot{84,100,28,i?W-pageH-120:W/2-330};
    if(i==0)return row==0?Slot{W/2-356,676,150,712}:row==1?Slot{W/2-356,752,40,712}:Slot{};
    if(i==1)return row==0?Slot{84,712,W>1800?330.:236.,W-846}:row==1?Slot{84,806,40,W-pageH-120}:Slot{84,854,32,W-pageH-120};
    return row==0?Slot{84,0,470,W-168}:row==1?Slot{318,232,44,W-402}:Slot{318,277,34,W-402};
}
static double unit(double v){return std::clamp(v,0.,1.);}
static double glide(double k){k=unit(k);return k<.5?4*k*k*k:1-pow(2-2*k,3)/2;}

static NSString *stageShader=@R"(
#include <metal_stdlib>
using namespace metal;
struct Line {float4 a,b;float W,k,span,ox,oy,amp,phase,air,wide,alpha,step;int c,n;};
struct Dot {float4 at [[position]];float4 color;float d,half_;};
static float2 weave(int i,float u,constant Line &l,const device float *amount){
    float X=float(i)/l.n*l.W,x=(X-l.ox)/l.span+.583,q=1-u;
    float m=sin(x*(15+l.c*6)+l.phase+l.c*2),v=sin(x*(23-l.c*6)-l.phase*.8+1.3*l.c+u*.9);
    float y=q*m*(.35+.65*m*m)*(.7+.3*sin(x*5-l.phase*.6))-u*v*v*v*.9+.10*sin(x*9+u*5+l.phase);
    float s=amount[clamp(i,0,l.n)];
    y=y*s*1.25+.10*l.air*(.3+s)*sin(x*88+u*7-l.phase*3.1);
    return float2(X,l.oy-l.amp*tanh(y))*l.k;
}
vertex Dot ribbon(uint v [[vertex_id]],uint s [[instance_id]],constant Line &l [[buffer(0)]],
                  const device float *amount [[buffer(1)]],constant float2 &size [[buffer(2)]]){
    int i=v/2;float side=v%2?1:-1,u=s*l.step/25;
    float2 p=weave(i,u,l,amount),t=normalize(weave(i+1,u,l,amount)-weave(i-1,u,l,amount));
    float h=l.wide*l.k/2,e=h+1;
    p+=float2(-t.y,t.x)*side*e;
    Dot o;
    o.at=float4(p.x/size.x*2-1,1-p.y/size.y*2,0,1);
    o.color=mix(l.a,l.b,u);o.color.a=l.alpha;o.d=side*e;o.half_=h;
    return o;
}
fragment float4 strand(Dot in [[stage_in]]){
    float a=in.color.a*saturate(in.half_+.5-abs(in.d));
    return float4(in.color.rgb*a,a);
}
vertex float4 whole(uint v [[vertex_id]]){return float4(v==1?3:-1,v==2?3:-1,0,1);}
fragment float4 paper(float4 at [[position]],texture2d<float> field [[texture(0)]],
                      texture2d<float> grain [[texture(1)]],constant float2 &size [[buffer(0)]]){
    constexpr sampler soft(filter::linear,address::clamp_to_edge);
    float2 n=float2(field.get_width(),field.get_height());
    float3 c=field.sample(soft,(at.xy/size*(n-1)+.5)/n).rgb;
    float4 g=grain.read(uint2(at.xy)%uint2(grain.get_width(),grain.get_height())); // one texel per pixel
    return float4(c*(1-g.a)+g.rgb,1);
}
)";
struct Line {float a[4],b[4],W,k,span,ox,oy,amp,phase,air,wide,alpha,step;int c,n;float pad[3];};
static_assert(sizeof(Line)==96);

struct Letter {
    CAShapeLayer *__strong fill=nil,*__strong pen=nil; // the pen is only there for the outline
    CALayer *__strong gate=nil,*__strong picture=nil;  // rising mask; color glyphs have no path
    id __strong path=nil;
    double size=0,advance=0;
    int row=0,n=0,all=1,shown=-1; // shown: 0 nothing, 1 the letter, else a symbol's tick
    bool wide=false;
};
struct Strip { // a line longer than its place, there twice so that it can go round
    CALayer *__strong band=nil;
    CAGradientLayer *__strong fade=nil;
    double round=0,speed=0,edge=0,offset=0; // page units
    int row=0;
};
struct Words {
    CALayer *__strong root=nil;                       // holds the next two
    CALayer *__strong pulse=nil,*__strong rest=nil;   // the title, which can grow with the beat, and the other lines
    CALayer *__strong title=nil;                      // letters of the title, on pulse
    std::vector<CALayer*> glow;                       // behind them, only its opacity changes
    CGPoint pivot={};                                 // start of the title, stays in place as it grows
    std::vector<Letter> letters;
    std::vector<Strip> strips;
    int effect=scrambled;
    bool settled=false;
};
struct Sign {id __strong path;double advance;};

@interface Stage : NSView {
    id<MTLDevice> device;
    id<MTLCommandQueue> commands;
    id<MTLRenderPipelineState> paper,thread;
    id<MTLTexture> field,grain;
    CAMetalLayer *behind,*over;
    CALayer *shade,*cover;
    CAGradientLayer *foot;
    NSImage *shownCover;
    Words now,old;
    NSArray<NSString*> *words;
    std::map<int,std::vector<Sign>> signs;
    std::vector<float> amount;
    std::vector<uint8_t> pixels;
    int from,at;
    double began,finish,lastField,U,W;
    BOOL moving,quiet; // quiet: Reduce Motion
}
@property(readonly) double gpu; // seconds the last frame took to draw
@property(nonatomic,readonly) int frames;
@property(nonatomic,readonly) double busy; // seconds the last frame took to prepare
-(void)restyle; // shows the text again after a change in the settings
-(void)frame:(const Feed&)feed;
-(void)test:(const Feed&)feed from:(int)a to:(int)b at:(double)seconds;
-(NSBitmapImageRep*)picture:(const Feed&)feed scale:(double)scale;
@end
@implementation Stage
-(instancetype)initWithFrame:(NSRect)frame{
    if((self=[super initWithFrame:frame])){
        from=at=0;began=-1;lastField=-5;
        device=MTLCreateSystemDefaultDevice();
        NSError *error=nil;
        id<MTLLibrary> library=[device newLibraryWithSource:stageShader options:nil error:&error];
        if(!library){NSLog(@"Full screen view: %@",error?:@"no Metal device");return nil;}
        commands=[device newCommandQueue];
        auto pipeline=[&](NSString *v,NSString *f,BOOL blended){
            auto d=[MTLRenderPipelineDescriptor new];
            d.vertexFunction=[library newFunctionWithName:v];d.fragmentFunction=[library newFunctionWithName:f];
            auto c=d.colorAttachments[0];
            c.pixelFormat=MTLPixelFormatBGRA8Unorm;c.blendingEnabled=blended;
            c.sourceRGBBlendFactor=c.sourceAlphaBlendFactor=MTLBlendFactorOne;
            c.destinationRGBBlendFactor=c.destinationAlphaBlendFactor=MTLBlendFactorOneMinusSourceAlpha;
            NSError *e=nil;
            id<MTLRenderPipelineState> p=[device newRenderPipelineStateWithDescriptor:d error:&e];
            if(!p)NSLog(@"Full screen view: %@",e);
            return p;
        };
        paper=pipeline(@"whole",@"paper",NO);thread=pipeline(@"ribbon",@"strand",YES);
        if(!paper || !thread)return nil;
        [self makeGrain];
        CALayer *root=[CALayer layer];
        root.backgroundColor=CGColorCreateSRGB(.10,.08,.15,1);
        self.layer=root;self.wantsLayer=YES;
        auto screen=[&](BOOL opaque){
            CAMetalLayer *l=[CAMetalLayer layer];
            l.device=device;l.pixelFormat=MTLPixelFormatBGRA8Unorm;l.opaque=opaque;
            auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);l.colorspace=space;CGColorSpaceRelease(space);
            return l;
        };
        behind=screen(YES);over=screen(NO);
        shade=[CALayer layer];cover=[CALayer layer];foot=[CAGradientLayer layer];
        shade.shadowOpacity=.42;
        cover.contentsGravity=kCAGravityResizeAspectFill;cover.masksToBounds=YES;
        cover.minificationFilter=kCAFilterTrilinear;
        foot.colors=@[(__bridge id)CGColorGetConstantColor(kCGColorBlack),(__bridge id)CGColorGetConstantColor(kCGColorClear)];
        foot.startPoint=CGPointMake(.5,0);foot.endPoint=CGPointMake(.5,1);
        [cover addSublayer:foot];
        for(CALayer *l in @[behind,shade,cover,over])[root addSublayer:l];
        [self setAccessibilityElement:YES];
        self.accessibilityRole=NSAccessibilityStaticTextRole;
    }
    return self;
}
-(BOOL)acceptsFirstResponder{return YES;}
-(void)makeGrain{ // the distribution used by Ambience
    constexpr int n=1024;
    std::vector<uint8_t> px(n*n*4);
    std::mt19937 rng(582);
    std::normal_distribution<double> noise(0,1);
    for(int i=0;i<n*n;i++){
        double v=noise(rng);
        int a=(int)std::min(120.,fabs(v)*(v<0?24:15));
        px[4*i]=px[4*i+1]=px[4*i+2]=v>0?a:0;px[4*i+3]=a;
    }
    auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:n height:n mipmapped:NO];
    grain=[device newTextureWithDescriptor:d];
    [grain replaceRegion:MTLRegionMake2D(0,0,n,n) mipmapLevel:0 withBytes:px.data() bytesPerRow:n*4];
}

// ---- Background, Ambience::update() for a wide page: glows keep their shape at any width.
-(void)paint:(double)time color:(const Palette&)p shot:(const Shot&)s{
    constexpr int h=84,glows=9;
    int w=(int)lround(h*W/pageH);
    if((int)field.width!=w){
        auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:w height:h mipmapped:NO];
        field=[device newTextureWithDescriptor:d];
        pixels.resize(w*h*4);
    }
    const double place[glows][2]={{.10,.22},{.30,.74},{.52,.16},{.74,.70},{.93,.26},{.06,.92},{.62,.98},{.40,.44},{.97,.88}};
    const int which[glows]={1,0,2,0,3,2,1,4,1};
    double gx[glows],gy[glows],t=time*.32;
    for(int j=0;j<glows;j++){
        gx[j]=place[j][0]+.07*sin(t*(.44+.03*j)+j*1.7);
        gy[j]=place[j][1]+.13*cos(t*(.50+.025*j)+j*2.3);
    }
    double kx=sqrt(10)*2*(W/pageH>2?1.12:1),ky=sqrt(10)/.75,tall=pageH/W;
    const Tint night{.10,.08,.15};
    auto d=pixels.data();
    for(int y=0;y<h;y++)for(int x=0;x<w;x++,d+=4){
        double u=x/(w-1.),v=y/(h-1.);
        double uu=u+(.09*sin(v*5+t*.9)+.03*sin(v*11-t*.7))*tall,vv=v+.06*sin(u/tall*3-t*.8);
        double r=unit((v-s.from)/s.over),k=s.calm+s.rise*r*r*(3-2*r);
        double dark=.16+.8*k*exp(-pow((uu-s.dx-.05*sin(t*.37))/s.dw,2)-pow((vv-s.dy)/s.dh,2));
        double sum=dark*.35;
        Tint c=night*sum;
        for(int j=0;j<glows;j++){
            double a=(uu-gx[j])*kx,b=(vv-gy[j])*ky,q=exp(-a*a-b*b)+.002;
            c=c+p[which[j]]*q;sum+=q;
        }
        c=c*(1/sum);
        double lum=.2126*c.r*c.r+.7152*c.g*c.g+.0722*c.b*c.b,cap=.40-.24*k,q=255*sqrt(cap/(lum+cap));
        d[0]=std::min(255.,c.r*q);d[1]=std::min(255.,c.g*q);d[2]=std::min(255.,c.b*q);d[3]=255;
    }
    [field replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:w*4];
}
// ---- Ribbons, drawMesh() with its scale taken from the layout.
-(void)ribbon:(int)c share:(double)share feed:(const Feed&)f shot:(const Shot&)s to:(id<MTLRenderCommandEncoder>)e size:(vector_float2)size{
    double span=pageW*s.S;
    int n=(int)ceil(W/span*240);
    amount.resize(n+1);
    for(int i=0;i<=n;i++){
        double x=double(i)/n,a=x*47;
        int k=std::min(46,(int)a);
        double b=a-k;b=b*b*(3-2*b);
        double env=f.envelope[c][k]*(1-b)+f.envelope[c][k+1]*b;
        double d=fabs(x*W-s.ox)/span/.583*22;
        int q=std::min(pulses-2,(int)d);
        double beat=(f.pulse[q]+(f.pulse[q+1]-f.pulse[q])*std::min(1.,d-q))*exp(-d/60);
        amount[i]=.12+env*(.45+.55*f.level)+1.9*beat;
    }
    Tint a=pale(f.color[c?2:0],.38+.25*f.kick),b=pale(f.color[c?1:4],.38+.25*f.kick);
    Line l{{float(a.r),float(a.g),float(a.b),1},{float(b.r),float(b.g),float(b.b),1},float(W),float(size.y/pageH),float(span),
        float(s.ox),float(s.oy),float(s.amp),float(fmod(f.phase,20*M_PI)),float(f.air),0,0,0,c,n,{}}; // every phase factor is a multiple of .1
    [e setRenderPipelineState:thread];
    [e setVertexBytes:&size length:sizeof size atIndex:2];
    id<MTLBuffer> data=[device newBufferWithBytes:amount.data() length:amount.size()*sizeof(float) options:MTLResourceStorageModeShared];
    [e setVertexBuffer:data offset:0 atIndex:1];
    auto draw=[&](double wide,double alpha,int step,int count){
        l.wide=wide*s.line;l.alpha=alpha*share;l.step=step;
        [e setVertexBytes:&l length:sizeof l atIndex:0];
        [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:2*(n+1) instanceCount:count];
    };
    draw(3.5,.05+.22*f.kick,5,6);
    draw(.6+.35*f.kick,.50+.38*f.kick,1,26);
}
-(void)render:(const Feed&)f shot:(const Shot&)s to:(id<MTLTexture>)a and:(id<MTLTexture>)b with:(id<MTLCommandBuffer>)buffer{
    auto pass=[&](id<MTLTexture> t){
        auto d=[MTLRenderPassDescriptor renderPassDescriptor];
        d.colorAttachments[0].texture=t;d.colorAttachments[0].loadAction=MTLLoadActionClear;
        d.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,0);d.colorAttachments[0].storeAction=MTLStoreActionStore;
        return [buffer renderCommandEncoderWithDescriptor:d];
    };
    vector_float2 size={float(a.width),float(a.height)};
    auto e=pass(a);
    [e setRenderPipelineState:paper];
    [e setFragmentTexture:field atIndex:0];[e setFragmentTexture:grain atIndex:1];
    [e setFragmentBytes:&size length:sizeof size atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [self ribbon:0 share:1 feed:f shot:s to:e size:size];
    if(s.front<1)[self ribbon:1 share:1-s.front feed:f shot:s to:e size:size];
    [e endEncoding];
    if(!b)return;
    e=pass(b);
    [self ribbon:1 share:s.front feed:f shot:s to:e size:size];
    [e endEncoding];
}

// ---- Text
// Places to break a title: between words, and in Japanese never before a particle.
-(NSArray<NSNumber*>*)breaks:(NSString*)str{
    NSMutableArray *found=[NSMutableArray new];
    auto kana=[](unichar c){return (c>=0x3000 && c<=0x309f) || c==0x30fc || (c>=0xff00 && c<=0xff0f);};
    auto han=[](unichar c){return c>=0x3040 && c<=0x9fff;};
    auto token=CFStringTokenizerCreate(nullptr,(__bridge CFStringRef)str,CFRangeMake(0,str.length),kCFStringTokenizerUnitWordBoundary,nullptr);
    while(CFStringTokenizerAdvanceToNextToken(token)!=kCFStringTokenizerTokenNone){
        CFIndex i=CFStringTokenizerGetCurrentTokenRange(token).location;
        if(i<=0)continue;
        unichar c=[str characterAtIndex:i],b=[str characterAtIndex:i-1];
        if([NSCharacterSet.whitespaceCharacterSet characterIsMember:c])continue;
        if([NSCharacterSet.whitespaceCharacterSet characterIsMember:b] || ((han(c) || han(b)) && !kana(c) && ![NSCharacterSet.punctuationCharacterSet characterIsMember:c]))
            [found addObject:@(i)];
    }
    CFRelease(token);
    return found;
}
static NSString *trimmed(NSString *str,double size,double limit){
    if(span(str,size)<=limit)return str;
    for(NSUInteger n=str.length;n>0;){
        n=[str rangeOfComposedCharacterSequenceAtIndex:n-1].location;
        NSString *cut=[[[str substringToIndex:n] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet] stringByAppendingString:@"…"];
        if(span(cut,size)<=limit)return cut;
    }
    return @"…";
}
// One line if it can stay at half the full size, else two.
-(NSArray<NSString*>*)fit:(NSString*)str slot:(Slot)s size:(double*)size{
    double one=span(str,100)/100;
    *size=std::min(s.size,s.limit/std::max(.01,one));
    if(*size>=s.size*.51)return @[str];
    if(style.scroll && !quiet){*size=std::min(s.size,s.limit/5.5);return @[str];} // a few letters always fit
    NSArray *best=nil;double least=1e9;
    for(NSNumber *cut in [self breaks:str]){
        auto space=NSCharacterSet.whitespaceCharacterSet;
        NSString *a=[[str substringToIndex:cut.intValue] stringByTrimmingCharactersInSet:space],*b=[[str substringFromIndex:cut.intValue] stringByTrimmingCharactersInSet:space];
        double w=std::max(span(a,100),span(b,100))/100;
        if(w<least){least=w;best=@[a,b];}
    }
    if(!best){*size=std::max(36.,*size);return @[trimmed(str,*size,s.limit)];}
    *size=std::max(36.,std::min(s.size*.54,s.limit/least));
    double room=s.limit*1.01; // widths do not scale exactly with the size
    return @[trimmed(best[0],*size,room),trimmed(best[1],*size,room)];
}
-(void)line:(NSString*)str x:(double)x base:(double)base size:(double)size row:(int)row first:(int)first all:(int)all color:(const Palette&)p on:(CALayer*)parent into:(Words&)w{
    Tint cool=pale(p[1],.6),warm=pale(p[0],.84);
    double scale=self.window?self.window.backingScaleFactor:2;
    NSFont *font=lettering(size*U);
    CTLineRef line=CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:str attributes:@{NSFontAttributeName:font}]);
    CGMutablePathRef halo=style.beat && !quiet && !row?CGPathCreateMutable():nullptr;
    int n=first;
    for(id item in (__bridge NSArray*)CTLineGetGlyphRuns(line)){
        CTRunRef run=(__bridge CTRunRef)item;
        CTFontRef used=(CTFontRef)CFDictionaryGetValue(CTRunGetAttributes(run),kCTFontAttributeName);
        CFIndex count=CTRunGetGlyphCount(run);
        std::vector<CGGlyph> glyph(count);std::vector<CGPoint> spot(count);std::vector<CGSize> advance(count);std::vector<CFIndex> index(count);
        CTRunGetGlyphs(run,CFRangeMake(0,0),glyph.data());CTRunGetPositions(run,CFRangeMake(0,0),spot.data());
        CTRunGetAdvances(run,CFRangeMake(0,0),advance.data());CTRunGetStringIndices(run,CFRangeMake(0,0),index.data());
        for(CFIndex i=0;i<count;i++,n++){
            if([NSCharacterSet.whitespaceCharacterSet characterIsMember:[str characterAtIndex:index[i]]])continue;
            Letter g;
            g.row=row;g.n=n;g.all=all;g.size=size*U;g.advance=advance[i].width;g.wide=advance[i].width>size*U*.9;
            CGPoint point=CGPointMake(x*U+spot[i].x,(pageH-base)*U+spot[i].y);
            CGPathRef path=CTFontCreatePathForGlyph(used,glyph[i],nullptr);
            if(path && style.font){ // variable fonts have overlapping parts, which the outline would show
                CGPathRef clean=CGPathCreateCopyByNormalizing(path,false);
                if(clean){CGPathRelease(path);path=clean;}
            }
            if(path && halo){auto move=CGAffineTransformMakeTranslation(point.x,point.y);CGPathAddPath(halo,&move,path);}
            CGColorRef color=(row==0?NSColor.whiteColor:tinted(row==3?pale(p[1],.82):row==2?cool:cool*(1-double(n)/all)+warm*(double(n)/all))).CGColor;
            auto shape=[&]{
                CAShapeLayer *l=[CAShapeLayer layer];
                l.contentsScale=scale;l.position=point;l.hidden=YES;
                [parent addSublayer:l];
                return l;
            };
            if(path){
                g.path=CFBridgingRelease(path);
                g.fill=shape();g.fill.path=(__bridge CGPathRef)g.path;g.fill.fillColor=color;
                if(w.effect==traced){
                    g.pen=shape();g.pen.path=(__bridge CGPathRef)g.path;g.pen.fillColor=nil;g.pen.strokeColor=color;
                    g.pen.lineWidth=(row?1.2:std::max(2.2,size*.011))*U;g.pen.lineJoin=kCALineJoinRound;
                    g.gate=[CALayer layer];g.gate.backgroundColor=CGColorGetConstantColor(kCGColorBlack);
                }
            }else{ // color glyphs, such as emoji
                double side=size*U*1.5;
                auto rep=bitmap((int)ceil(side*scale),(int)ceil(side*scale));
                auto c=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep].CGContext;
                CGContextScaleCTM(c,scale,scale);
                CGPoint pen=CGPointMake(size*U*.2,size*U*.3);
                CTFontDrawGlyphs(used,&glyph[i],&pen,1,c);CGContextFlush(c);
                g.picture=[CALayer layer];g.picture.contents=(__bridge id)rep.CGImage;
                g.picture.frame=CGRectMake(point.x-pen.x,point.y-pen.y,side,side);g.picture.hidden=YES;
                [parent addSublayer:g.picture];
            }
            w.letters.push_back(g);
        }
    }
    CFRelease(line);
    if(!halo)return;
    // Blurred once and kept as an image. The layer around it carries the opacity.
    CALayer *glow=[CALayer layer];
    glow.frame=glow.bounds=parent.bounds;glow.opacity=0;
    CAShapeLayer *l=[CAShapeLayer layer];
    l.contentsScale=scale;l.path=halo;CGPathRelease(halo);
    CGColorRef light=tinted(pale(p[0],.7)).CGColor;
    l.fillColor=l.shadowColor=light;
    l.shadowOpacity=1;l.shadowOffset=CGSizeZero;l.shadowRadius=size*.075*U;
    l.shouldRasterize=YES;l.rasterizationScale=scale/2; // soft anyway
    [glow addSublayer:l];
    [parent==w.title?w.pulse:parent insertSublayer:glow atIndex:0];
    w.glow.push_back(glow);
}
// 0 at rest, 1 on a full kick.
-(void)beat:(Words&)w by:(double)k{
    if(w.glow.empty())return;
    for(CALayer *l:w.glow)l.opacity=.9*k;
    double s=1+.018*k,x=w.pivot.x-CGRectGetMidX(w.pulse.bounds),y=w.pivot.y-CGRectGetMidY(w.pulse.bounds);
    w.pulse.transform=CATransform3DConcat(CATransform3DMakeScale(s,s,1),CATransform3DMakeTranslation(x*(1-s),y*(1-s),0));
}
-(void)move:(Strip&)s to:(double)offset{
    s.offset=offset;
    s.band.transform=CATransform3DMakeTranslation(-offset*U,0,0);
    CGColorRef left=CGColorCreateGenericGray(0,1-unit(offset/s.edge));
    CGColorRef black=CGColorGetConstantColor(kCGColorBlack);
    s.fade.colors=@[(__bridge id)left,(__bridge id)black,(__bridge id)black,(__bridge id)CGColorGetConstantColor(kCGColorClear)];
    CGColorRelease(left);
}
// Like line:, but a text wider than its place goes on a strip that can move.
-(void)place:(NSString*)str x:(double)x base:(double)base size:(double)size limit:(double)limit row:(int)row first:(int)first all:(int)all color:(const Palette&)p into:(Words&)w{
    CALayer *parent=row?w.rest:w.title;
    double wide=span(str,size*U)/U;
    if(wide<=limit*1.01 || !style.scroll || quiet){
        [self line:trimmed(str,size,limit*1.01) x:x base:base size:size row:row first:first all:all color:p on:parent into:w];
        return;
    }
    Strip s;s.row=row;
    double lead=size*.05;
    s.round=wide+size*.9;s.speed=size*(row?1.5:1.1);s.edge=size*.4;
    CGRect box=CGRectMake((x-lead)*U,(pageH-base-size*.5)*U,(limit+lead)*U,size*1.9*U);
    CALayer *place=[CALayer layer];
    place.frame=box;place.bounds=box; // the letters keep their page coordinates
    s.band=[CALayer layer];s.band.frame=s.band.bounds=box;
    s.fade=[CAGradientLayer layer];s.fade.frame=box;
    s.fade.startPoint=CGPointMake(0,.5);s.fade.endPoint=CGPointMake(1,.5);
    double e=s.edge/(limit+lead);
    s.fade.locations=@[@0,@(e),@(1-e),@1];
    place.mask=s.fade;
    [place addSublayer:s.band];[parent addSublayer:place];
    for(int k=0;k<2;k++)[self line:str x:x+k*s.round base:base size:size row:row first:first all:all color:p on:s.band into:w];
    [self move:s to:0];
    w.strips.push_back(s);
}
-(Words)compose:(NSArray<NSString*>*)str layout:(int)i effect:(int)effect color:(const Palette&)p{
    Words w;
    w.effect=effect;w.root=[CALayer layer];w.title=[CALayer layer];
    w.pulse=[CALayer layer];w.rest=[CALayer layer];
    w.root.frame=w.title.frame=w.pulse.frame=w.rest.frame=self.bounds;
    w.title.shadowRadius=9*U;w.title.shadowOffset=CGSizeZero;w.title.shadowOpacity=0;
    [w.pulse addSublayer:w.title];[w.root addSublayer:w.pulse];[w.root addSublayer:w.rest];
    double scale=self.window?self.window.backingScaleFactor:2;
    w.title.rasterizationScale=w.rest.rasterizationScale=scale;
    Slot s=slotAt(i,0,W);
    double size;
    NSArray<NSString*> *rows=[self fit:str[0] slot:s size:&size];
    double base=(i==2?880-.24*size:s.base)-(rows.count-1)*size*1.02;
    w.pivot=CGPointMake(s.x*U,(pageH-base)*U);
    int n=0,all=(int)MAX(1,[rows componentsJoinedByString:@""].length);
    for(NSString *row in rows){
        [self place:row x:s.x-bearing(row,size,lettering) base:base size:size limit:s.limit row:0 first:n all:all color:p into:w];
        n+=row.length;base+=size*1.02;
    }
    NSString *artist=str[1],*album=str[2];
    if(!slotAt(i,2,W).size){
        artist=artist.length && album.length?[NSString stringWithFormat:@"%@ - %@",artist,album]:artist.length?artist:album;
        album=@"";
    }else if(!artist.length){artist=album;album=@"";}
    for(int row=1;row<4;row++){
        NSString *t=row==1?artist:row==2?album:str[3];
        s=slotAt(i,row,W);
        if(!t.length)continue;
        if(s.right)s.x-=std::min(s.limit,span(t,s.size*U)/U);
        [self place:t x:s.x base:s.base size:s.size limit:s.limit row:row first:0 all:(int)t.length color:p into:w];
    }
    return w;
}
// Symbols of one size, narrow ones for Latin letters and full-width ones for Japanese.
-(const std::vector<Sign>&)signs:(double)size wide:(bool)wide{
    auto &list=signs[(int)lround(size*4)*2+wide];
    if(!list.empty())return list;
    NSString *all=wide?@"＃＄％＆＊＋／＝＠■□◆◇△▽○◎※":@"/\\|<>[]{}()+=*#%&$?!:;~^_-@§¥0123456789";
    for(NSUInteger i=0;i<all.length;i++){
        CTLineRef line=CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc]
            initWithString:[all substringWithRange:NSMakeRange(i,1)] attributes:@{NSFontAttributeName:lettering(size)}]);
        CFArrayRef runs=CTLineGetGlyphRuns(line);
        if(CFArrayGetCount(runs)){
            CTRunRef run=(CTRunRef)CFArrayGetValueAtIndex(runs,0);
            CGGlyph g;CGSize a;
            CTRunGetGlyphs(run,CFRangeMake(0,1),&g);CTRunGetAdvances(run,CFRangeMake(0,1),&a);
            CGPathRef path=CTFontCreatePathForGlyph((CTFontRef)CFDictionaryGetValue(CTRunGetAttributes(run),kCTFontAttributeName),g,nullptr);
            if(path)list.push_back({CFBridgingRelease(path),a.width});
        }
        CFRelease(line);
    }
    return list;
}
// A symbol about as wide as the letter it stands for.
-(void)scramble:(Letter&)g tick:(int)tick{
    if(g.shown==tick)return;
    g.shown=tick;
    auto &list=[self signs:g.size wide:g.wide];
    if(list.empty())return;
    std::vector<int> near(list.size());
    for(size_t i=0;i<near.size();i++)near[i]=(int)i;
    size_t few=std::min<size_t>(9,near.size());
    if(!g.wide)std::partial_sort(near.begin(),near.begin()+few,near.end(),[&](int a,int b){return fabs(list[a].advance-g.advance)<fabs(list[b].advance-g.advance);});
    else few=near.size();
    g.fill.path=(__bridge CGPathRef)list[near[arc4random_uniform((uint32_t)few)]].path;
    g.fill.hidden=NO;
}
-(void)letter:(Letter&)g visible:(bool)visible{
    if(g.shown==int(visible))return;
    g.shown=visible;
    g.picture.hidden=!visible;
    if(visible)g.fill.path=(__bridge CGPathRef)g.path;
    g.fill.hidden=!visible;
}
// t runs from 0 as the letters appear, or as they leave. Returns true once nothing moves any more.
-(bool)play:(Words&)w at:(double)t leaving:(bool)leaving{
    double last=0;
    if(w.settled && !leaving)return true;
    if(w.settled){w.settled=false;w.title.shouldRasterize=w.rest.shouldRasterize=NO;for(auto &g:w.letters)g.fill.mask=g.gate;}
    for(auto &g:w.letters){
        if(w.effect==scrambled){
            constexpr double brief=.28;
            double hold=g.row?.45:.65,start=textOrder[g.row]+g.n*std::min(g.row?.04:.09,1.2/g.all);
            int tick=2+(int)floor(t/.055+g.n*.37);
            if(leaving){
                start=(g.all-1-g.n)*(goneTime-brief)/g.all;
                if(t<start)[self letter:g visible:true];
                else if(t<start+brief && g.path)[self scramble:g tick:tick];
                else [self letter:g visible:false];
            }else{
                last=std::max(last,start+hold);
                if(t<start)[self letter:g visible:false];
                else if(t<start+hold && g.path)[self scramble:g tick:tick];
                else [self letter:g visible:t>=start+hold];
            }
            continue;
        }
        constexpr double draw=1.1,rise=.6;
        double pen,full,start=textOrder[g.row]+g.n*std::min(g.row?.03:.09,.9/g.all);
        if(leaving){double e=t-.2*g.n/g.all;full=1-unit(e/.25);pen=1-unit((e-.15)/.4);}
        else{
            pen=glide((t-start)/draw);full=1-pow(1-unit((t-start-draw*.75)/rise),3);
            last=std::max(last,start+draw*.75+rise);
        }
        g.pen.hidden=pen<=0;g.pen.strokeEnd=pen;g.pen.opacity=1-unit((full-.8)/.2);
        g.fill.hidden=full<=0;
        if(g.fill.mask!=g.gate)g.fill.mask=g.gate;
        g.gate.frame=CGRectMake(-g.size*.3,-g.size*.32,g.advance+g.size*.6,g.size*1.35*full);
        g.picture.hidden=full<=0;g.picture.opacity=full;
    }
    w.title.shadowOpacity=leaving?.35*(1-unit(t/.2)):.35*unit((t-last)/.25+1);
    if(leaving || t<last)return false;
    [self settle:w];
    return true;
}
// The finished title and the other lines are two flat images until they leave.
-(void)settle:(Words&)w{
    for(auto &g:w.letters){
        g.shown=1;g.pen.hidden=YES;g.fill.mask=nil;g.fill.hidden=NO;g.picture.hidden=NO;g.picture.opacity=1;
        g.fill.path=(__bridge CGPathRef)g.path;
    }
    w.title.shadowOpacity=.35;
    w.title.shouldRasterize=w.rest.shouldRasterize=YES;
    for(auto &s:w.strips)(s.row?w.rest:w.title).shouldRasterize=NO;
    w.settled=true;
}

// ---- Turns
-(void)restyle{signs.clear();began=-1;}
-(void)layout{
    [super layout];
    double height=self.bounds.size.height/pageH;
    if(height<=0)return;
    double w=self.bounds.size.width/height,scale=self.window?self.window.backingScaleFactor:2;
    if(fabs(height-U)<1e-6 && fabs(w-W)<1e-6 && behind.contentsScale==scale)return;
    U=height;W=w;
    [CATransaction begin];[CATransaction setDisableActions:YES];
    for(CAMetalLayer *l in @[behind,over]){
        l.frame=self.bounds;l.contentsScale=scale;
        l.drawableSize=CGSizeMake(round(self.bounds.size.width*scale),round(self.bounds.size.height*scale));
    }
    [CATransaction commit];
    signs.clear();shownCover=nil;began=-1;lastField=-5; // sizes changed, set everything again
}
-(void)viewDidChangeBackingProperties{[super viewDidChangeBackingProperties];self.needsLayout=YES;}
-(void)turn:(int)to words:(NSArray<NSString*>*)str color:(const Palette&)p now:(double)time{
    [old.root removeFromSuperlayer];
    old=now;
    NSArray<NSString*> *before=words;
    from=at;at=to;moving=from!=at;words=[str copy];began=time;finish=0;
    int effect=style.effect>=0?style.effect:(int)arc4random_uniform(effects);
    if(old.root && old.effect!=effect){ // leave the way the next text arrives
        [old.root removeFromSuperlayer];
        auto strips=old.strips;
        old=[self compose:before layout:from effect:effect color:p];
        for(size_t i=0;i<std::min(strips.size(),old.strips.size());i++)[self move:old.strips[i] to:strips[i].offset];
        [self.layer insertSublayer:old.root below:over];
        [self settle:old];
    }
    now=[self compose:words layout:at effect:effect color:p];
    [self.layer insertSublayer:now.root below:over];
}
-(void)setCover:(NSImage*)image animated:(BOOL)animated{
    if(shownCover==image && cover.contents)return;
    shownCover=image;
    double scale=self.window?self.window.backingScaleFactor:2,side=ceil(self.bounds.size.height*scale);
    if(image)for(NSImageRep *r in image.representations)
        if(r.pixelsWide>0)side=std::min(side,(double)MIN(r.pixelsWide,r.pixelsHigh)); // never enlarge here
    side=std::max(side,64.);
    auto rep=bitmap((int)side,(int)side);
    [NSGraphicsContext saveGraphicsState];
    auto g=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    NSGraphicsContext.currentContext=g;g.imageInterpolation=NSImageInterpolationHigh;
    [[NSColor colorWithSRGBRed:.13 green:.10 blue:.20 alpha:1] setFill];NSRectFill(NSMakeRect(0,0,side,side));
    if(image && image.size.width>0 && image.size.height>0){
        double k=std::max(side/image.size.width,side/image.size.height),w=image.size.width*k,h=image.size.height*k;
        [image drawInRect:NSMakeRect((side-w)/2,(side-h)/2,w,h) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1];
    }else [NSApp.applicationIconImage drawInRect:NSInsetRect(NSMakeRect(0,0,side,side),side/4,side/4) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:.9];
    [NSGraphicsContext restoreGraphicsState];
    if(animated){
        CATransition *fade=[CATransition animation];
        fade.type=kCATransitionFade;fade.duration=1;
        [cover addAnimation:fade forKey:@"cover"];
    }
    cover.contents=(__bridge id)rep.CGImage;
}
// Sets the layers for one moment and returns the blended layout.
-(Shot)pose:(const Feed&)f{
    if(f.reduced!=quiet){quiet=f.reduced;began=-1;}
    int first=0;
    while(!(style.layouts>>first&1))first++;
    if((quiet && at!=first) || !(style.layouts>>at&1)){at=first;began=-1;} // Reduce Motion keeps one layout
    if(began<0){
        [old.root removeFromSuperlayer];[now.root removeFromSuperlayer];
        old=Words();now=Words();from=at;
        [self turn:at words:f.words color:f.color now:f.now];
    }
    double e=f.now-began;
    BOOL done=finish>0;
    if(done){
        if(![words isEqual:f.words])[self turn:at words:f.words color:f.color now:f.now];
        else if(!f.reduced && e>style.hold){
            int to=at;
            do to=(to+1)%layouts;while(!(style.layouts>>to&1));
            [self turn:to words:f.words color:f.color now:f.now];
        }
        e=f.now-began;
    }
    [self setCover:f.cover animated:!f.reduced && shownCover!=nil];
    double gone=old.root?goneTime:0,start=moving?gone*.55:0,begin=moving?start+moveTime*.62:gone+(gone?.1:.4);
    if(f.reduced){
        [old.root removeFromSuperlayer];old=Words();
        if(!now.settled)[self settle:now];
        finish=1;start=-moveTime;
    }else if(!finish){
        if(old.root && e<gone)[self play:old at:e leaving:true];
        else{[old.root removeFromSuperlayer];old.root.hidden=YES;}
        if([self play:now at:e-begin leaving:false] && e>start+moveTime){finish=e;old=Words();}
    }
    [self beat:old by:f.kick*(1-unit(e/.2))];
    [self beat:now by:finish>0 && !quiet?f.kick*unit((e-finish)/.4):0];
    if(finish>0 && !quiet)for(auto &s:now.strips)[self move:s to:slide(e-finish,s.round,s.speed)];
    Shot s=blend(shotAt(from,W),shotAt(at,W),moving?glide((e-start)/moveTime):1);
    CGRect box=CGRectMake(s.x*U,(pageH-s.y-s.side)*U,s.side*U,s.side*U);
    shade.frame=cover.frame=box;
    CGPathRef path=CGPathCreateWithRect(CGRectMake(0,0,box.size.width,box.size.height),nullptr);
    shade.shadowPath=path;CGPathRelease(path);
    shade.shadowRadius=22*U;shade.shadowOffset=CGSizeMake(0,-14*U);
    // Keeps the title readable where it lies on a pale cover.
    foot.frame=CGRectMake(0,0,box.size.width,box.size.height*(at==1 || from==1?.5:.4));
    foot.opacity=.5*unit((s.side-204)/366);
    return s;
}
-(void)frame:(const Feed&)f{
    if(!U)[self layout];
    if(!U || !f.words)return;
    double t0=CACurrentMediaTime();
    [CATransaction begin];[CATransaction setDisableActions:YES];
    Shot s=[self pose:f];
    self.accessibilityLabel=[[f.words filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"length>0"]] componentsJoinedByString:@", "];
    over.hidden=s.front<=0;
    if(f.now-lastField>=1./20){lastField=f.now;[self paint:f.reduced?0:f.now color:f.color shot:s];}
    [CATransaction commit];
    id<CAMetalDrawable> a=[behind nextDrawable],b=over.hidden?nil:[over nextDrawable];
    if(a){
        id<MTLCommandBuffer> buffer=[commands commandBuffer];
        [self render:f shot:s to:a.texture and:b.texture with:buffer];
        __weak Stage *me=self;
        [buffer addCompletedHandler:^(id<MTLCommandBuffer> b){Stage *s=me;if(s)s->_gpu=b.GPUEndTime-b.GPUStartTime;}];
        [buffer presentDrawable:a];
        if(b)[buffer presentDrawable:b];
        [buffer commit];++_frames;
    }
    _busy=CACurrentMediaTime()-t0;
}

// ---- Tests without a screen
-(void)test:(const Feed&)f from:(int)a to:(int)b at:(double)seconds{
    [self layout];
    Feed g=f;
    at=a;began=-1;g.now=f.now-seconds-60;
    [CATransaction begin];[CATransaction setDisableActions:YES];
    if(a!=b){
        [self pose:g];g.now+=10;[self pose:g]; // settle the first layout
        [self turn:b words:f.words color:f.color now:f.now-seconds];
    }
    for(double t=0;t<seconds;t+=.1){g.now=f.now-seconds+t;[self pose:g];}
    [CATransaction commit];
}
-(NSBitmapImageRep*)picture:(const Feed&)f scale:(double)scale{
    [CATransaction begin];[CATransaction setDisableActions:YES];
    Shot s=[self pose:f];
    [self paint:f.now color:f.color shot:s];
    int w=(int)round(self.bounds.size.width*scale),h=(int)round(self.bounds.size.height*scale);
    auto d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:w height:h mipmapped:NO];
    d.usage=MTLTextureUsageRenderTarget;d.storageMode=MTLStorageModeShared;
    id<MTLTexture> a=[device newTextureWithDescriptor:d],b=[device newTextureWithDescriptor:d];
    id<MTLCommandBuffer> buffer=[commands commandBuffer];
    [self render:f shot:s to:a and:b with:buffer];
    [buffer commit];[buffer waitUntilCompleted];
    auto rep=bitmap(w,h);
    auto c=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep].CGContext;
    auto lay=[&](id<MTLTexture> t){
        NSMutableData *data=[NSMutableData dataWithLength:w*h*4];
        [t getBytes:data.mutableBytes bytesPerRow:w*4 fromRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0];
        auto source=CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
        auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        auto image=CGImageCreate(w,h,8,32,w*4,space,kCGBitmapByteOrder32Little|(CGBitmapInfo)kCGImageAlphaPremultipliedFirst,source,nullptr,false,kCGRenderingIntentDefault);
        CGContextDrawImage(c,CGRectMake(0,0,w,h),image);
        CGImageRelease(image);CGColorSpaceRelease(space);CGDataProviderRelease(source);
    };
    lay(a);
    // The cover and the letters, put together by Core Animation as on the screen.
    CGColorRef back=self.layer.backgroundColor;
    self.layer.backgroundColor=nil;behind.hidden=over.hidden=YES;
    self.layer.transform=CATransform3DMakeScale(scale,-scale,1); // the texture starts at the top
    self.layer.anchorPoint=CGPointZero;self.layer.position=CGPointMake(0,h);
    [CATransaction commit];[CATransaction flush];
    d.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead;
    id<MTLTexture> middle=[device newTextureWithDescriptor:d];
    CARenderer *r=[CARenderer rendererWithMTLTexture:middle options:@{kCARendererMetalCommandQueue:commands}];
    r.layer=self.layer;r.bounds=CGRectMake(0,0,w,h);
    [CATransaction flush];
    [r beginFrameAtTime:CACurrentMediaTime() timeStamp:nullptr];[r addUpdateRect:r.bounds];[r render];[r endFrame];
    buffer=[commands commandBuffer];[buffer commit];[buffer waitUntilCompleted];
    lay(middle);
    self.layer.backgroundColor=back;
    if(s.front>0)lay(b);
    CGContextFlush(c);
    return rep;
}
@end
