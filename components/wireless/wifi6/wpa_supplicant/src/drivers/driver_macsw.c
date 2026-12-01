/*
 * Driver interface for MACSW platform
 *
 * This software may be distributed under the terms of the BSD license.
 * See README for more details.
 */

#include "includes.h"

#include "common.h"
#include "driver.h"
#include "eloop.h"
#include "cfgmacsw.h"
#include "fhost.h"
#include "fhost_api.h"
#include "net_al.h"
#include "fhost_wpa.h"
#ifdef CONFIG_WIFI_WDS
#include "fhost_wds.h"
#endif

#include "macsw.h"

#include "common/ieee802_11_common.h"
#include "wifi_mgmr_ext.h"

#include "eloop_rtos.h"
#include "driver_macsw_priv.h"
#include "wpa_supplicant_i.h"


#if MACSW_WFA
/* Sentinel symbol for CI verification: nm <elf> | grep __ci_wfa_sentinel */
volatile int __ci_wfa_sentinel = 1;
#endif

#define TX_FRAME_TO_MS 300

#define MAC_FMT "%02X:%02X:%02X:%02X:%02X:%02X"
#define MAC_LIST(arr) (arr)[0], (arr)[1], (arr)[2], (arr)[3], (arr)[4], (arr)[5]

/**
 * Structure allocated for each frame sent by wpa_supplicant (@ref wpa_macsw_driver_init_tx_frame)
 * and freed once tx status is received (@ref wpa_macsw_driver_release_tx_frame).
 */
struct wpa_mac_tx_frame {
	// pointer to driver interface data
	struct wpa_macsw_driver_itf_data *drv;
	/* Immutable identity across the WIFI-task -> WPA-task handoff. */
	u32 vif_epoch;
	u32 peer_epoch;
	u32 assoc_cookie;
	// frame data length
	size_t data_len;
	// eapol frame
	bool eapol;
	/* Also guard the absence of a peer/cookie for rejection responses. */
	bool assoc_response;
	// dst addr (only for eapol)
	u8 dst_addr[ETH_ALEN];
	// frame data, actual buffer allocated is data_len bytes long
	u8 data[0];
};

struct wpa_macsw_driver_scan_res {
	struct dl_list list;
	struct wpa_scan_res *res;
};

enum wpa_macsw_driver_status {
	MACSW_ASSOCIATED = BIT(0),
	MACSW_DISASSOC_PENDING = BIT(1),
	MACSW_COMPLETED = BIT(2),
	MACSW_AP_STARTED = BIT(3),
	MACSW_INITIALIZED = BIT(4),
	MACSW_SCANNING = BIT(5),
	MACSW_EXT_AUTH = BIT(6),
	MACSW_RESTORE_UNKNOWN = BIT(7),
	/* Set only after associate is accepted, so the Auth/Assoc watchdog can deauth
	 * before MACSW reports a BSSID. Cleared on connect, disconnect, and deauth. */
	MACSW_CONNECTING = BIT(8),
};

struct macsw_tx_peer {
	u8 addr[ETH_ALEN];
	u32 epoch;
	u32 assoc_cookie;
};

struct macsw_tx_vif {
	u32 epoch;
	struct macsw_tx_peer peers[MACSW_REMOTE_STA_MAX];
};

/* Only the WPA task updates this sidecar. A driver/VIF pointer or station
 * index can be reused while a TX status is still queued, so neither is an
 * identity. Tokens survive driver reinitialization and never wrap. */
static struct macsw_tx_vif macsw_tx_vifs[MACSW_VIRT_DEV_MAX];
static u32 macsw_tx_token;

static u32 macsw_tx_next_token(void)
{
	if (macsw_tx_token == (u32) -1)
		return 0;
	return ++macsw_tx_token;
}

static int macsw_tx_vif_renew(struct wpa_macsw_driver_itf_data *drv)
{
	struct macsw_tx_vif *vif = &macsw_tx_vifs[drv->fhost_vif_idx];

	os_memset(vif, 0, sizeof(*vif));
	vif->epoch = macsw_tx_next_token();
	return vif->epoch ? 0 : -1;
}

static struct macsw_tx_peer *
macsw_tx_peer_find(struct wpa_macsw_driver_itf_data *drv, const u8 *addr,
		   int allow_free)
{
	struct macsw_tx_vif *vif = &macsw_tx_vifs[drv->fhost_vif_idx];
	struct macsw_tx_peer *free_peer = NULL;
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(vif->peers); i++) {
		struct macsw_tx_peer *peer = &vif->peers[i];

		if (peer->epoch && os_memcmp(peer->addr, addr, ETH_ALEN) == 0)
			return peer;
		if (!peer->epoch && !free_peer)
			free_peer = peer;
	}
	return allow_free ? free_peer : NULL;
}

// For STA only accept action frames
#define STA_MGMT_RX_FILTER ~CO_BIT(WLAN_FC_STYPE_ACTION)

// WFA OBSS detection needs neighboring Beacons to reach hostapd.
#if MACSW_WFA
#define AP_MGMT_RX_FILTER 0
#else
// For ordinary AP builds accept everything except Beacon.
#define AP_MGMT_RX_FILTER CO_BIT(WLAN_FC_STYPE_BEACON)
#endif

#if MACSW_MESH_EN
// Conversion table BETWEEN MESH_STATE defined in WPA and MAC
const int mesh_state_conversion[8] = {-1,
				      MESH_MPM_IDLE,
				      MESH_MPM_OPN_SNT,
				      MESH_MPM_OPN_RCVD,
				      MESH_MPM_CNF_RCVD,
				      MESH_MPM_ESTAB,
				      MESH_MPM_HOLDING,
				      -1
};
#endif

static int wpa_macsw_driver_vif_update(struct wpa_macsw_driver_itf_data *drv,
					int type, int p2p);

/******************************************************************************
 * Hostapd to cfgmacsw type conversion and utils functions
 *****************************************************************************/
static void macsw_to_hostapd_channel(struct mac_chan_def *macsw,
				    struct hostapd_channel_data *hostapd)
{
	u8 channel;

	memset(hostapd, 0, sizeof(*hostapd));

	hostapd->freq = macsw->freq;
	if (ieee80211_freq_to_chan(hostapd->freq, &channel) != NUM_HOSTAPD_MODES)
		hostapd->chan = channel;
	hostapd->flag = 0;
	hostapd->dfs_cac_ms = 0;
	hostapd->max_tx_power = macsw->tx_power;

	if (macsw->flags & CHAN_NO_IR) {
		hostapd->flag |= HOSTAPD_CHAN_NO_IR;
		hostapd->flag |= HOSTAPD_CHAN_RADAR | HOSTAPD_CHAN_DFS_USABLE;
		hostapd->dfs_cac_ms = 60000;
	}
	if (macsw->flags & CHAN_RADAR)
		hostapd->flag |= HOSTAPD_CHAN_RADAR;
	if (macsw->flags & CHAN_DISABLED) {
		hostapd->flag |= HOSTAPD_CHAN_DISABLED;
	}

	// TODO, update this accordingly to regulatory
	hostapd->allowed_bw = ~0;

	dl_list_init(&hostapd->survey_list);
}

static struct hostapd_channel_data *
macsw_get_mode_channel(struct hostapd_hw_modes *mode, int freq)
{
	int i;

	for (i = 0; i < mode->num_channels; i++) {
		struct hostapd_channel_data *chan = &mode->channels[i];

		if (chan->freq == freq &&
		    !(chan->flag & HOSTAPD_CHAN_DISABLED))
			return chan;
	}

	return NULL;
}

static void macsw_set_5g_channel_width_flags(struct hostapd_hw_modes *mode,
					      u8 max_bw)
{
	static const int center_freqs_80mhz[] = {
		5210, 5290, 5530, 5610, 5690, 5775, 5855
	};
	static const unsigned int vht80_flags[] = {
		HOSTAPD_CHAN_VHT_10_70,
		HOSTAPD_CHAN_VHT_30_50,
		HOSTAPD_CHAN_VHT_50_30,
		HOSTAPD_CHAN_VHT_70_10,
	};
	size_t i;

	if (max_bw < PHY_CHNL_BW_40)
		return;

	for (i = 0; i < ARRAY_SIZE(center_freqs_80mhz); i++) {
		int pair;
		size_t pos;

		for (pair = 0; pair < 2; pair++) {
			int lower_freq = center_freqs_80mhz[i] - 30 + pair * 40;
			struct hostapd_channel_data *lower;
			struct hostapd_channel_data *upper;

			lower = macsw_get_mode_channel(mode, lower_freq);
			upper = macsw_get_mode_channel(mode, lower_freq + 20);
			if (!lower || !upper)
				continue;
			lower->flag |= HOSTAPD_CHAN_HT40PLUS;
			lower->allowed_bw |= HOSTAPD_CHAN_WIDTH_40P;
			upper->flag |= HOSTAPD_CHAN_HT40MINUS;
			upper->allowed_bw |= HOSTAPD_CHAN_WIDTH_40M;
		}

		if (max_bw < PHY_CHNL_BW_80)
			continue;

		for (pos = 0; pos < ARRAY_SIZE(vht80_flags); pos++) {
			int freq = center_freqs_80mhz[i] - 30 + pos * 20;

			if (!macsw_get_mode_channel(mode, freq))
				break;
		}
		if (pos != ARRAY_SIZE(vht80_flags))
			continue;

		for (pos = 0; pos < ARRAY_SIZE(vht80_flags); pos++) {
			int freq = center_freqs_80mhz[i] - 30 + pos * 20;
			struct hostapd_channel_data *chan;

			chan = macsw_get_mode_channel(mode, freq);
			chan->flag |= vht80_flags[pos];
			chan->allowed_bw |= HOSTAPD_CHAN_WIDTH_80;
		}
	}
}

static void hostapd_to_macsw_op_channel(struct hostapd_freq_params *hostapd,
				       struct mac_chan_op *macsw)
{
	macsw->band = (hostapd->mode == HOSTAPD_MODE_IEEE80211A) ? PHY_BAND_5G : PHY_BAND_2G4;
	macsw->prim20_freq = hostapd->freq;
	macsw->center1_freq = hostapd->center_freq1;
	macsw->center2_freq = hostapd->center_freq2;
	switch (hostapd->bandwidth)
	{
	case 160:
		macsw->type = PHY_CHNL_BW_160;
		break;
	case 80:
		if (macsw->center2_freq)
			macsw->type = PHY_CHNL_BW_80P80;
		else
			macsw->type = PHY_CHNL_BW_80;
		break;
	case 40:
		macsw->type = PHY_CHNL_BW_40;
		break;
	case 20:
		macsw->type = PHY_CHNL_BW_20;
		break;
	default:
		// HT channel without center freq / bandwidth set
		if (hostapd->sec_channel_offset) {
			macsw->type = PHY_CHNL_BW_40;
			macsw->center1_freq = macsw->prim20_freq  + 10 * hostapd->sec_channel_offset;
		} else {
			macsw->type = PHY_CHNL_BW_20;
			macsw->center1_freq = macsw->prim20_freq;
		}
		break;
	}
	macsw->tx_power = 0;
	macsw->flags = 0;
}

static int hostapd_to_macsw_cipher(enum wpa_alg alg, size_t key_len)
{
	switch (alg) {
	case WPA_ALG_WEP:
		if (key_len == 5)
			return MAC_CIPHER_WEP40;
		return MAC_CIPHER_WEP104;
	case WPA_ALG_TKIP:
		return MAC_CIPHER_TKIP;
	case WPA_ALG_CCMP:
		return MAC_CIPHER_CCMP;
	case WPA_ALG_BIP_CMAC_128:
		return MAC_CIPHER_BIP_CMAC_128;
	case WPA_ALG_SMS4:
		return MAC_CIPHER_WPI_SMS4;
	case WPA_ALG_GCMP:
		return MAC_CIPHER_GCMP_128;
	case WPA_ALG_CCMP_256:
		return MAC_CIPHER_CCMP_256;
	case WPA_ALG_GCMP_256:
		return MAC_CIPHER_GCMP_256;
	case WPA_ALG_BIP_GMAC_128:
	case WPA_ALG_BIP_GMAC_256:
	case WPA_ALG_BIP_CMAC_256:
	case WPA_ALG_KRK:
	case WPA_ALG_NONE:
		return MAC_CIPHER_INVALID;
	}

	return MAC_CIPHER_INVALID;
}

#define MAC_AUTH_ALGO_INVALID 0xffff
static int hostapd_to_macsw_auth_alg(int auth_alg)
{
	switch (auth_alg)
	{
	case WPA_AUTH_ALG_OPEN:
		return  MAC_AUTH_ALGO_OPEN;
	case WPA_AUTH_ALG_SHARED:
		return MAC_AUTH_ALGO_SHARED;
	case WPA_AUTH_ALG_FT:
		return MAC_AUTH_ALGO_FT;
	case WPA_AUTH_ALG_SAE:
		return MAC_AUTH_ALGO_SAE;
	case WPA_AUTH_ALG_LEAP:
	default:
		return MAC_AUTH_ALGO_INVALID;
	}
}

static void macsw_to_hostapd_he_capab(struct mac_hecapability *macsw,
				     struct he_capabilities *hostapd)
{
	hostapd->he_supported = 1;
	os_memcpy(hostapd->phy_cap, macsw->phy_cap_info, HE_MAX_PHY_CAPAB_SIZE);
	os_memcpy(hostapd->mac_cap, macsw->mac_cap_info, HE_MAX_MAC_CAPAB_SIZE);
	os_memcpy(hostapd->mcs, &macsw->mcs_supp, HE_MAX_MCS_CAPAB_SIZE);
	os_memcpy(hostapd->ppet, macsw->ppe_thres, HE_MAX_PPET_CAPAB_SIZE);
}

static struct wpa_mac_tx_frame *
wpa_macsw_driver_init_tx_frame(struct wpa_macsw_driver_itf_data *drv, const u8 *data,
			      size_t data_len, const u8 *dst_addr)
{
	struct wpa_mac_tx_frame *tx_frame = NULL;
	struct macsw_tx_peer *peer = NULL;
	bool assoc_response = false;
	u32 vif_epoch = macsw_tx_vifs[drv->fhost_vif_idx].epoch;

	if (!vif_epoch)
		return NULL;
	if (dst_addr && (drv->status & MACSW_AP_STARTED)) {
		peer = macsw_tx_peer_find(drv, dst_addr, 0);
		if (!peer)
			return NULL;
	} else if (data && data_len >= IEEE80211_HDRLEN &&
		   WLAN_FC_GET_TYPE(data[0]) == WLAN_FC_TYPE_MGMT &&
		   (WLAN_FC_GET_STYPE(data[0]) == WLAN_FC_STYPE_ASSOC_RESP ||
		    WLAN_FC_GET_STYPE(data[0]) == WLAN_FC_STYPE_REASSOC_RESP)) {
		assoc_response = true;
		peer = macsw_tx_peer_find(drv,
				 ((const struct ieee80211_hdr *) data)->addr1, 0);
	}

	tx_frame = os_malloc(sizeof(struct wpa_mac_tx_frame) + data_len);
	if (!tx_frame) {
		//TRACE_FHOST(ERR, "[WPA] Failed to allocate frame buffer");
		return NULL;
	}

	tx_frame->drv = drv;
	tx_frame->vif_epoch = vif_epoch;
	tx_frame->peer_epoch = peer ? peer->epoch : 0;
	tx_frame->assoc_cookie = assoc_response && peer ? peer->assoc_cookie : 0;
	tx_frame->assoc_response = assoc_response;
	tx_frame->data_len = data_len;
	if (dst_addr) {
		tx_frame->eapol = true;
		os_memcpy(tx_frame->dst_addr, dst_addr, ETH_ALEN);
	} else {
		tx_frame->eapol = false;
	}
	//copy data is optional
	if (data) {
		os_memcpy(tx_frame->data, data, data_len);
	}

	return tx_frame;
}

static void wpa_macsw_driver_release_tx_frame(struct wpa_mac_tx_frame *tx_frame)
{
	os_free(tx_frame);
}

