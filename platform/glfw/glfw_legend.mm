#include "glfw_legend.hpp"

#import <AppKit/AppKit.h>

#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

namespace {

constexpr CGFloat kMargin = 12.0;
constexpr CGFloat kPadding = 8.0;

// One legend for the app's one window. Written without retain or release, so it holds under ARC and
// manual counting alike: the panel and its view live as long as the app.
NSPanel *legend = nil;
NSTextField *label = nil;

void place(NSWindow *parent) {
  const NSRect content = [parent contentRectForFrameRect:parent.frame];
  [legend setFrameOrigin:NSMakePoint(NSMinX(content) + kMargin, NSMinY(content) + kMargin)];
}

void create(NSWindow *parent) {
  legend = [[NSPanel alloc]
      initWithContentRect:NSZeroRect
                styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
                  backing:NSBackingStoreBuffered
                    defer:NO];
  legend.opaque = NO;
  legend.backgroundColor = NSColor.clearColor;
  legend.hasShadow = NO;
  legend.ignoresMouseEvents = YES;
  legend.hidesOnDeactivate = NO;
  legend.releasedWhenClosed = NO;

  NSView *box = [[NSView alloc] initWithFrame:NSZeroRect];
  box.wantsLayer = YES;
  box.layer.backgroundColor = [NSColor colorWithWhite:0.0 alpha:0.6].CGColor;
  box.layer.cornerRadius = 6.0;
  legend.contentView = box;

  label = [NSTextField labelWithString:@""];
  label.font = [NSFont monospacedSystemFontOfSize:12.0 weight:NSFontWeightRegular];
  label.textColor = NSColor.whiteColor;
  [box addSubview:label];

  // A child window follows its parent's moves, not a resize from the left or bottom edge.
  [NSNotificationCenter.defaultCenter addObserverForName:NSWindowDidResizeNotification
                                                  object:parent
                                                   queue:nil
                                              usingBlock:^(NSNotification *) {
                                                place(parent);
                                              }];
}

}  // namespace

void setGLFWLegend(GLFWwindow *window, const std::string &text) {
  @autoreleasepool {
    NSWindow *parent = glfwGetCocoaWindow(window);
    if (text.empty()) {
      if (legend.parentWindow) [legend.parentWindow removeChildWindow:legend];
      [legend orderOut:nil];
      return;
    }
    if (!legend) create(parent);

    label.stringValue = [NSString stringWithUTF8String:text.c_str()];
    [label sizeToFit];
    [label setFrameOrigin:NSMakePoint(kPadding, kPadding)];
    [legend setContentSize:NSMakeSize(NSWidth(label.frame) + 2 * kPadding,
                                      NSHeight(label.frame) + 2 * kPadding)];
    place(parent);
    if (legend.parentWindow != parent) [parent addChildWindow:legend ordered:NSWindowAbove];
  }
}
