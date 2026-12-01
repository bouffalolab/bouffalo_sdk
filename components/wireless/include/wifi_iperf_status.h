#pragma once

enum wifi_iperf_status {
    WIFI_IPERF_IDLE,
    WIFI_IPERF_RUNNING,
    WIFI_IPERF_CURRENT_TASK,
};

/* Report whether iperf is running and whether it owns the calling task. */
enum wifi_iperf_status wifi_iperf_status_get(void);
