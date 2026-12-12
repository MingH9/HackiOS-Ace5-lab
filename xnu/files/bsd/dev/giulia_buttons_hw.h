/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * OnePlus Ace 5 (giulia / SM8650) SPMI v7 observer-only physical buttons.
 *
 * Adapted from UniXNU-OnePlus-Ace5 (ios16/keys/giulia_keys.h, sm8650-keys.json):
 *   - SPMI Arbiter v7 core at 0x0c400000, observer at 0x0c440000 (stride 0x20)
 *   - PON HLOS (PPID 0x013, type 0x01, subtype 0x09):
 *       bit 7 (0x80) = power (KPDPWR_N)
 *       bit 6 (0x40) = volume up (RESIN_N)
 *   - PMIC GPIO6 (PPID 0x18d, type 0x10, subtype 0x13):
 *       bit 0 (0x01) = volume down (active low)
 *
 * Strictly observer-only EXT_READL commands: no PMIC register writes,
 * no IRQ acknowledgements, no pin configuration changes.
 */
#ifndef GIULIA_BUTTONS_HW_H
#define GIULIA_BUTTONS_HW_H

#include <stdint.h>

#define GBTN_SPMI_CORE_PA       0x0c400000UL
#define GBTN_SPMI_CORE_SIZE     0x4000UL
#define GBTN_SPMI_OBSERVER_PA   0x0c440000UL
#define GBTN_SPMI_OBSERVER_SIZE 0x8000UL

#define GBTN_PPID_PON           0x013u
#define GBTN_PPID_GPIO6         0x18du
#define GBTN_REG_TYPE           0x04u
#define GBTN_REG_SUBTYPE        0x05u
#define GBTN_REG_RT_STS         0x10u

#define GBTN_BIT_POWER          (1u << 0)
#define GBTN_BIT_VOL_UP         (1u << 1)
#define GBTN_BIT_VOL_DOWN       (1u << 2)
#define GBTN_DEBOUNCE_MS        40u
#define GBTN_RELEASE_FAILURES   4u

enum { GBTN_SPACE_CORE = 0, GBTN_SPACE_OBSERVER = 1 };
enum {
	GBTN_OK = 0,
	GBTN_ERR_VERSION = 1,
	GBTN_ERR_CHANNEL = 2,
	GBTN_ERR_CHANGED = 3,
	GBTN_ERR_IO = 4,
	GBTN_ERR_TIMEOUT = 5,
	GBTN_ERR_IDENTITY = 6,
};

struct gbtn_io {
	void *context;
	uint32_t (*read)(void *context, unsigned space, unsigned offset);
	void (*write)(void *context, unsigned space, unsigned offset, uint32_t value);
	void (*delay_us)(void *context, unsigned us);
};

struct gbtn_channel {
	unsigned apid;
	uint32_t mapping;
};

struct gbtn_hw {
	struct gbtn_channel pon;
	struct gbtn_channel gpio;
	uint32_t version;
	uint32_t status;
};

static inline int
gbtn_find_channel(const struct gbtn_io *io, unsigned count, unsigned ppid, struct gbtn_channel *ch)
{
	unsigned found = 0;

	for (unsigned i = 0; i < count; i++) {
		uint32_t m = io->read(io->context, GBTN_SPACE_CORE, 0x2000u + 4u * i);
		if (m == 0xffffffffu) {
			return GBTN_ERR_IO;
		}
		if (m != 0 && ((m >> 8) & 0xfffu) == ppid) {
			ch->apid = i;
			ch->mapping = m;
			found++;
		}
	}
	return found == 1 ? GBTN_OK : GBTN_ERR_CHANNEL;
}

static inline int
gbtn_resolve(const struct gbtn_io *io, struct gbtn_hw *hw)
{
	hw->version = io->read(io->context, GBTN_SPACE_CORE, 0u);
	uint32_t features = io->read(io->context, GBTN_SPACE_CORE, 4u);
	unsigned count = features & 0x7ffu;

	if ((hw->version >> 28) != 7u || features == 0xffffffffu || count == 0 || count > 1024u) {
		return GBTN_ERR_VERSION;
	}
	int err = gbtn_find_channel(io, count, GBTN_PPID_PON, &hw->pon);
	if (err != GBTN_OK) {
		return err;
	}
	return gbtn_find_channel(io, count, GBTN_PPID_GPIO6, &hw->gpio);
}

