// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magneto_body.h"
#include "magneto_field.h"

#include <gdextension_interface.h>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IOS
#include <stdio.h>
#define MAGNETOFORCE_IOS_UNBUFFER_STDOUT 1
#endif
#endif

using namespace godot;

#ifdef MAGNETOFORCE_IOS_UNBUFFER_STDOUT
// On device, Godot's print() goes to stdout, which is NOT a TTY when the app is
// launched under `devicectl ... --console`. C runtime rules make a non-TTY stdout
// FULLY buffered (4 KB blocks), so a scene that prints a few hundred bytes of
// verdict emits nothing observable: the text sits in the buffer, and when the run
// is ended by a signal the buffer dies with the process. The first on-device run
// looked completely silent for this reason alone, with the engine running fine
// (activity_log I-58).
//
// stderr is unbuffered by the same rules, which is why engine ERRORS were visible
// and ordinary prints were not - a confusing asymmetry if you do not expect it.
//
// Unbuffered rather than line-buffered on purpose: a crash or a signal mid-run must
// not be able to swallow the measurement that explains it. Device scenes print a
// bounded number of verdict lines, never per-frame spam, so the write-per-call cost
// is irrelevant here - do NOT copy this into a hot loop.
static void magnetoforce_ios_unbuffer_stdout() {
    setvbuf(stdout, nullptr, _IONBF, 0);
}
#endif

void initialize_magnetoforce(ModuleInitializationLevel p_level) {
    if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) return;
#ifdef MAGNETOFORCE_IOS_UNBUFFER_STDOUT
    magnetoforce_ios_unbuffer_stdout();
#endif
    DirAccess::make_dir_recursive_absolute("user://logs");
    GDREGISTER_CLASS(MagnetoField);
    GDREGISTER_CLASS(MagnetoBody);
}

void uninitialize_magnetoforce(ModuleInitializationLevel p_level) {
    (void)p_level;
}

extern "C" {
GDExtensionBool GDE_EXPORT magnetoforce_library_init(
    GDExtensionInterfaceGetProcAddress p_get_proc_address,
    const GDExtensionClassLibraryPtr p_library,
    GDExtensionInitialization* r_initialization) {
    GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library,
                                            r_initialization);
    init_obj.register_initializer(initialize_magnetoforce);
    init_obj.register_terminator(uninitialize_magnetoforce);
    init_obj.set_minimum_library_initialization_level(
        MODULE_INITIALIZATION_LEVEL_SCENE);
    return init_obj.init();
}
}
