// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magneto_field.h"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/physics_body3d.hpp>
#include <godot_cpp/classes/physics_server3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/classes/physics_direct_body_state3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <algorithm>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace {
inline mf::Vec3 to_mf(const Vector3& v) { return mf::Vec3{v.x, v.y, v.z}; }
inline Vector3 to_gd(const mf::Vec3& v) {
    return Vector3((real_t)v.x, (real_t)v.y, (real_t)v.z);
}
}  // namespace

MagnetoField::MagnetoField() {}
MagnetoField::~MagnetoField() { free_all_joints(); }

void MagnetoField::_bind_methods() {
    ClassDB::bind_method(D_METHOD("set_strength", "v"), &MagnetoField::set_strength);
    ClassDB::bind_method(D_METHOD("get_strength"), &MagnetoField::get_strength);
    ClassDB::bind_method(D_METHOD("set_polarity", "v"), &MagnetoField::set_polarity);
    ClassDB::bind_method(D_METHOD("get_polarity"), &MagnetoField::get_polarity);
    ClassDB::bind_method(D_METHOD("set_field_enabled", "v"),
                         &MagnetoField::set_field_enabled);
    ClassDB::bind_method(D_METHOD("get_field_enabled"), &MagnetoField::get_field_enabled);
    ClassDB::bind_method(D_METHOD("set_apply_path", "v"), &MagnetoField::set_apply_path);
    ClassDB::bind_method(D_METHOD("get_apply_path"), &MagnetoField::get_apply_path);
    ClassDB::bind_method(D_METHOD("set_params_path", "p"),
                         &MagnetoField::set_params_path);
    ClassDB::bind_method(D_METHOD("get_params_path"), &MagnetoField::get_params_path);
    ClassDB::bind_method(D_METHOD("get_params_loaded"),
                         &MagnetoField::get_params_loaded);

    ClassDB::bind_method(D_METHOD("get_body_count"), &MagnetoField::get_body_count);
    ClassDB::bind_method(D_METHOD("get_suppressed_count"),
                         &MagnetoField::get_suppressed_count);
    ClassDB::bind_method(D_METHOD("get_latched_count"), &MagnetoField::get_latched_count);
    ClassDB::bind_method(D_METHOD("get_latch_events"), &MagnetoField::get_latch_events);
    ClassDB::bind_method(D_METHOD("get_break_events"), &MagnetoField::get_break_events);
    ClassDB::bind_method(D_METHOD("get_latched_mass"), &MagnetoField::get_latched_mass);
    ClassDB::bind_method(D_METHOD("set_core_body", "p"), &MagnetoField::set_core_body);
    ClassDB::bind_method(D_METHOD("get_core_body"), &MagnetoField::get_core_body);
    ClassDB::bind_method(D_METHOD("set_latching_enabled", "v"),
                         &MagnetoField::set_latching_enabled);
    ClassDB::bind_method(D_METHOD("get_latching_enabled"),
                         &MagnetoField::get_latching_enabled);
    ClassDB::bind_method(D_METHOD("set_attach_mode", "v"), &MagnetoField::set_attach_mode);
    ClassDB::bind_method(D_METHOD("get_attach_mode"), &MagnetoField::get_attach_mode);
    ClassDB::bind_method(D_METHOD("get_compound_shape_count"),
                         &MagnetoField::get_compound_shape_count);
    ClassDB::bind_method(D_METHOD("get_core_shape_count"),
                         &MagnetoField::get_core_shape_count);
    ClassDB::bind_method(D_METHOD("set_mode", "m"), &MagnetoField::set_mode);
    ClassDB::bind_method(D_METHOD("get_mode"), &MagnetoField::get_mode);
    ClassDB::bind_method(D_METHOD("set_ac_freq", "hz"), &MagnetoField::set_ac_freq);
    ClassDB::bind_method(D_METHOD("get_ac_freq"), &MagnetoField::get_ac_freq);
    ClassDB::bind_method(D_METHOD("trigger_pulse"), &MagnetoField::trigger_pulse);
    ClassDB::bind_method(D_METHOD("get_modulated_moment"),
                         &MagnetoField::get_modulated_moment);
    ClassDB::bind_method(D_METHOD("get_emitters_active"),
                         &MagnetoField::get_emitters_active);
    ClassDB::bind_method(D_METHOD("get_emitters_culled"),
                         &MagnetoField::get_emitters_culled);
    ClassDB::bind_method(D_METHOD("get_clamped_count"), &MagnetoField::get_clamped_count);
    ClassDB::bind_method(D_METHOD("get_last_eval_usec"),
                         &MagnetoField::get_last_eval_usec);
    ClassDB::bind_method(D_METHOD("get_last_apply_usec"),
                         &MagnetoField::get_last_apply_usec);
    ClassDB::bind_method(D_METHOD("get_applied_force", "i"),
                         &MagnetoField::get_applied_force);
    ClassDB::bind_method(D_METHOD("get_step_force", "i"), &MagnetoField::get_step_force);
    ClassDB::bind_method(D_METHOD("get_total_force_magnitude"),
                         &MagnetoField::get_total_force_magnitude);

    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength"), "set_strength", "get_strength");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "polarity"), "set_polarity", "get_polarity");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "field_enabled"), "set_field_enabled",
                 "get_field_enabled");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "apply_path", PROPERTY_HINT_ENUM,
                              "ServerDirect,NodeCallback"),
                 "set_apply_path", "get_apply_path");
    ADD_PROPERTY(PropertyInfo(Variant::STRING, "params_path"), "set_params_path",
                 "get_params_path");
    ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "core_body"), "set_core_body",
                 "get_core_body");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "latching_enabled"),
                 "set_latching_enabled", "get_latching_enabled");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "attach_mode", PROPERTY_HINT_ENUM,
                              "Constraint,Compound"),
                 "set_attach_mode", "get_attach_mode");

    BIND_ENUM_CONSTANT(SERVER_DIRECT);
    BIND_ENUM_CONSTANT(NODE_CALLBACK);
    BIND_ENUM_CONSTANT(ATTACH_CONSTRAINT);
    BIND_ENUM_CONSTANT(ATTACH_COMPOUND);
}

