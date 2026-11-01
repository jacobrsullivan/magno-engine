// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// MagnetoBody — typed authoring child node for magnetic RigidBody3Ds.
//
// Replaces stringly-typed set_meta("magneto_*", ...) calls and manual Jolt
// contact_monitor boilerplate with Inspector-exposed properties and automatic
// shape geometry inference. Syncs metadata keys onto its parent RigidBody3D so
// both MagnetoBody-authored and legacy metadata-authored bodies share one path.
#ifndef MAGNETO_BODY_H
#define MAGNETO_BODY_H

#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include "magnetoforce/magnetoforce.h"

namespace godot {

class PhysicsBody3D;
class RigidBody3D;

class MagnetoBody : public Node {
    GDCLASS(MagnetoBody, Node)

public:
    enum MaterialClass {
        MATERIAL_INERT            = 0,
        MATERIAL_FERRO            = 1,
        MATERIAL_PERMANENT_MAGNET = 2,
        MATERIAL_CONDUCTIVE       = 3,
        MATERIAL_DIAMAGNETIC      = 4,
    };

    MagnetoBody() = default;
    ~MagnetoBody() override = default;

    void _ready() override;

    void set_material_class(int v);
    int get_material_class() const { return material_class_; }

    void set_auto_geometry(bool v);
    bool get_auto_geometry() const { return auto_geometry_; }

    void set_volume(double v);
    double get_volume() const { return volume_; }

    void set_radius(double v);
    double get_radius() const { return radius_; }

    void set_moment(double v);
    double get_moment() const { return moment_; }

    void set_moment_axis(const Vector3& v);
    Vector3 get_moment_axis() const { return moment_axis_; }

    void set_emitter_strength(double v);
    double get_emitter_strength() const { return emitter_strength_; }

    void set_emitter_axis(const Vector3& v);
    Vector3 get_emitter_axis() const { return emitter_axis_; }

    void set_standalone_emitter(bool v);
    bool get_standalone_emitter() const { return standalone_emitter_; }

    void set_can_latch(bool v);
    bool get_can_latch() const { return can_latch_; }

    void set_break_force_scale(double v);
    double get_break_force_scale() const { return break_force_scale_; }

    void set_anisotropy(double v);
    double get_anisotropy() const { return anisotropy_; }

    void set_auto_configure_body(bool v);
    bool get_auto_configure_body() const { return auto_configure_body_; }

    void sync_to_body(PhysicsBody3D* pb = nullptr);

protected:
    static void _bind_methods();

private:
    int     material_class_      = MATERIAL_FERRO;
    bool    auto_geometry_       = true;
    double  volume_              = 0.027;
    double  radius_              = 0.15;
    double  moment_              = 1.2e6;
    Vector3 moment_axis_         = Vector3(0.0f, 1.0f, 0.0f);
    double  emitter_strength_    = 0.0;
    Vector3 emitter_axis_        = Vector3(0.0f, 1.0f, 0.0f);
    bool    standalone_emitter_  = false;
    bool    can_latch_           = true;
    double  break_force_scale_   = 1.0;
    double  anisotropy_          = 0.0;
    bool    auto_configure_body_ = true;
};

}  // namespace godot

VARIANT_ENUM_CAST(godot::MagnetoBody::MaterialClass);

#endif  // MAGNETO_BODY_H