static const int macsw_legacy_rates[] =
	{ 10, 20, 55, 110, 60, 90, 120, 180, 240, 360, 480, 540 };
static const int macsw_legacy_rates_11b_only[] = { 10, 20, 55, 110 };
static const int macsw_legacy_rates_5g[] =
	{ 60, 90, 120, 180, 240, 360, 480, 540 };
static struct hostapd_channel_data macsw_2g_11b_channels[14];

static int *macsw_init_rates(int *num, bool is_11b_only)
{
	/* Assume all legacy rates are supported */
	if (is_11b_only) {
		*num = ARRAY_SIZE(macsw_legacy_rates_11b_only);
		return (int *) macsw_legacy_rates_11b_only;
	}

	*num = ARRAY_SIZE(macsw_legacy_rates);
	return (int *) macsw_legacy_rates;
}

bool macsw_hw_feature_uses_static_rates(const int *rates)
{
	return rates == macsw_legacy_rates ||
		rates == macsw_legacy_rates_11b_only ||
		rates == macsw_legacy_rates_5g;
}

bool macsw_hw_feature_uses_static_channels(const struct hostapd_channel_data *channels)
{
	return channels == macsw_2g_11b_channels;
}

static void macsw_ht_capabilities_init(struct hostapd_hw_modes *mode,
				      struct mac_htcapability *ht_cap)
{
	mode->flags |= HOSTAPD_MODE_FLAG_HT_INFO_KNOWN;
	mode->ht_capab = ht_cap->ht_capa_info;
	mode->a_mpdu_params = ht_cap->a_mpdu_param;
	os_memcpy(mode->mcs_set, ht_cap->mcs_rate, sizeof(mode->mcs_set));
}

static void macsw_vht_capabilities_init(struct hostapd_hw_modes *mode,
				       struct mac_vhtcapability *vht_cap)
{
	mode->flags |= HOSTAPD_MODE_FLAG_VHT_INFO_KNOWN;
	mode->vht_capab = vht_cap->vht_capa_info;
	os_memcpy(mode->vht_mcs_set, (u8 *)&vht_cap->rx_mcs_map,
		  sizeof(mode->vht_mcs_set));
}

static void macsw_he_capabilities_init(struct hostapd_hw_modes *mode,
				      struct mac_hecapability *he_cap)
{
	macsw_to_hostapd_he_capab(he_cap, &mode->he_capab[IEEE80211_MODE_INFRA]);
#if MACSW_BEACONING
    // disable twt for ap
    HE_MAC_CAPA_BIT_CLR(he_cap, TWT_REQ);
	macsw_to_hostapd_he_capab(he_cap, &mode->he_capab[IEEE80211_MODE_AP]);
#if MACSW_MESH_EN
	macsw_to_hostapd_he_capab(he_cap, &mode->he_capab[IEEE80211_MODE_MESH]);

#endif
	// In AP mode, always set capab "40/80MHz supported in 5G" as long as HW suuports
	// 40MHz otherwise wpa_supplicant prevent to start a 40MHz AP if 80MHz is not supported.
	// It is assumed that 80MHz will be refused at fhost level if not supported by the HW
	if ((mode->mode == HOSTAPD_MODE_IEEE80211A) &&
	    (mode->ht_capab & HT_CAP_INFO_SUPP_CHANNEL_WIDTH_SET)) {
		mode->he_capab[IEEE80211_MODE_AP].phy_cap[HE_PHYCAP_CHANNEL_WIDTH_SET_IDX] |=
			HE_PHYCAP_CHANNEL_WIDTH_SET_40MHZ_80MHZ_IN_5G;
#if MACSW_MESH_EN
		mode->he_capab[IEEE80211_MODE_MESH].phy_cap[HE_PHYCAP_CHANNEL_WIDTH_SET_IDX] |=
			HE_PHYCAP_CHANNEL_WIDTH_SET_40MHZ_80MHZ_IN_5G;
#endif
	}
#endif // MACSW_BEACONING


}

static void wpa_macsw_msg_hdr_init(struct wpa_macsw_driver_itf_data *drv,
				  struct cfgmacsw_msg_hdr *msg_hdr,
				  uint16_t id, uint16_t len)
{
	msg_hdr->len        = len;
	msg_hdr->id         = id;
	msg_hdr->resp_queue = drv->gdrv->resp_queue;
}

/******************************************************************************
 * Event processing functions
 *****************************************************************************/
static bool _wpa_macsw_driver_process_scan_result(struct wpa_macsw_driver_itf_data *drv,
				struct cfgmacsw_scan_result *res, u8 *ie, int ie_len, bool is_beacon,
				int bssid_index, u8* bssid, u8* multi_ssid_ie, uint16_t capa);
static bool _wpa_macsw_driver_process_multi_bssid_scan_result(struct wpa_macsw_driver_itf_data *drv,
				struct cfgmacsw_scan_result *res, bool is_beacon, u8 *ie, int ie_len);
static void wpa_macsw_driver_process_scan_result(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	struct ieee80211_mgmt *mgmt;
	struct cfgmacsw_scan_result res;
	u16 fc, capa;
	u8 *ie;
	bool is_beacon = false;
	int ie_len;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&res, msg_hdr, msg_len);
	if (!res.payload) {
		return;
	}

	drv = &gdrv->itfs[res.fhost_vif_idx];
	WPA_P2P_DEBUG("P2PDBG drv_scan_result fhost_vif=%d len=%u freq=%u rssi=%d init=%d\r\n",
	       res.fhost_vif_idx, res.length, res.freq, res.rssi,
	       !!(drv->status & MACSW_INITIALIZED));

	if (!(drv->status & MACSW_INITIALIZED) ||
	    (res.length < offsetof(struct ieee80211_mgmt, u.beacon.variable)))
		goto free_payload;

	mgmt = (struct ieee80211_mgmt *)res.payload;
	fc = le_to_host16(mgmt->frame_control);

	if (WLAN_FC_GET_TYPE(fc) != WLAN_FC_TYPE_MGMT)
		goto free_payload;
	if (WLAN_FC_GET_STYPE(fc) == WLAN_FC_STYPE_PROBE_RESP) {
		is_beacon = false;
		ie = mgmt->u.probe_resp.variable;
		ie_len = res.length - offsetof(struct ieee80211_mgmt, u.probe_resp.variable);
		capa = le_to_host16(mgmt->u.probe_resp.capab_info);
	} else if (WLAN_FC_GET_STYPE(fc) == WLAN_FC_STYPE_BEACON) {
		is_beacon = true;
		ie = mgmt->u.beacon.variable;
		ie_len = res.length - offsetof(struct ieee80211_mgmt, u.beacon.variable);
		capa = le_to_host16(mgmt->u.beacon.capab_info);
	} else {
		goto free_payload;
	}

	/* TODO: Add suport for filter option in scan request */

	// Process reference BSSID
	if (false == _wpa_macsw_driver_process_scan_result(drv, &res, ie, ie_len, is_beacon,
													  0, mgmt->bssid, NULL, capa)) {
		goto free_payload;
	}

    /* XXX:  Only handle Nontransmitted BSSID Profile with (Capability + ssid + index)
     * TODO: 1. not support other elements (inlcuding Non‐Inheritance) in Nontransmitted BSSID Profile
     */
	_wpa_macsw_driver_process_multi_bssid_scan_result(drv, &res, is_beacon, ie, ie_len);

free_payload:
	rtos_free(res.payload);
}

static void _wpa_macsw_driver_process_scan_ie_buffer(int bssid_index, u8* dst, u8*
								ref_ssid_ie, u8* multi_ssid_ie, u8 *ie, int origin_ie_len)
{
	u8 *delta1, *delta2;
	u8 multi_ssid_ie_len, ref_ssid_ie_len;

	if (bssid_index == 0) {
		os_memcpy(dst, ie, origin_ie_len);
	} else {
		multi_ssid_ie_len = multi_ssid_ie[1]+2;

		if (ref_ssid_ie == NULL) {
			// SSID IE
			os_memcpy(dst, multi_ssid_ie, multi_ssid_ie_len);
			dst += multi_ssid_ie_len;
			// Other IE
			os_memcpy(dst, ie, origin_ie_len);
		} else {
			// SSID IE
			ref_ssid_ie_len = ref_ssid_ie[1]+2;
			os_memcpy(dst, multi_ssid_ie, multi_ssid_ie_len);
			dst += multi_ssid_ie_len;
			// Other IE
			if (ref_ssid_ie == ie) {
				os_memcpy(dst, ie+ref_ssid_ie_len, origin_ie_len-ref_ssid_ie_len);
			} else {
				delta1 = ref_ssid_ie;
				delta2 = ref_ssid_ie + ref_ssid_ie_len;
				os_memcpy(dst, delta1, delta1-ie);
				dst += (ref_ssid_ie-ie);
				os_memcpy(dst, delta2, origin_ie_len-(delta2-ie));
			}
		}
	}
}

static bool _wpa_macsw_driver_process_scan_result(struct wpa_macsw_driver_itf_data *drv,
				struct cfgmacsw_scan_result *res, u8 *ie, int ie_len, bool is_beacon,
				int bssid_index, u8* bssid, u8* multi_ssid_ie, uint16_t capa)
{
	// TODO: Maybe Drop Multiple BSSID element

	struct wpa_macsw_driver_scan_res *drv_res, *prev_res = NULL;
	struct wpa_scan_res *wpa_res;
	struct ieee80211_mgmt *mgmt;
	u8 *dst, *prev_src;
	const u8 *ref_ssid_ie = NULL;
	int len = 0, origin_ie_len;

	mgmt = (struct ieee80211_mgmt *)res->payload;

	/* Check if result for this bssid is already present */
	dl_list_for_each(drv_res, &drv->scan_res,
			 struct wpa_macsw_driver_scan_res, list) {
		if (MAC_ADDR_CMP_PACKED(bssid, drv_res->res->bssid)) {
			prev_res = drv_res;
			break;
		}
	}

	if (prev_res) {
		if ((is_beacon && prev_res->res->beacon_ie_len) ||
		    (!is_beacon && prev_res->res->ie_len)) {
			/* assume content didn't change */
			return false;
		} else if (is_beacon) {
			len = prev_res->res->ie_len;
		} else {
			len = prev_res->res->beacon_ie_len;
		}
		prev_src = (u8 *)prev_res->res + sizeof(struct wpa_scan_res);
	}

	// Replace SSID element, if Non-transmitted BSSID
	origin_ie_len = ie_len;
	if (bssid_index) {
		ref_ssid_ie = get_ie(ie, ie_len, WLAN_EID_SSID);
		if (ref_ssid_ie == NULL) {
			ie_len += (multi_ssid_ie ? (multi_ssid_ie[1]+2) : 0);
		} else {
			ie_len -= (ref_ssid_ie[1]+2);
			ie_len += (multi_ssid_ie ? (multi_ssid_ie[1]+2) : 0);
		}
	}
	len += sizeof(struct wpa_scan_res) + ie_len;

	drv_res = os_malloc(sizeof(struct wpa_macsw_driver_scan_res));
	if (!drv_res)
		return false;

	wpa_res = os_malloc(len);
	if (!wpa_res) {
		os_free(drv_res);
		return false;
	}

	wpa_res->flags = WPA_SCAN_QUAL_INVALID | WPA_SCAN_NOISE_INVALID | WPA_SCAN_LEVEL_DBM;
	os_memcpy(wpa_res->bssid, bssid, ETH_ALEN);
	wpa_res->freq = res->freq;
	if (is_beacon) {
		wpa_res->tsf = WPA_GET_LE64(mgmt->u.beacon.timestamp);
		wpa_res->beacon_int = le_to_host16(mgmt->u.beacon.beacon_int);
		wpa_res->caps = capa;
	} else {
		wpa_res->tsf = WPA_GET_LE64(mgmt->u.probe_resp.timestamp);
		wpa_res->beacon_int = le_to_host16(mgmt->u.probe_resp.beacon_int);
		wpa_res->caps = capa;
	}
	wpa_res->level = res->rssi;
	wpa_res->age = 0; /* TODO */
	wpa_res->est_throughput = 0;
	wpa_res->snr = 0;

	dst = (u8 *)wpa_res + sizeof(struct wpa_scan_res);
	if (is_beacon) {
		wpa_res->beacon_ie_len = ie_len;
		if (prev_res) {
			wpa_res->ie_len = prev_res->res->ie_len;
			os_memcpy(dst, prev_src, wpa_res->ie_len);
			dst += wpa_res->ie_len;
		} else {
			wpa_res->ie_len = 0;
		}
		// Replace SSID element, if Non-transmitted BSSID
		_wpa_macsw_driver_process_scan_ie_buffer(bssid_index, dst, ref_ssid_ie,
												multi_ssid_ie, ie, origin_ie_len);
	} else {
		wpa_res->ie_len = ie_len;
		// Replace SSID element, if Non-transmitted BSSID
		_wpa_macsw_driver_process_scan_ie_buffer(bssid_index, dst, ref_ssid_ie,
												multi_ssid_ie, ie, origin_ie_len);
		if (prev_res) {
			dst += wpa_res->ie_len;
			wpa_res->beacon_ie_len = prev_res->res->beacon_ie_len;
			os_memcpy(dst, prev_src, wpa_res->beacon_ie_len);
		} else {
			wpa_res->beacon_ie_len = 0;
		}
	}

	drv_res->res = wpa_res;
	dl_list_add(&drv->scan_res, &drv_res->list);

	if (prev_res) {
		dl_list_del(&prev_res->list);
		os_free(prev_res->res);
		os_free(prev_res);
	}

	return true;
}

static bool _wpa_macsw_driver_process_multi_bssid_scan_result(struct wpa_macsw_driver_itf_data *drv,
				struct cfgmacsw_scan_result *res, bool is_beacon, u8 *ie, int ie_len)
{
	struct ieee80211_mgmt *mgmt;
	uint32_t ies = (uint32_t)ie;
	int ies_len = ie_len;
	uint16_t capa;

	mgmt = (struct ieee80211_mgmt *)res->payload;

