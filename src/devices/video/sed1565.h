// license:BSD-3-Clause
// copyright-holders:Carl Lom, Felipe Sanches, Sandro Ronco
#ifndef MAME_VIDEO_SED1565_H
#define MAME_VIDEO_SED1565_H

#pragma once

class sed1565_device_base : public device_t
{
public:
	static constexpr feature_type imperfect_features() { return feature::GRAPHICS; }

	// A0 selects command/status (0) or display data (1)
	void write(offs_t offset, u8 data);
	u8 read(offs_t offset);
	void control_w(u8 data);
	u8 status_r();
	void data_w(u8 data);
	u8 data_r();
	void reset_w(int state);

	// pixels by segment (x, 0-131) and common (y, 0-64) driver
	u32 screen_update(screen_device &screen, bitmap_ind16 &bitmap, rectangle const &cliprect);

protected:
	sed1565_device_base(machine_config const &mconfig, device_type type, char const *tag, device_t *owner, u32 clock);

	// device_t implementation
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset() override ATTR_COLD;

	// commands that aren't in the SED1565 set
	virtual void extended_command(u8 data);

	u8 m_pending;       // command waiting for its second byte

private:
	static constexpr u32 COLUMNS = 132;
	static constexpr u32 PAGES = 9;
	static constexpr u32 LINES = PAGES * 8 - 7;

	void internal_reset();

	u8 m_ram[PAGES * COLUMNS];
	u8 m_page;
	u8 m_column;
	u8 m_rmw_column;
	u8 m_start_line;
	u8 m_volume;
	u8 m_power;
	u8 m_bus_holder;    // display data reads come through this latch
	bool m_display_on;
	bool m_adc_reverse;
	bool m_com_reverse;
	bool m_inverse;
	bool m_all_on;
	bool m_rmw;
	bool m_reset;
};

class st7565_device : public sed1565_device_base
{
public:
	st7565_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0);
};

class nt7534_device : public sed1565_device_base
{
public:
	nt7534_device(machine_config const &mconfig, char const *tag, device_t *owner, u32 clock = 0);

protected:
	// sed1565_device_base implementation
	virtual void extended_command(u8 data) override;
};

DECLARE_DEVICE_TYPE(ST7565, st7565_device)
DECLARE_DEVICE_TYPE(NT7534, nt7534_device)

#endif // MAME_VIDEO_SED1565_H