void MagnetoField::set_strength(double v) { strength_ = v; }
double MagnetoField::get_strength() const { return strength_; }
void MagnetoField::set_polarity(int v) { polarity_ = (v < 0) ? -1 : 1; }
int MagnetoField::get_polarity() const { return polarity_; }
void MagnetoField::set_field_enabled(bool v) { enabled_ = v; }
bool MagnetoField::get_field_enabled() const { return enabled_; }
void MagnetoField::set_apply_path(int v) { apply_path_ = v; }
int MagnetoField::get_apply_path() const { return apply_path_; }
void MagnetoField::set_params_path(const String& p) { params_path_ = p; }
String MagnetoField::get_params_path() const { return params_path_; }
void MagnetoField::set_core_body(const NodePath& p) { core_body_path_ = p; }
NodePath MagnetoField::get_core_body() const { return core_body_path_; }
void MagnetoField::set_latching_enabled(bool v) { latching_enabled_ = v; }
bool MagnetoField::get_latching_enabled() const { return latching_enabled_; }
void MagnetoField::set_attach_mode(int v) { attach_mode_ = v; }

// FS-16. Switching mode restarts the clock, so a pulse always begins at t = 0 and an
// AC cycle always starts at a zero crossing — both deterministic (ATT-8 in spirit).
void MagnetoField::set_mode(int m) {
    mode_ = (mf::Mode)m;
    mode_time_ = 0.0;
}
void MagnetoField::set_ac_freq(double hz) { ac_freq_ = hz; }
void MagnetoField::trigger_pulse() {
    mode_ = mf::Mode::Pulse;
    mode_time_ = 0.0;
}
double MagnetoField::get_modulated_moment() const {
    mf::Core c;
    c.moment = params_.moment_max * strength_ * (double)polarity_;
    c.mode = mode_;
    c.time_s = mode_time_;
    c.ac_freq_hz = ac_freq_;
    return mf::ModulatedMoment(c, params_);
}
int MagnetoField::get_attach_mode() const { return attach_mode_; }

int MagnetoField::get_latched_count() const {
    int n = 0;
    for (const auto& kv : latch_state_) n += (kv.second == mf::Latch::Latched) ? 1 : 0;
    return n;
}

// ATT-4: the assembly's mass. A core carrying a steel plate must feel heavier.
double MagnetoField::get_latched_mass() const {
    double m = 0.0;
    for (size_t i = 0; i < objs_.size(); ++i) {
        auto it = latch_state_.find(objs_[i]);
        if (it != latch_state_.end() && it->second == mf::Latch::Latched) {
            m += (i < mass_.size()) ? mass_[i] : 0.0;
        }
    }
    return m;
}

