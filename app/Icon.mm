#include <initializer_list>
#import <AppKit/AppKit.h>
int main(){
    @autoreleasepool {
        for(int size:{16,32,128,256,512}) for(int scale:{1,2}){
            int n=size*scale;
            NSBitmapImageRep *img=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:n pixelsHigh:n bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
            NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:img];
            NSAffineTransform *matrix=[NSAffineTransform transform]; [matrix scaleBy:n/100.];[matrix concat];
            NSBezierPath *p=[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(6,6,88,88) xRadius:21 yRadius:21];
            NSGradient *grad=[[NSGradient alloc] initWithStartingColor:[NSColor colorWithSRGBRed:.06 green:.1 blue:.16 alpha:1] endingColor:[NSColor colorWithSRGBRed:.14 green:.25 blue:.32 alpha:1]];
            [grad drawInBezierPath:p angle:70];
            for(int i=0;i<9;i++){
                double height[]={10,22,39,54,28,45,31,16,8};
                [[NSColor colorWithSRGBRed:.29+.03*i green:.91 blue:.73+.03*i alpha:1] setFill];
                [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(15.5+i*8,50-height[i]*.5,5,height[i]) xRadius:2.5 yRadius:2.5] fill];
            }
            NSGraphicsContext.currentContext=nil;
            NSString *dest=[NSString stringWithFormat:@"build/Auralis.iconset/icon_%dx%d%@.png",size,size,scale==2?@"@2x":@""];
            if(![[img representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:dest atomically:YES])return 1;
        }
    }
}
