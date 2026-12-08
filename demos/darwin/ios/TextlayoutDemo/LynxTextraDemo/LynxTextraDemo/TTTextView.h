// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef DEMOS_DARWIN_IOS_TEXTLAYOUTDEMO_LYNXTEXTRADEMO_LYNXTEXTRADEMO_TTTEXTVIEW_H_
#define DEMOS_DARWIN_IOS_TEXTLAYOUTDEMO_LYNXTEXTRADEMO_LYNXTEXTRADEMO_TTTEXTVIEW_H_

#import <UIKit/UIKit.h>
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/fontmgr_collection.h"

NS_ASSUME_NONNULL_BEGIN

using namespace tttext;

@interface TTTextView : UIView

+ (void)TestWithId:(int32_t)id
          onCanvas:(Canvas*)canvas
    fontCollection:(FontmgrCollection*)font_collection;
@end

NS_ASSUME_NONNULL_END

#endif  // DEMOS_DARWIN_IOS_TEXTLAYOUTDEMO_LYNXTEXTRADEMO_LYNXTEXTRADEMO_TTTEXTVIEW_H_
