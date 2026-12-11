/**
 * @file display_dsi_bl618dg.c
 * @brief DSI host hardware access for BL618DG: DSI PLL, clocks, controller and D-PHY through the SDK drivers.
 *
 * Bring-up order: DSI PLL, escape clock and display clock, then controller and D-PHY. The panel is initialized
 * over LP packets after that; the HS video starts when the scanout asks for it.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "bus/dsi/display_dsi_hw.h"
#include "scanout/bl618dg_dpu/display_bl618dg_dpu_clock.h"
#include "bflb_core.h"
#include "bflb_dsi.h"
#include "bl618dg_clock.h"

#define DSI_PCLK_BOOST_FROM 60000000u /**< From this pixel clock on the line buffer is sized with 4 MHz more */
#define DSI_PCLK_BOOST      4000000u

/* The dsipll sheet of 616d_plls_info_20260902 places the VCO in (750, 1500] MHz. */
static void dsi_pll_power_on(uint32_t lane_mbps, uint32_t xtal_mhz)
{
    uint32_t vco_mhz = lane_mbps;
    uint8_t bitclk_div = 1;

    while (vco_mhz <= 750u) {
        vco_mhz *= 2u;
        bitclk_div *= 2u;
    }
    const GLB_DSIPLL_CFG_BASIC_Type basic = {
        .refdiv_ratio = vco_mhz <= 1100u ? 4 : 2,
        /* Speed 2 starts at 760 MHz, with a new band every 130 MHz up to speed 7. */
        .vco_speed = vco_mhz < 760u ? 1u : 2u + (vco_mhz - 760u) / 130u,
        .vco_idac_extra = 2,
        .tdc_dly_sel = vco_mhz <= 1100u ? 1 : 0,
        .dtc_r_sel = vco_mhz <= 1100u ? 2 : 0,
        .lf_alpha_base = 1,
        .lf_alpha_exp = 2,
        .lf_alpha_fast = 1,
        .lf_beta_exp = 3,
        .spd_gain = 2,
        .lms_ext_value = 32,
        .bitclk_div = bitclk_div,
        .resv0_1_0 = 1,
    };
    const GLB_DSIPLL_Cfg_Type pll = {
        .basicCfg = &basic,
        .sdmin = vco_mhz * basic.refdiv_ratio * 2048u / xtal_mhz,
    };

    GLB_DSIPLL_Ref_Clk_Sel(GLB_DSIPLL_REFCLK_XTAL_SOC);
    GLB_Power_On_DSIPLL(&pll, 1);
}

/* mipi_reg_20250411_wyan, rows 19-31. One UI is 1000 / lane_mbps ns.
 * For a time of (ns + ui * UI), the escape clock counts esc_mhz * (ns * lane_mbps + ui * 1000) / scale cycles.
 */
static int dsi_dphy_timing(uint32_t lane_mbps, uint32_t esc_mhz, bflb_dsi_dphy_config_t *phy)
{
    uint32_t scale = 1000u * lane_mbps;
    /* Round the shared HS/CLK prepare time up to the first cycle meeting 40 ns + 4 UI. */
    uint32_t prepare_cycles = ((40u * lane_mbps + 4000u) * esc_mhz + scale - 1u) / scale;
    uint32_t lpx = 50u * esc_mhz / 1000u + 1u;
    uint32_t exit_time = 100u * esc_mhz / 1000u + 1u;

    if (prepare_cycles * 1000u > 95u * esc_mhz || prepare_cycles * scale > (85u * lane_mbps + 6000u) * esc_mhz) {
        return -ENOTSUP;
    }
    *phy = (bflb_dsi_dphy_config_t){
        .time_clk_exit = exit_time,
        .time_clk_trail = 60u * esc_mhz / 1000u + 1u,
        .time_clk_zero = 300u * esc_mhz / 1000u + prepare_cycles + 1u,
        .time_data_exit = exit_time,
        .time_data_prepare = prepare_cycles - 1u,
        /* For the supported rates, 60 ns + 4 UI always exceeds 8 UI. */
        .time_data_trail = (60u * lane_mbps + 4000u) * esc_mhz / scale + 1u,
        .time_data_zero = (145u * lane_mbps + 10000u) * esc_mhz / scale - prepare_cycles + 2u,
        .time_lpx = lpx,
        .time_ta_get = 5u * (lpx + 1u) - 1u,
        .time_ta_go = 4u * (lpx + 1u) - 1u,
        .time_wakeup = 1000u * esc_mhz + 1u,
    };
    return 0;
}

/** @brief DSI data type of the controller for a link format. */
static uint8_t dsi_data_type(display_dsi_format_t format)
{
    switch (format) {
        case DISPLAY_DSI_FMT_RGB565:
            return BFLB_DSI_DATA_RGB565;
        case DISPLAY_DSI_FMT_RGB666:
            return BFLB_DSI_DATA_RGB666;
        default:
            return BFLB_DSI_DATA_RGB888;
    }
}

/** @brief Lane count code of the controller. */
static uint8_t dsi_lane_num(uint8_t lanes)
{
    return lanes == 1 ? BFLB_DSI_LANES_1 : (lanes == 2 ? BFLB_DSI_LANES_2 : BFLB_DSI_LANES_4);
}