    while (ies_len)
    {
        uint32_t mbssid_ie_addr, mbssid_ie_len;
        uint32_t sub_ie_addr, sub_ie_len;
        uint32_t sub_ies, bssid_ies;
        uint16_t subies_len, bssid_ies_len;
        uint32_t capa_addr = 0, bssid_index_ie_addr = 0, ssid_ie_addr = 0;
        uint8_t ssid_len, max_bssid_ind, bssid_index;
		uint8_t bssid[ETH_ALEN];

        // Try to get a Multiple BSSID element
        mbssid_ie_addr = mac_ie_multi_bssid_find(ies, ies_len);
        if (!mbssid_ie_addr)
            return false;

		memcpy(bssid, mgmt->bssid, 6);
        mbssid_ie_len = ((uint8_t*)mbssid_ie_addr)[MAC_INFOELT_LEN_OFT] + 2;
        max_bssid_ind = ((uint8_t*)mbssid_ie_addr)[MAC_MULTI_BSSID_MAX_INDICATOR_OFT];
        sub_ies = mbssid_ie_addr + MAC_MULTI_BSSID_SUB_IES_OFT;
        subies_len = mbssid_ie_len - MAC_MULTI_BSSID_SUB_IES_OFT;
        uint8_t orig_bssid_last_byte = bssid[5];

        while (subies_len)
        {
            // A Multiple BSSID element has been found, search for a nonTransmittedBSSID
            // profile inside it
            sub_ie_addr = mac_ie_sub_non_txed_bssid_find(sub_ies, subies_len);
            if (!sub_ie_addr)
                break;

            sub_ie_len = ((uint8_t*)sub_ie_addr)[MAC_INFOELT_LEN_OFT] + 2;
            bssid_ies = sub_ie_addr + MAC_MBSSID_NON_TXED_PROF_INFO_OFT;
            bssid_ies_len = sub_ie_len - MAC_MBSSID_NON_TXED_PROF_INFO_OFT;
            sub_ies += sub_ie_len;
            subies_len -= sub_ie_len;

            // Check if this is the start of a BSS profile - To do that we check if the
            // nonTransmitted BSSID capability element is the first of the sub-element
            if (mac_ie_non_txed_bssid_capa_find(bssid_ies, MAC_NON_TXED_BSSID_CAPA_LEN))
            {
                // New BSS profile, restart the search for both the BSSID index and SSID
                capa_addr = bssid_ies + MAC_NON_TXED_BSSID_CAPA_OFT;
                bssid_index_ie_addr = 0;
                ssid_ie_addr = 0;
            }
            else if (!capa_addr)
                continue;

            // Now search for the BSSID index and SSID
            if (!bssid_index_ie_addr)
                bssid_index_ie_addr = mac_ie_multi_bssid_index_find(bssid_ies, bssid_ies_len);
            if (!ssid_ie_addr)
                ssid_ie_addr = mac_ie_ssid_find(bssid_ies, bssid_ies_len, &ssid_len);

            // Drop wrong SSID length
            if (ssid_len > 32)
                continue;

            // Check length, whether ONLY (CAPA len + SSID len + BSSID id len)
            if (bssid_ies_len > ((bssid_index_ie_addr ? 4 : 0) +
                                 (ssid_ie_addr ? 2 + ssid_len : 0) +
                                 (capa_addr ? 3 : 0)))
            {
                printf("[WPA] Multiple BSSID has more elements, not supported!\n\r");
            }

            // Check if we have all the info related to the nonTransmitted BSSID and configure it
            if (bssid_index_ie_addr && ssid_ie_addr)
            {
				// Get capa
				capa = co_read16p(capa_addr);
                capa_addr = 0;
                // Get BSSID
                bssid_index = co_read8p(bssid_index_ie_addr + MAC_MULTI_BSSID_INDEX_OFT);
                bssid[5] &= ~(CO_BIT(max_bssid_ind)-1);
                bssid[5] |= (orig_bssid_last_byte + bssid_index) & (CO_BIT(max_bssid_ind)-1);
                // Save Beacon/Probe_resp
				if (false == _wpa_macsw_driver_process_scan_result(drv, res, ie, ie_len, is_beacon,
								bssid_index, bssid, (u8*)ssid_ie_addr, capa)) {
					return false;
				}
            }
        }
        ies_len -= (mbssid_ie_addr - ies) + mbssid_ie_len;
        ies = mbssid_ie_addr + mbssid_ie_len;
    }

	return true;
}

static void wpa_macsw_driver_process_scan_done_event(struct wpa_macsw_driver_data *gdrv)
{
    struct wpa_macsw_driver_itf_data *drv;
    struct cfgmacsw_scan_completed event;
    union wpa_event_data data;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	if (event.fhost_vif_idx >= MACSW_VIRT_DEV_MAX)
		return;
	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (event.survey_id != drv->survey_id)
		return;
	drv->status &= ~MACSW_SCANNING;
	WPA_P2P_DEBUG("P2PDBG drv_scan_done fhost_vif=%d status=%d result_cnt=%u init=%d\r\n",
	       event.fhost_vif_idx, event.status, event.result_cnt,
	       !!(drv->status & MACSW_INITIALIZED));
    if (!(drv->status & MACSW_INITIALIZED))
        return;

    memset(&data, 0, sizeof(data));
    data.scan_info.aborted = (event.status != CFGMACSW_SUCCESS);
    wpa_supplicant_event(drv->ctx, EVENT_SCAN_RESULTS, &data);
}

static void wpa_macsw_driver_process_connect_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_connect_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	/* Assoc result is in. The pre-assoc watchdog flag is no longer needed. */
	drv->status &= ~MACSW_CONNECTING;
	memset(&data, 0, sizeof(union wpa_event_data));

	if (event.status_code != WLAN_STATUS_SUCCESS) {
		data.assoc_reject.bssid = (u8 *)&event.bssid;
		data.assoc_reject.status_code = event.status_code;

		if ((data.assoc_reject.status_code == WLAN_STATUS_UNSPECIFIED_FAILURE) &&
		    (event.assoc_resp_ie_len == 0)) {
			data.assoc_reject.resp_ies = NULL ;
			data.assoc_reject.resp_ies_len = 0;
			data.assoc_reject.timed_out = 1;
		} else {
			data.assoc_reject.resp_ies = (event.req_resp_ies +
						      event.assoc_req_ie_len);
			data.assoc_reject.resp_ies_len = event.assoc_resp_ie_len;
			data.assoc_reject.timed_out = 0;
		}

		if (drv->next_auth_alg &&
		    (event.status_code == WLAN_STATUS_NOT_SUPPORTED_AUTH_ALG)) {
			// If several authentication algs were specified (i.e.
			// next_auth_alg), then we can remove the one we just
			// tried (MSB) from the list
			drv->next_auth_alg &= ~(1 << (31 - co_clz(drv->next_auth_alg)));
		}

		wpa_supplicant_event(drv->ctx, EVENT_ASSOC_REJECT, &data);
	} else {
		const u8 *ssid_ie;
		data.assoc_info.reassoc = 0;
		data.assoc_info.req_ies = event.req_resp_ies;
		data.assoc_info.req_ies_len = event.assoc_req_ie_len;
		data.assoc_info.resp_ies = event.req_resp_ies + event.assoc_req_ie_len;
		data.assoc_info.resp_ies_len = event.assoc_resp_ie_len;
		data.assoc_info.beacon_ies = NULL;
		data.assoc_info.beacon_ies_len = 0;
		data.assoc_info.freq = event.freq;
		data.assoc_info.wmm_params.info_bitmap = 0;
		data.assoc_info.addr = (u8 *)&event.bssid;
		data.assoc_info.subnet_status = 0;

		drv->status |= MACSW_ASSOCIATED;
		memcpy(drv->bssid, &event.bssid, ETH_ALEN);
		ssid_ie = get_ie(event.req_resp_ies, event.assoc_req_ie_len, WLAN_EID_SSID);
		if (ssid_ie) {
            // Avoid memory leak when reassociate because wpa_macsw_driver_process_disconnect_event() not be called
            if (drv->ssid) {
                os_free(drv->ssid);
                drv->ssid = NULL;
                drv->ssid_len = 0;
            }
			drv->ssid = os_malloc(ssid_ie[1]);
			if (drv->ssid) {
				drv->ssid_len = ssid_ie[1];
				memcpy(drv->ssid, &ssid_ie[2], ssid_ie[1]);
			}
		}
		wpa_supplicant_event(drv->ctx, EVENT_ASSOC, &data);
	}

	if (event.req_resp_ies)
		rtos_free(event.req_resp_ies);
}

static void wpa_macsw_driver_process_disconnect_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_disconnect_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	data.disassoc_info.addr = drv->bssid;
	data.disassoc_info.reason_code = event.reason_code;
	data.disassoc_info.ie = NULL;
	data.disassoc_info.ie_len = 0;
	data.disassoc_info.locally_generated = !!(drv->status & MACSW_DISASSOC_PENDING);

	/* A disconnect ends the pre-assoc window together with the other link flags. */
	drv->status &= ~(MACSW_ASSOCIATED | MACSW_DISASSOC_PENDING | MACSW_CONNECTING);
	if (drv->ssid) {
		os_free(drv->ssid);
		drv->ssid = NULL;
		drv->ssid_len = 0;
	}

	wpa_supplicant_event(drv->ctx, EVENT_DISASSOC, &data);
}


static void wpa_macsw_driver_process_mic_failure_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_mic_failure_event event;

  struct cfgmacsw_msg_hdr *msg_hdr;
  unsigned int msg_len;

  msg_len = eloop_get_request_body((void **)&msg_hdr);
  memcpy(&event, msg_hdr, msg_len);

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	data.michael_mic_failure.src = (u8 *)&event.addr;
	data.michael_mic_failure.unicast = event.ga ? 0 : 1;

	wpa_supplicant_event(drv->ctx, EVENT_MICHAEL_MIC_FAILURE, &data);
}

static void wpa_macsw_driver_process_rx_mgmt_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_rx_mgmt_event event;
	struct ieee80211_mgmt *mgmt;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	if (!event.payload_in_heap)
		return;

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED)) {
		goto err;
	}

	mgmt = (struct ieee80211_mgmt *)event.payload_in_heap;
	data.rx_mgmt.frame = event.payload_in_heap;
	data.rx_mgmt.frame_len = event.length;
	data.rx_mgmt.datarate = 0;
	data.rx_mgmt.drv_priv = drv;
	data.rx_mgmt.freq = event.freq;
	data.rx_mgmt.ssi_signal = event.rssi;
	if (WLAN_FC_GET_STYPE(le_to_host16(mgmt->frame_control)) ==
	    WLAN_FC_STYPE_ACTION) {
		WPA_P2P_DEBUG("P2PDBG drv_rx_mgmt fhost_vif=%d freq=%u stype=%u da="
		       MACSTR " sa=" MACSTR " bssid=" MACSTR
		       " len=%u init=%d\r\n",
		       event.fhost_vif_idx, event.freq,
		       WLAN_FC_GET_STYPE(le_to_host16(mgmt->frame_control)),
		       MAC2STR(mgmt->da), MAC2STR(mgmt->sa),
		       MAC2STR(mgmt->bssid), event.length,
		       !!(drv->status & MACSW_INITIALIZED));
	}

	if ((WLAN_FC_GET_STYPE(le_to_host16(mgmt->frame_control)) == WLAN_FC_STYPE_AUTH) &&
	    (le_to_host16(mgmt->u.auth.auth_alg) == WLAN_AUTH_SAE)) {
		// Since SAE authentication takes a lot of time to process ignore probe
		// request to avoid overflowed the event socket.
		// Since we are using external authentication in STA mode, wpa_supplicant
		// will call the send_external_auth_status callback when SAE authentication
		// is done even in AP mode, so filters are reset in this function.
		fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx,
					     AP_MGMT_RX_FILTER |
					     CO_BIT(WLAN_FC_STYPE_PROBE_REQ));
	}

	wpa_supplicant_event(drv->ctx, EVENT_RX_MGMT, &data);
err:
	if (event.payload_in_heap) {
		rtos_free(event.payload_in_heap);
	}
}

static void wpa_macsw_driver_process_unprot_disconnect(struct wpa_macsw_driver_data *gdrv, enum wpa_event_type wpa_event)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_rx_mgmt_event event;
	struct ieee80211_mgmt *mgmt;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	if (!event.payload_in_heap) {
		return;
	}

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED)) {
		goto err;
	}

	mgmt = (struct ieee80211_mgmt *)event.payload_in_heap;
	data.unprot_disassoc.sa = mgmt->sa;
	data.unprot_disassoc.da = mgmt->da;
	data.unprot_disassoc.reason_code = mgmt->u.disassoc.reason_code;//XXX reason_code layout is the same as deauth
	wpa_supplicant_event(drv->ctx, wpa_event, &data);

err:
	if (event.payload_in_heap) {
		rtos_free(event.payload_in_heap);
	}
}

static void wpa_macsw_driver_process_external_auth_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_external_auth_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	drv->status |= MACSW_EXT_AUTH;
	data.external_auth.action = EXT_AUTH_START;
	data.external_auth.key_mgmt_suite = event.akm;
	data.external_auth.bssid = (u8 *)event.bssid.array;
	data.external_auth.ssid = (u8 *)event.ssid.array;
	data.external_auth.ssid_len = event.ssid.length;

	// Need to forward Authentication frame for external authentication procedure
	fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx,
				     STA_MGMT_RX_FILTER ^ CO_BIT(WLAN_FC_STYPE_AUTH));
	wpa_supplicant_event(drv->ctx, EVENT_EXTERNAL_AUTH, &data);
}

static void wpa_macsw_driver_process_tx_status_event(struct wpa_macsw_driver_data *gdrv)
{
	union wpa_event_data data;
	struct cfgmac_tx_status_event event;
	struct wpa_mac_tx_frame *tx_frame;
	enum wpa_event_type wpa_event;
	const u8 *dst;
	bool acknowledged;
	struct macsw_tx_vif *vif;
	struct macsw_tx_peer *peer;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	tx_frame = (struct wpa_mac_tx_frame *)event.data;
	vif = &macsw_tx_vifs[tx_frame->drv->fhost_vif_idx];
	dst = tx_frame->eapol ? tx_frame->dst_addr :
		((struct ieee80211_hdr *)tx_frame->data)->addr1;
	if (!tx_frame->vif_epoch || tx_frame->vif_epoch != vif->epoch) {
		wpa_macsw_driver_release_tx_frame(tx_frame);
		return;
	}
	if (tx_frame->peer_epoch || tx_frame->assoc_response) {
		peer = macsw_tx_peer_find(tx_frame->drv, dst, 0);
		if (tx_frame->peer_epoch != (peer ? peer->epoch : 0) ||
		    (tx_frame->assoc_response &&
		     tx_frame->assoc_cookie != (peer ? peer->assoc_cookie : 0))) {
			wpa_macsw_driver_release_tx_frame(tx_frame);
			return;
		}
	}

	if (tx_frame->eapol)
	{
		data.eapol_tx_status.dst = tx_frame->dst_addr;
		data.eapol_tx_status.data = tx_frame->data;
		data.eapol_tx_status.data_len = tx_frame->data_len;
		data.eapol_tx_status.ack = event.acknowledged;
		wpa_event = EVENT_EAPOL_TX_STATUS;
	}
	else
	{
		data.tx_status.type = WLAN_FC_GET_TYPE(tx_frame->data[0]);
		data.tx_status.stype = WLAN_FC_GET_STYPE(tx_frame->data[0]);
		data.tx_status.dst = ((struct ieee80211_hdr *)tx_frame->data)->addr1;
		data.tx_status.data = tx_frame->data;
		data.tx_status.data_len = tx_frame->data_len;
		acknowledged = event.acknowledged;
		/*
		 * A P2P peer can receive the association response while its ACK is
		 * lost on the GO side.  Treating that status as a hard TX failure
		 * makes hostapd remove the freshly added STA before EAPOL-1 arrives,
		 * which creates a spurious first-attempt 4-way timeout.  Limit this
		 * compatibility path to successful association responses on the
		 * fixed P2P GO VIF; all other management TX statuses keep their
		 * hardware result.
		 */
		#ifdef CONFIG_MACSW_P2P
		if (!acknowledged &&
		    (data.tx_status.stype == WLAN_FC_STYPE_ASSOC_RESP ||
		     data.tx_status.stype == WLAN_FC_STYPE_REASSOC_RESP) &&
		    (tx_frame->drv->status & MACSW_AP_STARTED) &&
		    tx_frame->drv->fhost_vif_idx ==
			WIFI_MGMR_P2P_FHOST_VIF_IDX &&
		    tx_frame->data_len >= IEEE80211_HDRLEN + 4 &&
		    WPA_GET_LE16(tx_frame->data + IEEE80211_HDRLEN + 2) ==
			WLAN_STATUS_SUCCESS) {
			acknowledged = true;
			WPA_P2P_DEBUG("P2PDBG assoc_resp_no_ack_accept fhost_vif=%d dst="
			       MACSTR "\r\n",
			       tx_frame->drv->fhost_vif_idx,
			       MAC2STR(data.tx_status.dst));
		}
		#endif
		data.tx_status.ack = acknowledged;
		wpa_event = EVENT_TX_STATUS;
	}
	dst = tx_frame->eapol ? tx_frame->dst_addr :
		((struct ieee80211_hdr *)tx_frame->data)->addr1;
	WPA_P2P_DEBUG("P2PDBG drv_tx_status_event fhost_vif=%d type=%u stype=%u dst="
	       MACSTR " ack=%d len=%u init=%d\r\n",
	       tx_frame->drv->fhost_vif_idx,
	       tx_frame->eapol ? 0xff : data.tx_status.type,
	       tx_frame->eapol ? 0xff : data.tx_status.stype,
	       MAC2STR(dst),
	       event.acknowledged, (unsigned int)tx_frame->data_len,
	       !!(tx_frame->drv->status & MACSW_INITIALIZED));

	// Interface may have been stopped just after posting the TX_STATUS event
	if (tx_frame->drv->status & MACSW_INITIALIZED)
		wpa_supplicant_event(tx_frame->drv->ctx, wpa_event, &data);

	wpa_macsw_driver_release_tx_frame(tx_frame);
}

