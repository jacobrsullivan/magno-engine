// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magneto_body.h"

#include <godot_cpp/classes/box_shape3d.hpp>
#include <godot_cpp/classes/capsule_shape3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/cylinder_shape3d.hpp>
#include <godot_cpp/classes/physics_body3d.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {
constexpr double kPi = 3.14159265358979323846;
}  // namespace

void MagnetoBody::_bind_methods() {
    ClassDB::bind_method(D_METHOD("set_material_class", "v"),
                         &MagnetoBody::set_material_class);
    ClassDB::bind_method(D_METHOD("get_material_class"),
                         &MagnetoBody::get_material_class);
    ClassDB::bind_method(D_METHOD("set_auto_geometry", "v"),
                         &MagnetoBody::set_auto_geometry);
    ClassDB::bind_method(D_METHOD("get_auto_geometry"),
                         &MagnetoBody::get_auto_geometry);
    ClassDB::bind_method(D_METHOD("set_volume", "v"), &MagnetoBody::set_volume);
    ClassDB::bind_method(D_METHOD("get_volume"), &MagnetoBody::get_volume);
    ClassDB::bind_method(D_METHOD("set_radius", "v"), &MagnetoBody::set_radius);
    ClassDB::bind_method(D_METHOD("get_radius"), &MagnetoBody::get_radius);
    ClassDB::bind_method(D_METHOD("set_moment", "v"), &MagnetoBody::set_moment);
    ClassDB::bind_method(D_METHOD("get_moment"), &MagnetoBody::get_moment);
    ClassDB::bind_method(D_METHOD("set_moment_axis", "v"),
                         &MagnetoBody::set_moment_axis);
    ClassDB::bind_method(D_METHOD("get_moment_axis"), &MagnetoBody::get_moment_axis);
    ClassDB::bind_method(D_METHOD("set_emitter_strength", "v"),
                         &MagnetoBody::set_emitter_strength);
    ClassDB::bind_method(D_METHOD("get_emitter_strength"),
                         &MagnetoBody::get_emitter_strength);
    ClassDB::bind_method(D_METHOD("set_emitter_axis", "v"),
                         &MagnetoBody::set_emitter_axis);
    ClassDB::bind_method(D_METHOD("get_emitter_axis"), &MagnetoBody::get_emitter_axis);
    ClassDB::bind_method(D_METHOD("set_standalone_emitter", "v"),
                         &MagnetoBody::set_standalone_emitter);
    ClassDB::bind_method(D_METHOD("get_standalone_emitter"),
                         &MagnetoBody::get_standalone_emitter);
    ClassDB::bind_method(D_METHOD("set_can_latch", "v"), &MagnetoBody::set_can_latch);
    ClassDB::bind_method(D_METHOD("get_can_latch"), &MagnetoBody::get_can_latch);
    ClassDB::bind_method(D_METHOD("set_break_force_scale", "v"),
                         &MagnetoBody::set_break_force_scale);
    ClassDB::bind_method(D_METHOD("get_break_force_scale"),
                         &MagnetoBody::get_break_force_scale);
    ClassDB::bind_method(D_METHOD("set_anisotropy", "v"), &MagnetoBody::set_anisotropy);
    ClassDB::bind_method(D_METHOD("get_anisotropy"), &MagnetoBody::get_anisotropy);
    ClassDB::bind_method(D_METHOD("set_auto_configure_body", "v"),
                         &MagnetoBody::set_auto_configure_body);
    ClassDB::bind_method(D_METHOD("get_auto_configure_body"),
                         &MagnetoBody::get_auto_configure_body);

    ADD_PROPERTY(PropertyInfo(Variant::INT, "material_class", PROPERTY_HINT_ENUM,
                              "Inert,Ferro,PermanentMagnet,Conductive,Diamagnetic"),
                 "set_material_class", "get_material_class");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_geometry"),
                 "set_auto_geometry", "get_auto_geometry");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "volume"), "set_volume", "get_volume");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius"), "set_radius", "get_radius");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "moment"), "set_moment", "get_moment");
    ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "moment_axis"),
                 "set_moment_axis", "get_moment_axis");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "emitter_strength"),
                 "set_emitter_strength", "get_emitter_strength");
    ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "emitter_axis"),
                 "set_emitter_axis", "get_emitter_axis");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "standalone_emitter"),
                 "set_standalone_emitter", "get_standalone_emitter");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "can_latch"),
                 "set_can_latch", "get_can_latch");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "break_force_scale"),
                 "set_break_force_scale", "get_break_force_scale");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "anisotropy", PROPERTY_HINT_RANGE,
                              "0.0,1.0,0.01"),
                 "set_anisotropy", "get_anisotropy");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_configure_body"),
                 "set_auto_configure_body", "get_auto_configure_body");

    BIND_ENUM_CONSTANT(MATERIAL_INERT);
    BIND_ENUM_CONSTANT(MATERIAL_FERRO);
    BIND_ENUM_CONSTANT(MATERIAL_PERMANENT_MAGNET);
    BIND_ENUM_CONSTANT(MATERIAL_CONDUCTIVE);
    BIND_ENUM_CONSTANT(MATERIAL_DIAMAGNETIC);
}

void MagnetoBody::_ready() { sync_to_body(); }

