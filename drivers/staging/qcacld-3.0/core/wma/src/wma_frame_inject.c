/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * CrossPair monitor injection, adapted to nabu cos16.1 management TX lifecycle.
 * A real hidden STA supplies firmware state; injected addresses stay intact.
 */
#include "wma.h"
#include "wma_frame_inject.h"
#include "cds_api.h"
#include "qdf_mem.h"
#include "qdf_nbuf.h"
#include "wlan_mgmt_txrx_utils_api.h"
#include "wlan_objmgr_vdev_obj.h"
#include "wlan_objmgr_peer_obj.h"

static QDF_STATUS wma_inject_set_rate(struct tx_send_params *param,
				      u8 rate, bool no_ack, bool data)
{
	static const u8 rates[] = {
		2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108
	};
	unsigned int i;

	if (!rate)
		rate = 108;

	for (i = 0; i < QDF_ARRAY_SIZE(rates); i++) {
		if (rate == rates[i])
			break;
	}
	if (i == QDF_ARRAY_SIZE(rates))
		return QDF_STATUS_E_INVAL;

	param->mcs_mask = 1 << i;
	param->nss_mask = 1;
	/* retry_limit counts transmissions, including the initial attempt. */
	param->retry_limit = no_ack ? 1 : 4;
	param->bw_mask = 1 << 2; /* 20 MHz legacy TX */
	param->preamble_type = i < 4 ? 1 << 1 : 1 << 0;
	param->frame_type = data;
	return QDF_STATUS_SUCCESS;
}

QDF_STATUS wma_inject_frame_via_vdev(void *wma_context, u8 tx_vdev_id,
				     const u8 *frame, u32 frame_len,
				     u8 legacy_rate, bool no_ack)
{
	tp_wma_handle wma = wma_context;
	struct wmi_mgmt_params param = {0};
	struct wlan_objmgr_vdev *vdev;
	struct wlan_objmgr_peer *peer;
	qdf_nbuf_t nbuf;
	QDF_STATUS status;
	u32 hdr_len = sizeof(struct ieee80211_frame);
	u8 type;
	bool data;

	if (!wma || !wma->psoc || !wma->wmi_handle || !wma->interfaces ||
	    !frame || frame_len < hdr_len ||
	    frame_len > WMA_INJECT_MAX_FRAME_LEN)
		return QDF_STATUS_E_INVAL;

	type = frame[0] & IEEE80211_FC0_TYPE_MASK;
	data = type == IEEE80211_FC0_TYPE_DATA;
	if ((frame[0] & 0x03) ||
	    (type != IEEE80211_FC0_TYPE_MGT && !data))
		return QDF_STATUS_E_INVAL;

	if (data) {
		if ((frame[1] & IEEE80211_FC1_DIR_MASK) ==
		    IEEE80211_FC1_DIR_DSTODS)
			hdr_len += QDF_MAC_ADDR_SIZE;
		if (frame[0] & QDF_IEEE80211_FC0_SUBTYPE_QOS) {
			hdr_len += sizeof(u16);
			if (frame[1] & IEEE80211_FC1_ORDER)
				hdr_len += sizeof(u32);
		}
	}
	if (frame_len < hdr_len || tx_vdev_id >= wma->max_bssid ||
	    !wma->interfaces[tx_vdev_id].vdev_active)
		return QDF_STATUS_E_INVAL;

	/* The HTT management fallback cannot provide raw-frame injection. */
	if (!wmi_service_enabled(wma->wmi_handle, wmi_service_mgmt_tx_wmi))
		return QDF_STATUS_E_NOSUPPORT;

	status = wma_inject_set_rate(&param.tx_param, legacy_rate,
				     no_ack, data);
	if (QDF_IS_STATUS_ERROR(status))
		return status;

	vdev = wlan_objmgr_get_vdev_by_id_from_psoc(wma->psoc, tx_vdev_id,
						    WLAN_LEGACY_WMA_ID);
	if (!vdev)
		return QDF_STATUS_E_INVAL;

	if (wlan_vdev_mlme_get_opmode(vdev) != QDF_STA_MODE) {
		status = QDF_STATUS_E_INVAL;
		goto release_vdev;
	}

	/* A vdev reference alone does not protect the self-peer from detach. */
	wlan_vdev_obj_lock(vdev);
	peer = wlan_vdev_get_selfpeer(vdev);
	status = peer ? wlan_objmgr_peer_try_get_ref(peer, WLAN_LEGACY_WMA_ID) :
			QDF_STATUS_E_INVAL;
	wlan_vdev_obj_unlock(vdev);
	if (QDF_IS_STATUS_ERROR(status))
		goto release_vdev;

	param.qdf_ctx = cds_get_context(QDF_MODULE_ID_QDF_DEVICE);
	if (!param.qdf_ctx) {
		status = QDF_STATUS_E_INVAL;
		goto release_peer;
	}

	nbuf = qdf_nbuf_alloc(NULL, frame_len, 0, 0, false);
	if (!nbuf) {
		status = QDF_STATUS_E_NOMEM;
		goto release_peer;
	}
	param.pdata = qdf_nbuf_put_tail(nbuf, frame_len);
	if (!param.pdata) {
		status = QDF_STATUS_E_NOMEM;
		goto free_nbuf;
	}
	qdf_mem_copy(param.pdata, frame, frame_len);
	param.tx_frame = nbuf;
	param.frm_len = frame_len;
	param.vdev_id = tx_vdev_id;
	param.tx_params_valid = true;
	/* chanfreq=0 follows the channel selected by monitor set-channel. */

	/*
	 * Allocate a real descriptor and a completion-held peer ref. WMI maps
	 * the nbuf; completion unmaps it and NULL callbacks free it. On failure
	 * WMI has undone any mapping and mgmt-txrx has returned its descriptor,
	 * but the caller owns the nbuf. Driver shutdown drains pending TX.
	 */
	status = wlan_mgmt_txrx_mgmt_frame_tx(peer, NULL, nbuf, NULL, NULL,
					      WLAN_UMAC_COMP_MGMT_TXRX, &param);
	if (QDF_IS_STATUS_SUCCESS(status))
		goto release_peer;

free_nbuf:
	qdf_nbuf_free(nbuf);
release_peer:
	wlan_objmgr_peer_release_ref(peer, WLAN_LEGACY_WMA_ID);
release_vdev:
	wlan_objmgr_vdev_release_ref(vdev, WLAN_LEGACY_WMA_ID);
	return status;
}