static void wpa_macsw_driver_tx_status(uint32_t frame_id, bool acknowledged, void *arg)
{
	struct wpa_mac_tx_frame *tx_frame = arg;
	struct wpa_macsw_driver_itf_data *drv = tx_frame->drv;
	//struct wpa_macsw_driver_data *gdrv = drv->gdrv;
	struct cfgmac_tx_status_event event;


	// Remember this callback is called in the WIFI task context, so we cannot call
	// wpa_supplicant_event as this may call another driver interface.
	// Instead defer its processing by sending an event to the wpa_supplicant task.
	event.hdr.id = CFGMACSW_TX_STATUS_EVENT;
	event.hdr.len = sizeof(event);
	event.data = (uint8_t *)tx_frame;
	event.acknowledged = acknowledged;
	WPA_P2P_DEBUG("P2PDBG drv_tx_status_cb fhost_vif=%d frame_id=%u ack=%d len=%u init=%d\r\n",
	       drv->fhost_vif_idx, frame_id, acknowledged,
	       (unsigned int)tx_frame->data_len,
	       !!(drv->status & MACSW_INITIALIZED));

	if (!(drv->status & MACSW_INITIALIZED) || fhost_cntrl_cfgmacsw_event_send(&event.hdr))
		wpa_macsw_driver_release_tx_frame(tx_frame);
}

static void wpa_macsw_driver_process_probe_client_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_probe_client_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED) || !event.client_present)
		return;

	memcpy(data.client_poll.addr, event.addr->array, ETH_ALEN);
	wpa_supplicant_event(drv->ctx, EVENT_DRIVER_CLIENT_POLL_OK, &data);
}

static void wpa_macsw_driver_remain_on_channel_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_remain_on_channel_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	data.remain_on_channel.duration = event.duration;
	data.remain_on_channel.freq     = event.freq;

	drv = &gdrv->itfs[event.fhost_vif_idx];
	WPA_P2P_DEBUG("P2PDBG drv_roc_event fhost_vif=%d freq=%u duration=%u init=%d\r\n",
	       event.fhost_vif_idx, event.freq, event.duration,
	       !!(drv->status & MACSW_INITIALIZED));
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	wpa_supplicant_event(drv->ctx, EVENT_REMAIN_ON_CHANNEL, &data);
}

static void wpa_macsw_driver_remain_on_channel_exp_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_remain_on_channel_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	data.remain_on_channel.freq = event.freq;

	drv = &gdrv->itfs[event.fhost_vif_idx];
	WPA_P2P_DEBUG("P2PDBG drv_roc_exp fhost_vif=%d freq=%u init=%d\r\n",
	       event.fhost_vif_idx, event.freq,
	       !!(drv->status & MACSW_INITIALIZED));
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	wpa_supplicant_event(drv->ctx, EVENT_CANCEL_REMAIN_ON_CHANNEL, &data);
}

static void wpa_macsw_driver_new_peer_candidate_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_new_peer_candidate_event event;

	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	data.mesh_peer.ie_len = event.ie_len;
	data.mesh_peer.ies = event.ies;
	data.mesh_peer.peer = event.peer;

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	wpa_supplicant_event(drv->ctx, EVENT_NEW_PEER_CANDIDATE, &data);

	if (event.ies) {
		rtos_free(event.ies);
		rtos_free(event.peer);
	}

}

static void wpa_macsw_driver_process_csa_finish_event(struct wpa_macsw_driver_data *gdrv)
{
	struct wpa_macsw_driver_itf_data *drv;
	union wpa_event_data data;
	struct cfgmacsw_csa_finish_event event;
	struct cfgmacsw_msg_hdr *msg_hdr;
	unsigned int msg_len;

	msg_len = eloop_get_request_body((void **)&msg_hdr);
	memcpy(&event, msg_hdr, msg_len);

	drv = &gdrv->itfs[event.fhost_vif_idx];
	if (!(drv->status & MACSW_INITIALIZED))
		return;

	if (event.status == 0) {
		os_memset(&data, 0, sizeof(data));
		data.ch_switch.freq = event.freq;
		data.ch_switch.ht_enabled = 1;
		data.ch_switch.ch_offset = 0;
		data.ch_switch.ch_width = CHAN_WIDTH_20;
		data.ch_switch.cf1 = event.freq;
		data.ch_switch.cf2 = 0;
		wpa_supplicant_event(drv->ctx, EVENT_CH_SWITCH, &data);
	}
}

/******************************************************************************
 * Send / Receive functions
 *****************************************************************************/
static void wpa_macsw_driver_event(int sock, void *eloop_ctx, void *sock_ctx)
{
	struct wpa_macsw_driver_data *gdrv = eloop_ctx;
	struct cfgmacsw_msg_hdr *msg_hdr;

  eloop_get_request_body((void **)&msg_hdr);

  //TRACE_FHOST(WPA_INFO, "wpa_macsw_driver_data %u\r\n", msg_hdr->id);

	switch (msg_hdr->id) {
	case CFGMACSW_SCAN_RESULT_EVENT:
		wpa_macsw_driver_process_scan_result(gdrv);
		break;
	case CFGMACSW_SCAN_DONE_EVENT:
		wpa_macsw_driver_process_scan_done_event(gdrv);
		break;
	case CFGMACSW_CONNECT_EVENT:
		wpa_macsw_driver_process_connect_event(gdrv);
		break;
	case CFGMACSW_DISCONNECT_EVENT:
		wpa_macsw_driver_process_disconnect_event(gdrv);
		break;
	case CFGMACSW_MIC_FAILURE_EVENT:
		wpa_macsw_driver_process_mic_failure_event(gdrv);
		break;
	case CFGMACSW_RX_MGMT_EVENT:
		wpa_macsw_driver_process_rx_mgmt_event(gdrv);
		break;
	case CFGMACSW_UNPROT_DISASSOCIATE:
		wpa_macsw_driver_process_unprot_disconnect(gdrv, EVENT_UNPROT_DISASSOC);
		break;
	case CFGMACSW_UNPROT_DEAUTHENTICATE:
		wpa_macsw_driver_process_unprot_disconnect(gdrv, EVENT_UNPROT_DEAUTH);
		break;
	case CFGMACSW_EXTERNAL_AUTH_EVENT:
		wpa_macsw_driver_process_external_auth_event(gdrv);
		break;
	case CFGMACSW_TX_STATUS_EVENT:
		wpa_macsw_driver_process_tx_status_event(gdrv);
		break;
	case CFGMACSW_PROBE_CLIENT_EVENT:
		wpa_macsw_driver_process_probe_client_event(gdrv);
		break;
	case CFGMACSW_REMAIN_ON_CHANNEL_EVENT:
		wpa_macsw_driver_remain_on_channel_event(gdrv);
		break;
	case CFGMACSW_REMAIN_ON_CHANNEL_EXP_EVENT:
		wpa_macsw_driver_remain_on_channel_exp_event(gdrv);
		break;
	case CFGMACSW_NEW_PEER_CANDIDATE_EVENT:
		wpa_macsw_driver_new_peer_candidate_event(gdrv);
		break;
	case CFGMACSW_CSA_FINISH_EVENT:
		wpa_macsw_driver_process_csa_finish_event(gdrv);
		break;
	default:
		fhost_cntrl_cfgmacsw_event_discard(gdrv->resp_queue, msg_hdr);
		break;
	}
}

/******************************************************************************
 * Drivers interface implemenation
 *****************************************************************************/
static void *wpa_macsw_driver_init2(void *ctx, const char *ifname, void *global_priv)
{
	struct wpa_macsw_driver_data *gdrv = global_priv;
	struct wpa_macsw_driver_itf_data *drv = NULL;
	struct fhost_vif_status vif_status;
	int fhost_vif_idx;
	int p2p = 0;
	int type;

	//TRACE_FHOST(WPA_INFO, "Driver MACSW init for %s", TR_STR_8(ifname));

	fhost_vif_idx = fhost_vif_idx_from_name(ifname);
	if (fhost_vif_idx < 0)
		goto err;

	if (fhost_get_vif_status(fhost_vif_idx, &vif_status))
		goto err;

	if ((vif_status.type != VIF_STA) && (vif_status.type != VIF_AP) &&
	    (vif_status.type != VIF_MESH_POINT) && (vif_status.type != VIF_UNKNOWN))
		goto err;

	drv = &gdrv->itfs[fhost_vif_idx];
	memset(drv, 0, sizeof(*drv));

	drv->ctx = ctx;
	drv->gdrv = gdrv;
	drv->fhost_vif_idx = fhost_vif_idx;
	drv->vif_init_type = vif_status.type;
	dl_list_init(&drv->scan_res);
	drv->status = MACSW_INITIALIZED;
	drv->ssid = NULL;
	drv->ssid_len = 0;
	if (macsw_tx_vif_renew(drv))
		goto err;

	if (vif_status.type == VIF_UNKNOWN) {
		type = VIF_STA;
		if (fhost_vif_idx != MGMR_VIF_STA) {
			p2p = 1;
			drv->status |= MACSW_RESTORE_UNKNOWN;
		}
	} else {
		type = vif_status.type;
	}

	if (wpa_macsw_driver_vif_update(drv, type, p2p))
		goto err;

	// Configure default RX filters (whatever initial interface type is)
	fhost_wpa_set_mgmt_rx_filter(fhost_vif_idx, STA_MGMT_RX_FILTER);

	fhost_wpa_send_event(FHOST_WPA_INTERFACE_ADDED, NULL, 0, drv->fhost_vif_idx);
	return drv;

err:
  //TRACE_FHOST(ERR, "Failed to initialize MACSW driver for %s: "
	//	    "fhost_vif_idx=%d type=%d drv=%p", TR_STR_8(ifname),
	//	    fhost_vif_idx, vif_status.type, TR_PTR(drv));
	return NULL;
}

static void wpa_macsw_driver_deinit(void *priv)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct wpa_macsw_driver_scan_res *cur, *next;

	//TRACE_FHOST(WPA_INFO, "{FVIF-%d} Driver MACSW deinit", drv->fhost_vif_idx);

	drv->status &= ~MACSW_INITIALIZED;
	os_memset(&macsw_tx_vifs[drv->fhost_vif_idx], 0,
		  sizeof(macsw_tx_vifs[drv->fhost_vif_idx]));

	if (drv->status & MACSW_SCANNING) {
		// TODO: abort scan
		//TRACE_FHOST(ERR, "Need to implement abort scan");
	}

	dl_list_for_each_safe(cur, next, &drv->scan_res,
			      struct wpa_macsw_driver_scan_res, list) {
		dl_list_del(&cur->list);
		os_free(cur->res);
		os_free(cur);
	}
	if (drv->ssid) {
		os_free(drv->ssid);
		drv->ssid = NULL;
	}

	/*
	 * SoftAP and P2P share fhost vif 1. driver_init2 only sets
	 * MACSW_RESTORE_UNKNOWN when the vif started as VIF_UNKNOWN, so a
	 * SoftAP teardown used to leave type=AP. The next P2P GC associate
	 * then failed with CFGMACSW_INVALID_VIF.
	 */
	if ((drv->status & MACSW_RESTORE_UNKNOWN) ||
	    drv->fhost_vif_idx != MGMR_VIF_STA)
		wpa_macsw_driver_vif_update(drv, VIF_UNKNOWN, 0);

	fhost_wpa_send_event(FHOST_WPA_INTERFACE_REMOVED, NULL, 0, drv->fhost_vif_idx);
}

static void *wpa_macsw_driver_global_init(void *ctx)
{
	struct wpa_macsw_driver_data *gdrv;

	//TRACE_FHOST(WPA_INFO, "Driver MACSW Global init");

	gdrv = os_zalloc(sizeof(struct wpa_macsw_driver_data));
	if (gdrv == NULL)
		goto err;

	gdrv->ctx = ctx;

	if (rtos_queue_create(sizeof(void *), 1, &gdrv->resp_queue)) {
		goto err;
	}

	eloop_register_read_sock(ELOOP_EVT_WPA_DRV_CTRL, wpa_macsw_driver_event, gdrv, NULL);

	// Extended Capabilities
#define SET_EXT_CAPA_BIT(x)					\
	gdrv->extended_capab[(x)/8] |= 1 << ((x) % 8);		\
	gdrv->extended_capab_mask[(x)/8] |= 1 << ((x) % 8)

#if MACSW_TWT
	SET_EXT_CAPA_BIT(77); // TWT requester
#endif

#undef SET_EXT_CAPA_BIT

	return gdrv;

err:
	//TRACE_FHOST(ERR, "Failed to initialize Global MACSW driver: gdrv=%p link=%p",
	//	    TR_PTR(gdrv), (gdrv) ? TR_PTR(gdrv->link) : 0);

	if (gdrv) {
		os_free(gdrv);
	}
	return NULL;
}

static void wpa_macsw_driver_global_deinit(void *priv)
{
	struct wpa_macsw_driver_data *gdrv = priv;
	unsigned int i;

	//TRACE_FHOST(WPA_INFO, "Driver MACSW Global deinit");

	for (i = 0; i < ARRAY_SIZE(gdrv->itfs); i++) {
		if (gdrv->itfs[i].status & MACSW_INITIALIZED)
			wpa_macsw_driver_deinit(&gdrv->itfs[i]);
	}

	eloop_unregister_read_sock(ELOOP_EVT_WPA_DRV_CTRL);
	rtos_queue_delete(gdrv->resp_queue);
	os_free(gdrv);
}

static uint8_t *wpa_macsw_build_bcn(struct wpa_driver_ap_params *params, int *bcn_len,
				   int *tim_oft, int *tim_len)
{
	uint8_t *bcn_start, *bcn;

	*bcn_len = params->head_len + params->tail_len + MAC_TIM_MIN_LEN;
	bcn_start = os_malloc(*bcn_len);
	if (!bcn_start)
		return NULL;

	bcn = bcn_start;
#ifdef CONFIG_WIFI_GATEWAY
#define BCN_HEADER_LEN    24
#define BCN_FIX_PARAM_LEN 12
	memcpy(bcn, params->head, BCN_HEADER_LEN + BCN_FIX_PARAM_LEN);
	bcn += BCN_HEADER_LEN + BCN_FIX_PARAM_LEN;
	// TIM element
	bcn[0] = MAC_ELTID_TIM;
	bcn[1] = MAC_TIM_MIN_LEN - 2;
	bcn[2] = 0;
	bcn[3] = (uint8_t)params->dtim_period;
	bcn[4] = 0;
	bcn[5] = 0;
	bcn += MAC_TIM_MIN_LEN;
	memcpy(bcn, params->head + BCN_HEADER_LEN + BCN_FIX_PARAM_LEN, params->head_len-(BCN_HEADER_LEN + BCN_FIX_PARAM_LEN));
	bcn += params->head_len-(BCN_HEADER_LEN + BCN_FIX_PARAM_LEN);
	// TAIL
	memcpy(bcn, params->tail, params->tail_len);

	*tim_oft = BCN_HEADER_LEN + BCN_FIX_PARAM_LEN;
	*tim_len = MAC_TIM_MIN_LEN;
#else
	memcpy(bcn, params->head, params->head_len);
	bcn += params->head_len;
	// TIM element
	bcn[0] = MAC_ELTID_TIM;
	bcn[1] = MAC_TIM_MIN_LEN - 2;
	bcn[2] = 0;
	bcn[3] = (uint8_t)params->dtim_period;
	bcn[4] = 0;
	bcn[5] = 0;
	bcn += MAC_TIM_MIN_LEN;
	// TAIL
	memcpy(bcn, params->tail, params->tail_len);

	*tim_oft = params->head_len;
	*tim_len = MAC_TIM_MIN_LEN;
#endif

	return bcn_start;
}
static int wpa_macsw_driver_update_bcn(struct wpa_macsw_driver_itf_data *drv,
				      struct wpa_driver_ap_params *params)
{
	struct cfgmacsw_bcn_update cmd;
	struct cfgmacsw_resp resp;
	int res = 0;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_BCN_UPDATE_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_BCN_UPDATE_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.bcn = wpa_macsw_build_bcn(params, &cmd.bcn_len, &cmd.tim_oft, &cmd.tim_len);
	if (!cmd.bcn)
		return -1;