int MagnetoField::get_suppressed_count() const {
    int n = 0;
    for (uint8_t b : suppressed_) n += b ? 1 : 0;
    return n;
}

int MagnetoField::get_clamped_count() const {
    int n = 0;
    for (uint8_t b : clamped_) n += b ? 1 : 0;
    return n;
}

Vector3 MagnetoField::get_applied_force(int i) const {
    if (i < 0 || i >= (int)applied_.size()) return Vector3();
    return applied_[i];
}

Vector3 MagnetoField::get_step_force(int i) const {
    if (i < 0 || i >= (int)force_.size()) return Vector3();
    return to_gd(force_[i]);
}

double MagnetoField::get_total_force_magnitude() const {
    double t = 0.0;
    for (const mf::Vec3& f : force_) {
        t += std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    }
    return t;
}

// Joints are server RIDs; nothing frees them for us. Leaving them behind leaks one
// RID per latched body at exit (activity_log I-22).
void MagnetoField::free_all_joints() {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    for (auto& kv : joints_) {
        if (kv.second.is_valid()) ps->free_rid(kv.second);
    }
    joints_.clear();
}

void MagnetoField::_exit_tree() { free_all_joints(); }

void MagnetoField::_ready() {
    // Load the shipped parameter sheet. A bad sheet is a hard failure, not a silent
    // fallback to defaults (PARAM-9 / the loader contract).
    //
    // Read through FileAccess, not fopen. The sheet is exported into the .pck, and on
    // iOS there is no loose copy on the filesystem at all - the old
    // globalize_path() + fopen() route could not see it, so every scene on device ran
    // on struct defaults while printing an error and carrying on (activity_log I-65).
    // FileAccess reads res:// inside a .pck and plain paths off disk, so one call
    // covers desktop and device.
    //
    // params_loaded_ exists so the failure is observable from GDScript. The comment
    // above has always claimed a hard failure; push_error alone was a silent fallback
    // with a log line, and a measurement run must be able to refuse to report.
    params_loaded_ = false;
    char err[256] = {0};
    const CharString path_utf8 = params_path_.utf8();
    Ref<FileAccess> f = FileAccess::open(params_path_, FileAccess::READ);
    if (f.is_null()) {
        UtilityFunctions::push_error(
            String("[MagnetoField] parameter sheet UNREADABLE, running on compiled "
                   "defaults - any number measured in this run is INVALID: ") +
            params_path_);
    } else {
        const String text = f->get_as_text();
        f->close();
        if (!mf::LoadParamsFromText(text.utf8().get_data(), path_utf8.get_data(),
                                    params_, err, sizeof(err))) {
            UtilityFunctions::push_error(
                String("[MagnetoField] parameter sheet REJECTED, running on compiled "
                       "defaults - any number measured in this run is INVALID: ") +
                String(err));
        } else {
            params_loaded_ = true;
            UtilityFunctions::print(
                String("[MagnetoField] params loaded: ") + params_path_);
        }
    }

    // The physical core body the constraints attach to (ATT-5).
    Node* cb = get_node_or_null(core_body_path_);
    PhysicsBody3D* core_body = Object::cast_to<PhysicsBody3D>(cb);
    if (core_body != nullptr) {
        core_rid_ = core_body->get_rid();
        RigidBody3D* crb = Object::cast_to<RigidBody3D>(core_body);
        core_base_mass_ = (crb != nullptr) ? (double)crb->get_mass() : 0.0;
        core_own_shapes_ = (int)PhysicsServer3D::get_singleton()
                               ->body_get_shape_count(core_rid_);
        UtilityFunctions::print(String("[MagnetoField] core owns ") +
                                String::num_int64(core_own_shapes_) +
                                String(" shape(s) before absorption"));
        UtilityFunctions::print(String("[MagnetoField] core body: ") +
                                String(core_body->get_name()));
    } else {
        UtilityFunctions::push_warning(
            "[MagnetoField] no core body at core_body path; latching disabled");
        latching_enabled_ = false;
    }

    // FS-12: build the query objects once and reuse them. See I-16.
    query_shape_.instantiate();
    query_shape_->set_radius((real_t)params_.R_field);
    query_params_.instantiate();
    query_params_->set_shape(query_shape_);
    query_params_->set_collide_with_bodies(true);
    query_params_->set_collide_with_areas(false);

    // Reserve the mirror once so steady-state ticks never reallocate.
    const size_t cap = 256;
    pos_.reserve(cap); vel_.reserve(cap); mat_.reserve(cap);
    vol_.reserve(cap); rad_.reserve(cap); ids_.reserve(cap);
    objs_.reserve(cap); contacting_.reserve(cap);
    force_.reserve(cap); torque_.reserve(cap);
    suppressed_.reserve(cap); clamped_.reserve(cap); applied_.reserve(cap);
}

