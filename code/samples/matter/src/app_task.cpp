/*
 * Based on the Nordic Matter temperature_sensor sample.
 *
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "app_task.h"

#include "app/matter_init.h"
#include "app/task_executor.h"
#include "board/board.h"
#include "clusters/identify.h"
#include "lib/core/CHIPError.h"

#include <app-common/zap-generated/attributes/Accessors.h>
#include <app/clusters/soil-measurement-server/soil-measurement-cluster.h>
#include <app/server-cluster/ServerClusterInterfaceRegistry.h>
#include <data-model-providers/codegen/CodegenDataModelProvider.h>

extern "C" {
#include <prstlib/adc.h>
#include <prstlib/sensors.h>
}

#include <zephyr/logging/log.h>

#include <algorithm>
#include <cmath>

LOG_MODULE_DECLARE(app, CONFIG_CHIP_APP_LOG_LEVEL);

using namespace ::chip;
using namespace ::chip::app;
using namespace ::chip::DeviceLayer;

namespace
{
constexpr EndpointId kTemperatureEndpointId = 1;
constexpr EndpointId kHumidityEndpointId = 2;
constexpr EndpointId kLightEndpointId = 3;
constexpr EndpointId kSoilEndpointId = 4;

constexpr uint32_t kMeasurementIntervalMs = CONFIG_PRST_MATTER_SLEEP_DURATION_SEC * 1000;

prst_sensors_t sSensors;

/* Identify blinks the only LED of the board. The status LED behaviour is restored afterwards. */
class IdentifyDelegateImpl : public Clusters::IdentifyDelegate {
public:
	void OnIdentifyStart(Clusters::IdentifyCluster &) override
	{
		Nrf::PostTask([] {
			Nrf::GetBoard().GetLED(Nrf::DeviceLeds::LED1).Blink(Nrf::LedConsts::kIdentifyBlinkRate_ms);
		});
	}
	void OnIdentifyStop(Clusters::IdentifyCluster &) override
	{
		Nrf::PostTask([] { Nrf::GetBoard().RunLedStateHandler(); });
	}
	void OnTriggerEffect(Clusters::IdentifyCluster &) override {}
	bool IsTriggerEffectEnabled() const override { return false; }
};

IdentifyDelegateImpl sIdentifyDelegate;
DefaultTimerDelegate sTimerDelegate;

/* One Identify cluster per sensor endpoint (EP1-EP4). */
Nrf::Matter::IdentifyCluster sIdentifyClusters[] = {
	{ kTemperatureEndpointId, sIdentifyDelegate, sTimerDelegate },
	{ kHumidityEndpointId, sIdentifyDelegate, sTimerDelegate },
	{ kLightEndpointId, sIdentifyDelegate, sTimerDelegate },
	{ kSoilEndpointId, sIdentifyDelegate, sTimerDelegate },
};

/* Soil Measurement is a code-driven cluster, it has to be instantiated and registered manually. */
const Clusters::Globals::Structs::MeasurementAccuracyRangeStruct::Type kSoilAccuracyRanges[] = {
	{ .rangeMin = 0, .rangeMax = 100, .percentMax = MakeOptional(static_cast<Percent100ths>(1000)) }
};

const Clusters::SoilMeasurement::Attributes::SoilMoistureMeasurementLimits::TypeInfo::Type kSoilLimits = {
	.measurementType = Clusters::Globals::MeasurementTypeEnum::kSoilMoisture,
	.measured = true,
	.minMeasuredValue = 0,
	.maxMeasuredValue = 100,
	.accuracyRanges = DataModel::List<const Clusters::Globals::Structs::MeasurementAccuracyRangeStruct::Type>(kSoilAccuracyRanges)
};

RegisteredServerCluster<Clusters::SoilMeasurementCluster> sSoilCluster(kSoilEndpointId, kSoilLimits);

void LogOnFailure(const char *what, Protocols::InteractionModel::Status status)
{
	if (status != Protocols::InteractionModel::Status::Success) {
		LOG_ERR("Updating %s failed %x", what, to_underlying(status));
	}
}

/* The status LED must not stay on once the device is commissioned, to save energy. */
void UpdateStatusLed()
{
	auto &led = Nrf::GetBoard().GetLED(Nrf::DeviceLeds::LED1);

	switch (Nrf::GetBoard().GetDeviceState()) {
	case Nrf::DeviceState::DeviceDisconnected:
	case Nrf::DeviceState::DeviceAdvertisingBLE:
		led.Blink(Nrf::LedConsts::StatusLed::Disconnected::kOn_ms,
			  Nrf::LedConsts::StatusLed::Disconnected::kOff_ms);
		break;
	case Nrf::DeviceState::DeviceConnectedBLE:
		led.Blink(Nrf::LedConsts::StatusLed::BleConnected::kOn_ms,
			  Nrf::LedConsts::StatusLed::BleConnected::kOff_ms);
		break;
	case Nrf::DeviceState::DeviceProvisioned:
	default:
		led.Set(false);
		break;
	}
}
} /* namespace */

