#pragma once
// Colors, type and small shapes shared by the views. Included by Menu.h.
static NSColor *ink(double alpha){return [NSColor colorWithWhite:1 alpha:alpha];}
static NSColor *tinted(Tint c,double alpha=1){return [NSColor colorWithSRGBRed:c.r green:c.g blue:c.b alpha:alpha];}
// Pale version of a cover color, light enough for text and traces.
static Tint pale(Tint c,double k=.55){return c*(1-k)+Tint{1,1,1}*k;}
static NSFont *face(double size){
    return [NSFont fontWithName:@"Futura-CondensedMedium" size:size]?:
           [NSFont fontWithName:@"AvenirNextCondensed-Medium" size:size]?:[NSFont systemFontOfSize:size];
}
static double widthOf(NSString *str,double size,NSFont *(*type)(double)=face){
    return [str sizeWithAttributes:@{NSFontAttributeName:type(size)}].width;
}
// Text is placed by baseline so that Japanese fallback fonts do not shift rows.
// align: 0 left, 1 center, 2 right. A second color makes a horizontal gradient.
static void text(NSString *str,double x,double base,double size,NSColor *color,int align=0,double limit=0,NSColor *second=nil){
    if(!str.length)return;
    auto make=[&](NSString *s){
        return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:s
            attributes:@{(id)kCTFontAttributeName:face(size),(id)kCTForegroundColorAttributeName:(id)color.CGColor}]);
    };
    CTLineRef line=make(str);
    double w=CTLineGetTypographicBounds(line,nullptr,nullptr,nullptr);
    if(limit>0 && w>limit){
        CTLineRef dots=make(@"…"),cut=CTLineCreateTruncatedLine(line,limit,kCTLineTruncationEnd,dots);
        CFRelease(dots);
        if(cut){CFRelease(line);line=cut;w=CTLineGetTypographicBounds(line,nullptr,nullptr,nullptr);}
    }
    x-=w*align/2;
    CGContextRef c=NSGraphicsContext.currentContext.CGContext;
    CGContextSaveGState(c);
    CGRect box=CGRectMake(x-3,base-size*1.3,w+6,size*1.8);
    if(second)CGContextBeginTransparencyLayerWithRect(c,box,nullptr);
    CGContextSetTextMatrix(c,CGAffineTransformMakeScale(1,-1));
    CGContextSetTextPosition(c,x,base);
    CTLineDraw(line,c);
    if(second){
        CGContextSetBlendMode(c,kCGBlendModeSourceIn);
        auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        auto g=CGGradientCreateWithColors(space,(__bridge CFArrayRef)@[(id)color.CGColor,(id)second.CGColor],nullptr);
        CGContextDrawLinearGradient(c,g,CGPointMake(x,0),CGPointMake(x+w,0),kCGGradientDrawsBeforeStartLocation|kCGGradientDrawsAfterEndLocation);
        CGGradientRelease(g);CGColorSpaceRelease(space);
        CGContextEndTransparencyLayer(c);
    }
    CGContextRestoreGState(c);
    CFRelease(line);
}
// Empty space before the first glyph, noticeable in large type.
static double bearing(NSString *str,double size,NSFont *(*type)(double)=face){
    if(!str.length)return 0;
    CTLineRef line=CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:str
        attributes:@{(id)kCTFontAttributeName:type(size)}]);
    double x=CTLineGetBoundsWithOptions(line,kCTLineBoundsUseGlyphPathBounds).origin.x;
    CFRelease(line);
    return std::clamp(x,0.,size*.12);
}
static void panel(NSRect box,double radius=6,double alpha=.34){
    [[NSColor colorWithSRGBRed:.07 green:.05 blue:.13 alpha:alpha] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:box xRadius:radius yRadius:radius] fill];
}
static void line(double x,double y,double xx,double yy,NSColor *color){
    [color setStroke];[NSBezierPath strokeLineFromPoint:NSMakePoint(x,y) toPoint:NSMakePoint(xx,yy)];
}
static void trace(const std::vector<Extrema>& data,int ch,NSRect box,double scale,NSColor *color){
    double mid=NSMidY(box),amp=box.size.height*.49;
    line(NSMinX(box),mid,NSMaxX(box),mid,[color colorWithAlphaComponent:.55]);
    auto path=[NSBezierPath bezierPath];
    // Merge samples per half point, the finest column a Retina display can show.
    unsigned n=(unsigned)std::min<double>(data.size(),box.size.width*2);
    double last=mid;
    for(unsigned i=0;i<n;i++){
        float hi=-1e9,lo=1e9;
        for(size_t j=i*data.size()/n;j<(i+1)*data.size()/n;j++){hi=std::max(hi,data[j].hi[ch]);lo=std::min(lo,data[j].lo[ch]);}
        double x=box.origin.x+box.size.width*i/n;
        double a=mid-amp*std::clamp(hi*scale,-1.,1.);
        double b=mid-amp*std::clamp(lo*scale,-1.,1.);
        if(i){[path moveToPoint:NSMakePoint(x-box.size.width/n,last)];[path lineToPoint:NSMakePoint(x,(a+b)/2)];}
        [path moveToPoint:NSMakePoint(x,a)];[path lineToPoint:NSMakePoint(x,b)];
        last=(a+b)/2;
    }
    [color setStroke];path.lineWidth=.8;[path stroke];
}
static NSString *timeText(double seconds){
    int total=(int)std::clamp(seconds,0.,359999.);
    return [NSString stringWithFormat:@"%d:%02d",total/60,total%60];
}
static NSString *levelText(double v){return v>1e-6?[NSString stringWithFormat:@"%.1f",20*log10(v)]:@"−∞";}

// Thin progress bar. Tracking, keyboard and accessibility stay NSSlider's own.
@interface BarCell : NSSliderCell
@property(strong) NSColor *left,*right;
@end
@implementation BarCell
-(void)drawWithFrame:(NSRect)frame inView:(NSView*)view{
    double f=self.maxValue>self.minValue?(self.doubleValue-self.minValue)/(self.maxValue-self.minValue):0;
    NSRect bar=NSMakeRect(NSMinX(frame),NSMidY(frame)-2,NSWidth(frame),4);
    [[NSColor colorWithWhite:0 alpha:.34] setFill];NSRectFillUsingOperation(bar,NSCompositingOperationSourceOver);
    bar.size.width*=f;
    if(bar.size.width>0)[[[NSGradient alloc] initWithStartingColor:self.left?:ink(.6) endingColor:self.right?:ink(1)] drawInRect:bar angle:0];
    if(self.showsFirstResponder){
        [NSGraphicsContext saveGraphicsState];
        NSSetFocusRingStyle(NSFocusRingOnly);NSRectFill(NSInsetRect(NSMakeRect(NSMinX(frame),NSMidY(frame)-2,NSWidth(frame),4),-1,-1));
        [NSGraphicsContext restoreGraphicsState];
    }
}
@end
