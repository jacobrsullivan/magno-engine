// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// iOS-only workaround for a Godot 4.7.2 export-template packaging bug.
//
// The template's libgodot.a vendors SDL3's core (SDL.o, SDL_joystick.o, SDL_haptic.o,
// the hidapi backends...) because Godot uses SDL for joypad and haptics on iOS. It does
// NOT include SDL's uikit video backend, since Godot supplies its own windowing. But
// SDL.o's SDL_IsTablet()/SDL_IsTV() still call into that backend, so the archive
// references _SDL_IsIPad and _SDL_IsAppleTV while defining neither:
//
//   libgodot.a:SDL.ios.template_debug.arm64.o:   U _SDL_IsAppleTV
//   libgodot.a:SDL.ios.template_debug.arm64.o:   U _SDL_IsIPad
//
// Nothing in any shipped library defines them (verified with nm across every .a in the
// exported project), so every static iOS link fails. This file supplies them.
//
// Deliberately implemented with sysctl rather than UIKit so it stays a plain C++
// translation unit — pulling in UIKit would make this the only Objective-C++ source in
// the engine and drag the ObjC toolchain into a build that otherwise does not need it.
// hw.machine returns the hardware string, e.g. "iPhone15,4" or "iPad13,1".
//
// This is NOT engine code and nothing in MagnetoForce calls it. Delete it the moment the
// template ships the symbols (activity_log I-56). Compiled on iOS only — see SConstruct.

#include <godot_cpp/core/version.hpp>
#include <string.h>
#include <sys/sysctl.h>

// Scoped to Godot 4.x where the iOS template archive references _SDL_IsIPad /
// _SDL_IsAppleTV without linking SDL's uikit backend.
#if GODOT_VERSION_MAJOR == 4

namespace {

bool hw_machine_has_prefix(const char *prefix, size_t prefix_len) {
	char model[64] = {0};
	size_t len = sizeof(model) - 1;
	if (sysctlbyname("hw.machine", model, &len, nullptr, 0) != 0) {
		return false;
	}
	return strncmp(model, prefix, prefix_len) == 0;
}

} // namespace

// SDL3 declares both as `bool f(void)` with C linkage.
extern "C" {

bool SDL_IsIPad(void) {
	return hw_machine_has_prefix("iPad", 4);
}

bool SDL_IsAppleTV(void) {
	return hw_machine_has_prefix("AppleTV", 7);
}

} // extern "C"

#endif // GODOT_VERSION_MAJOR == 4
