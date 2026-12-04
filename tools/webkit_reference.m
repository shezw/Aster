/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
/* Development-only macOS WebKit witness. No runtime dependency on Cocoa. */
#import <Cocoa/Cocoa.h>
#import <WebKit/WebKit.h>
#include <stdio.h>
static void stop_app(void) {
    [NSApp stop:nil];
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined
        location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:0
        context:nil subtype:0 data1:0 data2:0] atStart:NO];
}
/* WebKit's own test driver sends window-local moves through this selector. */
@interface WKWebView (AsterReferenceMouse)
- (void)_simulateMouseMove:(NSEvent *)event;
@end
/* An event target for WebKit without exposing a window on the user's desktop.
 * Native mouse handling can ask AppKit to order its window in response to a click. */
@interface BackgroundInputWindow : NSWindow
@end
// WebKit 27+ permits a document to remain logically visible in an unordered
// window. This SPI is confined to the local reference test executable.
@interface WKWebViewConfiguration (BackgroundReference)
- (void)_setBackgroundTextExtractionEnabled:(BOOL)enabled;
@end
@interface BackgroundInputWindow ()
@property(nonatomic,weak) NSView *pressedView;
@property(nonatomic) BOOL testKeyboardFocus;
@end
@implementation BackgroundInputWindow
// Report logical keyboard focus to WebKit without activating or ordering AppKit.
- (BOOL)isKeyWindow { return self.testKeyboardFocus || [super isKeyWindow]; }
- (void)sendEvent:(NSEvent *)event
{
    NSView *target=self.pressedView;
    switch (event.type) {
    case NSEventTypeLeftMouseDown:
        target=[self.contentView hitTest:[self.contentView convertPoint:event.locationInWindow fromView:nil]];
        self.pressedView=target;
        [target mouseDown:event];
        break;
    case NSEventTypeLeftMouseDragged: [target mouseDragged:event]; break;
    case NSEventTypeLeftMouseUp: [target mouseUp:event]; self.pressedView=nil; break;
    case NSEventTypeKeyDown: [self.firstResponder keyDown:event]; break;
    case NSEventTypeKeyUp: [self.firstResponder keyUp:event]; break;
    default: [super sendEvent:event]; break;
    }
}
- (void)orderWindow:(NSWindowOrderingMode)place relativeTo:(NSInteger)other
{
    if (place==NSWindowOut) [super orderWindow:place relativeTo:other];
}
@end

