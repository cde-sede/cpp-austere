// expect: exit 0
// prebuilt: build/sdl3/SDL3.dll tooling/sdl.sh
// ca::dl::foreign_library with SDL3: a window of its dummy video driver, made and destroyed.
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/dl/foreign_library.hpp"

struct SDL_Window;

static constexpr ca::u32 INIT_VIDEO    = 0x20U;
static constexpr ca::u64 WINDOW_HIDDEN = 0x08U;

auto main(void) -> int {

	auto sdl = ca::dl::foreign_library::make(CA_TEST_PREBUILT);
	if (!sdl)
		return sdl.error().cleanup() ? 1 : 2;

	const auto set_hint       = sdl->find_as<bool(const char*, const char*)>("SDL_SetHint");
	const auto init           = sdl->find_as<bool(ca::u32)>("SDL_Init");
	const auto driver         = sdl->find_as<const char*(void)>("SDL_GetCurrentVideoDriver");
	const auto create_window  = sdl->find_as<SDL_Window*(const char*, int, int, ca::u64)>("SDL_CreateWindow");
	const auto window_size    = sdl->find_as<bool(SDL_Window*, int*, int*)>("SDL_GetWindowSize");
	const auto destroy_window = sdl->find_as<void(SDL_Window*)>("SDL_DestroyWindow");
	const auto quit           = sdl->find_as<void(void)>("SDL_Quit");
	if (!set_hint || !init || !driver || !create_window || !window_size || !destroy_window || !quit)
		return 3;

	if (!ca::dl::foreign_call(*set_hint, "SDL_VIDEO_DRIVER", "dummy") || !ca::dl::foreign_call(*init, INIT_VIDEO))
		return 4;
	const char* const name = ca::dl::foreign_call(*driver);
	if (name == nullptr || ca::sv::str{name} != "dummy")
		return 5;

	SDL_Window* const window = ca::dl::foreign_call(*create_window, "ca", 320, 200, WINDOW_HIDDEN);
	if (window == nullptr)
		return 6;
	int width  = 0;
	int height = 0;
	if (!ca::dl::foreign_call(*window_size, window, &width, &height) || width != 320 || height != 200)
		return 7;

	ca::dl::foreign_call(*destroy_window, window);
	ca::dl::foreign_call(*quit);
	return sdl->cleanup() ? 0 : 8;
}