	for (int i = 0; i < BCN_MAX_CSA_CPT; i++)
	{
		cmd.csa_oft[i] = 0;
	}

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || resp.status != CFGMACSW_SUCCESS)
		res = -1;

	os_free(cmd.bcn);
	return res;
}

int wpa_macsw_driver_control_bcn(struct wpa_macsw_driver_itf_data *drv,
                                     uint8_t bcn_mode, int bcn_timer, bool bcn_stop)
{
       struct cfgmacsw_bcn_control cmd;
       struct cfgmacsw_resp resp;
       int res = 0;

       wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_BCN_CONTROL_CMD, sizeof(cmd));
       wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_BCN_CONTROL_RESP, sizeof(resp));

       cmd.fhost_vif_idx = drv->fhost_vif_idx;
       cmd.bcn_mode = bcn_mode;
       cmd.bcn_timer = bcn_timer;
       cmd.bcn_stop = bcn_stop;

       if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || resp.status != CFGMACSW_SUCCESS)
            res = -1;

       return res;
}

static int macsw_populate_2g_mode(struct hostapd_hw_modes *mode,
				  const struct cfgmacsw_hw_feature *feat,
				  enum hostapd_hw_mode hw_mode,
				  bool is_11b_only_rates)
{
	struct hostapd_channel_data *chan;
	struct mac_chan_def *chan_tag;
	int i;

	mode->mode = hw_mode;
	mode->num_channels = feat->chan->chan2G4_cnt;
	if (hw_mode == HOSTAPD_MODE_IEEE80211B) {
		mode->channels = macsw_2g_11b_channels;
	} else {
		mode->channels = os_malloc(feat->chan->chan2G4_cnt *
				   sizeof(struct hostapd_channel_data));
		if (!mode->channels)
			return -1;
	}

	chan = mode->channels;
	chan_tag = feat->chan->chan2G4;
	for (i = 0; i < feat->chan->chan2G4_cnt; i++, chan++, chan_tag++)
		macsw_to_hostapd_channel(chan_tag, chan);

	mode->rates = macsw_init_rates(&mode->num_rates, is_11b_only_rates);
	if (!mode->rates)
		return -1;

	if (hw_mode == HOSTAPD_MODE_IEEE80211G && feat->me_config.ht_supp) {
		macsw_ht_capabilities_init(mode, (struct mac_htcapability *)&feat->me_config.ht_cap);

		if (feat->me_config.he_supp)
			macsw_he_capabilities_init(mode, (struct mac_hecapability *)&feat->me_config.he_cap);
	}

	return 0;
}


static struct hostapd_hw_modes *wpa_macsw_driver_get_hw_feature_data(void *priv,
								    u16 *num_modes,
								    u16 *flags, u8 *dfs)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_msg cmd;
	struct cfgmacsw_hw_feature feat;
	struct hostapd_hw_modes *modes, *mode;
	struct hostapd_channel_data *chan;
	struct mac_chan_def *chan_tag;
	int i;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_HW_FEATURE_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &feat.hdr, CFGMACSW_HW_FEATURE_RESP, sizeof(feat));

	*flags = 0;
	*dfs = 0;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &feat.hdr))
		return NULL;

	*num_modes = 0;
	if (feat.chan->chan2G4_cnt)
		*num_modes += 2;
	if (feat.chan->chan5G_cnt)
		*num_modes += 1;
	modes = os_zalloc(*num_modes * sizeof(struct hostapd_hw_modes));
	if (!modes)
		return NULL;

	mode = modes;
	if (feat.chan->chan2G4_cnt) {
		/*
		 * Export 2.4 GHz primarily as 11g so STA/AP capability
		 * derivation keeps using the normal ERP path. Add a separate
		 * 11b mode for channel 14 and explicit 11b-only AP operation.
		 */
		if (macsw_populate_2g_mode(mode, &feat, HOSTAPD_MODE_IEEE80211G,
					   feat.ap_11b_only))
			goto err;
		mode++;

		if (macsw_populate_2g_mode(mode, &feat, HOSTAPD_MODE_IEEE80211B,
					   true))
			goto err;
		mode++;
	}

	if (feat.chan->chan5G_cnt) {
		mode->mode = HOSTAPD_MODE_IEEE80211A;
		mode->num_channels = feat.chan->chan5G_cnt;
		mode->channels = os_malloc(feat.chan->chan5G_cnt *
					   sizeof(struct hostapd_channel_data));
		if (!mode->channels)
			goto err;

		chan = mode->channels;
		chan_tag = feat.chan->chan5G;
		for (i = 0 ; i < feat.chan->chan5G_cnt ; i++, chan++, chan_tag++) {
			macsw_to_hostapd_channel(chan_tag, chan);
		}

		mode->rates = (int *) macsw_legacy_rates_5g;
		mode->num_rates = ARRAY_SIZE(macsw_legacy_rates_5g);

		if (feat.me_config.ht_supp) {
			macsw_ht_capabilities_init(mode, &feat.me_config.ht_cap);

			if (feat.me_config.vht_supp)
				macsw_vht_capabilities_init(mode, &feat.me_config.vht_cap);

			if (feat.me_config.he_supp)
				macsw_he_capabilities_init(mode, &feat.me_config.he_cap);
		}
		macsw_set_5g_channel_width_flags(mode,
						 feat.me_config.phy_bw_max);
		mode++;
	}

	return modes;

err:
	for (i = 0; i < *num_modes; i++) {
		if (!macsw_hw_feature_uses_static_channels(modes[i].channels))
			os_free(modes[i].channels);
		if (!macsw_hw_feature_uses_static_rates(modes[i].rates))
			os_free(modes[i].rates);
	}

	os_free(modes);
	return NULL;
}

static int wpa_macsw_driver_get_capa(void *priv, struct wpa_driver_capa *capa)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_msg cmd;
	struct cfgmacsw_get_capa_resp resp;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_GET_CAPA_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_GET_CAPA_RESP, sizeof(resp));

	os_memset(capa, 0, sizeof(*capa));

	// Send command to get actual cipher support from fhost
	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr)) {
		wpa_printf(MSG_ERROR, "Failed to get capabilities from fhost");
		return -1;
	}

	capa->key_mgmt = WPA_DRIVER_CAPA_KEY_MGMT_WPA |
			 WPA_DRIVER_CAPA_KEY_MGMT_WPA_PSK |
			 WPA_DRIVER_CAPA_KEY_MGMT_WPA2 |
			 WPA_DRIVER_CAPA_KEY_MGMT_WPA2_PSK |
			 WPA_DRIVER_CAPA_KEY_MGMT_SUITE_B |
			 WPA_DRIVER_CAPA_KEY_MGMT_SUITE_B_192;

	// Build cipher capabilities from fhost response
	capa->enc = WPA_DRIVER_CAPA_ENC_WEP40 | WPA_DRIVER_CAPA_ENC_WEP104;

	if (resp.cipher_support & CFGMACSW_CIPHER_TKIP)
		capa->enc |= WPA_DRIVER_CAPA_ENC_TKIP;
	if (resp.cipher_support & CFGMACSW_CIPHER_CCMP)
		capa->enc |= WPA_DRIVER_CAPA_ENC_CCMP;
	if (resp.cipher_support & CFGMACSW_CIPHER_CCMP_256)
		capa->enc |= WPA_DRIVER_CAPA_ENC_CCMP_256;
	if (resp.cipher_support & CFGMACSW_CIPHER_GCMP_128)
		capa->enc |= WPA_DRIVER_CAPA_ENC_GCMP;
	if (resp.cipher_support & CFGMACSW_CIPHER_GCMP_256)
		capa->enc |= WPA_DRIVER_CAPA_ENC_GCMP_256;

#if MACSW_MFP
	capa->enc |= WPA_DRIVER_CAPA_ENC_BIP;
#endif

        capa->auth = WPA_DRIVER_AUTH_OPEN |
                     WPA_DRIVER_AUTH_SHARED |
                     WPA_DRIVER_AUTH_LEAP;

	capa->flags = WPA_DRIVER_FLAGS_SET_KEYS_AFTER_ASSOC_DONE |
		      WPA_DRIVER_FLAGS_HT_2040_COEX |
		      WPA_DRIVER_FLAGS_VALID_ERROR_CODES;

#if MACSW_BEACONING
	capa->flags |= WPA_DRIVER_FLAGS_AP |
		       WPA_DRIVER_FLAGS_EAPOL_TX_STATUS |
#ifndef CFG_ENABLE_AP_PS
		       WPA_DRIVER_FLAGS_AP_MLME;
#else
		       WPA_DRIVER_FLAGS_AP_MLME |
		       WPA_DRIVER_FLAGS_AP_UAPSD;
#endif
	capa->flags |= WPA_DRIVER_FLAGS_AP_CSA;
#endif
#if MACSW_CRYPTOLIB
	capa->flags |= WPA_DRIVER_FLAGS_SAE;
#endif
#if MACSW_P2P
	capa->flags |= WPA_DRIVER_FLAGS_P2P_CONCURRENT;
	capa->flags |= WPA_DRIVER_FLAGS_P2P_CAPABLE;
#endif
#if MACSW_TDLS
	capa->flags |= WPA_DRIVER_FLAGS_TDLS_SUPPORT;
#endif
#if MACSW_MESH_EN
	capa->flags |= WPA_DRIVER_FLAGS_MESH;
#endif
#if MACSW_WFA
    capa->flags |= WPA_DRIVER_FLAGS_OBSS_SCAN;
    printf("CI: WFA macro active, sentinel=%d\r\n", __ci_wfa_sentinel);
#endif

	capa->wmm_ac_supported = 0;
	//capa->mac_addr_rand_scan_supported = 0;
	//capa->mac_addr_rand_sched_scan_supported = 0;
	capa->max_scan_ssids = 1;
	//capa->max_sched_scan_ssids = 0;
	//capa->max_sched_scan_plans = 0;
	//capa->max_sched_scan_plan_interval = 0;
	//capa->max_sched_scan_plan_iterations = 0;
	//capa->sched_scan_supported = 0;
	//capa->max_match_sets = 0;
	//capa->max_remain_on_chan = 100;
	capa->max_stations = MACSW_REMOTE_STA_MAX;
	//capa->probe_resp_offloads;
	//capa->max_acl_mac_addrs;
	capa->num_multichan_concurrent = 1;
	capa->extended_capa = drv->gdrv->extended_capab;
	capa->extended_capa_mask = drv->gdrv->extended_capab_mask;
	capa->extended_capa_len = sizeof(drv->gdrv->extended_capab);
	//capa->wowlan_triggers;
	//capa->rrm_flags = 0;
	//capa->conc_capab = 0;
	//capa->max_conc_chan_2_4 = 0;
	//capa->max_conc_chan_5_0 = 0;
	capa->max_csa_counters = 2;

	return 0;
}

static int wpa_macsw_driver_set_key(void *priv, struct wpa_driver_set_key_params *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_set_key cmd;
	struct cfgmacsw_resp resp = { 0 };
	int ret;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_SET_KEY_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_SET_KEY_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.addr = (const struct mac_addr *)params->addr;
	if (params->alg == WPA_ALG_NONE) {
		cmd.cipher_suite = MAC_CIPHER_INVALID;
	} else {
		cmd.cipher_suite = hostapd_to_macsw_cipher(params->alg, params->key_len);
		if (cmd.cipher_suite == MAC_CIPHER_INVALID)
			return -1;
	}
	cmd.key_idx = params->key_idx;
	cmd.key = params->key;
	cmd.key_len = params->key_len;
	cmd.seq = params->seq;
	cmd.seq_len = params->seq_len;
	cmd.pairwise = !!(params->key_flag & KEY_FLAG_PAIRWISE);

	ret = fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);
	if (ret || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	return 0;
}

static u32 macsw_survey_sequence;

static int wpa_macsw_driver_scan2(void *priv, struct wpa_driver_scan_params *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_scan cmd;
	struct cfgmacsw_resp resp = { 0 };
	int ret;

	memset(&cmd, 0, sizeof(cmd));

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_SCAN_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_SCAN_RESP, sizeof(resp));

	if (params->num_ssids > SCAN_SSID_MAX)
		return -1;

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.passive = false;
	if (params->num_ssids == 0) {
		params->num_ssids = 1;
		params->ssids[0].ssid = NULL;
		params->ssids[0].ssid_len = 0;
		cmd.passive = true;
	}
	cmd.ssids = (struct cfgmacsw_scan_ssid *)params->ssids;
	cmd.ssid_cnt = params->num_ssids;
	cmd.extra_ies = params->extra_ies;
	cmd.extra_ies_len = params->extra_ies_len;
	cmd.freqs = params->freqs;
	cmd.no_cck = params->p2p_probe;
	cmd.bssid = params->bssid;
	if (params->duration_mandatory)
		cmd.duration = params->duration;
	else
		cmd.duration = 0;
	cmd.probe_cnt = params->probe_cnt;
	cmd.is_cntrl_link = false;
	if (++macsw_survey_sequence == 0)
		++macsw_survey_sequence;
	drv->survey_id = cmd.survey_id = macsw_survey_sequence;

	ret = fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);
	WPA_P2P_DEBUG("P2PDBG drv_scan_req fhost_vif=%d ret=%d status=%d ssid_cnt=%d first_freq=%d p2p_probe=%d ie_len=%u\r\n",
	       drv->fhost_vif_idx, ret, resp.status, cmd.ssid_cnt,
	       params->freqs ? params->freqs[0] : 0, params->p2p_probe,
	       (unsigned int) params->extra_ies_len);
	if (ret || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	drv->status |= MACSW_SCANNING;

	return 0;
}

static int wpa_macsw_driver_get_survey(void *priv, unsigned int freq)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_get_survey cmd = {0};
	struct cfgmacsw_get_survey_resp resp = {0};
	union wpa_event_data data;
	struct freq_survey *survey, *tmp;
	unsigned int i;
	int ret = -1;

	os_memset(&data, 0, sizeof(data));
	dl_list_init(&data.survey_results.survey_list);
	data.survey_results.freq_filter = freq;
	cmd.results = os_calloc(SCAN_CHANNEL_MAX, sizeof(*cmd.results));
	if (!cmd.results)
		return -1;
	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_GET_SURVEY_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_GET_SURVEY_RESP, sizeof(resp));
	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.survey_id = drv->survey_id;
	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) ||
	    resp.status != CFGMACSW_SUCCESS || !resp.count ||
	    resp.count > SCAN_CHANNEL_MAX)
		goto out;

	for (i = 0; i < resp.count; i++) {
		struct cfgmacsw_survey *raw = &cmd.results[i];
		if (freq && freq != raw->freq)
			continue;
		/* Require full coverage; missing measurements must never win ACS. */
		if (!raw->time_ms || raw->busy_ms > raw->time_ms || raw->noise_dbm >= 0) {
			wpa_printf(MSG_ERROR, "ACS: Invalid survey for %u MHz", raw->freq);
			goto out;
		}
		survey = os_zalloc(sizeof(*survey));
		if (!survey)
			goto out;
		survey->ifidx = drv->fhost_vif_idx;
		survey->freq = raw->freq;
		survey->nf = raw->noise_dbm;
		survey->channel_time = raw->time_ms;
		survey->channel_time_busy = raw->busy_ms;
		survey->filled = SURVEY_HAS_NF | SURVEY_HAS_CHAN_TIME |
			SURVEY_HAS_CHAN_TIME_BUSY;
		dl_list_add_tail(&data.survey_results.survey_list, &survey->list);
	}
	if (dl_list_empty(&data.survey_results.survey_list))
		goto out;
	/* hostapd takes ownership of accepted samples synchronously. */
	wpa_supplicant_event(drv->ctx, EVENT_SURVEY, &data);
	ret = 0;
