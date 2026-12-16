// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

package com.lynx.textra;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import junit.framework.TestCase;

public class HostCompatibilityTest extends TestCase {
  public void testRepeatedImportsShareOnlyIdenticalTypefaces() {
    JavaFontManager manager = new JavaFontManager(0);
    Typeface regular = Typeface.DEFAULT;
    int first = manager.importTypeface(regular);
    int bold = manager.importTypeface(Typeface.DEFAULT_BOLD);
    assertTrue(first != bold);
    for (int i = 0; i < 10000; ++i) {
      assertEquals(first, manager.importTypeface(regular));
    }
    assertSame(regular, manager.GetTypefaceByIndex(first).mTypeface);
    assertSame(Typeface.DEFAULT_BOLD, manager.GetTypefaceByIndex(bold).mTypeface);
  }

  private static class RecordingCanvas extends Canvas {
    int fills;
    int strokes;

    @Override
    public void drawRect(float left, float top, float right, float bottom, Paint paint) {
      if (paint.getStyle() != Paint.Style.STROKE)
        ++fills;
      if (paint.getStyle() != Paint.Style.FILL)
        ++strokes;
    }
  }

  private static BBufferInputStream rect(int fill, int stroke) {
    ByteBuffer bytes = ByteBuffer.allocate(37).order(ByteOrder.LITTLE_ENDIAN);
    bytes.putFloat(0).putFloat(0).putFloat(10).putFloat(10);
    bytes.putFloat(1).putInt(fill).putInt(stroke).putFloat(14).putFloat(0);
    bytes.put((byte) 0xc0);
    return new BBufferInputStream(bytes.array());
  }

  public void testZeroColorsDoNotIssueExtraDraws() throws IOException {
    JavaCanvasHelper helper = new JavaCanvasHelper(new JavaFontManager(0));
    RecordingCanvas canvas = new RecordingCanvas();
    helper.canvas_ = canvas;
    helper.drawRect(rect(0xff123456, 0));
    assertEquals(1, canvas.fills);
    assertEquals(0, canvas.strokes);
    helper.drawRect(rect(0, 0xffabcdef));
    assertEquals(1, canvas.fills);
    assertEquals(1, canvas.strokes);
    helper.drawRect(rect(0, 0));
    assertEquals(1, canvas.fills);
    assertEquals(1, canvas.strokes);
  }
}
