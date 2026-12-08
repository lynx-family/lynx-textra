/**
 * @file main.c
 *
 */

/*********************
 *      INCLUDES
 *********************/

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE /* needed for usleep() */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <textra/textra.h>

#include <cstring>

#ifdef _MSC_VER
#include <Windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif
#include <SDL.h>

#include "hal/hal.h"
#include "lvgl.h"

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/

/**********************
 *  STATIC VARIABLES
 **********************/

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

#define CANVAS_WIDTH 300
#define CANVAS_HEIGHT 200

static void timer_cb(lv_timer_t* timer) {
  textra_text_layout_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_LVGL;
  textra_text_layout_t* engine = nullptr;
  if (textra_text_layout_create(&options, &engine)) return;
  textra_paragraph_t* paragraph = nullptr;
  textra_paragraph_options_t paragraph_options{};
  paragraph_options.struct_size = sizeof(paragraph_options);
  textra_paragraph_create(&paragraph_options, &paragraph);
  textra_style_t* style = nullptr;
  textra_style_create(&style);
  textra_style_set_text_size(style, 24);
  textra_style_set_foreground_color(style, TEXTRA_COLOR_RED);
  const char text[] = "hello world~~ 中国人";
  textra_paragraph_add_text_run(paragraph, style, text, sizeof(text) - 1);
  textra_layout_region_options_t region_options{};
  region_options.struct_size = sizeof(region_options);
  region_options.width = CANVAS_WIDTH;
  region_options.height = CANVAS_HEIGHT;
  region_options.width_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  region_options.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
  textra_layout_region_t* region = nullptr;
  textra_layout_region_create(&region_options, &region);
  textra_text_context_t* context = nullptr;
  textra_text_context_create(&context);
  textra_layout_flow_t flow;
  auto status =
      textra_text_layout_layout(engine, paragraph, region, context, &flow);
  lv_obj_t* canvas = (lv_obj_t*)lv_timer_get_user_data(timer);
  lv_layer_t layer;
  lv_canvas_init_layer(canvas, &layer);
  lv_canvas_fill_bg(canvas, lv_color_white(), LV_OPA_COVER);
  textra_canvas_t record{};
  record.struct_size = sizeof(record);
  record.backend = options.backend;
  record.native_canvas = &layer;
  if (!status && !textra_native_canvas_callbacks_initialize(&record)) {
    textra_layout_drawer_options_t draw{};
    draw.struct_size = sizeof(draw);
    draw.canvas = &record;
    textra_layout_drawer_t* drawer = nullptr;
    if (!textra_layout_drawer_create(&draw, &drawer)) {
      textra_layout_drawer_draw_region(drawer, region);
      textra_layout_drawer_destroy(drawer);
    }
    record.callbacks->destroy(record.native_canvas);
  }
  lv_canvas_finish_layer(canvas, &layer);
  textra_text_context_destroy(context);
  textra_layout_region_destroy(region);
  textra_paragraph_destroy(paragraph);
  textra_style_destroy(style);
  textra_text_layout_destroy(engine);
}

void lv_example_canvas_11(void) {
  /*Create a buffer for the canvas*/
  LV_DRAW_BUF_DEFINE_STATIC(draw_buf, CANVAS_WIDTH, CANVAS_HEIGHT,
                            LV_COLOR_FORMAT_ARGB8888);
  LV_DRAW_BUF_INIT_STATIC(draw_buf);

  lv_obj_t* canvas = lv_canvas_create(lv_screen_active());
  lv_obj_set_size(canvas, CANVAS_WIDTH, CANVAS_HEIGHT);

  lv_obj_center(canvas);

  lv_canvas_set_draw_buf(canvas, &draw_buf);

  lv_timer_create(timer_cb, 16, canvas);
}

#if LV_USE_OS != LV_OS_FREERTOS

int main(int argc, char** argv) {
  (void)argc; /*Unused*/
  (void)argv; /*Unused*/

  /*Initialize LVGL*/
  lv_init();

  /*Initialize the HAL (display, input devices, tick) for LVGL*/
  sdl_hal_init(320, 480);

  /* Run the default demo */
  /* To try a different demo or example, replace this with one of: */
  /* - lv_demo_benchmark(); */
  /* - lv_demo_stress(); */
  /* - lv_example_label_1(); */
  /* - etc. */
  lv_example_canvas_11();
  // lv_demo_widgets();

  while (1) {
    /* Periodically call the lv_task handler.
     * It could be done in a timer interrupt or an OS task too.*/
    uint32_t sleep_time_ms = lv_timer_handler();
    if (sleep_time_ms == LV_NO_TIMER_READY) {
      sleep_time_ms = LV_DEF_REFR_PERIOD;
    }
#ifdef _MSC_VER
    Sleep(sleep_time_ms);
#else
    usleep(sleep_time_ms * 1000);
#endif
  }

  return 0;
}

#endif

/**********************
 *   STATIC FUNCTIONS
 **********************/

#if LV_ENABLE_GLOBAL_CUSTOM
#include <lvgl/src/core/lv_global.h>
extern "C" {
static lv_global_t textra_demo_lvgl_global;
lv_global_t* lv_global_default(void) { return &textra_demo_lvgl_global; }
}
#endif