// Feed the SoA mirror from the physics broadphase (FS-9: no second broadphase).
// A sphere query around the core is exactly the overlap list the field needs.
void MagnetoField::refresh_mirror() {
    ids_.clear(); objs_.clear();
    pos_.clear(); vel_.clear(); mat_.clear(); vol_.clear(); rad_.clear();
    contacting_.clear(); mass_.clear(); impulse_.clear(); moment_.clear();

    PhysicsDirectSpaceState3D* space = get_world_3d()->get_direct_space_state();
    if (space == nullptr || query_params_.is_null()) return;

    Transform3D xf;
    xf.origin = get_global_position();
    query_params_->set_transform(xf);

    const TypedArray<Dictionary> hits = space->intersect_shape(query_params_, 256);
    for (int i = 0; i < hits.size(); ++i) {
        const Dictionary d = hits[i];
        Object* obj = ObjectDB::get_instance((uint64_t)(int64_t)d.get("collider_id", 0));
        RigidBody3D* rb = Object::cast_to<RigidBody3D>(obj);
        if (rb == nullptr) continue;

        // Material class rides on a node meta so authoring stays in the scene.
        int m = (int)mf::Material::Ferro;
        if (rb->has_meta("magneto_material")) {
            m = (int)rb->get_meta("magneto_material");
        }
        if ((mf::Material)m == mf::Material::Inert) continue;  // MAT-8 early-out

        double volume = 8.0e-3, radius = 0.15;
        if (rb->has_meta("magneto_volume")) volume = (double)rb->get_meta("magneto_volume");
        if (rb->has_meta("magneto_radius")) radius = (double)rb->get_meta("magneto_radius");

        ids_.push_back(rb->get_rid());
        objs_.push_back((uint64_t)rb->get_instance_id());
        pos_.push_back(to_mf(rb->get_global_position()));
        vel_.push_back(to_mf(rb->get_linear_velocity()));
        mat_.push_back((mf::Material)m);
        vol_.push_back(volume);
        rad_.push_back(radius);

        // I-9 / FS-5: the contact predicate. FS-5 requires r <= R_latch AND
        // contacting; 0b could only test the radius. Without this, a body that
        // drifts inside R_latch without touching gets no force at all and floats.
        contacting_.push_back(rb->get_contact_count() > 0 ? 1 : 0);
        mass_.push_back((double)rb->get_mass());

        // MAT-6: a permanent magnet's moment is fixed IN THE BODY, so it rotates with
        // it. Authored as a local axis + magnitude on the node; rotated into world
        // space here. This is what makes alignment torque real (MAT-4c contrast).
        mf::Vec3 wm{};
        if ((mf::Material)m == mf::Material::PermanentMagnet) {
            Vector3 local(0, 1, 0);
            double magnitude = 1.0e6;
            if (rb->has_meta("magneto_moment_axis"))
                local = (Vector3)rb->get_meta("magneto_moment_axis");
            if (rb->has_meta("magneto_moment"))
                magnitude = (double)rb->get_meta("magneto_moment");
            const Vector3 w =
                rb->get_global_transform().basis.xform(local.normalized()) *
                (real_t)magnitude;
            wm = mf::Vec3{w.x, w.y, w.z};
        }
        moment_.push_back(wm);

        // ATT-7 break predicate needs an impulse. Jolt exposes per-contact impulse
        // through the direct body state; sum this tick's contacts.
        double imp = 0.0;
        PhysicsDirectBodyState3D* st =
            PhysicsServer3D::get_singleton()->body_get_direct_state(rb->get_rid());
        if (st != nullptr) {
            const int nc = st->get_contact_count();
            for (int k = 0; k < nc; ++k) imp += (double)st->get_contact_impulse(k).length();
        }
        impulse_.push_back(imp);
    }

    // Re-inject absorbed bodies. They are gone from the broadphase but the state
    // machine must still see them, or a compound body could never break (I-27).
    for (const auto& kv : absorbed_state_) {
        RigidBody3D* rb =
            Object::cast_to<RigidBody3D>(ObjectDB::get_instance(kv.first));
        if (rb == nullptr) continue;
        ids_.push_back(rb->get_rid());
        objs_.push_back(kv.first);
        pos_.push_back(kv.second.pos);
        vel_.push_back(mf::Vec3{});
        mat_.push_back(kv.second.mat);
        vol_.push_back(kv.second.vol);
        rad_.push_back(kv.second.rad);
        contacting_.push_back(1);        // rigidly attached: permanently in contact
        mass_.push_back(kv.second.mass);
        impulse_.push_back(0.0);         // no contacts of its own once absorbed
        moment_.push_back(mf::Vec3{});
    }

    const size_t n = ids_.size();
    force_.assign(n, mf::Vec3{});
    torque_.assign(n, mf::Vec3{});
    suppressed_.assign(n, 0);
    clamped_.assign(n, 0);
    applied_.assign(n, Vector3());
    latch_ev_.assign(n, 0);
    break_ev_.assign(n, 0);
    // Restore persistent attachment state for the bodies in this tick's mirror.
    st_.resize(n);
    dwell_.resize(n);
    for (size_t i = 0; i < n; ++i) {
        auto its = latch_state_.find(objs_[i]);
        st_[i] = (its == latch_state_.end()) ? mf::Latch::Free : its->second;
        auto itd = latch_dwell_.find(objs_[i]);
        dwell_[i] = (itd == latch_dwell_.end()) ? 0 : itd->second;
    }
}

