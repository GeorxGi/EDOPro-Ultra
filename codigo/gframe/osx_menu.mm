#include "osx_menu.h"
#include <AvailabilityMacros.h>
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <cmath>
#include <mutex>

#if !defined(MAC_OS_X_VERSION_10_12) || MAC_OS_X_VERSION_MIN_REQUIRED < MAC_OS_X_VERSION_10_12
#define NSEventModifierFlagControl NSControlKeyMask
#define NSEventModifierFlagCommand NSCommandKeyMask
#endif

void (*toggleFullScreenCallback)(void) = NULL;

@interface EdoproHandler : NSObject
-(void)spawn;
-(void)toggle;
@end

@implementation EdoproHandler
-(void)spawn {
	const char* abspath = [[[NSBundle mainBundle] bundlePath] UTF8String];
	char command[256] = "open -n ";
	strcat(command, abspath);
	system(strcat(command, " --args -m"));
}

-(void)toggle {
	[NSApp activateIgnoringOtherApps:YES];
#if defined(__MAC_10_7) && defined(MAC_OS_X_VERSION_10_7) && MAC_OS_X_VERSION_MIN_REQUIRED >= MAC_OS_X_VERSION_10_7
	[[NSApp mainWindow] toggleFullScreen:nil];
#endif
	toggleFullScreenCallback();
}
@end

EdoproHandler* handler;

