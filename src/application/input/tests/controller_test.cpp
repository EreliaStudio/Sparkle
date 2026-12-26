#include <gtest/gtest.h>

#include <cstdlib>
#include <stdexcept>

#include "application/input/controller.hpp"

TEST(ControllerTest, StandardUsage)
{
	spk::Controller controller;
	for (const spk::InputState state : controller.buttons)
	{
		EXPECT_EQ(state, spk::InputState::Up);
	}
	for (const float trigger : controller.triggers)
	{
		EXPECT_FLOAT_EQ(trigger, 0.0f);
	}
	EXPECT_FLOAT_EQ(controller.leftStick.x, 0.0f);
	EXPECT_FLOAT_EQ(controller.leftStick.y, 0.0f);
	EXPECT_FLOAT_EQ(controller.rightStick.x, 0.0f);
	EXPECT_FLOAT_EQ(controller.rightStick.y, 0.0f);

	controller[spk::Controller::Button::A] = spk::InputState::Down;
	controller[spk::Controller::Button::Start] = spk::InputState::Down;
	controller[spk::Controller::Trigger::Left] = 0.25f;
	controller[spk::Controller::Trigger::Right] = 0.75f;
	controller.leftStick = {0.5f, -0.25f};
	controller.rightStick = {-0.125f, 0.875f};

	const spk::Controller &constant = controller;
	EXPECT_EQ(constant[spk::Controller::Button::A], spk::InputState::Down);
	EXPECT_EQ(constant[spk::Controller::Button::B], spk::InputState::Up);
	EXPECT_EQ(constant[spk::Controller::Button::Start], spk::InputState::Down);
	EXPECT_FLOAT_EQ(constant[spk::Controller::Trigger::Left], 0.25f);
	EXPECT_FLOAT_EQ(constant[spk::Controller::Trigger::Right], 0.75f);
	EXPECT_FLOAT_EQ(constant.leftStick.x, 0.5f);
	EXPECT_FLOAT_EQ(constant.leftStick.y, -0.25f);
	EXPECT_FLOAT_EQ(constant.rightStick.x, -0.125f);
	EXPECT_FLOAT_EQ(constant.rightStick.y, 0.875f);
}

TEST(ControllerTest, EveryButtonSupportsMutableAndConstIndexing)
{
	spk::Controller controller;
	for (std::size_t index = 0; index < spk::Controller::NbButton; ++index)
	{
		const auto button = static_cast<spk::Controller::Button>(index);
		controller[button] = spk::InputState::Down;
		const spk::Controller &constant = controller;
		EXPECT_EQ(constant[button], spk::InputState::Down);
		controller[button] = spk::InputState::Up;
		EXPECT_EQ(constant[button], spk::InputState::Up);
	}
}

TEST(ControllerTest, EveryTriggerSupportsMutableAndConstIndexing)
{
	spk::Controller controller;
	const spk::Controller::Trigger triggers[] = {
		spk::Controller::Trigger::Left,
		spk::Controller::Trigger::Right,
	};

	for (const spk::Controller::Trigger trigger : triggers)
	{
		controller[trigger] = 0.5f;
		const spk::Controller &constant = controller;
		EXPECT_FLOAT_EQ(constant[trigger], 0.5f);
	}
}

TEST(ControllerTest, InvalidButtonThrows)
{
	EXPECT_EXIT(
		{
			spk::Controller controller;
			const auto invalid = static_cast<spk::Controller::Button>(spk::Controller::NbButton);
			try
			{
				(void)controller[invalid];
			} catch (const std::out_of_range &)
			{
				std::exit(0);
			} catch (...)
			{
				std::exit(2);
			}
			std::exit(1);
		},
		::testing::ExitedWithCode(0),
		"");

	EXPECT_EXIT(
		{
			const spk::Controller controller;
			const auto invalid = static_cast<spk::Controller::Button>(spk::Controller::NbButton);
			try
			{
				(void)controller[invalid];
			} catch (const std::out_of_range &)
			{
				std::exit(0);
			} catch (...)
			{
				std::exit(2);
			}
			std::exit(1);
		},
		::testing::ExitedWithCode(0),
		"");
}

TEST(ControllerTest, InvalidTriggerThrows)
{
	EXPECT_EXIT(
		{
			spk::Controller controller;
			const auto invalid = static_cast<spk::Controller::Trigger>(spk::Controller::NbTrigger);
			try
			{
				(void)controller[invalid];
			} catch (const std::out_of_range &)
			{
				std::exit(0);
			} catch (...)
			{
				std::exit(2);
			}
			std::exit(1);
		},
		::testing::ExitedWithCode(0),
		"");
}