void MagnetoField::apply_server_direct() {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    for (size_t i = 0; i < ids_.size(); ++i) {
        const Vector3 f = to_gd(force_[i]);
        const Vector3 t = to_gd(torque_[i]);
        ps->body_apply_central_force(ids_[i], f);
        ps->body_apply_torque(ids_[i], t);
        applied_[i] = f;
    }
}

void MagnetoField::apply_node_callback() {
    for (size_t i = 0; i < objs_.size(); ++i) {
        RigidBody3D* rb =
            Object::cast_to<RigidBody3D>(ObjectDB::get_instance(objs_[i]));
        if (rb == nullptr) continue;
        const Vector3 f = to_gd(force_[i]);
        rb->apply_central_force(f);
        rb->apply_torque(to_gd(torque_[i]));
        applied_[i] = f;
    }
}

// ATT-5: attachment via Jolt primitives. A 6DOF joint with linear and angular
// limits enabled and left at their zero defaults is a fixed constraint.
//
// MagnetoForce DECIDED; this EXECUTES (architecture.md §7). ATT-Q1 (compound vs
// constraints) stays open — constraints are used here because partial break is
// natural and there is no rebuild churn; settle it on measured cost.
// ATT-5, CONSTRAINT path. A 6DOF joint with linear and angular limits enabled and
// left at their zero defaults is a fixed constraint. Kept as the reference and for
// anything that must break individually — but it does NOT scale (I-24).
void MagnetoField::attach_constraint(size_t i, uint64_t key, RigidBody3D* rb) {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    if (joints_.find(key) != joints_.end() || !core_rid_.is_valid()) return;
    Node3D* cn = Object::cast_to<Node3D>(get_node_or_null(core_body_path_));
    const Transform3D core_xf = (cn != nullptr) ? cn->get_global_transform()
                                                : Transform3D();
    const Transform3D body_xf = rb->get_global_transform();
    RID j = ps->joint_create();
    ps->joint_make_generic_6dof(j, core_rid_, core_xf.affine_inverse() * body_xf,
                                ids_[i], Transform3D());
    for (int ax = 0; ax < 3; ++ax) {
        ps->generic_6dof_joint_set_flag(
            j, (Vector3::Axis)ax,
            PhysicsServer3D::G6DOF_JOINT_FLAG_ENABLE_LINEAR_LIMIT, true);
        ps->generic_6dof_joint_set_flag(
            j, (Vector3::Axis)ax,
            PhysicsServer3D::G6DOF_JOINT_FLAG_ENABLE_ANGULAR_LIMIT, true);
    }
    joints_[key] = j;
}

