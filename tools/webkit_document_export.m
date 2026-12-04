/* Aster | A S T E R | 2026-11-19
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* 800x480 HTML document reference. Compile with Cocoa/WebKit/PDFKit.
 * Offscreen document export, not a display/window screenshot. */
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#import <PDFKit/PDFKit.h>
static NSString *output;
static void finish(int code){fflush(stdout);fflush(stderr);exit(code);}
static BOOL raster(NSData *data,NSString *prefix)
{
    PDFDocument *document=[[PDFDocument alloc]initWithData:data];PDFPage *page=[document pageAtIndex:0];if(!page)return NO;
    NSBitmapImageRep *bitmap=[[NSBitmapImageRep alloc]initWithBitmapDataPlanes:NULL pixelsWide:800 pixelsHigh:480 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:3200 bitsPerPixel:32];
    [NSGraphicsContext saveGraphicsState];NSGraphicsContext *graphics=[NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap];[NSGraphicsContext setCurrentContext:graphics];
    [[NSColor whiteColor]setFill];NSRectFill(NSMakeRect(0,0,800,480));NSRect bounds=[page boundsForBox:kPDFDisplayBoxMediaBox];
    CGContextScaleCTM(graphics.CGContext,800/bounds.size.width,480/bounds.size.height);
    [page drawWithBox:kPDFDisplayBoxMediaBox toContext:graphics.CGContext];[NSGraphicsContext restoreGraphicsState];
    NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];return [png writeToFile:[prefix stringByAppendingPathExtension:@"png"] atomically:YES];
}
@interface Exporter:NSObject<WKNavigationDelegate>
@end
@implementation Exporter
-(void)export:(WKWebView *)view
{
    WKPDFConfiguration *config=[WKPDFConfiguration new];config.rect=CGRectMake(0,0,800,480);
    [view createPDFWithConfiguration:config completionHandler:^(NSData *data,NSError *error){
        if(error){fprintf(stderr,"PDF export: %s\n",error.description.UTF8String);finish(1);return;}
        if(!data || ![data writeToFile:[output stringByAppendingPathExtension:@"pdf"] atomically:YES]){fputs("PDF write failed\n",stderr);finish(1);return;}
        if(!raster(data,output))finish(1);
        puts("PASS ordinary HTML page exported by WebKit PDF, rasterized at 800x480");finish(0);
    }];
}
-(void)ready:(WKWebView *)view
{
    [view evaluateJavaScript:@"globalThis.__asterExportReady !== false" completionHandler:^(id result,NSError *error){
        if(error){fprintf(stderr,"ready check: %s\n",error.description.UTF8String);finish(1);return;}
        if([result boolValue]){
            [view evaluateJavaScript:@"JSON.stringify({userAgent:navigator.userAgent,results:globalThis.__wptResults})" completionHandler:^(id metadata,NSError *failure){
                if(failure){fprintf(stderr,"metadata: %s\n",failure.description.UTF8String);finish(1);return;}
                if([metadata isKindOfClass:[NSString class]])[(NSString *)metadata writeToFile:[output stringByAppendingPathExtension:@"json"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
                [self export:view];
            }];return;}
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,20*NSEC_PER_MSEC),dispatch_get_main_queue(),^{[self ready:view];});
    }];
}
-(void)webView:(WKWebView *)view didFinishNavigation:(WKNavigation *)navigation
{(void)navigation;[self ready:view];}
-(void)webView:(WKWebView *)view didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error
{(void)view;(void)navigation;fprintf(stderr,"navigation: %s\n",error.description.UTF8String);finish(1);}
@end
int main(int argc,char **argv)
{
    @autoreleasepool{
        if(argc==4&&!strcmp(argv[1],"--pdf")){NSData *data=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[2]]];
            return raster(data,[NSString stringWithUTF8String:argv[3]])?0:1;}
        if(argc!=3)return 2;[NSApplication sharedApplication];[NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited];
        output=[NSString stringWithUTF8String:argv[2]];Exporter *exporter=[Exporter new];WKWebView *view=[[WKWebView alloc]initWithFrame:NSMakeRect(0,0,800,480)];view.navigationDelegate=exporter;
        NSURL *url=[NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]]];[view loadFileURL:url allowingReadAccessToURL:[url URLByDeletingLastPathComponent]];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,30*NSEC_PER_SEC),dispatch_get_main_queue(),^{fputs("WebKit PDF timeout\n",stderr);finish(1);});
        [NSApp run];
    }
    return 0;
}