void AppTask::ButtonEventHandler(Nrf::ButtonState state, Nrf::ButtonMask hasChanged)
{
	/* Factory reset and DFU are handled by the default button handler of Nrf::Board. */
}

void AppTask::UpdateMeasurements()
{
	if (prst_sensors_read_all(&sSensors)) {
		LOG_ERR("Reading sensors failed");
		return;
	}

	/* Battery voltage in mV and remaining capacity in units of 0.5 %. */
	const uint32_t battMilliVolts = static_cast<uint32_t>(std::max<int32_t>(sSensors.batt.adc_read.millivolts, 0));
	const uint8_t battPercent =
		static_cast<uint8_t>(std::clamp(std::lround(200.0f * sSensors.batt.percentage), 0L, 200L));
	LogOnFailure("battery voltage", Clusters::PowerSource::Attributes::BatVoltage::Set(kRootEndpointId, battMilliVolts));
	LogOnFailure("battery percentage",
		     Clusters::PowerSource::Attributes::BatPercentRemaining::Set(kRootEndpointId, battPercent));

	/* Temperature in units of 0.01 degC. */
	const int16_t temperature = static_cast<int16_t>(std::lround(100.0f * sSensors.shtc3.temp_c));
	LogOnFailure("temperature",
		     Clusters::TemperatureMeasurement::Attributes::MeasuredValue::Set(kTemperatureEndpointId, temperature));

	/* Relative humidity in units of 0.01 %. */
	const uint16_t humidity =
		static_cast<uint16_t>(std::clamp(std::lround(10000.0f * sSensors.shtc3.rel_humi), 0L, 10000L));
	LogOnFailure("humidity", Clusters::RelativeHumidityMeasurement::Attributes::MeasuredValue::Set(
					 kHumidityEndpointId, humidity));

	/* Illuminance: 10000 * log10(lux) + 1, 0 means "below the measurable range". */
	uint16_t illuminance = 0;
	if (sSensors.photo.brightness > 0) {
		illuminance = static_cast<uint16_t>(
			std::clamp(std::lround(10000.0 * std::log10(static_cast<double>(sSensors.photo.brightness)) + 1.0),
				   1L, 0xFFFEL));
	}
	LogOnFailure("illuminance",
		     Clusters::IlluminanceMeasurement::Attributes::MeasuredValue::Set(kLightEndpointId, illuminance));

	/* Soil moisture in percent. */
	const uint8_t soil = static_cast<uint8_t>(std::clamp(std::lround(100.0f * sSensors.soil.percentage), 0L, 100L));
	if (sSoilCluster.Cluster().SetSoilMoistureMeasuredValue(DataModel::MakeNullable(soil)) != CHIP_NO_ERROR) {
		LOG_ERR("Updating soil moisture failed");
	}

	LOG_INF("batt %u mV (%u x0.5%%), temp %d x0.01C, rh %u x0.01%%, lux %u, soil %u%%", battMilliVolts, battPercent,
		temperature, humidity, sSensors.photo.brightness, soil);
}

void AppTask::MeasurementTimeoutCallback(k_timer *timer)
{
	DeviceLayer::PlatformMgr().ScheduleWork([](intptr_t) { AppTask::Instance().UpdateMeasurements(); }, 0);
}

CHIP_ERROR AppTask::Init()
{
	/* Initialize Matter stack */
	ReturnErrorOnFailure(Nrf::Matter::PrepareServer());

	if (!Nrf::GetBoard().Init(ButtonEventHandler, UpdateStatusLed)) {
		LOG_ERR("User interface initialization failed.");
		return CHIP_ERROR_INCORRECT_STATE;
	}

	/* Register Matter event handler that controls the connectivity status LED based on the captured Matter network
	 * state. */
	ReturnErrorOnFailure(Nrf::Matter::RegisterEventHandler(Nrf::Board::DefaultMatterEventHandler, 0));

	for (auto &identify : sIdentifyClusters) {
		ReturnErrorOnFailure(identify.Init());
	}

	ReturnErrorOnFailure(CodegenDataModelProvider::Instance().Registry().Register(sSoilCluster.Registration()));

	/* Initialize the ADC and read all sensors once, so that they go into their low-power state. */
	if (prst_adc_init()) {
		LOG_ERR("ADC initialization failed");
		return CHIP_ERROR_INCORRECT_STATE;
	}
	if (prst_sensors_read_all(&sSensors)) {
		LOG_ERR("Initial sensor read failed");
		return CHIP_ERROR_INCORRECT_STATE;
	}

	return Nrf::Matter::StartServer();
}

CHIP_ERROR AppTask::StartApp()
{
	ReturnErrorOnFailure(Init());

	/* Publish the first values right away, then periodically. */
	DeviceLayer::PlatformMgr().ScheduleWork([](intptr_t) { AppTask::Instance().UpdateMeasurements(); }, 0);

	k_timer_init(&mTimer, AppTask::MeasurementTimeoutCallback, nullptr);
	k_timer_start(&mTimer, K_MSEC(kMeasurementIntervalMs), K_MSEC(kMeasurementIntervalMs));

	while (true) {
		Nrf::DispatchNextTask();
	}

	return CHIP_NO_ERROR;
}