out:
	dl_list_for_each_safe(survey, tmp, &data.survey_results.survey_list,
			     struct freq_survey, list) {
		dl_list_del(&survey->list);
		os_free(survey);
	}
	os_free(cmd.results);
	return ret;
}

static struct wpa_scan_results * wpa_macsw_driver_get_scan_results2(void *priv)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	int nb_res = dl_list_len(&drv->scan_res);
	struct wpa_scan_results *res;
	struct wpa_macsw_driver_scan_res *cur, *next;
	int i = 0;


	res = os_malloc(sizeof(struct wpa_scan_results));
	if (!res) {
		return NULL;
	}
	res->num = nb_res;

	if (nb_res) {
		res->res = os_malloc(sizeof(struct wpa_scan_res *) * nb_res);
		if (!res->res) {
			os_free(res);
			return NULL;
		}

		dl_list_for_each_safe(cur, next, &drv->scan_res,
				      struct wpa_macsw_driver_scan_res, list) {
			if (!cur->res->ie_len) {
				cur->res->ie_len = cur->res->beacon_ie_len;
				cur->res->beacon_ie_len = 0;
			}
			res->res[i] = cur->res;
			dl_list_del(&cur->list);
			os_free(cur);
			i++;
		}
		os_get_reltime(&res->fetch_time);
	} else {
		res->res = NULL;
	}

	return res;
}

static int wpa_macsw_driver_vif_update(struct wpa_macsw_driver_itf_data *drv,
					int type, int p2p)
{
	struct cfgmacsw_set_vif_type cmd;
	struct cfgmacsw_resp resp;

	// Update the interface with correct parameters
	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_SET_VIF_TYPE_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_SET_VIF_TYPE_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.type = type;
	cmd.p2p = p2p;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	return 0;
}

static int wpa_macsw_driver_associate_ap(struct wpa_macsw_driver_itf_data *drv,
					struct wpa_driver_associate_params *params)
{
	if (params->uapsd == -1)
		params->uapsd = 0;

	fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, AP_MGMT_RX_FILTER);

	return 0;
}

static int wpa_macsw_driver_associate(void *priv,
				     struct wpa_driver_associate_params *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_connect cmd;
	struct cfgmacsw_resp resp = { 0 };
	int ret;

	if (params->mode == IEEE80211_MODE_AP)
		return wpa_macsw_driver_associate_ap(drv, params);

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_CONNECT_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_CONNECT_RESP, sizeof(resp));

	if (!params->bssid)
		return -1;
	cmd.bssid = params->bssid;
	cmd.ssid.ssid = params->ssid;
	cmd.ssid.len = params->ssid_len;

	cmd.chan.freq = params->freq.freq;
	if (params->freq.freq < 5000)
		cmd.chan.band = PHY_BAND_2G4;
	else
		cmd.chan.band = PHY_BAND_5G;
	cmd.chan.flags = 0;
	cmd.chan.tx_power = 0;
    cmd.wpa = 0;

	cmd.flags = CONTROL_PORT_HOST;
	if ((params->pairwise_suite == WPA_CIPHER_WEP40) ||
	    (params->pairwise_suite == WPA_CIPHER_TKIP) ||
	    (params->pairwise_suite == WPA_CIPHER_WEP104))
		cmd.flags |= DISABLE_HT;
	if (params->wpa_proto) {
		cmd.flags |= WPA_WPA2_IN_USE;
        cmd.wpa = params->wpa_proto;
    }
	if (params->key_mgmt_suite == WPA_KEY_MGMT_IEEE8021X_NO_WPA &&
	    (params->pairwise_suite == WPA_CIPHER_NONE ||
	     params->pairwise_suite == WPA_CIPHER_WEP104 ||
	     params->pairwise_suite == WPA_CIPHER_WEP40))
		cmd.flags |= CONTROL_PORT_NO_ENC;

	if (params->mgmt_frame_protection == MGMT_FRAME_PROTECTION_REQUIRED)
		cmd.flags |= MFP_IN_USE;

	cmd.ctrl_port_ethertype = htons(ETH_P_PAE);

	// Only consider authentication algo that are supported
	params->auth_alg &= (WPA_AUTH_ALG_OPEN | WPA_AUTH_ALG_SHARED |
			     WPA_AUTH_ALG_FT | WPA_AUTH_ALG_SAE);

	if (params->auth_alg == 0)
		return -2;

	cmd.auth_alg = hostapd_to_macsw_auth_alg(params->auth_alg);
	if (cmd.auth_alg == MAC_AUTH_ALGO_INVALID)  {
		// Multiple Authentication algos (as we already filter out unsupported algo).
		int auth_alg;

		if (drv->next_auth_alg & params->auth_alg)
			params->auth_alg &= drv->next_auth_alg;
		else
			drv->next_auth_alg = params->auth_alg;

		// drv->next_auth_alg contains the list of auth algs. Try with
		// the first one (i.e. with the MSB) and if it is not supported
		// it will be removed in wpa_macsw_driver_process_connect_event
		auth_alg = (1 << (31 - co_clz(params->auth_alg)));
		cmd.auth_alg = hostapd_to_macsw_auth_alg(auth_alg);
	}

	if (cmd.auth_alg == MAC_AUTH_ALGO_SAE) {
		cmd.wpa = MAC_AUTH_ALGO_SAE;
	}

	cmd.fhost_vif_idx = drv->fhost_vif_idx;

	/* for now only support station role */
	if (params->mode != IEEE80211_MODE_INFRA)
		return -3;

	{
		struct fhost_vif_status vif_status;
		int p2p = (drv->fhost_vif_idx != MGMR_VIF_STA);

		if (!fhost_get_vif_status(drv->fhost_vif_idx, &vif_status) &&
		    vif_status.type != VIF_STA) {
			wpa_printf(MSG_INFO,
				   "P2P: convert fhost_vif=%d type=%d to STA before associate",
				   drv->fhost_vif_idx, vif_status.type);
			if (wpa_macsw_driver_vif_update(drv, VIF_STA, p2p))
				return -4;
		}
	}

	cmd.uapsd = params->uapsd;

	cmd.ie = params->wpa_ie;
	cmd.ie_len = params->wpa_ie_len;
	/* cmd is not zeroed. 0 keeps the MACSW default.
	 * 300 s and above are passed as 299 s: one ke_timer delay must stay under 300 s. */
	if (params->auth_assoc_timeout_sec <= 0)
		cmd.auth_assoc_timeout_sec = 0;
	else if (params->auth_assoc_timeout_sec > 299)
		cmd.auth_assoc_timeout_sec = 299;
	else
		cmd.auth_assoc_timeout_sec = (uint16_t)params->auth_assoc_timeout_sec;

	ret = fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);
	WPA_P2P_DEBUG("P2PDBG drv_assoc fhost_vif=%d ret=%d status=%d bssid=" MACSTR
	       " ssid_len=%d freq=%d mode=%d\r\n",
	       drv->fhost_vif_idx, ret, resp.status, MAC2STR(params->bssid),
	       params->ssid_len, params->freq.freq, params->mode);
	if (ret || (resp.status != CFGMACSW_SUCCESS))
		return -4;

	/* Early returns above did not accept the connect, so they leave this clear. */
	drv->status |= MACSW_CONNECTING;
	return 0;
}

static int wpa_macsw_driver_get_bssid(void *priv, u8 *bssid)
{
	struct wpa_macsw_driver_itf_data *drv = priv;

	if (drv->status & MACSW_ASSOCIATED) {
		memcpy(bssid, drv->bssid, ETH_ALEN);
	} else {
		memset(bssid, 0, ETH_ALEN);
	}

	return 0;
}

static int wpa_macsw_driver_get_ssid(void *priv, u8 *ssid)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	int ret = 0;

	if (drv->status & MACSW_ASSOCIATED) {
		if (drv->ssid) {
			memcpy(ssid, drv->ssid, drv->ssid_len);
			ret = drv->ssid_len;
		} else {
			ret = -1;
		}
	}

	return ret;
}

static int wpa_macsw_driver_set_supp_port(void *priv, int authorized)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_ctrl_port cmd;
	struct cfgmacsw_resp resp;

	if (!(drv->status & MACSW_ASSOCIATED))
		return 0;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_CTRL_PORT_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_CTRL_PORT_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.authorized = authorized;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	return 0;
}

static int wpa_macsw_driver_deauthenticate(void *priv, const u8 *addr, u16 reason_code)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_disconnect cmd;
	struct cfgmacsw_resp resp;

	/* CONNECTING has no BSSID yet, so only an associated link compares addr. */
	if (!(drv->status & MACSW_ASSOCIATED) &&
	    !(drv->status & MACSW_CONNECTING))
		return -1;

	if ((drv->status & MACSW_ASSOCIATED) &&
	    memcmp(addr, drv->bssid, ETH_ALEN))
		return -1;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_DISCONNECT_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_DISCONNECT_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.reason_code = reason_code;
    cmd.status_code = wpa_supplicant_get_status_code(drv->ctx);

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	/* DISASSOC_PENDING only marks a link that already associated. */
	if (drv->status & MACSW_ASSOCIATED)
		drv->status |= MACSW_DISASSOC_PENDING;
	drv->status &= ~MACSW_CONNECTING;

	return 0;
}

/* Derive the result inside the WPA task and attach it to the existing event. */
static void wpa_macsw_driver_connected(struct wpa_macsw_driver_itf_data *drv)
{
    struct wpa_supplicant *wpa_s = drv->ctx;
    struct fhost_wpa_connected connected = {0};

    memcpy(connected.bssid, wpa_s->bssid, sizeof(connected.bssid));
#if defined(CONFIG_SAE) && defined(CONFIG_SME)
    if (wpa_key_mgmt_sae(wpa_s->key_mgmt) && wpa_s->sae_auth_completed &&
        wpa_s->sme.sae.state == SAE_ACCEPTED) {
#ifndef CONFIG_SAE_BASIC_ONLY
        connected.sae_method = wpa_s->sme.sae.h2e ? WIFI_MGMR_SAE_METHOD_H2E :
                                                  WIFI_MGMR_SAE_METHOD_HNP;
#else
        connected.sae_method = WIFI_MGMR_SAE_METHOD_HNP;
#endif
    }
#endif
    wpa_s->sae_auth_completed = false;
    fhost_wpa_send_event(FHOST_WPA_CONNECTED, &connected, sizeof(connected),
                        drv->fhost_vif_idx);
}

static int wpa_macsw_driver_set_operstate(void *priv, int state, int  old_state, int new_state)
{
	struct wpa_macsw_driver_itf_data *drv = priv;

	if ((old_state == -1) && (new_state == -1)) {
		if (state == 1) {
			drv->status |= MACSW_COMPLETED;
			drv->next_auth_alg = 0;
			wpa_macsw_driver_connected(drv);
		} else if (drv->status & MACSW_COMPLETED) {
			// set_operstate is called with state = 0 when wpa state machine
			// enters WPA_ASSOCIATING, WPA_ASSOCIATED or WPA_DISCONNECTED
			// We just want to send disconnected when WPA_DISCONNECTED state is entered
			// (i.e. when WPA_COMPLETED was first entered)
			drv->status &= ~MACSW_COMPLETED;
			fhost_wpa_send_event(FHOST_WPA_DISCONNECTED, NULL, 0, drv->fhost_vif_idx);
		}
	} else {
		if (state == 1) {
			drv->status |= MACSW_COMPLETED;
			drv->next_auth_alg = 0;
			wpa_macsw_driver_connected(drv);
		} else if ( (old_state > WPA_INACTIVE) &&
					(new_state == WPA_DISCONNECTED)) {
			// set_operstate is called with state = 0 when wpa state machine
			// enters WPA_ASSOCIATING, WPA_ASSOCIATED or WPA_DISCONNECTED
			// We just want to send disconnected when WPA_DISCONNECTED state is entered
			// (i.e. when WPA_COMPLETED was first entered)
			drv->status &= ~MACSW_COMPLETED;
			fhost_wpa_send_event(FHOST_WPA_DISCONNECTED, NULL, 0, drv->fhost_vif_idx);
		}
	}

	return 0;
}

static int wpa_macsw_driver_send_mlme(void *priv, const u8 *data, size_t data_len,
				     int noack, unsigned int freq, const u16 *csa_offs,
				     size_t csa_offs_len, int no_encrypt,
				     unsigned int wait)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct wpa_mac_tx_frame *tx_frame = NULL;
	struct macsw_tx_peer *peer;
	cb_fhost_tx cb = NULL;
    uint32_t ret = 0;


	if (freq || csa_offs_len) {
		//TRACE_FHOST(ERR, "[WPA] TODO: support freq/csa_offs_len in send_mlme");
	}

	if (!noack) {
		tx_frame = wpa_macsw_driver_init_tx_frame(drv, data, data_len, NULL);
		if (!tx_frame) {
            wpa_extra_printf("[WPA]%s No tx frame!\r\n", __func__);
			return -1;
        }
		cb = wpa_macsw_driver_tx_status;
		if ((drv->status & MACSW_AP_STARTED) &&
		    data_len >= IEEE80211_HDRLEN + 4 &&
		    WLAN_FC_GET_TYPE(data[0]) == WLAN_FC_TYPE_MGMT &&
		    (WLAN_FC_GET_STYPE(data[0]) == WLAN_FC_STYPE_ASSOC_RESP ||
		     WLAN_FC_GET_STYPE(data[0]) == WLAN_FC_STYPE_REASSOC_RESP) &&
		    WPA_GET_LE16(data + IEEE80211_HDRLEN + 2) == WLAN_STATUS_SUCCESS) {
			peer = macsw_tx_peer_find(drv,
					 ((const struct ieee80211_hdr *) data)->addr1, 0);
			if (!peer || !(tx_frame->assoc_cookie = macsw_tx_next_token())) {
				wpa_macsw_driver_release_tx_frame(tx_frame);
				return -1;
			}
			tx_frame->peer_epoch = peer->epoch;
			/* Register before handing ownership to FHOST: a rejected TX
			 * can already call back synchronously. Its caller still gets
			 * the real submission failure and performs normal cleanup. */
			peer->assoc_cookie = tx_frame->assoc_cookie;
		}
	}

    ret = fhost_send_80211_frame(drv->fhost_vif_idx, data, data_len, 0, cb, tx_frame);
    if (ret < 4) {
        /* 0/1/2 precede the FHOST handoff. For 3, FHOST has consumed
         * the buffer and may already have invoked cb; do not free twice. */
        if (ret < 3 && tx_frame)
            wpa_macsw_driver_release_tx_frame(tx_frame);
        wpa_extra_printf("[WPA]Fhost send failed, ret is %u\r\n", ret);
        return -1;
    }

	return 0;
}

