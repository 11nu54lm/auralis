// Wireframe of the modeled room, the measured speaker positions and the tracked head.
// Meters, listener at the origin: x right, y front, z up. Included by Menu.h.
struct P3 {double x,y,z;};
static P3 operator+(P3 a,P3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
static P3 operator*(P3 a,double k){return {a.x*k,a.y*k,a.z*k};}
// Same walls as WALLS in room.py.
constexpr double wall[3][2]={{-2.35,2.85},{-2.5,2.75},{-1.2,1.3}};
constexpr double homeTurn=-15,homeTilt=27;
// What the drawing depends on besides the head direction.
enum {ofProfile,ofRoom,ofCenter,ofFit,ofCue,ofSize,shownValues};
using Shown=std::array<double,shownValues>;
static Shown shownNow(){
    return {double(selected),roomAmount,centerAmount,earFit,frontCue,headShift/Focus::itd*100};
}

@interface SceneView : NSView {
    double turn,tilt,scale,drawnYaw;
    Shown shown;
    double touched[shownValues]; // when each value last changed
    BOOL glowing;
    NSPoint shift;
}
@property(nonatomic) Tint warm,cool;
@property(nonatomic) BOOL tracked;
-(void)refresh;
@end
@implementation SceneView
-(instancetype)initWithFrame:(NSRect)frame{
    if((self=[super initWithFrame:frame])){
        turn=homeTurn;tilt=homeTilt;shown=shownNow();
        std::fill(touched,touched+shownValues,-10.);
        self.toolTip=@"Follows the sliders above. Drag to look around, double-click to reset.";
        [self setAccessibilityElement:YES];
        [self setAccessibilityRole:NSAccessibilityImageRole];
    }
    return self;
}
-(BOOL)isFlipped{return YES;}
-(BOOL)mouseDownCanMoveWindow{return NO;}
-(void)mouseDown:(NSEvent*)event{
    if(event.clickCount==2){turn=homeTurn;tilt=homeTilt;self.needsDisplay=YES;}
}
-(void)mouseDragged:(NSEvent*)event{
    turn=remainder(turn+event.deltaX*.5,360);
    tilt=std::clamp(tilt+event.deltaY*.4,5.,88.);
    self.needsDisplay=YES;
}
-(double)yaw{return _tracked?std::clamp<double>(headYaw.load(),-Heading::most,Heading::most):0;}
-(NSString*)facing{
    if(!_tracked)return @"Head tracking off";
    long d=lround(fabs(self.yaw));
    return d?[NSString stringWithFormat:@"Head  %ld° %@%@",d,self.yaw>0?@"left":@"right",d>=Heading::most?@" (limit)":@""]:@"Head  0° front";
}
-(void)refresh{
    double now=NSProcessInfo.processInfo.systemUptime;
    Shown latest=shownNow();
    BOOL glow=NO;
    for(int i=0;i<shownValues;i++){
        if(fabs(latest[i]-shown[i])>.01)touched[i]=now;
        glow|=now-touched[i]<1.2;
    }
    // One more frame after the glow ends clears it.
    if(!self.hidden && (latest!=shown || glow || glowing || fabs(self.yaw-drawnYaw)>.1))self.needsDisplay=YES;
    shown=latest;glowing=glow;
    NSString *s=[NSString stringWithFormat:@"Room layout. %@",self.facing];
    if(![s isEqualToString:self.accessibilityLabel])[self setAccessibilityLabel:s];
}
// 1 right after a value was changed, fading to 0. Marks what the control does.
-(double)glow:(int)value{
    double t=NSProcessInfo.processInfo.systemUptime-touched[value];
    return t<.5?1:std::max(0.,1-(t-.5)/.7);
}
-(NSColor*)mark:(NSColor*)color value:(int)value{
    return [color blendedColorWithFraction:[self glow:value] ofColor:[NSColor colorWithSRGBRed:.55 green:1 blue:.8 alpha:1]]?:color;
}
// Perspective camera orbiting the room's center. z of the result is the distance.
-(P3)eye:(P3)p{
    p=p+P3{-.25,-.125,-.05};
    double a=turn*M_PI/180,b=tilt*M_PI/180;
    double x=p.x*cos(a)+p.y*sin(a),y=-p.x*sin(a)+p.y*cos(a);
    double depth=11+y*cos(b)-p.z*sin(b),up=y*sin(b)+p.z*cos(b);
    return {x/depth,-up/depth,depth};
}
-(NSPoint)at:(P3)p{
    P3 e=[self eye:p];
    return NSMakePoint(e.x*scale+shift.x,e.y*scale+shift.y);
}
-(void)fit:(NSRect)area{
    double lo[2]={1e9,1e9},hi[2]={-1e9,-1e9};
    for(int i=0;i<8;i++){
        P3 e=[self eye:{wall[0][i&1],wall[1][i>>1&1],wall[2][i>>2]}];
        lo[0]=std::min(lo[0],e.x);hi[0]=std::max(hi[0],e.x);
        lo[1]=std::min(lo[1],e.y);hi[1]=std::max(hi[1],e.y);
    }
    scale=std::min(area.size.width/(hi[0]-lo[0]),area.size.height/(hi[1]-lo[1]));
    shift=NSMakePoint(NSMidX(area)-scale*(lo[0]+hi[0])/2,NSMidY(area)-scale*(lo[1]+hi[1])/2);
}
-(void)path:(std::vector<P3>)points color:(NSColor*)color width:(double)width closed:(BOOL)closed dash:(BOOL)dash fill:(double)fill{
    auto path=[NSBezierPath bezierPath];
    for(size_t i=0;i<points.size();i++){
        NSPoint q=[self at:points[i]];
        if(i)[path lineToPoint:q];else [path moveToPoint:q];
    }
    if(closed)[path closePath];
    if(fill>0){[[color colorWithAlphaComponent:fill] setFill];[path fill];}
    const CGFloat gap[]={3,3};
    if(dash)[path setLineDash:gap count:2 phase:0];
    path.lineWidth=width;path.lineJoinStyle=NSLineJoinStyleRound;path.lineCapStyle=dash?NSLineCapStyleButt:NSLineCapStyleRound;
    [color setStroke];[path stroke];
}
-(void)from:(P3)a to:(P3)b color:(NSColor*)color width:(double)width{
    [self path:{a,b} color:color width:width closed:NO dash:NO fill:0];
}
-(void)label:(NSString*)s at:(P3)p dx:(double)dx dy:(double)dy size:(double)size color:(NSColor*)color{
    NSPoint q=[self at:p];
    text(s,q.x+dx,q.y+dy,size,color,1);
}
-(void)room{
    BOOL on=selected && roomAmount>0;
    double a=on?.5+.4*roomAmount/100:.32,floor=wall[2][0];
    for(int x=-2;x<=2;x++)[self from:{double(x),wall[1][0],floor} to:{double(x),wall[1][1],floor} color:ink(.1) width:.6];
    for(int y=-2;y<=2;y++)[self from:{wall[0][0],double(y),floor} to:{wall[0][1],double(y),floor} color:ink(.1) width:.6];
    for(int i=0;i<8;i++)for(int axis=0;axis<3;axis++)if(!(i>>axis&1)){
        int j=i|1<<axis;
        auto corner=[](int k){return P3{wall[0][k&1],wall[1][k>>1&1],wall[2][k>>2]};};
        double far=std::clamp(([self eye:corner(i)*.5+corner(j)*.5].z-8.5)/5,0.,1.);
        [self path:{corner(i),corner(j)} color:tinted(_cool,a*(1-.45*far)) width:on?1.2:.8 closed:NO dash:!on fill:0];
    }
    if(on)[self reflections];
    NSColor *c=tinted(_cool,on?.95:.7);
    // Dimensions sit on the edges closest to the camera.
    double nearY=cos(turn*M_PI/180)>0?wall[1][0]:wall[1][1],nearX=sin(turn*M_PI/180)<0?wall[0][1]:wall[0][0];
    auto size=[](int k){return [NSString stringWithFormat:@"%.4g m",wall[k][1]-wall[k][0]];};
    [self label:size(0) at:{.25,nearY,floor} dx:0 dy:14 size:12 color:c];
    [self label:size(1) at:{nearX,.125,floor} dx:nearX>0==(cos(turn*M_PI/180)>0)?20:-20 dy:12 size:12 color:c];
}
// First reflections of L and R off the four walls, from the mirrored speaker as in room.py.
// Their strength follows Room. The walls themselves do not move.
-(void)reflections{
    double k=roomAmount/100;
    NSColor *color=[self mark:tinted(_cool) value:ofRoom];
    for(int e:{-1,1})for(int axis=0;axis<2;axis++)for(int side=0;side<2;side++){
        P3 s={double(e),1.732,0},m=s;
        double w=wall[axis][side];
        (axis?m.y:m.x)=2*w-(axis?s.y:s.x);
        P3 hit=m*(w/(axis?m.y:m.x));
        [self path:{s,hit,{0,0,0}} color:[color colorWithAlphaComponent:.12+.55*k] width:.6+.9*k closed:NO dash:NO fill:0];
        std::vector<P3> dot;
        double r=.03+.07*k;
        for(int i=0;i<10;i++){
            double a=i*M_PI/5;
            dot.push_back(hit+(axis?P3{r*cos(a),0,r*sin(a)}:P3{0,r*cos(a),r*sin(a)}));
        }
        [self path:dot color:[color colorWithAlphaComponent:.3+.65*k] width:.8 closed:YES dash:NO fill:.5];
    }
}
// Front cue: wave fronts on the way from C to the head, stronger and more of them with the setting.
-(void)waves{
    double k=frontCue/100;
    NSColor *color=[self mark:tinted(_warm) value:ofCue];
    int n=1+(int)lround(k*4);
    for(int i=0;i<n;i++){
        double y=1.72-.24*i,wide=.13+.045*i;
        std::vector<P3> v;
        for(int j=-6;j<=6;j++){double a=j/6.;v.push_back({wide*a*1.6,y+.09*a*a,0});}
        [self path:v color:[color colorWithAlphaComponent:.3+.65*k] width:1+1.2*k closed:NO dash:NO fill:0];
    }
}
-(void)speaker:(double)degrees name:(NSString*)name strength:(double)strength{
    double a=degrees*M_PI/180;
    P3 out={-sin(a),cos(a),0},side={cos(a),sin(a),0},up={0,0,1},c=out*2;
    NSColor *color=strength>0?tinted(_warm,.45+.55*strength):ink(.35);
    if(!degrees)color=[self mark:color value:ofCenter];
    BOOL off=strength<=0;
    double w=.18,h=.28,d=.32;
    std::vector<P3> face_,rear;
    for(auto k:{std::pair<int,int>{-1,-1},{1,-1},{1,1},{-1,1}}){
        P3 q=c+side*(w*k.first)+up*(h*k.second);
        face_.push_back(q);rear.push_back(q+out*d);
    }
    [self path:rear color:color width:.9 closed:YES dash:off fill:0];
    for(int i=0;i<4;i++)[self path:{face_[i],rear[i]} color:color width:.9 closed:NO dash:off fill:0];
    [self path:face_ color:color width:1.2 closed:YES dash:off fill:off?0:.22];
    for(auto cone:{std::pair<double,double>{.125,-.09},{.055,.15}}){
        std::vector<P3> ring;
        for(int i=0;i<20;i++)ring.push_back(c+side*(cone.first*cos(i*M_PI/10))+up*(cone.second+cone.first*sin(i*M_PI/10)));
        [self path:ring color:color width:.8 closed:YES dash:NO fill:0];
    }
    [self path:{c+up*-h,{c.x,c.y,wall[2][0]}} color:[color colorWithAlphaComponent:.35] width:.8 closed:NO dash:NO fill:0];
    // Sound path to the listener.
    if(!off)[self path:{c,out*.42} color:[color colorWithAlphaComponent:.25+.4*strength] width:degrees?1:1+1.4*strength closed:NO dash:YES fill:0];
    [self label:name at:c+up*h dx:0 dy:-9 size:15 color:off?ink(.6):ink(1)];
}
-(void)head{
    double yaw=self.yaw*M_PI/180,r=.28; // drawn about three times life size
    P3 front={-sin(yaw),cos(yaw),0},side={cos(yaw),sin(yaw),0},up={0,0,1};
    // Head size and Ear fit are a few percent, so the drawing triples them.
    BOOL own=selected==6;
    double wide=.85*(own?1+3*headShift/Focus::itd:1),pinna=1.25*(own && centerAmount>0?1+3*earFit/100:1);
    NSColor *color=ink(.95),*accent=_tracked?[NSColor colorWithSRGBRed:.55 green:1 blue:.8 alpha:1]:ink(.6);
    // The range that head tracking covers, at ear height.
    std::vector<P3> fan={{0,0,0}};
    for(int d=-Heading::most;d<=Heading::most;d+=5)fan.push_back({-sin(d*M_PI/180)*1.4,cos(d*M_PI/180)*1.4,0});
    [self path:fan color:[accent colorWithAlphaComponent:_tracked?.55:.35] width:.8 closed:YES dash:NO fill:_tracked?.16:.07];
    [self path:{{0,0,-r*1.2},{0,0,wall[2][0]}} color:ink(.3) width:.8 closed:NO dash:NO fill:0];
    auto ring=[&](P3 a,P3 b,double alpha){
        std::vector<P3> v;
        for(int i=0;i<28;i++)v.push_back(a*cos(i*M_PI/14)+b*sin(i*M_PI/14));
        [self path:v color:[[self mark:color value:ofSize] colorWithAlphaComponent:alpha] width:1 closed:YES dash:NO fill:0];
    };
    ring(front*r,up*(r*1.25),.95);ring(side*(r*wide),up*(r*1.25),.7);ring(front*r,side*(r*wide),.95);
    for(int e:{-1,1}){
        std::vector<P3> ear;
        for(int i=0;i<14;i++)ear.push_back(side*(e*r*(wide+.07))+front*(.07*pinna*cos(i*M_PI/7))+up*(.1*pinna*sin(i*M_PI/7)));
        [self path:ear color:[self mark:color value:ofFit] width:1.2 closed:YES dash:NO fill:.3];
    }
    [self path:{front*(r*.98)+up*.07,front*(r*1.4)+up*-.03,front*(r*.98)+up*-.07} color:color width:1.3 closed:NO dash:NO fill:0];
    // Facing direction.
    P3 tip=front*1.4;
    [self from:front*(r*1.45) to:tip color:accent width:2.2];
    [self path:{tip+front*-.17+side*.09,tip,tip+front*-.17+side*-.09} color:accent width:2.2 closed:NO dash:NO fill:0];
}
-(void)drawRect:(NSRect)dirty{
    drawnYaw=self.yaw;
    NSRect box=self.bounds;
    panel(box,8,.38);
    [self fit:NSMakeRect(18,38,box.size.width-36,box.size.height-84)];
    [self room];
    BOOL on=selected!=0;
    double center=on && selected==6?centerAmount/100:0;
    [self speaker:0 name:@"C" strength:center];
    [self speaker:30 name:@"L" strength:on?1:0];
    [self speaker:-30 name:@"R" strength:on?1:0];
    if(center>0)[self waves];
    [self head];
    text(self.facing,13,22,14,_tracked?[NSColor colorWithSRGBRed:.55 green:1 blue:.8 alpha:1]:ink(.85));
    text(@"Drag to rotate",box.size.width-13,22,12,ink(.75),2);
    // The value being changed replaces the caption for a moment.
    NSString *caption=on?@"Speakers 2 m away, L/R at 30°":@"Bypass: speakers and room are not used";
    int recent=0;
    for(int i=1;i<shownValues;i++)if(touched[i]>touched[recent])recent=i;
    double lit=recent?[self glow:recent]:0;
    if(on && lit>0){
        NSArray *what=@[@"",@"Room %.0f %%  ·  Wall reflections",@"Center %.0f %%  ·  Front speaker",@"Ear fit %+.0f %%  ·  Ears, drawn ×3",
                        @"Front cue %.0f %%  ·  Waves from C",@"Head size %+.0f %%  ·  Drawn ×3"];
        caption=[NSString stringWithFormat:what[recent],shown[recent]];
    }
    text(caption,13,box.size.height-12,12,lit>0 && on?[NSColor colorWithSRGBRed:.55 green:1 blue:.8 alpha:1]:ink(.95));
    if(on)text(roomAmount>0?[NSString stringWithFormat:@"Modeled room %.0f %%",roomAmount]:@"Modeled room off",box.size.width-13,box.size.height-12,12,tinted(_cool),2);
}
@end
