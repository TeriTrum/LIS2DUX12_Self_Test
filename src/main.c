/*
 * Copyright (c) 2012-2014 Wind River Systems, Inc.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/sys/printk.h>
#include <zephyr/drivers/i2c.h>
#include <stdio.h>
#include <string.h>

#include "lis2dux12_reg.h"

#define I2C_DEV_NODE DT_NODELABEL(i2c22)
#define SENSOR_NODE DT_NODELABEL(lis2dux12)

// ACCE_INT1 Pin: P0.02
#define INT1_NODE DT_NODELABEL(gpio0)
#define INT1_PIN 2

// ACCE_INT2 Pin: P1.23
#define INT2_NODE DT_NODELABEL(gpio1)
#define INT2_PIN 23

static const struct i2c_dt_spec sensor_i2c = I2C_DT_SPEC_GET(SENSOR_NODE);
stmdev_ctx_t dev_ctx;

// Ham boc thu vien I2C cho ST
static int32_t platform_write(void *handle, uint8_t reg, const uint8_t *buf, uint16_t len)
{
	return i2c_burst_write_dt((const struct i2c_dt_spec *)handle, reg, buf, len);
}
static int32_t platform_read(void *handle, uint8_t reg, uint8_t *buf, uint16_t len)
{
	return i2c_burst_read_dt((const struct i2c_dt_spec *)handle, reg, buf, len);
}

// Sensor power on
static int hardware_early_init(void)
{
	// Mo khoa nguon cho cam bien (P3.11)
	const struct device *gpio3_dev = DEVICE_DT_GET(DT_NODELABEL(gpio3));
	if (device_is_ready(gpio3_dev))
	{
		gpio_pin_configure(gpio3_dev, 11, GPIO_OUTPUT | GPIO_OUTPUT_INIT_HIGH);
	}
	return 0;
}

// Self test
static bool lis2dux12_self_test(stmdev_ctx_t *ctx)
{
	uint8_t whoamI;
	uint8_t state_high, state_low;

	// LIS2DUX12 Device ID Check
	lis2dux12_device_id_get(ctx, &whoamI);
	if (whoamI != LIS2DUX12_ID)
	{
		printk("Error: Sensor ID mismatch (0x%02X)\n", whoamI);
		while (1)
			;
	}

	lis2dux12_sw_reset(ctx); // Restore default configuration
	k_msleep(10);			 // Boot time

	// ACCE_INT1 Check
	const struct device *gpio_int1_dev = DEVICE_DT_GET(INT1_NODE);
	if (!device_is_ready(gpio_int1_dev))
	{
		printk("Port GPIO cho INT1 chua san sang!\n");
		return false;
	}

	// Danh thuc chan int1 va int2 cua lis2dux12 bang data ready
	lis2dux12_pin_int1_route_t int1_route = {0};	// Dinh tuyen chan int1 su dung cac chuc nang nang cao
	int1_route.drdy = 1;							// Chi dung drdy
	lis2dux12_pin_int1_route_set(ctx, &int1_route); // Set chan int1 chi su dung drdy

	lis2dux12_pin_int2_route_t int2_route = {0};	// Dinh tuyen chan int2 su dung cac chuc nang nang cao
	int2_route.drdy = 1;							// Chi dung drdy
	lis2dux12_pin_int2_route_set(ctx, &int2_route); // Set chan int2 chi su dung drdy

	// Chuyen chan P0.02 thanh Input
	gpio_pin_configure(gpio_int1_dev, INT1_PIN, GPIO_INPUT);

	// Ep cam bien xuat muc HIGH ra chan INT1 (Active Low)
	lis2dux12_int_pin_polarity_set(ctx, LIS2DUX12_ACTIVE_LOW);
	k_msleep(10); // Cho 10ms de dien ap tren chan int1 on dinh
	state_high = gpio_pin_get(gpio_int1_dev, INT1_PIN);

	// Tra cam bien ve muc LOW (Active High)
	lis2dux12_int_pin_polarity_set(ctx, LIS2DUX12_ACTIVE_HIGH);
	k_msleep(10);
	state_low = gpio_pin_get(gpio_int1_dev, INT1_PIN);

	// Kiem tra Logic
	if (state_high != 1 || state_low != 0)
	{
		printk("Day ngat INT1 loi\n");
		return false;
	}
	state_high = 2; // Reset 2 bien de tiep tuc kiem tra chan int2
	state_low = 2;

	// ACCE_INT2 Check
	const struct device *gpio_int2_dev = DEVICE_DT_GET(INT2_NODE);
	if (!device_is_ready(gpio_int2_dev))
	{
		printk("Port GPIO cho INT2 chua san sang!\n");
		return false;
	}

	// Chuyen chan P1.23 thanh Input
	gpio_pin_configure(gpio_int2_dev, INT2_PIN, GPIO_INPUT);

	// Ep cam bien xuat muc HIGH ra chan INT1 (Active Low)
	lis2dux12_int_pin_polarity_set(ctx, LIS2DUX12_ACTIVE_LOW);
	k_msleep(10);
	state_high = gpio_pin_get(gpio_int2_dev, INT2_PIN);

	// Tra cam bien ve muc LOW (Active High)
	lis2dux12_int_pin_polarity_set(ctx, LIS2DUX12_ACTIVE_HIGH);
	k_msleep(10);
	state_low = gpio_pin_get(gpio_int2_dev, INT2_PIN);

	// Kiem tra Logic
	if (state_high != 1 || state_low != 0)
	{
		printk("Day ngat INT2 loi\n");
		return false;
	}

	printk("LIS2DUX12 da san sang hoat dong!\n");

	lis2dux12_sw_reset(&dev_ctx); // Resets configuration
	return true;
}

int main(void)
{
	// Bat nguon cho sensor
	hardware_early_init();

	// Khoi tao bus I2C
	const struct device *i2c_dev = DEVICE_DT_GET(I2C_DEV_NODE);
	if (!device_is_ready(i2c_dev))
	{
		printk("Bus I2C chua san sang!\n");
		return 0; // Dung luon
	}

	// Gan ham doc/ghi cho thu vien ST
	dev_ctx.write_reg = platform_write;
	dev_ctx.read_reg = platform_read;
	dev_ctx.handle = (void *)&sensor_i2c;

	// Danh thuc cam bien khoi Deep Sleep truoc khi Test
	lis2dux12_exit_deep_power_down(&dev_ctx);

	// Self test
	lis2dux12_self_test(&dev_ctx);

	while (1)
	{
		k_msleep(1000);
	}
}