/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _WLAN_HDD_FRAME_INJECT_H
#define _WLAN_HDD_FRAME_INJECT_H

#include <linux/types.h>

struct sk_buff;

/* Strip radiotap, returning the requested legacy rate in 500 kbps units. */
int hdd_mon_strip_radiotap(struct sk_buff *skb, u8 *rate, bool *no_ack);

#endif