int display_dsi_hw_init(display_dsi_host_t *host)
{
    host->dsi = bflb_device_get_by_name(host->cfg.dev ? host->cfg.dev : "dsi");
    return host->dsi ? 0 : -ENODEV;
}

int display_dsi_hw_open(display_dsi_host_t *host, const display_video_mode_t *video, uint8_t vc)
{
    const display_dsi_link_t *link = &video->dsi;
    display_bl618dg_dpu_clk_t clk;
    bflb_dsi_dphy_config_t phy;
    uint32_t xtal_hz = Clock_System_Clock_Get(BL_SYSTEM_CLOCK_XTAL);
    uint32_t xtal_mhz = xtal_hz / 1000000u;
    uint32_t lane_mask = BFLB_DSI_LANE_CLOCK;

    if ((xtal_hz != 40000000u && xtal_hz != 52000000u) || link->lane_mbps <= 100u || link->lane_mbps >= 1500u) {
        return -ENOTSUP;
    }
    if (link->phy) {
        phy = (bflb_dsi_dphy_config_t){
            .time_clk_zero = link->phy->clk_zero,
            .time_clk_trail = link->phy->clk_trail,
            .time_clk_exit = link->phy->clk_exit,
            .time_data_zero = link->phy->data_zero,
            .time_data_trail = link->phy->data_trail,
            .time_data_exit = link->phy->data_exit,
            .time_data_prepare = link->phy->data_prepare,
            .time_ta_go = link->phy->ta_go,
            .time_ta_get = link->phy->ta_get,
            .time_req_ready = link->phy->req_ready,
            .time_lpx = link->phy->lpx,
            .time_wakeup = link->phy->wakeup,
        };
    } else if (dsi_dphy_timing(link->lane_mbps, xtal_mhz, &phy)) {
        return -ENOTSUP;
    }
    if (display_bl618dg_dpu_clock_select(Clock_System_Clock_Get(BL_SYSTEM_CLOCK_XCLK), video->clock_hz, &clk)) {
        return -ENOTSUP;
    }

    /* Validate the new timing before taking down the current link. */
    if (host->video) {
        display_dsi_hw_close(host);
    } else {
        GLB_Power_Off_DSIPLL();
    }
    dsi_pll_power_on(link->lane_mbps, xtal_mhz);
    GLB_Set_DSI_ESC_CLK(1, 0, 0); /* XTAL, divide by 1 */
    GLB_Set_Display_CLK(ENABLE, (uint8_t)clk.src, clk.div);

    bflb_dsi_config_t cfg = {
        .virtual_chan = vc,
        .lane_num = dsi_lane_num(link->lanes),
        .lane_order = (uint8_t)host->cfg.lane_order,
        .data_type = dsi_data_type(link->format),
        .sync_type = BFLB_DSI_HS_SYNC_EVENT_MODE,
        .vsa = (uint8_t)video->vsw,
        .vfp = (uint8_t)video->vfp,
    };

    bflb_dsi_init(host->dsi, &cfg);
    bflb_dsi_phy_reset(host->dsi);
    bflb_dsi_phy_enable(host->dsi);
    bflb_dsi_phy_config(host->dsi, &phy);

    /* The clock lane is always on; data lanes are enabled from lane 0 up */
    for (uint8_t i = 0; i < link->lanes; i++) {
        lane_mask |= BFLB_DSI_LANE_DATA0 << i;
    }
    bflb_dsi_phy_enable_lanes(host->dsi, lane_mask);
    return 0;
}

void display_dsi_hw_close(display_dsi_host_t *host)
{
    bflb_dsi_phy_hs_mode_stop(host->dsi);
    bflb_dsi_deinit(host->dsi);
    GLB_Power_Off_DSIPLL();
}

int display_dsi_hw_send(display_dsi_host_t *host, uint8_t type, bool is_long, uint8_t vc, const uint8_t *payload,
                        uint16_t len)
{
    const bflb_dsi_lpdt_msg_t msg = {
        .virtual_chan = vc,
        .data_type = type,
        .tx_len = len,
        .tx_buf = payload,
    };

    return is_long ? bflb_dsi_lpdt_send_long_packet(host->dsi, &msg) : bflb_dsi_lpdt_send_short_packet(host->dsi, &msg);
}

void display_dsi_hw_hs_start(display_dsi_host_t *host, const display_video_mode_t *video)
{
    /* The pixel clock is read back from the display clock that was set up when the link was opened */
    uint32_t pixel_clock = Clock_Peripheral_Clock_Get(BL_PERIPHERAL_CLOCK_DISPLAY);
    /* The line buffer calculation needs the width as a multiple of 4; the timing uses the real width */
    uint32_t lb_width = ((uint32_t)video->width + 3u) & ~3u;

    if (pixel_clock >= DSI_PCLK_BOOST_FROM) {
        pixel_clock += DSI_PCLK_BOOST;
    }
    bflb_dsi_set_line_buffer_threshold(host->dsi, lb_width, pixel_clock, (uint32_t)video->dsi.lane_mbps * 1000000u,
                                       dsi_data_type(video->dsi.format), dsi_lane_num(video->dsi.lanes));
    bflb_dsi_phy_hs_mode_start(host->dsi);
}

int display_dsi_hw_hs_stop(display_dsi_host_t *host)
{
    return bflb_dsi_phy_hs_mode_stop(host->dsi);
}
