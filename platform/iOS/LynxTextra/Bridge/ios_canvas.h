// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PLATFORM_IOS_LYNXTEXTRA_BRIDGE_IOS_CANVAS_H_
#define PLATFORM_IOS_LYNXTEXTRA_BRIDGE_IOS_CANVAS_H_
#import <UIKit/UIKit.h>
#include <textra/textra.h>

#include <memory>

#import "TTTextDrawerDelegate.h"
void DestroyIOSCanvas(textra_canvas_t* canvas);
using IOSCanvasOwner =
    std::unique_ptr<textra_canvas_t, decltype(&DestroyIOSCanvas)>;
IOSCanvasOwner CreateIOSCanvas(CGContextRef context,
                               id<TTTextDrawerDelegate> drawer = nil);
#endif  // PLATFORM_IOS_LYNXTEXTRA_BRIDGE_IOS_CANVAS_H_