void EDOPRO_SetupMenuBar(void (*callback)(void)) {
	toggleFullScreenCallback = callback;
	@autoreleasepool {
		// Apparently in a newer version of Irrlicht's CIrrDeviceOSX.mm

		NSString* bundleName = @""; // Cannot actually set the main menu title at runtime
		NSMenu* systemMenuBar = [[[NSMenu alloc] initWithTitle:@"MainMenu"] autorelease];
		NSMenu* appMainMenu = [[[NSMenu alloc] initWithTitle:bundleName] autorelease];
		NSMenu* dockMenu = [[NSApp delegate] applicationDockMenu:NSApp];
		handler = [[EdoproHandler alloc] init];

		NSMenuItem* appMainMenuOpener = [systemMenuBar addItemWithTitle:bundleName action:nil keyEquivalent:@""];
		[systemMenuBar setSubmenu:appMainMenu forItem:appMainMenuOpener];

		NSMenuItem* newWindowItem = [appMainMenu addItemWithTitle:@"New Window" action:@selector(spawn) keyEquivalent:@"n"];
		[newWindowItem setTarget:handler];
		[newWindowItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
		[dockMenu addItem:[newWindowItem copyWithZone:nil]];

		NSMenuItem* fullScreenItem = [appMainMenu addItemWithTitle:@"Toggle Full Screen" action:@selector(toggle) keyEquivalent:@"f"];
		[fullScreenItem setTarget:handler];
		[fullScreenItem setKeyEquivalentModifierMask:NSEventModifierFlagControl+NSEventModifierFlagCommand];
		[dockMenu addItem:[fullScreenItem copyWithZone:nil]];

#if defined(__MAC_10_7) && defined(MAC_OS_X_VERSION_10_7) && MAC_OS_X_VERSION_MIN_REQUIRED >= MAC_OS_X_VERSION_10_7
		NSWindowCollectionBehavior newBehavior = [[NSApp mainWindow] collectionBehavior];
		newBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;
		[[NSApp mainWindow] setCollectionBehavior:newBehavior];
#endif

		NSMenuItem* quitItem = [appMainMenu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
		[quitItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];

		[NSApp setMainMenu:systemMenuBar];
	}
	EDOPRO_InstallScrollHook();
}

void EDOPRO_ToggleFullScreen() {
	[handler toggle];
}

std::string EDOPRO_GetWindowRect(void* _window) {
	NSWindow* Window = (NSWindow*)_window;
	NSString* str = NSStringFromRect(Window.frame);
	return [str UTF8String];
}

void EDOPRO_SetWindowRect(void* _window, const char* rect_string) {
	NSWindow* Window = (NSWindow*)_window;
	NSString* str = [NSString stringWithUTF8String : rect_string];
	NSRect frame = NSRectFromString(str);
	if(frame.size.width && frame.size.height)
		[Window setFrame : frame display : YES];
}

float EDOPRO_GetBackingScaleFactor() {
	@autoreleasepool {
		CGFloat scale = [[NSScreen mainScreen] backingScaleFactor];
		return (scale >= 1.0) ? (float)scale : 1.0f;
	}
}

void EDOPRO_SyncCursor(bool wantIBeam) {
	@autoreleasepool {
		if(![NSApp isActive])
			return;
		NSWindow* win = [NSApp keyWindow];
		if(!win)
			return;
		NSView* view = [win contentView];
		if(!view)
			return;
		NSPoint loc = [win mouseLocationOutsideOfEventStream];
		NSRect bounds = [view bounds];
		// Solo tocar el cursor cuando el puntero esta dentro del area de contenido (sin invadir barra de titulo ni bordes de resize)
		if(!NSPointInRect(loc, NSInsetRect(bounds, 4.0, 4.0)))
			return;
		NSCursor* target = wantIBeam ? [NSCursor IBeamCursor] : [NSCursor arrowCursor];
		if([NSCursor currentCursor] != target)
			[target set];
	}
}

void EDOPRO_SetSwapInterval(void* _context, int interval) {
	@autoreleasepool {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		GLint swap = (interval > 0) ? 1 : 0;
		NSOpenGLContext* ctx = (NSOpenGLContext*)_context;
		NSOpenGLContext* cur = [NSOpenGLContext currentContext];
		if(ctx)
			[ctx setValues:&swap forParameter:NSOpenGLCPSwapInterval];
		if(cur && cur != ctx)
			[cur setValues:&swap forParameter:NSOpenGLCPSwapInterval];
#pragma clang diagnostic pop
	}
}

double EDOPRO_GetDisplayRefreshRate(void* _window) {
	@autoreleasepool {
		NSWindow* win = (NSWindow*)_window;
		if(!win)
			win = [NSApp mainWindow] ? [NSApp mainWindow] : [NSApp keyWindow];
		NSScreen* scr = (win && [win screen]) ? [win screen] : [NSScreen mainScreen];
		if(!scr)
			return 60.0;

		double hz = 0.0;
		if(@available(macOS 12.0, *)) {
			NSInteger maxFps = [scr maximumFramesPerSecond];
			if(maxFps >= 24 && maxFps <= 480)
				hz = (double)maxFps;
		}
		if(hz <= 0.0) {
			NSDictionary* desc = [scr deviceDescription];
			NSNumber* screenNum = desc ? [desc objectForKey:@"NSScreenNumber"] : nil;
			if(screenNum) {
				CGDirectDisplayID did = (CGDirectDisplayID)[screenNum unsignedIntValue];
				CGDisplayModeRef mode = CGDisplayCopyDisplayMode(did);
				if(mode) {
					double modeHz = CGDisplayModeGetRefreshRate(mode);
					CGDisplayModeRelease(mode);
					if(modeHz >= 24.0 && modeHz <= 480.0)
						hz = modeHz;
				}
			}
		}
		return (hz >= 24.0 && hz <= 480.0) ? hz : 60.0;
	}
}

int EDOPRO_GetWindowVisibilityState(void* _window) {
	@autoreleasepool {
		if([NSApp isHidden])
			return 2;
		NSWindow* win = (NSWindow*)_window;
		if(!win)
			win = [NSApp mainWindow] ? [NSApp mainWindow] : [NSApp keyWindow];
		if(!win)
			return 0;
		if([win isMiniaturized] || ![win isVisible])
			return 2;
		if(([win occlusionState] & NSWindowOcclusionStateVisible) == 0)
			return 2;
		if(![NSApp isActive])
			return 1;
		return 0;
	}
}

namespace {
std::mutex g_scrollMutex;
float g_horizPreciseAccum = 0.0f;
float g_horizDiscreteAccum = 0.0f;
bool g_lastScrollHorizontal = false;
bool g_lastScrollPrecise = false;

typedef NSEvent* (*NextEventIMP)(id, SEL, NSEventMask, NSDate*, NSRunLoopMode, BOOL);
NextEventIMP g_origNextEventIMP = nullptr;

NSEvent* EDOPRO_NextEventMatchingMask(id self, SEL _cmd, NSEventMask mask, NSDate* expiration, NSRunLoopMode mode, BOOL dequeue) {
	NSEvent* ev = g_origNextEventIMP ? g_origNextEventIMP(self, _cmd, mask, expiration, mode, dequeue) : nil;
	if(dequeue && ev && [ev type] == NSEventTypeScrollWheel) {
		const BOOL precise = [ev hasPreciseScrollingDeltas];
		const double dx = precise ? ([ev scrollingDeltaX] / 24.0) : [ev scrollingDeltaX];
		const double dy = precise ? ([ev scrollingDeltaY] / 24.0) : [ev scrollingDeltaY];
		if(dx != 0.0 || dy != 0.0) {
			std::lock_guard<std::mutex> lock(g_scrollMutex);
			g_lastScrollPrecise = (precise != NO);
			g_lastScrollHorizontal = (std::fabs(dx) > std::fabs(dy) * 1.15);
			if(dx != 0.0) {
				if(precise)
					g_horizPreciseAccum += (float)dx;
				else
					g_horizDiscreteAccum += (float)dx;
			}
		}
	}
	return ev;
}
} // namespace

void EDOPRO_InstallScrollHook() {
	static dispatch_once_t onceToken;
	dispatch_once(&onceToken, ^{
		Method m = class_getInstanceMethod([NSApplication class], @selector(nextEventMatchingMask:untilDate:inMode:dequeue:));
		if(m)
			g_origNextEventIMP = (NextEventIMP)method_setImplementation(m, (IMP)EDOPRO_NextEventMatchingMask);
	});
}

void EDOPRO_ConsumeHorizontalScroll(float& preciseDelta, float& discreteDelta) {
	EDOPRO_InstallScrollHook();
	std::lock_guard<std::mutex> lock(g_scrollMutex);
	preciseDelta = g_horizPreciseAccum;
	discreteDelta = g_horizDiscreteAccum;
	g_horizPreciseAccum = 0.0f;
	g_horizDiscreteAccum = 0.0f;
}

bool EDOPRO_LastScrollWasHorizontal() {
	std::lock_guard<std::mutex> lock(g_scrollMutex);
	return g_lastScrollHorizontal;
}

bool EDOPRO_LastScrollWasPrecise() {
	std::lock_guard<std::mutex> lock(g_scrollMutex);
	return g_lastScrollPrecise;
}

@interface EdoproDeckPanelDelegate : NSObject<NSOpenSavePanelDelegate>
@end

@implementation EdoproDeckPanelDelegate
-(BOOL)panel:(id)sender shouldEnableURL:(NSURL*)url {
	(void)sender;
	if(!url || ![url isFileURL])
		return NO;
	NSURL* resolved = [url URLByResolvingSymlinksInPath];
	NSURL* target = resolved ? resolved : url;
	NSNumber* isDir = nil;
	NSNumber* isPkg = nil;
	[target getResourceValue:&isDir forKey:NSURLIsDirectoryKey error:nil];
	[target getResourceValue:&isPkg forKey:NSURLIsPackageKey error:nil];
	if([isDir boolValue] && ![isPkg boolValue])
		return YES;
	NSString* ext = [[target pathExtension] lowercaseString];
	return ([ext isEqualToString:@"ydk"] || [ext isEqualToString:@"ydke"]);
}
@end

std::vector<std::string> EDOPRO_OpenDeckFilesDialog(const char* titleUtf8, const char* messageUtf8, const char* promptUtf8) {
	std::vector<std::string> result;
	@autoreleasepool {
		NSWindow* prevWin = [NSApp keyWindow] ? [NSApp keyWindow] : [NSApp mainWindow];
		NSOpenPanel* panel = [NSOpenPanel openPanel];
		EdoproDeckPanelDelegate* delegate = [[[EdoproDeckPanelDelegate alloc] init] autorelease];
		[panel setDelegate:delegate];
		if(titleUtf8 && titleUtf8[0])
			[panel setTitle:[NSString stringWithUTF8String:titleUtf8]];
		if(messageUtf8 && messageUtf8[0])
			[panel setMessage:[NSString stringWithUTF8String:messageUtf8]];
		if(promptUtf8 && promptUtf8[0])
			[panel setPrompt:[NSString stringWithUTF8String:promptUtf8]];
		[panel setCanChooseFiles:YES];
		[panel setCanChooseDirectories:NO];
		[panel setAllowsMultipleSelection:YES];
		[panel setResolvesAliases:YES];
		[panel setTreatsFilePackagesAsDirectories:NO];

		const NSModalResponse resp = [panel runModal];
		[panel setDelegate:nil];
		if(resp == NSModalResponseOK) {
			for(NSURL* url in [panel URLs]) {
				NSString* path = [url path];
				if(path && [path length] > 0)
					result.emplace_back([path UTF8String]);
			}
		}
		if(prevWin)
			[prevWin makeKeyAndOrderFront:nil];
	}
	return result;
}
