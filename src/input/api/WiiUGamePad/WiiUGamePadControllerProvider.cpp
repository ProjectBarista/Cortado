#include "input/api/WiiUGamePad/WiiUGamePadController.h"
#include "Common/Barista.h"

std::vector<std::shared_ptr<ControllerBase>> WiiUGamePadControllerProvider::get_controllers()
{
	return { std::make_shared<WiiUGamePadController>(0) };
}

bool WiiUGamePadControllerProvider::is_connected(size_t index) const
{
	barista_input input{};
	return index == 0 && Barista::ReadInput(input);
}

ControllerState WiiUGamePadControllerProvider::get_state(size_t index) const
{
	ControllerState state{};
	barista_input input{};
	if (index || !Barista::ReadInput(input))
		return state;

	// Cemu button order matches the names in WiiUGamePadController.
	constexpr uint32 masks[]{ 0x8000, 0x4000, 0x2000, 0x1000, 0x20, 0x10, 0x80, 0x40,
		0x4, 0x8, 0x2, 0x200, 0x100, 0x800, 0x400, 0x800000, 0x400000, 0x200000 };
	for (size_t i = 0; i < std::size(masks); ++i)
		state.buttons.SetButtonState(kButton0 + i, (input.buttons & masks[i]) != 0);

	// The SDK reports positive Y down. Cemu uses positive Y up.
	state.axis = {input.sticks[0] / 32767.f, -input.sticks[1] / 32767.f};
	state.rotation = {input.sticks[2] / 32767.f, -input.sticks[3] / 32767.f};
	return state;
}
