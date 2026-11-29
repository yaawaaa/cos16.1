/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __WMA_FRAME_INJECT_H
#define __WMA_FRAME_INJECT_H

#include "qdf_types.h"
#include "qdf_status.h"

/* CrossPair's raw-frame limit, excluding radiotap and the hardware FCS. */
#define WMA_INJECT_MAX_FRAME_LEN 1532

/**
 * wma_inject_frame_via_vdev() - queue a raw frame on a real injection STA
 * @wma_context: WMA handle
 * @tx_vdev_id: initialized STA vdev, kept alive by the caller's op ref
 * @frame: unchanged 802.11 management or data frame, without radiotap/FCS
 * @frame_len: frame length
 * @legacy_rate: rate in 500 kbps units; zero selects 54 Mbps
 * @no_ack: request a single attempt (firmware has no no-ACK-policy field)
 *
 * The management TX framework owns successful submissions until completion
 * or driver drain. Success means queued, not verified transmission over air.
 *
 * Return: QDF status
 */
QDF_STATUS wma_inject_frame_via_vdev(void *wma_context, u8 tx_vdev_id,
				     const u8 *frame, u32 frame_len,
				     u8 legacy_rate, bool no_ack);

#endif /* __WMA_FRAME_INJECT_H */
