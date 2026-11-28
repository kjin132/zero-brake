// 핸드브레이크와 부스트. 패드, Shift, 드리프트 탈출 효과는 지속 시간을 별도로 관리한다.
#include "vehicle/CarAbility.h"

namespace
{
constexpr float DRIFT_MIN_SPEED = 10.0f;
constexpr float DRIFT_MIN_ANGLE = 9.0f * PI / 180.0f;
constexpr float DRIFT_HOLD_TIME = 0.45f;
constexpr float DRIFT_EXIT_WINDOW = 0.80f;
constexpr float DRIFT_EXIT_ANGLE = 7.0f * PI / 180.0f;
constexpr float DRIFT_BOOST_TIME = 0.90f;
}

void CarAbility_Update(Car& car, const CarInput& in, float dt)
{
	if (dt <= 0.0f) return;
	car.padBoostTime = std::max(0.0f, car.padBoostTime - dt);
	car.driftBoostTime = std::max(0.0f, car.driftBoostTime - dt);
	car.handbrakeOn = !car.finished && in.handbrake && std::fabs(car.speed) > 3.0f;
	if (car.handbrakeOn)
	{
		car.speed *= std::exp(-0.65f * dt);
		float target = in.steer * glm::radians(30.0f);
		car.slipAngle = glm::mix(car.slipAngle, target, 1.0f - std::exp(-4.0f * dt));
	}
	if (!in.boost) car.boostExhausted = false;
	bool manual = !car.finished && !car.handbrakeOn && in.boost &&
		!car.boostExhausted && car.driftBoostTime <= 0.0f && car.boostGauge > 0.0f && car.speed > 2.0f && in.throttle > 0.0f;
	if (manual)
	{
		car.boostGauge = std::max(0.0f, car.boostGauge - 0.5f * dt);
		if (car.boostGauge <= 0.0f) car.boostExhausted = true;
	}
	else if (!in.boost)
		car.boostGauge = std::min(1.0f, car.boostGauge + 0.08f * dt);
	if (car.finished)
	{
		car.padBoostTime = 0.0f;
		CarAbility_ResetDrift(car);
	}
	car.boostTime = std::max({car.padBoostTime, car.driftBoostTime, manual ? 0.05f : 0.0f});
}

void CarAbility_ResetDrift(Car& car)
{
	car.driftCharge = 0.0f;
	car.driftExitWindow = 0.0f;
	car.driftBoostTime = 0.0f;
	car.driftInterrupted = false;
}

void CarAbility_ResolveDrift(Car& car, const CarInput& in, float dt, bool contacted)
{
	if (car.finished || dt <= 0.0f) return;
	if (contacted)
	{
		car.driftCharge = 0.0f;
		car.driftExitWindow = 0.0f;
		car.driftInterrupted = in.handbrake;
		return;
	}

	const float slip = std::fabs(car.slipAngle);
	if (in.handbrake)
	{
		car.driftExitWindow = 0.0f;
		const bool sliding = car.handbrakeOn && car.speed >= DRIFT_MIN_SPEED && slip >= DRIFT_MIN_ANGLE;
		if (sliding && !car.driftInterrupted && car.driftBoostTime <= 0.0f)
			car.driftCharge = std::min(1.0f, car.driftCharge + dt / DRIFT_HOLD_TIME);
		else
			car.driftCharge = 0.0f;
		return;
	}

	if (car.driftCharge >= 1.0f) car.driftExitWindow = DRIFT_EXIT_WINDOW;
	car.driftCharge = 0.0f;
	car.driftInterrupted = false;
	car.driftExitWindow = std::max(0.0f, car.driftExitWindow - dt);
	if (car.driftExitWindow <= 0.0f) return;
	if (car.speed < DRIFT_MIN_SPEED || in.brake > 0.0f)
	{
		car.driftExitWindow = 0.0f;
		return;
	}
	if (in.throttle > 0.0f && slip <= DRIFT_EXIT_ANGLE)
	{
		car.driftExitWindow = 0.0f;
		car.driftBoostTime = DRIFT_BOOST_TIME;
		car.boostTime = std::max(car.boostTime, car.driftBoostTime);
	}
}

void CarAbility_OnBoostPad(Car& car)
{
	if (car.finished) return;
	car.padBoostTime = 2.0f;
	car.boostTime = std::max(car.boostTime, car.padBoostTime);
}

float CarAbility_MaxSpeedScale(const Car& car) { return car.boostTime > 0.0f ? 1.25f : 1.0f; }
float CarAbility_AccelScale(const Car& car) { return car.boostTime > 0.0f ? 1.6f : 1.0f; }
float CarAbility_SteerScale(const Car& car) { return car.handbrakeOn ? 1.35f : 1.0f; }
float CarAbility_GripScale(const Car& car) { return car.handbrakeOn ? 0.15f : 1.0f; }