// ATT-5, COMPOUND path. Absorb the body's collision shape into the core body and take
// the body out of the simulation. The clump becomes ONE body with N shapes instead of
// N bodies joined by N constraints, which is the whole point (ATT-Q1).
//
// The Shape3D Ref is retained so the shape RID stays valid after the source node is
// removed from the tree.
void MagnetoField::attach_compound(size_t i, uint64_t key, RigidBody3D* rb) {
    (void)i;
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    if (!core_rid_.is_valid()) return;
    if (absorbed_shapes_.find(key) != absorbed_shapes_.end()) return;

    CollisionShape3D* cs = nullptr;
    for (int k = 0; k < rb->get_child_count(); ++k) {
        cs = Object::cast_to<CollisionShape3D>(rb->get_child(k));
        if (cs != nullptr) break;
    }
    if (cs == nullptr || cs->get_shape().is_null()) return;

    Node3D* cn = Object::cast_to<Node3D>(get_node_or_null(core_body_path_));
    const Transform3D core_xf = (cn != nullptr) ? cn->get_global_transform()
                                                : Transform3D();
    const Transform3D local = core_xf.affine_inverse() * rb->get_global_transform() *
                              cs->get_transform();

    Ref<Shape3D> shape = cs->get_shape();
    ps->body_add_shape(core_rid_, shape->get_rid(), local);
    absorbed_shapes_[key] = shape;      // keep the RID alive
    compound_order_.push_back(key);     // shape index == position here
    // Retain enough state to keep feeding this body to the state machine after it
    // leaves the broadphase, so ATT-7 break detection still applies to it (I-27).
    Absorbed a;
    a.pos = mf::Vec3{rb->get_global_position().x, rb->get_global_position().y,
                     rb->get_global_position().z};
    a.mat = mf::Material::Ferro;
    a.vol = 0.027; a.rad = params_.r_obj_ref; a.mass = (double)rb->get_mass();
    a.local_xf = core_xf.affine_inverse() * rb->get_global_transform();
    if (rb->has_meta("magneto_volume")) a.vol = (double)rb->get_meta("magneto_volume");
    if (rb->has_meta("magneto_radius")) a.rad = (double)rb->get_meta("magneto_radius");
    absorbed_state_[key] = a;

    // Take the source body out of the simulation. Disable through the NODE, not
    // body_clear_shapes on the server: clearing behind the node's back desyncs its
    // shape indices from the server's, and Godot later calls body_remove_shape on an
    // already-empty body (activity_log I-29).
    cs->set_disabled(true);
    rb->set_linear_velocity(Vector3());
    rb->set_angular_velocity(Vector3());
    rb->set_freeze_enabled(true);
    rb->set_visible(false);
}

// ATT-7 break, COMPOUND path. Removing a shape shifts every later index down by one,
// so compound_order_ is kept as the mirror of the core's shape list.
void MagnetoField::detach_compound(uint64_t key) {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    auto it = std::find(compound_order_.begin(), compound_order_.end(), key);
    if (it == compound_order_.end()) return;
    // Offset past the core's own shapes — index 0 is the core's collider, not ours.
    const int idx = core_own_shapes_ + (int)(it - compound_order_.begin());

    Node3D* cn = Object::cast_to<Node3D>(get_node_or_null(core_body_path_));
    const Transform3D core_xf = (cn != nullptr) ? cn->get_global_transform()
                                                : Transform3D();
    const int have = (int)ps->body_get_shape_count(core_rid_);
    if (idx >= 0 && idx < have) {
        ps->body_remove_shape(core_rid_, idx);
    } else {
        UtilityFunctions::push_warning(
            String("[MagnetoField] detach_compound: shape index ") + String::num_int64(idx) +
            String(" out of range (core has ") + String::num_int64(have) + String(")"));
    }
    compound_order_.erase(it);

    RigidBody3D* rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(key));
    auto sh = absorbed_shapes_.find(key);
    if (rb != nullptr && sh != absorbed_shapes_.end()) {
        for (int k = 0; k < rb->get_child_count(); ++k) {
            CollisionShape3D* c2 = Object::cast_to<CollisionShape3D>(rb->get_child(k));
            if (c2 != nullptr) { c2->set_disabled(false); break; }
        }
        rb->set_freeze_enabled(false);
        rb->set_visible(true);
        // Release with the assembly's motion: v = v_core + omega x r. Letting go of a
        // moving clump should throw it, not drop it (PR-7).
        RigidBody3D* crb = Object::cast_to<RigidBody3D>(cn);
        if (crb != nullptr) {
            const Vector3 r = rb->get_global_position() - core_xf.origin;
            rb->set_linear_velocity(crb->get_linear_velocity() +
                                    crb->get_angular_velocity().cross(r));
            rb->set_angular_velocity(crb->get_angular_velocity());
        }
        // Re-seat clear of the core so the released body does not start overlapped.
        Vector3 d = rb->get_global_position() - core_xf.origin;
        const real_t min_sep = (real_t)(params_.r_core + params_.r_obj_ref);
        if (d.length() < min_sep) {
            if (d.length() < 0.0001f) d = Vector3(1, 0, 0);
            rb->set_global_position(core_xf.origin + d.normalized() * min_sep);
        }
    }
    absorbed_shapes_.erase(key);
    absorbed_state_.erase(key);
}