@interface Witness : NSObject <WKNavigationDelegate>
@property(nonatomic) BOOL finished;
@property(nonatomic) int result;
@property(nonatomic,copy) NSArray *actions;
@property(nonatomic) BOOL started;
@property(nonatomic) NSTimeInterval origin;
@property(nonatomic) BOOL publicEntry,typescript;
@property(nonatomic,strong) NSMutableDictionary *reading;
@property(nonatomic) NSInteger httpStatus;
@end
@implementation Witness
- (void)entryFrame:(WKWebView *)view
{
    if(self.finished)return;
    if(view.loading && NSProcessInfo.processInfo.systemUptime-self.origin<10){
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC),dispatch_get_main_queue(),^{[self entryFrame:view];});return;
    }
    NSDictionary *state=@{@"title":view.title ?: @"",@"final_path":view.URL.path ?: @"",@"http_status":@(self.httpStatus),
                          @"still_loading":@(view.loading)};
    NSData *data=[NSJSONSerialization dataWithJSONObject:state options:0 error:nil];
    NSString *path=NSProcessInfo.processInfo.environment[@"ASTER_REFERENCE_PNG"];
    [view takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *failure){
        NSBitmapImageRep *bitmap=image?[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation]:nil;
        NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        if(failure || !data || !path || ![png writeToFile:path atomically:YES])self.result=1;
        else {fwrite(data.bytes,1,data.length,stdout);putchar('\n');}
        self.finished=YES;stop_app();
    }];
}
- (void)webView:(WKWebView *)view decidePolicyForNavigationResponse:(WKNavigationResponse *)response
    decisionHandler:(void (^)(WKNavigationResponsePolicy))decisionHandler
{
    (void)view;
    if(self.publicEntry && response.forMainFrame && [response.response isKindOfClass:NSHTTPURLResponse.class])
        self.httpStatus=((NSHTTPURLResponse *)response.response).statusCode;
    decisionHandler(WKNavigationResponsePolicyAllow);
}
- (void)waitForVue:(WKWebView *)view
{
    if(self.finished)return;
    [view evaluateJavaScript:@"!!document.querySelector('#app')?.__vue_app__ && !!document.querySelector('a.outline-link[href=\"#ref\"]')" completionHandler:^(id ready,NSError *error){
        if(!error && [ready isEqual:@YES]){
            self.origin=NSProcessInfo.processInfo.systemUptime;
            [self drive:view index:0];return;
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC),dispatch_get_main_queue(),^{[self waitForVue:view];});
    }];
}
- (void)waitForEditor:(WKWebView *)view
{
    if(self.finished)return;
    NSString *js=@"(()=>{const e=document.querySelector('#monaco-editor-embed .monaco-editor'),r=e?.getBoundingClientRect();return r?.width && e.querySelector('.view-lines')?.innerText ? [r.left+125,r.top+17] : null})()";
    [view evaluateJavaScript:js completionHandler:^(id point,NSError *error){
        if(!error && [point isKindOfClass:NSArray.class] && [point count]==2){
            self.origin=NSProcessInfo.processInfo.systemUptime;
            self.actions=@[@[@"snapshot",@"entry"],@[@"down",point[0],point[1]],@[@"up",point[0],point[1]],
                @[@"select-all"],@[@"text",@"const x: number = 2"],@[@"at",@5000],@[@"snapshot",@"edited"]];
            if(NSProcessInfo.processInfo.environment[@"ASTER_REFERENCE_TS_HOVER"]){
                self.actions=[self.actions arrayByAddingObjectsFromArray:@[@[@"hover-token"],@[@"at",@12500],@[@"snapshot",@"hover"],
                    @[@"move",@22,@20],@[@"at",@14300],@[@"snapshot",@"away"]]];
            }
            [self drive:view index:0];return;
        }
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,250*NSEC_PER_MSEC),dispatch_get_main_queue(),^{[self waitForEditor:view];});
    }];
}
- (void)webView:(WKWebView *)view didCommitNavigation:(WKNavigation *)navigation
{
    if(self.typescript && !self.started){self.started=YES;[self waitForEditor:view];return;}
    if(self.reading && !self.started){self.started=YES;[self waitForVue:view];return;}
    (void)navigation;if(!self.publicEntry || self.started)return;
    self.started=YES;self.origin=NSProcessInfo.processInfo.systemUptime;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,2500*NSEC_PER_MSEC),dispatch_get_main_queue(),^{[self entryFrame:view];});
}
- (void)capture:(WKWebView *)view
{
    NSString *js=self.typescript?
        @"(()=>{const source=document.querySelector('#monaco-editor-embed .view-lines')?.innerText||'',outputs=[...document.querySelectorAll('pre,code')].filter(e=>{const b=e.getBoundingClientRect();return b.width&&b.height&&b.x>innerWidth/2&&b.top<innerHeight}).map(e=>e.innerText);return JSON.stringify({source,outputs,passed:source.replace(/\\s/g,'')==='constx:number=2' && outputs.some(s=>/^(?:\"usestrict\";)?(?:const|var|let)x=2;?$/.test(s.replace(/\\s/g,'')))})})()":
        @"globalThis.__wptFinished ? JSON.stringify({results:globalThis.__wptResults,userAgent:navigator.userAgent}) : null";
    [view evaluateJavaScript:js
          completionHandler:^(id result,NSError *error) {
        if (!error && (!result || result==[NSNull null])) {
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,20*NSEC_PER_MSEC),dispatch_get_main_queue(),^{ [self capture:view]; }); return;
        }
        if (error || ![result isKindOfClass:[NSString class]]) {
            fprintf(stderr,"WebKit evaluation failed: %s\n",error.description.UTF8String); self.result=1;
        } else {
            puts([(NSString *)result UTF8String]);
            if(self.typescript){
                NSDictionary *record=[NSJSONSerialization JSONObjectWithData:[result dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
                if(![record[@"passed"] boolValue])self.result=1;
            }
            const char *path=getenv("ASTER_REFERENCE_PNG");
            if(path){
                NSString *destination=[NSString stringWithUTF8String:path];
                [view takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *failure){
                    NSBitmapImageRep *bitmap=image?[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation]:nil;
                    NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
                    if(failure || ![png writeToFile:destination atomically:YES])self.result=1;
                    self.finished=YES;stop_app();
                }];
                return;
            }
        }
        self.finished=YES; stop_app();
    }];
}
- (void)drive:(WKWebView *)view index:(NSUInteger)index
{
    if(self.reading && index==self.actions.count){
        NSDictionary *entry=self.reading[@"entry"],*ref=self.reading[@"ref"],*next=self.reading[@"adjacent"],*back=self.reading[@"back"];
        BOOL passed=[ref[@"href"] hasSuffix:@"#ref"] && [back[@"href"] isEqual:ref[@"href"]] &&
            [ref[@"code"] boolValue] && [back[@"code"] boolValue] &&
            [next[@"heading"] containsString:@"计算属性"] && [ref[@"scroll"] doubleValue]>[entry[@"scroll"] doubleValue]+80 &&
            fabs([ref[@"refY"] doubleValue]-[back[@"refY"] doubleValue])<=3 &&
            fabs([ref[@"scroll"] doubleValue]-[back[@"scroll"] doubleValue])<=3;
        self.reading[@"passed"]=@(passed);
        if(!passed)self.result=1;
        NSData *data=[NSJSONSerialization dataWithJSONObject:self.reading options:0 error:nil];
        if(data){fwrite(data.bytes,1,data.length,stdout);putchar('\n');}else self.result=1;
        self.finished=YES;stop_app();return;
    }
    if (index==self.actions.count) { [self capture:view]; return; }
    NSArray *step=self.actions[index];
    NSString *kind=step.firstObject;
    NSWindow *window=view.window;
    NSTimeInterval now=NSProcessInfo.processInfo.systemUptime;
    NSEvent *event=nil;
    NSView *wheelTarget=nil;
    NSString *hoverProbe=NSProcessInfo.processInfo.environment[@"ASTER_REFERENCE_TS_HOVER"];
    if(self.typescript && hoverProbe && [kind isEqual:@"hover-token"]){
        NSString *probe=[NSString stringWithContentsOfFile:hoverProbe encoding:NSUTF8StringEncoding error:nil];
        if(!probe){self.result=1;self.finished=YES;stop_app();return;}
        [view evaluateJavaScript:probe completionHandler:^(NSDictionary *state,NSError *error){
            NSArray *pt=state[@"target"];
            if(error || pt.count!=2){self.result=1;self.finished=YES;stop_app();return;}
            NSMutableArray *steps=[self.actions mutableCopy];
            steps[index]=@[@"move",pt[0],pt[1]];self.actions=steps;[self drive:view index:index];
        }];return;
    }
    if([kind isEqual:@"visible-link"] && self.reading){
        NSString *selector=[step[1] isEqual:@"outline"]?@"a.outline-link[href=\"#ref\"]":@".VPSidebar a[href*=\"/guide/essentials/computed\"]";
        NSString *js=[NSString stringWithFormat:@"(()=>{for(const a of document.querySelectorAll('%@')){const range=document.createRange();range.selectNodeContents(a);const r=range.getBoundingClientRect(),x=r.x+r.width/2,y=r.y+r.height/2;if(r.width&&a.contains(document.elementFromPoint(x,y)))return [x,y]}return null})()",selector];
        [view evaluateJavaScript:js completionHandler:^(id point,NSError *error){
            if(error || ![point isKindOfClass:NSArray.class] || [point count]!=2){self.finished=YES;self.result=1;stop_app();return;}
            NSMutableArray *actions=[self.actions mutableCopy];
            [actions replaceObjectAtIndex:index withObject:@[@"move",point[0],point[1]]];
            [actions insertObject:@[@"down",point[0],point[1]] atIndex:index+1];
            [actions insertObject:@[@"up",point[0],point[1]] atIndex:index+2];
            fprintf(stderr,"LINK %s at %.1f %.1f\n",[step[1] UTF8String],[point[0] doubleValue],[point[1] doubleValue]);
            self.actions=actions;[self drive:view index:index];
        }];return;
    }else if([kind isEqual:@"at"]){
        double wait=fmax(0,self.origin+[step[1] doubleValue]/1000-now);
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(int64_t)(wait*NSEC_PER_SEC)),dispatch_get_main_queue(),^{[self drive:view index:index+1];});
        return;
    } else if([kind isEqual:@"traverse"]){
        WKNavigation *navigation=[step[1] isEqual:@"back"]?[view goBack]:[view goForward];
        if(!navigation){self.result=1;self.finished=YES;stop_app();return;}
    } else if([kind isEqual:@"snapshot"]){
        NSString *folder=NSProcessInfo.processInfo.environment[@"ASTER_REFERENCE_FRAMES"];
        if(!folder || [step[1] rangeOfString:@"^[a-z0-9-]+$" options:NSRegularExpressionSearch].location==NSNotFound){
            self.result=1;self.finished=YES;stop_app();return;
        }
        NSString *path=[[folder stringByAppendingPathComponent:step[1]] stringByAppendingPathExtension:@"png"];
        [view takeSnapshotWithConfiguration:nil completionHandler:^(NSImage *image,NSError *error){
            double end=NSProcessInfo.processInfo.systemUptime;
            NSBitmapImageRep *bitmap=image?[NSBitmapImageRep imageRepWithData:image.TIFFRepresentation]:nil;
            NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
            if(error || ![png writeToFile:path atomically:YES]){self.result=1;self.finished=YES;stop_app();return;}
            fprintf(stderr,"WITNESS %s %.3f %.3f\n",[step[1] UTF8String],now*1000,end*1000);
            if(getenv("ASTER_REFERENCE_STATE")){
                [view evaluateJavaScript:@"JSON.stringify(globalThis.__wptResults)" completionHandler:^(id value,NSError *failure){
                    if(failure || ![value isKindOfClass:NSString.class]){self.result=1;self.finished=YES;stop_app();return;}
                    fprintf(stderr,"APP_STATE %s %s\n",[step[1] UTF8String],[value UTF8String]);
                    [self drive:view index:index+1];
                }];return;
            }
            if(self.typescript && hoverProbe && ([step[1] isEqual:@"hover"] || [step[1] isEqual:@"away"])){
                NSString *probe=[NSString stringWithContentsOfFile:hoverProbe encoding:NSUTF8StringEncoding error:nil];
                [view evaluateJavaScript:probe completionHandler:^(NSDictionary *state,NSError *err){
                    NSData *row=state && !err?[NSJSONSerialization dataWithJSONObject:state options:0 error:nil]:nil;
                    if(!row){self.result=1;self.finished=YES;stop_app();return;}
                    fprintf(stderr,"HOVER %s %.*s\n",[step[1] UTF8String],(int)row.length,(const char *)row.bytes);
                    NSString *text=[state[@"cards"] componentsJoinedByString:@" "];
                    BOOL match=[text rangeOfString:@"^const\\s+x\\s*:\\s*number$" options:NSRegularExpressionSearch].location!=NSNotFound;
                    if([step[1] isEqual:@"hover"]?!match:[state[@"cards"] count]!=0)self.result=1;
                    [self drive:view index:index+1];
                }];return;
            }
            if(self.reading){
                NSString *js=@"(()=>{const h=document.getElementById('ref'),r=h?.getBoundingClientRect();return {href:location.href,scroll:scrollY,heading:document.querySelector('main h1')?.innerText||'',refY:r?.y??null,refVisible:!!(r&&r.bottom>0&&r.y<innerHeight),code:[...document.querySelectorAll('main pre')].some(e=>{const b=e.getBoundingClientRect();return b.height>0&&b.bottom>0&&b.y<innerHeight&&e.innerText.includes('ref(0)')})}})()";
                [view evaluateJavaScript:js completionHandler:^(id state,NSError *err){
                    if(err || ![state isKindOfClass:NSDictionary.class]){self.finished=YES;self.result=1;stop_app();return;}
                    self.reading[step[1]]=state;[self drive:view index:index+1];
                }];return;
            }
            [self drive:view index:index+1];
        }];
        return;
    } else if([kind isEqual:@"wheel"]){
        NSPoint point=NSMakePoint([step[1] doubleValue],view.isFlipped?[step[2] doubleValue]:NSHeight(view.bounds)-[step[2] doubleValue]);
        NSPoint local=[view convertPoint:point toView:nil];
        wheelTarget=[view hitTest:[view convertPoint:point toView:view.superview]] ?: view;
        CGEventRef wheel=CGEventCreateScrollWheelEvent(NULL,kCGScrollEventUnitPixel,1,-[step[3] intValue]);
        if(!wheel){self.result=1;self.finished=YES;stop_app();return;}
        // A CG-backed NSEvent has no window. WebKit's native test driver encodes window coordinates here.
        CGEventSetLocation(wheel,CGPointMake(local.x,NSHeight(NSScreen.screens.firstObject.frame)-local.y));
        CGEventSetIntegerValueField(wheel,kCGScrollWheelEventIsContinuous,1);
        CGEventSetTimestamp(wheel,(uint64_t)(now*NSEC_PER_SEC));
        event=[NSEvent eventWithCGEvent:wheel];CFRelease(wheel);
    } else if ([kind isEqual:@"resize"]) {
        [window setContentSize:NSMakeSize([step[1] doubleValue],[step[2] doubleValue])];
    } else if ([kind isEqual:@"down"] || [kind isEqual:@"up"] || [kind isEqual:@"move"] || [kind isEqual:@"drag"]) {
        CGFloat x=[step[1] doubleValue],y=[step[2] doubleValue];
        NSPoint point=NSMakePoint(x,view.isFlipped?y:NSHeight(view.bounds)-y);
        NSEventType type=[kind isEqual:@"down"]?NSEventTypeLeftMouseDown:[kind isEqual:@"up"]?NSEventTypeLeftMouseUp:
            [kind isEqual:@"drag"]?NSEventTypeLeftMouseDragged:NSEventTypeMouseMoved;
        event=[NSEvent mouseEventWithType:type
            location:[view convertPoint:point toView:nil] modifierFlags:0 timestamp:now
            windowNumber:window.windowNumber context:nil eventNumber:(NSInteger)index+1 clickCount:type==NSEventTypeMouseMoved?0:1 pressure:1];
    } else if ([kind isEqual:@"preedit"] && [window.firstResponder respondsToSelector:@selector(setMarkedText:selectedRange:replacementRange:)]) {
        [(id<NSTextInputClient>)window.firstResponder setMarkedText:step[1] selectedRange:NSMakeRange([step[1] length],0) replacementRange:NSMakeRange(NSNotFound,0)];
    } else if ([kind isEqual:@"select-all"] && self.typescript) {
        for(NSNumber *type in @[@(NSEventTypeKeyDown),@(NSEventTypeKeyUp)]){
            NSEvent *key=[NSEvent keyEventWithType:(NSEventType)type.unsignedIntegerValue location:NSZeroPoint
                modifierFlags:NSEventModifierFlagCommand timestamp:now windowNumber:window.windowNumber context:nil
                characters:@"a" charactersIgnoringModifiers:@"a" isARepeat:NO keyCode:0];
            [window sendEvent:key];
        }
    } else if (([kind isEqual:@"text"] || [kind isEqual:@"commit"]) && [window.firstResponder respondsToSelector:@selector(insertText:replacementRange:)]) {
        [(id<NSTextInputClient>)window.firstResponder insertText:step[1] replacementRange:NSMakeRange(NSNotFound,0)];
    } else if ([kind isEqual:@"key"] && ([step[1] isEqual:@"Tab"] || [step[1] isEqual:@"Escape"] || [step[1] isEqual:@"Enter"])) {
        NSString *chars=[step[1] isEqual:@"Tab"]?@"\t":[step[1] isEqual:@"Escape"]?@"\x1b":@"\r";
        unsigned short code=[step[1] isEqual:@"Tab"]?48:[step[1] isEqual:@"Escape"]?53:36;
        for(NSNumber *type in @[@(NSEventTypeKeyDown),@(NSEventTypeKeyUp)]){
            [window sendEvent:[NSEvent keyEventWithType:(NSEventType)type.unsignedIntegerValue location:NSZeroPoint modifierFlags:0 timestamp:now
                windowNumber:window.windowNumber context:nil characters:chars charactersIgnoringModifiers:chars isARepeat:NO keyCode:code]];
        }
    } else if (([kind isEqual:@"keydown"] || [kind isEqual:@"keyup"]) && [step[1] isEqual:@"Enter"]) {
        event=[NSEvent keyEventWithType:[kind isEqual:@"keydown"]?NSEventTypeKeyDown:NSEventTypeKeyUp
            location:NSZeroPoint modifierFlags:0 timestamp:now windowNumber:window.windowNumber context:nil
            characters:@"\r" charactersIgnoringModifiers:@"\r" isARepeat:NO keyCode:36];
    } else {
        fprintf(stderr,"Unsupported WebKit driver action: %s\n",kind.UTF8String);
        self.result=1;self.finished=YES;stop_app();return;
    }
    if (event) {
        if(getenv("ASTER_REFERENCE_FRAMES"))fprintf(stderr,"WITNESS %s %.3f\n",kind.UTF8String,now*1000);
        if(wheelTarget)[wheelTarget scrollWheel:event];
        else if((hoverProbe || !window.visible) && event.type==NSEventTypeMouseMoved && [view respondsToSelector:@selector(_simulateMouseMove:)])
            [view _simulateMouseMove:event];
        else [window sendEvent:event];
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,50*NSEC_PER_MSEC),dispatch_get_main_queue(),^{
        [self drive:view index:index+1];
    });
}
- (void)webView:(WKWebView *)view didFinishNavigation:(WKNavigation *)navigation
{
    (void)navigation;
    if (self.started || self.publicEntry) return;
    self.started=YES;
    self.origin=NSProcessInfo.processInfo.systemUptime;
    if (self.actions) [self drive:view index:0];
    else [self capture:view];
}
- (void)webView:(WKWebView *)view didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error
{ (void)view; (void)navigation; fprintf(stderr,"WebKit navigation: %s\n",error.description.UTF8String); self.result=1; self.finished=YES; stop_app(); }
- (void)webView:(WKWebView *)view didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error
{ [self webView:view didFailNavigation:navigation withError:error]; }
@end
int main(int argc,const char **argv)
{
    @autoreleasepool {
        BOOL present=argc>=3 && !strcmp(argv[argc-1],"--show-window");
        if (present || (argc>=3 && !strcmp(argv[argc-1],"--background"))) --argc;
        BOOL driven=argc==4 && !strcmp(argv[2],"--actions");
        BOOL typescript=argc==3 && !strcmp(argv[2],"--public-typescript") && !strcmp(argv[1],"https://www.typescriptlang.org/play/");
        BOOL corpus=argc==4 && !strcmp(argv[2],"--public-entry");
        BOOL vue=argc==3 && !strcmp(argv[2],"--public-vue") && !strcmp(argv[1],"https://cn.vuejs.org/guide/essentials/reactivity-fundamentals.html");
        BOOL windowed=driven || corpus || typescript || vue || (argc==3 && !strcmp(argv[2],"--window"));
        if (argc!=2 && !windowed) { fputs("usage: webkit_reference file-or-loopback-http-url [--window | --actions file] [--background | --show-window]\n",stderr); return 2; }
        [NSApplication sharedApplication]; [NSApp setActivationPolicy:present ? NSApplicationActivationPolicyRegular : NSApplicationActivationPolicyProhibited];
        NSURL *url=[NSURL URLWithString:[NSString stringWithUTF8String:argv[1]]];
        BOOL localHTTP=([url.scheme isEqualToString:@"http"] || [url.scheme isEqualToString:@"https"]) &&
            ([@[@"127.0.0.1",@"localhost",@"::1"] containsObject:url.host]);
        if(corpus){
            NSData *data=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[3]]];
            id list=data?[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL]:nil;
            BOOL allowed=NO;
            if([list isKindOfClass:NSArray.class])for(id site in list)
                if([site isKindOfClass:NSDictionary.class] && [site[@"url"] isEqual:url.absoluteString]){allowed=YES;break;}
            if(!allowed || ![url.scheme isEqual:@"https"])return 2;
        }
        if (!corpus && !vue && !typescript && !url.isFileURL && !localHTTP) { fputs("Only local files or loopback HTTP test servers are accepted\n",stderr); return 2; }
        Witness *witness=[Witness new];
        witness.publicEntry=corpus;witness.typescript=typescript;
        if(vue){
            witness.reading=[NSMutableDictionary dictionary];
            witness.actions=@[@[@"at",@1500],@[@"snapshot",@"entry"],@[@"visible-link",@"outline"],
                @[@"at",@5000],@[@"snapshot",@"ref"],@[@"visible-link",@"adjacent"],@[@"at",@14500],
                @[@"snapshot",@"adjacent"],@[@"traverse",@"back"],@[@"at",@20500],@[@"snapshot",@"back"]];
        }
        if (driven) {
            NSData *data=[NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[3]]];
            id steps=data?[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL]:nil;
            if (![steps isKindOfClass:NSArray.class]) return 2;
            for (id step in steps) {
                if (![step isKindOfClass:NSArray.class] || [step count]<2 || ![step[0] isKindOfClass:NSString.class]) return 2;
                if([step[0] isEqual:@"at"]){if([step count]!=2 || ![step[1] isKindOfClass:NSNumber.class] || [step[1] integerValue]<0 || [step[1] integerValue]>30000)return 2;continue;}
                if([step[0] isEqual:@"traverse"]){if([step count]!=2 || ![@[@"back",@"forward"] containsObject:step[1]])return 2;continue;}
                if([step[0] isEqual:@"wheel"]){if([step count]!=4)return 2;for(NSUInteger i=1;i<4;++i)if(![step[i] isKindOfClass:NSNumber.class])return 2;continue;}
                BOOL mouse=[@[@"down",@"up",@"move",@"drag",@"resize"] containsObject:step[0]];
                if (mouse && ([step count]!=3 || ![step[1] isKindOfClass:NSNumber.class] || ![step[2] isKindOfClass:NSNumber.class])) return 2;
                if (!mouse && ([step count]!=2 || ![step[1] isKindOfClass:NSString.class])) return 2;
            }
            witness.actions=steps;
        }
        int width=800,height=480;
        const char *viewport=getenv("ASTER_REFERENCE_VIEWPORT");
        char extra;
        if(viewport && (sscanf(viewport,"%dx%d%c",&width,&height,&extra)!=2 || width<=0 || height<=0))return 2;
        WKWebViewConfiguration *configuration=[WKWebViewConfiguration new];
        NSString *tabPolicy=NSProcessInfo.processInfo.environment[@"ASTER_REFERENCE_TAB_NAVIGATION"];
        if(tabPolicy && ![tabPolicy isEqual:@"all-controls"]){
            fputs("unknown ASTER_REFERENCE_TAB_NAVIGATION\n",stderr);return 2;
        }
        if(tabPolicy)configuration.preferences.tabFocusesLinks=YES;
        BOOL offscreenActivity=!present && [configuration respondsToSelector:@selector(_setBackgroundTextExtractionEnabled:)];
        if(offscreenActivity)[configuration _setBackgroundTextExtractionEnabled:YES];
        if(corpus || vue || typescript)configuration.websiteDataStore=WKWebsiteDataStore.nonPersistentDataStore;
        WKWebView *view=[[WKWebView alloc] initWithFrame:NSMakeRect(0,0,width,height) configuration:configuration]; view.navigationDelegate=witness;
        NSWindow *window=nil;
        if (windowed || present) {
            Class windowClass=present ? NSWindow.class : BackgroundInputWindow.class;
            window=[[windowClass alloc] initWithContentRect:NSMakeRect(100,100,width,height) styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
            if(!present)((BackgroundInputWindow *)window).testKeyboardFocus=tabPolicy!=nil;
            window.title=@"Aster WebKit interaction witness"; window.acceptsMouseMovedEvents=YES; window.contentView=view;
            [NSApp finishLaunching];
            if (present) {
                [window makeKeyAndOrderFront:nil];
                [NSApp activateIgnoringOtherApps:YES];
            }
            [window makeFirstResponder:view];
            if (present) {
                NSDate *activation=[NSDate dateWithTimeIntervalSinceNow:0.5];
                while (activation.timeIntervalSinceNow>0) [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
            }
        }
        fprintf(stderr,"WEBKIT_HOST presentation=%s visible=%d activity=%s\n",present?"window":"background",(int)window.visible,offscreenActivity?"offscreen":"system");
        if(tabPolicy)fprintf(stderr,"WEBKIT_TAB_NAVIGATION all-controls=%d\n",(int)view.configuration.preferences.tabFocusesLinks);
        if(url.isFileURL)[view loadFileURL:url allowingReadAccessToURL:[url URLByDeletingLastPathComponent]];
        else [view loadRequest:[NSURLRequest requestWithURL:url]];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(vue||typescript?75:30)*NSEC_PER_SEC),dispatch_get_main_queue(),^{
            if(!witness.finished){fputs("WebKit witness timed out\n",stderr);witness.result=1;witness.finished=YES;stop_app();}
        });
        [NSApp run];
        if (!present && (window.visible || NSApp.active)) {
            fputs("background reference unexpectedly presented or activated\n",stderr);
            return 1;
        }
        return witness.result;
    }
}
