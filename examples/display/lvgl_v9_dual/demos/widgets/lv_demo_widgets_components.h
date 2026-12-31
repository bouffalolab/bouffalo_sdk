/**
 * @file lv_demo_widgets_components.h
 *
 */

#ifndef LV_DEMO_WIDGETS_COMPONENTS_H
#define LV_DEMO_WIDGETS_COMPONENTS_H

#ifdef __cplusplus
extern "C" {
#endif

/*********************
 *      INCLUDES
 *********************/
#include "lvgl.h"

#if LV_USE_DEMO_WIDGETS

/*********************
 *      DEFINES
 *********************/

/**********************
 *      TYPEDEFS
 **********************/

typedef enum {
    DISP_SMALL,
    DISP_MEDIUM,
    DISP_LARGE,
} disp_size_t;

typedef struct {
    lv_display_t * display;
    lv_obj_t * tv;
    lv_obj_t * keyboard;
    lv_obj_t * calendar;
    lv_obj_t * chart1;
    lv_obj_t * chart2;
    lv_chart_series_t * ser1;
    lv_chart_series_t * ser3;
    disp_size_t disp_size;
    const lv_font_t * font_large;
    const lv_font_t * font_normal;
    lv_style_t style_title;
    lv_style_t style_text_muted;
    lv_style_t style_icon;
    lv_style_t style_bullet;
    uint32_t sessions[3];
    bool session_falling[3];
    lv_style_t speed_arcs[2];
    lv_style_t speed_ticks[2];
} widgets_state_t;

void lv_demo_widgets_components_init(widgets_state_t * w);
lv_obj_t * lv_demo_widgets_title_create(widgets_state_t * w, lv_obj_t * parent, const char * text);

/**********************
 *      MACROS
 **********************/

#endif /* LV_USE_DEMO_WIDGETS */

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_DEMO_WIDGETS_COMPONENTS_H*/