static int wpa_macsw_driver_send_external_auth_status(void *priv,
						     struct external_auth *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_external_auth_status status;
	struct cfgmacsw_resp resp;

	if (!(drv->status & MACSW_EXT_AUTH))
	{
		// If external authentication has not been started then this is an
		// AP or MESH interface.
		// Now that SAE processing is done we can re-start processing probe request
		fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, AP_MGMT_RX_FILTER);
		return 0;
	}

	drv->status &= ~MACSW_EXT_AUTH;
	fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, STA_MGMT_RX_FILTER);
	wpa_macsw_msg_hdr_init(drv, &status.hdr, CFGMACSW_EXTERNAL_AUTH_STATUS_RESP, sizeof(status));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_EXTERNAL_AUTH_STATUS_RESP_RESP, sizeof(resp));
	status.fhost_vif_idx = drv->fhost_vif_idx;
	status.status = params->status;

	if (fhost_cntrl_cfgmacsw_cmd_send(&status.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	return 0;
}

static int wpa_macsw_driver_set_ap(void *priv, struct wpa_driver_ap_params *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_start_ap cmd;
	struct cfgmacsw_resp resp;
	int res = -1;
	int p2p = 0;

	drv->dtim_period = params->dtim_period;

	if (drv->status & MACSW_AP_STARTED)
		return wpa_macsw_driver_update_bcn(drv, params);

#ifdef CONFIG_MACSW_P2P
	if (!p2p && params->ssid && params->ssid_len >= 7 &&
	    os_memcmp(params->ssid, "DIRECT-", 7) == 0)
		p2p = 1;
#endif

	if (wpa_macsw_driver_vif_update(drv, VIF_AP, p2p))
		return -1;
	if (macsw_tx_vif_renew(drv))
		return -1;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_START_AP_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_START_AP_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.basic_rates.length = 0;
	if (params->basic_rates) {
		int i = 0;
		while (params->basic_rates[i] != -1) {
			cmd.basic_rates.array[i] = ((uint8_t)(params->basic_rates[i] / 5) |
						    MAC_BASIC_RATE);
			i++;
		}
		cmd.basic_rates.length = i;
	}
	hostapd_to_macsw_op_channel(params->freq, &cmd.chan);

	cmd.bcn = wpa_macsw_build_bcn(params, &cmd.bcn_len, &cmd.tim_oft, &cmd.tim_len);
	if (!cmd.bcn)
		return -1;
	cmd.bcn_int = params->beacon_int;
	cmd.flags = CONTROL_PORT_HOST;
	if (params->key_mgmt_suites & WPA_KEY_MGMT_IEEE8021X_NO_WPA &&
	    (!params->pairwise_ciphers ||
	     params->pairwise_ciphers & (WPA_CIPHER_WEP104 | WPA_CIPHER_WEP40)))
		cmd.flags |= CONTROL_PORT_NO_ENC;
	if (params->wpa_version)
		cmd.flags |= WPA_WPA2_IN_USE;
	cmd.ctrl_ethertype = htons(ETH_P_PAE);

	if (!fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) &&
	    (resp.status == CFGMACSW_SUCCESS)) {
		res = 0;
		drv->status |= MACSW_AP_STARTED;
	}

	os_free(cmd.bcn);
	return res;
}

static int wpa_macsw_driver_switch_channel(void *priv,
					   struct csa_settings *settings)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_bcn_update cmd;
	struct cfgmacsw_resp resp;
	struct wpa_driver_ap_params params;
	int res = 0;

	if (!(drv->status & MACSW_AP_STARTED))
		return -1;

	/* Build a beacon carrying the CSA IE (settings->beacon_csa). Only the
	 * head/tail/dtim fields are consumed by wpa_macsw_build_bcn(). */
	os_memset(&params, 0, sizeof(params));
	params.head = settings->beacon_csa.head;
	params.head_len = settings->beacon_csa.head_len;
	params.tail = settings->beacon_csa.tail;
	params.tail_len = settings->beacon_csa.tail_len;
	params.dtim_period = drv->dtim_period;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_BCN_UPDATE_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_BCN_UPDATE_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.bcn = wpa_macsw_build_bcn(&params, &cmd.bcn_len, &cmd.tim_oft, &cmd.tim_len);
	if (!cmd.bcn)
		return -1;

	/* hostapd reports the CSA counter offset relative to the beacon tail,
	 * while the firmware expects an offset from the start of the beacon
	 * buffer. wpa_macsw_build_bcn() lays the buffer out as
	 * [head][TIM][tail], so shift by (tim_oft + tim_len). */
	for (int i = 0; i < BCN_MAX_CSA_CPT; i++) {
		if (settings->counter_offset_beacon[i])
			cmd.csa_oft[i] = cmd.tim_oft + cmd.tim_len +
					 settings->counter_offset_beacon[i];
		else
			cmd.csa_oft[i] = 0;
	}

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || resp.status != CFGMACSW_SUCCESS)
		res = -1;

	os_free(cmd.bcn);
	return res;
}

static int wpa_macsw_driver_deinit_ap(void *priv)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_resp resp;
	struct cfgmacsw_set_vif_type cmd;
	int epoch_ret = macsw_tx_vif_renew(drv);

	// Always reset to STA filter whatever initial interface type
	fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, STA_MGMT_RX_FILTER);

	if (drv->status & MACSW_AP_STARTED) {
		struct cfgmacsw_stop_ap stop;
		drv->status &= ~MACSW_AP_STARTED;
		wpa_macsw_msg_hdr_init(drv, &stop.hdr, CFGMACSW_STOP_AP_CMD, sizeof(stop));
		wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_STOP_AP_RESP, sizeof(resp));
		stop.fhost_vif_idx = drv->fhost_vif_idx;

		if (fhost_cntrl_cfgmacsw_cmd_send(&stop.hdr, &resp.hdr) ||
		    (resp.status != CFGMACSW_SUCCESS))
			return -1;
	}

	if (drv->status & MACSW_SCANNING) {
		// TODO:
		//TRACE_FHOST(ERR, "Need to abort scan");
	}

	// Group teardown keeps a temporary P2P interface alive for further use.
	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_SET_VIF_TYPE_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_SET_VIF_TYPE_RESP, sizeof(resp));
	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	if (drv->status & MACSW_RESTORE_UNKNOWN) {
		cmd.type = VIF_STA;
		cmd.p2p = true;
	} else {
		cmd.type = drv->vif_init_type;
		cmd.p2p = false;
	}

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	return epoch_ret;
}

static int wpa_macsw_driver_set_tx_queue_params(void *priv, int queue, int aifs, int cw_min,
					       int cw_max, int burst_time)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_set_edca cmd;
	struct cfgmacsw_resp resp;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_SET_EDCA_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_SET_EDCA_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;

	// In WPA Supplicant the order of the tx queue is inversed compare to the MAC:
	// conf->tx_queue[0] = txq_vo ... conf->tx_queue[3] = txq_bk
	// An inversion of the order is done before copying to the tx_queue of the MAC
	cmd.hw_queue = (AC_MAX - 1) - queue;
	cmd.aifsn = aifs;
	cmd.cwmin = cw_min;
	cmd.cwmax = cw_max;
	cmd.txop = (burst_time * 100 + 16) / 32;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	return 0;
}

static int wpa_macsw_driver_hapd_send_eapol(void *priv, const u8 *addr, const u8 *data,
					   size_t data_len, int encrypt,
					   const u8 *own_addr, u32 flags)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmac_tx_status_event event;
	struct wpa_mac_tx_frame *tx_frame;
	bool ack;
	struct macsw_tx_peer *peer = macsw_tx_peer_find(drv, addr, 0);

	/* A queued EAPOL confirmation must not be attributed to a replacement
	 * station with the same address. Do not submit untracked AP traffic. */
	if ((drv->status & MACSW_AP_STARTED) && !peer)
		return -1;

	if (net_l2_send(fhost_to_net_if(drv->fhost_vif_idx), data, data_len, ETH_P_PAE,
			addr, &ack))
		return -1;

	tx_frame = wpa_macsw_driver_init_tx_frame(drv, data, data_len, addr);
	if (!tx_frame)
		return -1;

	event.hdr.id = CFGMACSW_TX_STATUS_EVENT;
	event.hdr.len = sizeof(event);
	event.data = (uint8_t *)tx_frame;
	event.acknowledged = ack;

	if (fhost_cntrl_cfgmacsw_event_send(&event.hdr))
		wpa_macsw_driver_release_tx_frame(tx_frame);

	return 0;
}

#ifdef CONFIG_WIFI_WDS
static void wpa_macsw_wds_auto_release(struct wpa_macsw_driver_itf_data *drv,
				       const u8 *addr, bool bound)
{
	if (bound)
		fhost_wds_auto_peer_bind(drv->fhost_vif_idx, addr, false);
}
#endif

static int wpa_macsw_driver_sta_add(void *priv, struct hostapd_sta_add_params *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_resp resp;
	struct macsw_tx_peer *peer = NULL;
	u32 peer_epoch = 0;
#ifdef CONFIG_WIFI_WDS
	bool wds_bound = false;
#endif

#ifdef CONFIG_WIFI_WDS
	/* Bind before the association response. Same MAC is idempotent.
	 * Take the single backhaul slot before the association response is sent. */
	if (!params->set &&
	    fhost_wds_auto_enabled(drv->fhost_vif_idx, WIFI_WDS_ROLE_AP)) {
		bool backhaul = !!(params->flags & WPA_STA_MULTI_AP);

		if (!backhaul) {
			if (fhost_wds_auto_sta_admit(drv->fhost_vif_idx,
						    params->addr, false) !=
			    WIFI_WDS_OK)
				return -1;
		} else if (fhost_wds_auto_peer_bind(drv->fhost_vif_idx,
						    params->addr, true) !=
			   WIFI_WDS_OK) {
			return -1;
		} else {
			wds_bound = true;
		}
	}
#endif

	if (!params->set && (drv->status & MACSW_AP_STARTED)) {
		peer = macsw_tx_peer_find(drv, params->addr, 1);
		if (!peer || !macsw_tx_vifs[drv->fhost_vif_idx].epoch ||
		    !(peer_epoch = macsw_tx_next_token())) {
#ifdef CONFIG_WIFI_WDS
			wpa_macsw_wds_auto_release(drv, params->addr, wds_bound);
#endif
			return -1;
		}
	}

	if (params->set)
	{
		#if MACSW_MESH_EN
		struct cfgmacsw_mesh_peer_update_ntf cmd;

		if ((params->plink_state == 0) || (params->plink_state > 6))
			return -1;

		memset(&cmd, 0, sizeof(cmd));
		wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_MESH_PEER_UPDATE_NTF_CMD, sizeof(cmd));
		wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_MESH_PEER_UPDATE_NTF_RESP, sizeof(resp));

		cmd.fhost_vif_idx = drv->fhost_vif_idx;
		cmd.addr = (const struct mac_addr *)params->addr;
		cmd.state = mesh_state_conversion[params->plink_state];

		if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
			return -1;
		#else
		return -1;
		#endif
	}
	else
	{
		struct cfgmacsw_sta_add cmd;
		memset(&cmd, 0, sizeof(cmd));
		wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_STA_ADD_CMD, sizeof(cmd));
		wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_STA_ADD_RESP, sizeof(resp));

		cmd.fhost_vif_idx = drv->fhost_vif_idx;
		cmd.aid = params->aid;
		cmd.addr = (const struct mac_addr *)params->addr;

		cmd.rate_set.length = params->supp_rates_len;
		if (cmd.rate_set.length > MAC_RATESET_LEN)
			cmd.rate_set.length = MAC_RATESET_LEN;
		os_memcpy(cmd.rate_set.array, params->supp_rates, cmd.rate_set.length);

		if (params->capability & WLAN_CAPABILITY_SHORT_PREAMBLE)
			cmd.flags |= STA_SHORT_PREAMBLE_CAPA;

		if (params->ht_capabilities) {
			cmd.flags |= STA_HT_CAPA;
			os_memcpy(&cmd.ht_cap, params->ht_capabilities, sizeof(cmd.ht_cap));
		}
		if (params->vht_capabilities) {
			cmd.flags |= STA_VHT_CAPA;
			os_memcpy(&cmd.vht_cap, params->vht_capabilities, sizeof(cmd.vht_cap));
		}
		if (params->he_capab) {
			int ppe_idx, ppe_len;

			cmd.flags |= STA_HE_CAPA;
			os_memcpy(&cmd.he_cap.mac_cap_info, params->he_capab->he_mac_capab_info,
				  sizeof(cmd.he_cap.mac_cap_info));
			os_memcpy(&cmd.he_cap.phy_cap_info, params->he_capab->he_phy_capab_info,
				  sizeof(cmd.he_cap.phy_cap_info));

			cmd.he_cap.mcs_supp.rx_mcs_80 = WPA_GET_LE16(&params->he_capab->optional[0]);
			cmd.he_cap.mcs_supp.tx_mcs_80 = WPA_GET_LE16(&params->he_capab->optional[2]);

			if (params->he_capab->he_phy_capab_info[0] &
			    HE_PHYCAP_CHANNEL_WIDTH_SET_160MHZ_IN_5G) {
				cmd.he_cap.mcs_supp.rx_mcs_160 = WPA_GET_LE16(&params->he_capab->optional[4]);
				cmd.he_cap.mcs_supp.tx_mcs_160 = WPA_GET_LE16(&params->he_capab->optional[6]);
				if (params->he_capab->he_phy_capab_info[0] &
				    HE_PHYCAP_CHANNEL_WIDTH_SET_80PLUS80MHZ_IN_5G) {
					cmd.he_cap.mcs_supp.rx_mcs_80p80 = WPA_GET_LE16(&params->he_capab->optional[8]);
					cmd.he_cap.mcs_supp.tx_mcs_80p80 = WPA_GET_LE16(&params->he_capab->optional[10]);
					ppe_idx = 12;
				} else {
					cmd.he_cap.mcs_supp.rx_mcs_80p80 = 0xFFFF;
					cmd.he_cap.mcs_supp.tx_mcs_80p80 = 0xFFFF;
					ppe_idx = 8;
				}
			} else {
				cmd.he_cap.mcs_supp.rx_mcs_160 = 0xFFFF;
				cmd.he_cap.mcs_supp.tx_mcs_160 = 0xFFFF;
				ppe_idx = 4;
			}

			ppe_len = (params->he_capab_len - ppe_idx -
				   offsetof(struct ieee80211_he_capabilities, optional));
			os_memcpy(&cmd.he_cap.ppe_thres, &params->he_capab->optional[ppe_idx], ppe_len);
		}
		if (params->vht_opmode_enabled) {
			cmd.flags |= STA_OPMOD_NOTIF;
			cmd.opmode = params->vht_opmode;
		}
		if (params->flags & WPA_STA_WMM)
			cmd.flags |= STA_QOS_CAPA;
		if (params->flags & WPA_STA_MFP)
			cmd.flags |= STA_MFP_CAPA;
		cmd.uapsd_queues = (params->qosinfo & 0xF);
		cmd.max_sp_len  = (params->qosinfo & 0x60) >> 4;
		cmd.listen_interval = params->listen_interval;

		if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS)) {
#ifdef CONFIG_WIFI_WDS
			wpa_macsw_wds_auto_release(drv, params->addr, wds_bound);
#endif
			return -1;
		}
		if (peer) {
			os_memcpy(peer->addr, params->addr, ETH_ALEN);
			peer->epoch = peer_epoch;
			peer->assoc_cookie = 0;
		}
	}

	return 0;
}

static int wpa_macsw_driver_sta_remove(void *priv, const u8 *addr)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_sta_remove cmd;
	struct cfgmacsw_resp resp;
	struct macsw_tx_peer *peer;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_STA_REMOVE_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_STA_REMOVE_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.addr = (const struct mac_addr *)addr;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;
	peer = macsw_tx_peer_find(drv, addr, 0);
	if (peer) {
		os_memset(peer, 0, sizeof(*peer));
	}

	return 0;
}

static int wpa_macsw_driver_sta_set_flags(void *priv, const u8 *addr,
					 unsigned int total_flags, unsigned int flags_or,
					 unsigned int flags_and)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_ctrl_port cmd;
	struct cfgmacsw_resp resp;
	int authorized = -1;

	// Only support authorized flag for now
	if (flags_or & WPA_STA_AUTHORIZED)
		authorized = 1;
	if (!(flags_and & WPA_STA_AUTHORIZED))
		authorized = 0;

	if (authorized < 0)
		return 0;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_CTRL_PORT_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_CTRL_PORT_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	os_memcpy(cmd.addr.array, addr, ETH_ALEN);
	cmd.authorized = authorized;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) ||
	    resp.status != CFGMACSW_SUCCESS) {
#ifdef CONFIG_WIFI_WDS
		static unsigned int port_error_logs;

		if (port_error_logs++ < 16)
			wpa_printf(MSG_WARNING,
				   "WDS STA port update failed vif=%u peer=" MACSTR
				   " authorized=%d",
				   drv->fhost_vif_idx, MAC2STR(addr), authorized);
#endif
		return -1;
	}

	return 0;
}