// Godot's own count of shapes on the core body — the ground truth for whether
// body_add_shape actually took effect, as opposed to our bookkeeping.
int MagnetoField::get_core_shape_count() const {
    if (!core_rid_.is_valid()) return -1;
    return (int)PhysicsServer3D::get_singleton()->body_get_shape_count(core_rid_);
}

// ATT-4: a core that picks up a steel plate must feel heavier. Recompute the assembly
// mass whenever the latched set changes and push it to the solver. Inertia is left on
// auto so Jolt recomputes it from the compound's shapes — which is precisely the
// "off-axis" half of the requirement.
void MagnetoField::rebuild_core_mass() {
    if (!core_rid_.is_valid()) return;
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    double m = core_base_mass_;
    for (const auto& kv : absorbed_state_) m += kv.second.mass;
    for (const auto& kv : joints_) {
        auto it = absorbed_state_.find(kv.first);
        if (it == absorbed_state_.end()) {
            RigidBody3D* rb =
                Object::cast_to<RigidBody3D>(ObjectDB::get_instance(kv.first));
            if (rb != nullptr) m += (double)rb->get_mass();
        }
    }
    // Set through the NODE, not body_set_param. Writing the server directly leaves
    // the node's own mass property stale, so gameplay code reading core.mass sees the
    // old value — the same node/server desync class as I-29.
    Node* cb = get_node_or_null(core_body_path_);
    RigidBody3D* crb = Object::cast_to<RigidBody3D>(cb);
    if (crb != nullptr && m > 0.0) {
        crb->set_mass((real_t)m);
        // Zero inertia tells the server to derive it from the compound's shapes,
        // which is the "off-axis" half of ATT-4.
        crb->set_inertia(Vector3());
    } else if (m > 0.0) {
        ps->body_set_param(core_rid_, PhysicsServer3D::BODY_PARAM_MASS, m);
    }
}

// An absorbed body's collision lives on the core, but its NODE is frozen where it was.
// Carry it along each tick so the visual assembly moves as one and so a released body
// inherits the assembly's motion (I-31).
void MagnetoField::carry_absorbed_bodies() {
    Node3D* cn = Object::cast_to<Node3D>(get_node_or_null(core_body_path_));
    if (cn == nullptr) return;
    const Transform3D core_xf = cn->get_global_transform();
    for (const auto& kv : absorbed_state_) {
        RigidBody3D* rb =
            Object::cast_to<RigidBody3D>(ObjectDB::get_instance(kv.first));
        if (rb != nullptr) rb->set_global_transform(core_xf * kv.second.local_xf);
    }
}

// PR-9: a latched module tagged as an emitter contributes its own field source.
// Built in stable latch order so the same clump always yields the same active set
// (FS-15); the cap and the culling are the solver's job, not ours.
void MagnetoField::rebuild_emitters() {
    emitters_.clear();
    for (uint64_t key : compound_order_) {           // stable: latch order
        RigidBody3D* rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(key));
        if (rb == nullptr || !rb->has_meta("magneto_emitter")) continue;
        const double strength = (double)rb->get_meta("magneto_emitter");
        if (strength == 0.0) continue;
        Vector3 axis(0, 1, 0);
        if (rb->has_meta("magneto_emitter_axis"))
            axis = (Vector3)rb->get_meta("magneto_emitter_axis");
        const Vector3 w = rb->get_global_transform().basis.xform(axis.normalized());
        mf::Emitter e;
        const Vector3 pp = rb->get_global_position();
        e.position = mf::Vec3{pp.x, pp.y, pp.z};
        e.axis = mf::Vec3{w.x, w.y, w.z};
        e.moment = strength * (double)strength_;      // modules scale with the player
        emitters_.push_back(e);
    }
}

