/**
 * @file lv_demo_widgets_components.c
 *
 */

/*********************
 *      INCLUDES
 *********************/
#include "lv_demo_widgets_components.h"
#if LV_USE_DEMO_WIDGETS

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
 *  GLOBAL VARIABLES
 **********************/
/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void lv_demo_widgets_components_init(widgets_state_t * w)
{
#if LV_USE_DEMO_BENCHMARK && LV_DEMO_BENCHMARK_ALIGNED_FONTS
    LV_FONT_DECLARE(lv_font_benchmark_montserrat_12_aligned)
    LV_FONT_DECLARE(lv_font_benchmark_montserrat_14_aligned)
    LV_FONT_DECLARE(lv_font_benchmark_montserrat_16_aligned)
    LV_FONT_DECLARE(lv_font_benchmark_montserrat_18_aligned)
    LV_FONT_DECLARE(lv_font_benchmark_montserrat_20_aligned)
    LV_FONT_DECLARE(lv_font_benchmark_montserrat_24_aligned)
#define USE_ALIGNED_FONTS
#endif

    if(lv_display_get_horizontal_resolution(w->display) <= 320) w->disp_size = DISP_SMALL;
    else if(lv_display_get_horizontal_resolution(w->display) < 720) w->disp_size = DISP_MEDIUM;
    else w->disp_size = DISP_LARGE;

    w->font_large = LV_FONT_DEFAULT;
    w->font_normal = LV_FONT_DEFAULT;

    if(w->disp_size == DISP_LARGE) {
#ifdef USE_ALIGNED_FONTS
        w->font_large     = &lv_font_benchmark_montserrat_24_aligned;
#elif LV_FONT_MONTSERRAT_24
        w->font_large     = &lv_font_montserrat_24;
#else
        LV_LOG_WARN("LV_FONT_MONTSERRAT_24 or LV_DEMO_BENCHMARK_ALIGNED_FONTS is not enabled for the widgets demo. Using LV_FONT_DEFAULT instead.");
#endif
#ifdef USE_ALIGNED_FONTS
        w->font_normal    = &lv_font_benchmark_montserrat_16_aligned;
#elif LV_FONT_MONTSERRAT_16
        w->font_normal    = &lv_font_montserrat_16;
#else
        LV_LOG_WARN("LV_FONT_MONTSERRAT_16 or LV_DEMO_BENCHMARK_ALIGNED_FONTS is not enabled for the widgets demo. Using LV_FONT_DEFAULT instead.");
#endif
    }
    else if(w->disp_size == DISP_MEDIUM) {
#ifdef USE_ALIGNED_FONTS
        w->font_large     = &lv_font_benchmark_montserrat_20_aligned;
#elif LV_FONT_MONTSERRAT_20
        w->font_large     = &lv_font_montserrat_20;
#else
        LV_LOG_WARN("LV_FONT_MONTSERRAT_20 or LV_DEMO_BENCHMARK_ALIGNED_FONTS is not enabled for the widgets demo. Using LV_FONT_DEFAULT instead.");
#endif
#ifdef USE_ALIGNED_FONTS
        w->font_normal    = &lv_font_benchmark_montserrat_14_aligned;
#elif LV_FONT_MONTSERRAT_14
        w->font_normal    = &lv_font_montserrat_14;
#else
        LV_LOG_WARN("LV_FONT_MONTSERRAT_14 or LV_DEMO_BENCHMARK_ALIGNED_FONTS is not enabled for the widgets demo. Using LV_FONT_DEFAULT instead.");
#endif
    }
    else {   /* w->disp_size == DISP_SMALL */
#ifdef USE_ALIGNED_FONTS
        w->font_large     = &lv_font_benchmark_montserrat_18_aligned;
#elif LV_FONT_MONTSERRAT_18
        w->font_large     = &lv_font_montserrat_18;
#else
        LV_LOG_WARN("LV_FONT_MONTSERRAT_18 or LV_DEMO_BENCHMARK_ALIGNED_FONTS is not enabled for the widgets demo. Using LV_FONT_DEFAULT instead.");
#endif
#ifdef USE_ALIGNED_FONTS
        w->font_normal    = &lv_font_benchmark_montserrat_12_aligned;
#elif LV_FONT_MONTSERRAT_12
        w->font_normal    = &lv_font_montserrat_12;
#else
        LV_LOG_WARN("LV_FONT_MONTSERRAT_12 or LV_DEMO_BENCHMARK_ALIGNED_FONTS is not enabled for the widgets demo. Using LV_FONT_DEFAULT instead.");
#endif
    }
    lv_obj_set_style_text_font(w->tv, w->font_normal, 0);


    lv_style_init(&w->style_title);
    lv_style_set_text_font(&w->style_title, w->font_large);

    lv_style_init(&w->style_text_muted);
    lv_style_set_text_opa(&w->style_text_muted, LV_OPA_50);


    lv_style_init(&w->style_icon);
    lv_style_set_text_color(&w->style_icon, lv_theme_get_color_primary(w->tv));
    lv_style_set_text_font(&w->style_icon, w->font_large);

    lv_style_init(&w->style_bullet);
    lv_style_set_border_width(&w->style_bullet, 0);
    lv_style_set_radius(&w->style_bullet, LV_RADIUS_CIRCLE);

}

lv_obj_t * lv_demo_widgets_title_create(widgets_state_t * w, lv_obj_t * parent, const char * text)
{
    lv_obj_t * label = lv_label_create(parent);
    lv_obj_add_style(label, &w->style_title, 0);
    lv_label_set_text_static(label, text);

    return label;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

#endif /* LV_USE_DEMO_WIDGETS */