static int wpa_macsw_driver_sta_deauth(void *priv, const u8 *own_addr, const u8 *addr,
				      u16 reason)
{
	struct ieee80211_mgmt mgmt;
    int ret;

	os_memset(&mgmt, 0, sizeof(mgmt));
	mgmt.frame_control = IEEE80211_FC(WLAN_FC_TYPE_MGMT,
					  WLAN_FC_STYPE_DEAUTH);
	os_memcpy(mgmt.da, addr, ETH_ALEN);
	os_memcpy(mgmt.sa, own_addr, ETH_ALEN);
	os_memcpy(mgmt.bssid, own_addr, ETH_ALEN);
	mgmt.u.deauth.reason_code = host_to_le16(reason);

	ret = wpa_macsw_driver_send_mlme(priv, (u8 *) &mgmt,
					 IEEE80211_HDRLEN + sizeof(mgmt.u.deauth),
					 0, 0, NULL, 0, 0, 0);
    if (!ret) {
        printf("[WPA]SEND DEAUTH: DA: " MAC_FMT " SA: " MAC_FMT " BSSID: " MAC_FMT \
                " reason_code: %u\r\n", MAC_LIST(mgmt.da), \
                MAC_LIST(mgmt.sa), MAC_LIST(mgmt.bssid),\
                host_to_le16(reason));
    }

    return ret;
}

static int wpa_macsw_driver_sta_disassoc(void *priv, const u8 *own_addr, const u8 *addr,
					u16 reason)
{
	struct ieee80211_mgmt mgmt;
    int ret;

	os_memset(&mgmt, 0, sizeof(mgmt));
	mgmt.frame_control = IEEE80211_FC(WLAN_FC_TYPE_MGMT,
					  WLAN_FC_STYPE_DISASSOC);
	os_memcpy(mgmt.da, addr, ETH_ALEN);
	os_memcpy(mgmt.sa, own_addr, ETH_ALEN);
	os_memcpy(mgmt.bssid, own_addr, ETH_ALEN);
	mgmt.u.disassoc.reason_code = host_to_le16(reason);
	ret = wpa_macsw_driver_send_mlme(priv, (u8 *) &mgmt,
					 IEEE80211_HDRLEN + sizeof(mgmt.u.disassoc),
					 0, 0, NULL, 0, 0, 0);
    if (!ret) {
        printf("[WPA]SEND DISASSO: DA: " MAC_FMT " SA: " MAC_FMT " BSSID: " MAC_FMT \
                " reason_code:%u\r\n", MAC_LIST(mgmt.da), \
                MAC_LIST(mgmt.sa), MAC_LIST(mgmt.bssid),\
                host_to_le16(reason));
    }
    return ret;
}

static int wpa_macsw_driver_get_seqnum(const char *ifname, void *priv, const u8 *addr,
				      int idx, u8 *seq)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_key_seqnum cmd;
	struct cfgmacsw_key_seqnum_resp resp;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_KEY_SEQNUM_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_KEY_SEQNUM_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.addr = (const struct mac_addr *)addr;
	cmd.key_idx = idx;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) || (resp.status != CFGMACSW_SUCCESS))
		return -1;

	// assume buffer is always 8 bytes long
	for (int i = 0 ; i < 8 ; i ++) {
		seq[i] = (resp.seqnum >> (8 * i)) & 0xff;
	}

	return 0;
}

static int wpa_macsw_get_inact_sec(void *priv, const u8 *addr)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_get_sta_info cmd;
	struct cfgmacsw_get_sta_info_resp resp;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_GET_STA_INFO_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_GET_STA_INFO_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.addr = (const struct mac_addr *)addr;

	if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr))
		return -1;

	return resp.inactive_msec / 1000;
}

static void wpa_macsw_poll_client(void *priv, const u8 *own_addr,
				 const u8 *addr, int qos)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_probe_client cmd;
	struct cfgmacsw_resp resp;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_PROBE_CLIENT_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_PROBE_CLIENT_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.addr = (const struct mac_addr *)addr;

	fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);
}

static const char *wpa_macsw_get_radio_name(void *priv)
{
	return wpa_driver_macsw_ops.name;
}

static int wpa_macsw_remain_on_channel(void *priv, unsigned int freq, unsigned int duration)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_remain_on_channel cmd;
	struct cfgmacsw_resp resp = { 0 };
	int ret;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_REMAIN_ON_CHANNEL_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_REMAIN_ON_CHANNEL_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	cmd.duration = duration;
	cmd.freq = freq;

	ret = fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);
	WPA_P2P_DEBUG("P2PDBG drv_roc_req fhost_vif=%d freq=%u duration=%u ret=%d status=%d\r\n",
		       drv->fhost_vif_idx, freq, duration, ret, resp.status);

	if (ret || resp.status != CFGMACSW_SUCCESS)
		return -1;
	return 0;
}

static int wpa_macsw_cancel_remain_on_channel(void *priv)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_cancel_remain_on_channel cmd;
	struct cfgmacsw_resp resp = { 0 };
	int ret;

	cmd.fhost_vif_idx = drv->fhost_vif_idx;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_CANCEL_REMAIN_ON_CHANNEL_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_CANCEL_REMAIN_ON_CHANNEL_RESP, sizeof(resp));

	ret = fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);
	WPA_P2P_DEBUG("P2PDBG drv_cancel_roc fhost_vif=%d ret=%d status=%d\r\n",
		       drv->fhost_vif_idx, ret, resp.status);

	if (ret || resp.status != CFGMACSW_SUCCESS)
		return -1;
	return 0;
}

static int wpa_macsw_send_action(void *priv, unsigned int freq, unsigned int wait,
				const u8 *dst, const u8 *src, const u8 *bssid,
				const u8 *data, size_t data_len, int no_cck)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct wpa_mac_tx_frame *tx_frame = NULL;
	struct ieee80211_hdr *hdr;
	cb_fhost_tx cb = NULL;
    uint32_t ret = 0;

	tx_frame = wpa_macsw_driver_init_tx_frame(drv, NULL, IEEE80211_HDRLEN + data_len, NULL);
	if (!tx_frame)
		return -1;
	cb = wpa_macsw_driver_tx_status;

	os_memcpy(tx_frame->data + IEEE80211_HDRLEN, data, data_len);

	hdr = (struct ieee80211_hdr *)tx_frame->data;
	hdr->frame_control = IEEE80211_FC(WLAN_FC_TYPE_MGMT, WLAN_FC_STYPE_ACTION);

	os_memcpy(hdr->addr1, dst, ETH_ALEN);
	os_memcpy(hdr->addr2, src, ETH_ALEN);
	os_memcpy(hdr->addr3, bssid, ETH_ALEN);

    ret = fhost_send_80211_frame(drv->fhost_vif_idx, tx_frame->data, IEEE80211_HDRLEN + data_len, no_cck, cb, tx_frame);
    WPA_P2P_DEBUG("P2PDBG drv_send_action fhost_vif=%d freq=%u wait=%u dst=" MACSTR
           " src=" MACSTR " bssid=" MACSTR " len=%u no_cck=%d ret=%u\r\n",
           drv->fhost_vif_idx, freq, wait, MAC2STR(dst), MAC2STR(src),
           MAC2STR(bssid), (unsigned int)data_len, no_cck, ret);
    if (ret < 4) {
        if (ret < 3)
            wpa_macsw_driver_release_tx_frame(tx_frame);
        return -1;
    }

    return 0;
}

static int wpa_macsw_driver_abort_scan(void *priv, u64 scan_cookie)
{
    struct wpa_macsw_driver_itf_data *drv = priv;
    struct cfgmacsw_abort_scan cmd;
    struct cfgmacsw_resp resp;

    (void)scan_cookie;
    memset(&cmd, 0, sizeof(cmd));
    memset(&resp, 0, sizeof(resp));
    wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_ABORT_SCAN_CMD, sizeof(cmd));
    wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_ABORT_SCAN_RESP, sizeof(resp));
    cmd.fhost_vif_idx = drv->fhost_vif_idx;

    if (fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr) ||
        (resp.status != CFGMACSW_SUCCESS))
        return -1;

    return 0;
}

static int wpa_macsw_probe_req_report(void *priv, int report)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct fhost_vif_status vif_status;
	int rx_filter;

	fhost_get_vif_status(drv->fhost_vif_idx, &vif_status);

	if (vif_status.type != VIF_AP)
	{
		rx_filter = fhost_wpa_get_mgmt_rx_filter(drv->fhost_vif_idx);

		if (report)
			fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, rx_filter & ~(CO_BIT(WLAN_FC_STYPE_PROBE_REQ)));
		else
			fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, rx_filter | (CO_BIT(WLAN_FC_STYPE_PROBE_REQ)));
	}

	return 0;
}

#if MACSW_MESH_EN
static int wpa_macsw_init_mesh(void *priv)
{
	int rx_filter;

	struct wpa_macsw_driver_itf_data *drv = priv;
	if (wpa_macsw_driver_vif_update(drv, VIF_MESH_POINT, 0))
		return -1;

	fhost_wpa_set_mgmt_rx_filter(drv->fhost_vif_idx, AP_MGMT_RX_FILTER);

	return 0;
}

static int wpa_macsw_join_mesh(void *priv,struct wpa_driver_mesh_join_params *params)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_join_mesh_cmd cmd;
	struct cfgmacsw_resp resp;
	struct hostapd_freq_params *freq = &params->freq;

	int i = 0, basic_rates = 0, rate_oft = 0;
	int rate_len = MAC_RATESET_LEN;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_JOIN_MESH_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_JOIN_MESH_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;
	if (params->beacon_int != 0)
		cmd.bcn_int = params->beacon_int;
	else
		cmd.bcn_int = 1000;
	if (params->dtim_period != 0)
		cmd.dtim_period = params->dtim_period;
	else
		cmd.dtim_period = 2;
	cmd.mesh_id_len = params->meshid_len;
	cmd.mesh_id = params->meshid;
	cmd.user_mpm = 1;
	cmd.is_auth = params->flags & WPA_DRIVER_MESH_FLAG_SAE_AUTH;
	if (params->flags & WPA_DRIVER_MESH_FLAG_SAE_AUTH)
		cmd.auth_id = MESH_CONF_AUTH_PROTO_SAE;
	else
		cmd.auth_id = MESH_CONF_AUTH_PROTO_NO_AUTH;
	cmd.ie_len = params->ie_len;
	cmd.ie = params->ies;

	// Compute the number of legacy rates depending on the band
	if ( params->freq.freq >= PHY_FREQ_5G)
	{
		rate_len = MAC_RATES_ELMT_MAX_LEN;
		rate_oft = 4;
	}

	for (int i = rate_oft; i < rate_len; i++)
	{
		cmd.rates.array[i-rate_oft] = mac_id2rate[i];
	}
	cmd.rates.length = rate_len;

	i = 0;

	while (params->basic_rates[i] > 0)
	{
		for (int j = rate_oft ; j < rate_len; j++)
		{
			if (params->basic_rates[i] / 5 == mac_id2rate[j])
			{
				cmd.rates.array[j] |= MAC_BASIC_RATE;
				break;
			}
		}
		i++;
	}

	hostapd_to_macsw_op_channel(&params->freq, &cmd.chan);

	fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);

	return 0;
}

static int wpa_macsw_leave_mesh(void *priv)
{
	struct wpa_macsw_driver_itf_data *drv = priv;
	struct cfgmacsw_leave_mesh_cmd cmd;
	struct cfgmacsw_resp resp;

	wpa_macsw_msg_hdr_init(drv, &cmd.hdr, CFGMACSW_LEAVE_MESH_CMD, sizeof(cmd));
	wpa_macsw_msg_hdr_init(drv, &resp.hdr, CFGMACSW_LEAVE_MESH_RESP, sizeof(resp));

	cmd.fhost_vif_idx = drv->fhost_vif_idx;

	fhost_cntrl_cfgmacsw_cmd_send(&cmd.hdr, &resp.hdr);

	return 0;
}
#endif //MACSW_MESH_EN

#ifdef CONFIG_WIFI_WDS
/* Tell fhost when Multi-AP enables four-address mode. WDS and this link's PTK share one bridge port. */
static int wpa_macsw_driver_set_4addr_mode(void *priv,
					const char *bridge_ifname, int val)
{
	struct wpa_macsw_driver_itf_data *drv = priv;

	(void) bridge_ifname;
	if (!fhost_wds_auto_enabled(drv->fhost_vif_idx, WIFI_WDS_ROLE_STA))
		return -1;
	return fhost_wds_auto_peer_bind(drv->fhost_vif_idx, drv->bssid,
				       val != 0) == WIFI_WDS_OK ? 0 : -1;
}

static int wpa_macsw_driver_set_wds_sta(void *priv, const u8 *addr,
				      int aid, int val,
				      const char *bridge_ifname,
				      char *ifname_wds)
{
	struct wpa_macsw_driver_itf_data *drv = priv;

	(void) aid;
	(void) bridge_ifname;
	/* WDS shares the physical Wi-Fi bridge port and the peer's PTK. */
	if (ifname_wds)
		ifname_wds[0] = '\0';
	if (!fhost_wds_auto_enabled(drv->fhost_vif_idx, WIFI_WDS_ROLE_AP))
		return -1;
	return fhost_wds_auto_peer_bind(drv->fhost_vif_idx, addr,
				       val != 0) == WIFI_WDS_OK ? 0 : -1;
}
#endif /* CONFIG_WIFI_WDS */

const struct wpa_driver_ops wpa_driver_macsw_ops = {
	.name = "MACSW",
	.desc = "MACSW + LwIP driver",
	.init2 = wpa_macsw_driver_init2,
	.deinit = wpa_macsw_driver_deinit,
	.global_init = wpa_macsw_driver_global_init,
	.global_deinit = wpa_macsw_driver_global_deinit,
	.get_hw_feature_data = wpa_macsw_driver_get_hw_feature_data,
	.get_capa = wpa_macsw_driver_get_capa,
	.set_key = wpa_macsw_driver_set_key,
    .scan2 = wpa_macsw_driver_scan2,
	.get_survey = wpa_macsw_driver_get_survey,
    .abort_scan = wpa_macsw_driver_abort_scan,
	.get_scan_results2 = wpa_macsw_driver_get_scan_results2,
	.set_supp_port = wpa_macsw_driver_set_supp_port,
	.associate = wpa_macsw_driver_associate,
	.get_bssid = wpa_macsw_driver_get_bssid,
	.get_ssid = wpa_macsw_driver_get_ssid,
	.deauthenticate = wpa_macsw_driver_deauthenticate,
	.set_operstate = wpa_macsw_driver_set_operstate,
	.send_mlme = wpa_macsw_driver_send_mlme,
	.send_external_auth_status = wpa_macsw_driver_send_external_auth_status,
	.set_ap = wpa_macsw_driver_set_ap,
	.deinit_ap = wpa_macsw_driver_deinit_ap,
	.switch_channel = wpa_macsw_driver_switch_channel,
	.set_tx_queue_params = wpa_macsw_driver_set_tx_queue_params,
	.hapd_send_eapol = wpa_macsw_driver_hapd_send_eapol,
	.sta_add = wpa_macsw_driver_sta_add,
	.sta_remove = wpa_macsw_driver_sta_remove,
	.sta_set_flags = wpa_macsw_driver_sta_set_flags,
	.sta_deauth = wpa_macsw_driver_sta_deauth,
	.sta_disassoc = wpa_macsw_driver_sta_disassoc,
#ifdef CONFIG_WIFI_WDS
	.set_4addr_mode = wpa_macsw_driver_set_4addr_mode,
	.set_wds_sta = wpa_macsw_driver_set_wds_sta,
#endif
	.get_seqnum = wpa_macsw_driver_get_seqnum,
	.get_inact_sec = wpa_macsw_get_inact_sec,
	.poll_client = wpa_macsw_poll_client,
	.get_radio_name = wpa_macsw_get_radio_name,
	.remain_on_channel = wpa_macsw_remain_on_channel,
	.cancel_remain_on_channel = wpa_macsw_cancel_remain_on_channel,
	.send_action = wpa_macsw_send_action,
	.probe_req_report = wpa_macsw_probe_req_report,
	#if MACSW_MESH_EN
	.init_mesh = wpa_macsw_init_mesh,
	.join_mesh = wpa_macsw_join_mesh,
	.leave_mesh = wpa_macsw_leave_mesh,
	#endif
};
