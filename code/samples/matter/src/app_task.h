/*
 * Based on the Nordic Matter temperature_sensor sample.
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#pragma once

#include "board/board.h"

#include <platform/CHIPDeviceLayer.h>

class AppTask {
public:
	static AppTask &Instance()
	{
		static AppTask sAppTask;
		return sAppTask;
	};

	CHIP_ERROR StartApp();

	/* Reads all sensors and publishes the values to the Matter data model. Runs in the Matter thread. */
	void UpdateMeasurements();

private:
	CHIP_ERROR Init();
	k_timer mTimer;

	static void MeasurementTimeoutCallback(k_timer *timer);
	static void ButtonEventHandler(Nrf::ButtonState state, Nrf::ButtonMask hasChanged);
};