static inline int
gbtn_read(const struct gbtn_io *io, struct gbtn_hw *hw, const struct gbtn_channel *ch,
    unsigned offset, unsigned *value)
{
	if (offset > 255u || ch->apid >= 1024u) {
		return GBTN_ERR_CHANNEL;
	}
	if (io->read(io->context, GBTN_SPACE_CORE, 0x2000u + 4u * ch->apid) != ch->mapping) {
		return GBTN_ERR_CHANGED;
	}
	unsigned base = ch->apid * 0x20u;
	io->write(io->context, GBTN_SPACE_OBSERVER, base, 0x08000000u | (offset << 4));
	for (unsigned i = 0; i < 1000u; i++) {
		hw->status = io->read(io->context, GBTN_SPACE_OBSERVER, base + 8u);
		if (hw->status == 0xffffffffu || (hw->status & 0x0eu) != 0) {
			return GBTN_ERR_IO;
		}
		if ((hw->status & 1u) != 0) {
			*value = io->read(io->context, GBTN_SPACE_OBSERVER, base + 0x18u) & 0xffu;
			return GBTN_OK;
		}
		io->delay_us(io->context, 1u);
	}
	return GBTN_ERR_TIMEOUT;
}

static inline int
gbtn_identify(const struct gbtn_io *io, struct gbtn_hw *hw)
{
	const struct gbtn_channel *ch[2] = { &hw->pon, &hw->gpio };
	const unsigned types[2] = { 0x01u, 0x10u };
	const unsigned subtypes[2] = { 0x09u, 0x13u };

	for (unsigned i = 0; i < 2; i++) {
		unsigned type = 0, subtype = 0;
		int err = gbtn_read(io, hw, ch[i], GBTN_REG_TYPE, &type);
		if (err != GBTN_OK) {
			return err;
		}
		err = gbtn_read(io, hw, ch[i], GBTN_REG_SUBTYPE, &subtype);
		if (err != GBTN_OK) {
			return err;
		}
		if (type != types[i] || subtype != subtypes[i]) {
			return GBTN_ERR_IDENTITY;
		}
	}
	return GBTN_OK;
}

/* Bit 0: power, Bit 1: volume up, Bit 2: volume down (GPIO6 active low). */
static inline unsigned
gbtn_decode(unsigned pon_rt_sts, unsigned gpio6_rt_sts)
{
	return ((pon_rt_sts >> 7) & 1u) | (((pon_rt_sts >> 6) & 1u) << 1) | ((!(gpio6_rt_sts & 1u)) << 2);
}

struct gbtn_filter {
	unsigned candidate;
	unsigned stable;
	unsigned delivered;
	unsigned live;          /* bitmask of keys that have been seen released since boot */
	uint64_t since_ms[3];
};

static inline void
gbtn_filter_init(struct gbtn_filter *f, unsigned initial_raw, uint64_t now_ms)
{
	f->candidate = initial_raw & 0x7u;
	f->stable = initial_raw & 0x7u;
	f->delivered = 0;
	f->live = (~initial_raw) & 0x7u;
	for (unsigned k = 0; k < 3; k++) {
		f->since_ms[k] = now_ms;
	}
}

/* A failed sample is not evidence of a sustained press. After losing the
 * stream, release only keys we posted and require a fresh stable idle level
 * before accepting another press. Never replay a held key on recovery. */
static inline unsigned
gbtn_filter_fault(struct gbtn_filter *f, unsigned failures, uint64_t now_ms)
{
	if (failures < GBTN_RELEASE_FAILURES) {
		f->candidate = f->stable;
		return 0;
	}
	unsigned release = f->delivered;
	gbtn_filter_init(f, 0x7u, now_ms);
	return release;
}

/* Returns bitmask of live keys whose debounced state changed relative to delivered. */
static inline unsigned
gbtn_filter_sample(struct gbtn_filter *f, unsigned raw, uint64_t now_ms)
{
	raw &= 0x7u;
	for (unsigned k = 0; k < 3; k++) {
		unsigned bit = 1u << k;
		if ((raw ^ f->candidate) & bit) {
			f->candidate ^= bit;
			f->since_ms[k] = now_ms;
		}
		if (now_ms - f->since_ms[k] >= GBTN_DEBOUNCE_MS) {
			f->stable = (f->stable & ~bit) | (f->candidate & bit);
			if (!(f->live & bit) && !(f->stable & bit)) {
				f->live |= bit;
			}
		}
	}
	return (f->stable ^ f->delivered) & f->live;
}

#endif /* GIULIA_BUTTONS_HW_H */