void MagnetoBody::set_material_class(int v) {
    material_class_ = std::clamp(v, (int)MATERIAL_INERT, (int)MATERIAL_DIAMAGNETIC);
    sync_to_body();
}

void MagnetoBody::set_auto_geometry(bool v) {
    auto_geometry_ = v;
    sync_to_body();
}

void MagnetoBody::set_volume(double v) {
    volume_ = std::fmax(0.0, v);
    sync_to_body();
}

void MagnetoBody::set_radius(double v) {
    radius_ = std::fmax(0.001, v);
    sync_to_body();
}

void MagnetoBody::set_moment(double v) {
    moment_ = v;
    sync_to_body();
}

void MagnetoBody::set_moment_axis(const Vector3& v) {
    moment_axis_ = v;
    sync_to_body();
}

void MagnetoBody::set_emitter_strength(double v) {
    emitter_strength_ = v;
    sync_to_body();
}

void MagnetoBody::set_emitter_axis(const Vector3& v) {
    emitter_axis_ = v;
    sync_to_body();
}

void MagnetoBody::set_standalone_emitter(bool v) {
    standalone_emitter_ = v;
    sync_to_body();
}

void MagnetoBody::set_can_latch(bool v) {
    can_latch_ = v;
    sync_to_body();
}

void MagnetoBody::set_break_force_scale(double v) {
    break_force_scale_ = std::fmax(0.01, v);
    sync_to_body();
}

void MagnetoBody::set_anisotropy(double v) {
    anisotropy_ = std::clamp(v, 0.0, 1.0);
    sync_to_body();
}

void MagnetoBody::set_auto_configure_body(bool v) {
    auto_configure_body_ = v;
    sync_to_body();
}

void MagnetoBody::sync_to_body(PhysicsBody3D* pb) {
    if (pb == nullptr) {
        pb = Object::cast_to<PhysicsBody3D>(get_parent());
    }
    if (pb == nullptr) return;
    RigidBody3D* rb = Object::cast_to<RigidBody3D>(pb);

    if (auto_geometry_) {
        for (int i = 0; i < pb->get_child_count(); ++i) {
            CollisionShape3D* cs = Object::cast_to<CollisionShape3D>(pb->get_child(i));
            if (cs == nullptr || cs->get_shape().is_null()) continue;
            Ref<Shape3D> sh = cs->get_shape();
            if (BoxShape3D* box = Object::cast_to<BoxShape3D>(sh.ptr())) {
                const Vector3 sz = box->get_size();
                volume_ = (double)sz.x * (double)sz.y * (double)sz.z;
                radius_ = 0.5 * std::min({(double)sz.x, (double)sz.y, (double)sz.z});
                break;
            }
            if (SphereShape3D* sph = Object::cast_to<SphereShape3D>(sh.ptr())) {
                const double r = (double)sph->get_radius();
                volume_ = (4.0 / 3.0) * kPi * r * r * r;
                radius_ = r;
                break;
            }
            if (CylinderShape3D* cyl = Object::cast_to<CylinderShape3D>(sh.ptr())) {
                const double r = (double)cyl->get_radius();
                const double h = (double)cyl->get_height();
                volume_ = kPi * r * r * h;
                radius_ = std::min(r, 0.5 * h);
                break;
            }
            if (CapsuleShape3D* cap = Object::cast_to<CapsuleShape3D>(sh.ptr())) {
                const double r = (double)cap->get_radius();
                const double h = (double)cap->get_height();
                const double cyl_h = std::fmax(0.0, h - 2.0 * r);
                volume_ = kPi * r * r * cyl_h + (4.0 / 3.0) * kPi * r * r * r;
                radius_ = std::min(r, 0.5 * h);
                break;
            }
        }
    }

    if (rb != nullptr && auto_configure_body_ && material_class_ != MATERIAL_INERT) {
        rb->set_contact_monitor(true);
        if (rb->get_max_contacts_reported() < 8) {
            rb->set_max_contacts_reported(8);
        }
        rb->set_use_continuous_collision_detection(true);
    }

    pb->set_meta("magneto_material", material_class_);
    pb->set_meta("magneto_volume", volume_);
    pb->set_meta("magneto_radius", radius_);
    pb->set_meta("magneto_moment", moment_);
    pb->set_meta("magneto_moment_axis", moment_axis_);
    pb->set_meta("magneto_can_latch", can_latch_);
    pb->set_meta("magneto_break_scale", break_force_scale_);
    pb->set_meta("magneto_anisotropy", anisotropy_);
    if (emitter_strength_ != 0.0) {
        pb->set_meta("magneto_emitter", emitter_strength_);
        pb->set_meta("magneto_emitter_axis", emitter_axis_);
        // Static/Animatable bodies or explicitly flagged bodies emit without needing to
        // be latched to the player Core first.
        const bool is_standalone = standalone_emitter_ || (rb == nullptr);
        pb->set_meta("magneto_emitter_standalone", is_standalone);
    } else if (pb->has_meta("magneto_emitter")) {
        pb->remove_meta("magneto_emitter");
        if (pb->has_meta("magneto_emitter_standalone")) {
            pb->remove_meta("magneto_emitter_standalone");
        }
    }
}
