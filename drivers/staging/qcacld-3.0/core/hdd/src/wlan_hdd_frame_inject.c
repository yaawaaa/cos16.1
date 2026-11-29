/* SPDX-License-Identifier: GPL-2.0 */
/* Keep the kernel radiotap definitions separate from the vendor PHY macros. */
#include <linux/skbuff.h>
#include <net/cfg80211.h>
#include <net/ieee80211_radiotap.h>
#include <asm/unaligned.h>
#include "wlan_hdd_frame_inject.h"

int hdd_mon_strip_radiotap(struct sk_buff *skb, u8 *rate, bool *no_ack)
{
	struct ieee80211_radiotap_iterator iter;
	struct ieee80211_radiotap_header *rtap;
	u16 len, tx_flags;
	u8 flags = 0;
	int ret;

	*rate = 0;
	*no_ack = false;
	if (!pskb_may_pull(skb, sizeof(*rtap)))
		return -EINVAL;

	rtap = (void *)skb->data;
	len = get_unaligned_le16(&rtap->it_len);
	if (len < sizeof(*rtap) || len >= skb->len ||
	    !pskb_may_pull(skb, len))
		return -EINVAL;

	rtap = (void *)skb->data;
	/*
	 * Only the standard fields through DATA_RETRIES are understood here.
	 * Reject namespaces/extensions and newer PHY formats. In particular,
	 * field 18 has no size entry in this kernel's radiotap iterator.
	 */
	if (get_unaligned_le32(&rtap->it_present) & ~0x0003ffffU)
		return -EOPNOTSUPP;
	ret = ieee80211_radiotap_iterator_init(&iter, rtap, len, NULL);
	if (ret)
		return ret;

	while (!(ret = ieee80211_radiotap_iterator_next(&iter))) {
		if (!iter.is_radiotap_ns)
			continue;
		switch (iter.this_arg_index) {
		case IEEE80211_RADIOTAP_FLAGS:
			flags = *iter.this_arg;
			break;
		case IEEE80211_RADIOTAP_RATE:
			*rate = *iter.this_arg;
			break;
		case IEEE80211_RADIOTAP_TX_FLAGS:
			tx_flags = get_unaligned_le16(iter.this_arg);
			if (tx_flags & ~IEEE80211_RADIOTAP_F_TX_NOACK)
				return -EOPNOTSUPP;
			*no_ack = !!(tx_flags & IEEE80211_RADIOTAP_F_TX_NOACK);
			break;
		}
	}
	if (ret != -ENOENT)
		return ret;

	/* Padding/encryption cannot be requested through this raw WMI path. */
	if (flags & (IEEE80211_RADIOTAP_F_WEP | IEEE80211_RADIOTAP_F_FRAG |
		     IEEE80211_RADIOTAP_F_DATAPAD |
		     IEEE80211_RADIOTAP_F_BADFCS))
		return -EOPNOTSUPP;
	if (flags & IEEE80211_RADIOTAP_F_FCS) {
		if (skb->len - len <= 4 || pskb_trim(skb, skb->len - 4))
			return -EINVAL;
	}
	skb_pull(skb, len);
	/* Packet sockets may supply non-linear skbs; WMA needs a flat frame. */
	return skb_linearize(skb);
}
