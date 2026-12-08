// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_IOS_TEXTLAYOUTDEMO_LYNXTEXTRADEMO_LYNXTEXTRADEMO_TTTEXTVIEW_H_
#define DEMOS_DARWIN_IOS_TEXTLAYOUTDEMO_LYNXTEXTRADEMO_LYNXTEXTRADEMO_TTTEXTVIEW_H_

#import <UIKit/UIKit.h>
#include <textra/textra.h>

NS_ASSUME_NONNULL_BEGIN

@interface TTTextView : UIView

+ (void)TestWithId:(int32_t)id
          onCanvas:(textra_canvas_t*)canvas
    fontCollection:(const textra_text_layout_options_t*)options;
@end

NS_ASSUME_NONNULL_END

#endif  // DEMOS_DARWIN_IOS_TEXTLAYOUTDEMO_LYNXTEXTRADEMO_LYNXTEXTRADEMO_TTTEXTVIEW_H_