void MagnetoField::execute_latching() {
    bool set_changed = false;
    for (size_t i = 0; i < ids_.size(); ++i) {
        const uint64_t key = objs_[i];
        if (latch_ev_[i]) {
            RigidBody3D* rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(key));
            if (rb != nullptr) {
                // ATT-6: recentre before freezing the pose, in either mode (I-19).
                Node3D* cn = Object::cast_to<Node3D>(get_node_or_null(core_body_path_));
                if (cn != nullptr) {
                    const Vector3 centre = cn->get_global_position();
                    Vector3 d = rb->get_global_position() - centre;
                    const real_t dist = d.length();
                    const real_t min_sep = (real_t)(params_.r_core + rad_[i]);
                    if (dist > 0.0001f && dist < min_sep) {
                        rb->set_global_position(centre + d.normalized() * min_sep);
                        rb->set_linear_velocity(Vector3());
                        rb->set_angular_velocity(Vector3());
                    }
                }
                if (attach_mode_ == ATTACH_COMPOUND) attach_compound(i, key, rb);
                else                                 attach_constraint(i, key, rb);
                ++latch_events_;
                set_changed = true;
            }
        }
        if (break_ev_[i]) {
            if (attach_mode_ == ATTACH_COMPOUND) {
                detach_compound(key);
            } else {
                auto it = joints_.find(key);
                if (it != joints_.end()) {
                    PhysicsServer3D::get_singleton()->free_rid(it->second);
                    joints_.erase(it);
                }
            }
            ++break_events_;
            set_changed = true;
        }
    }
    if (set_changed) rebuild_core_mass();   // ATT-4
}

void MagnetoField::_physics_process(double delta) {
    if (Engine::get_singleton()->is_editor_hint()) return;
    if (!enabled_) {
        force_.assign(force_.size(), mf::Vec3{});
        return;
    }

    refresh_mirror();
    if (ids_.empty()) {
        last_eval_usec_ = 0.0;
        last_apply_usec_ = 0.0;
        return;
    }

    mf::Core core;
    core.position = to_mf(get_global_position());
    const Vector3 axis = get_global_transform().basis.get_column(1).normalized();
    core.axis = to_mf(axis);
    core.moment = params_.moment_max * strength_ * (double)polarity_;
    // FS-16: the host owns the clock; the solver stays pure.
    mode_time_ += delta;
    core.mode = mode_;
    core.time_s = mode_time_;
    core.ac_freq_hz = ac_freq_;

    mf::Bodies b;
    b.position = pos_.data();
    b.velocity = vel_.data();
    b.material = mat_.data();
    b.volume   = vol_.data();
    b.radius   = rad_.data();
    b.count    = ids_.size();

    mf::Out o;
    o.force = force_.data();
    o.torque = torque_.data();
    o.suppressed = reinterpret_cast<bool*>(suppressed_.data());
    o.clamped = reinterpret_cast<bool*>(clamped_.data());

    b.contacting = contacting_.data();
    b.mass = mass_.data();
    b.moment = moment_.data();

    rebuild_emitters();
    mf::Emitters E;
    E.items = emitters_.empty() ? nullptr : emitters_.data();
    E.count = emitters_.size();

    mf::LatchIO L;
    L.state = st_.data();
    L.dwell = dwell_.data();
    L.latch_event = latch_ev_.data();
    L.break_event = break_ev_.data();
    L.impulse = impulse_.data();

    const uint64_t t0 = Time::get_singleton()->get_ticks_usec();
    mf::MagnetoStep(delta, core, params_, b, o,
                    latching_enabled_ ? &L : nullptr, &E);
    emitters_active_ = o.emitters_active;
    emitters_culled_ = o.emitters_culled;

    if (latching_enabled_) {
        for (size_t i = 0; i < ids_.size(); ++i) {
            latch_state_[objs_[i]] = st_[i];
            latch_dwell_[objs_[i]] = dwell_[i];
        }
    }

    const uint64_t t1 = Time::get_singleton()->get_ticks_usec();
    if (apply_path_ == NODE_CALLBACK) {
        apply_node_callback();
    } else {
        apply_server_direct();
    }
    if (latching_enabled_) {
        execute_latching();
        carry_absorbed_bodies();
    }

    const uint64_t t2 = Time::get_singleton()->get_ticks_usec();

    last_eval_usec_ = (double)(t1 - t0);
    last_apply_usec_ = (double)(t2 - t1);
}
