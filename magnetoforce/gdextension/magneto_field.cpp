// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
#include "magneto_field.h"
#include "magneto_body.h"

#include <godot_cpp/classes/base_material3d.hpp>
#include <godot_cpp/classes/collision_shape3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/physics_body3d.hpp>
#include <godot_cpp/classes/physics_direct_body_state3d.hpp>
#include <godot_cpp/classes/physics_server3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/rigid_body3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/world3d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace {
constexpr double kPi = 3.14159265358979323846;

inline mf::Vec3 to_mf(const Vector3& v) { return mf::Vec3{v.x, v.y, v.z}; }
inline Vector3 to_gd(const mf::Vec3& v) {
    return Vector3((real_t)v.x, (real_t)v.y, (real_t)v.z);
}

void draw_ring(ImmediateMesh* mesh, const Vector3& centre, real_t radius,
               const Color& col, int plane, int segments = 36) {
    for (int s = 0; s < segments; ++s) {
        const double a0 = 2.0 * kPi * (double)s / (double)segments;
        const double a1 = 2.0 * kPi * (double)(s + 1) / (double)segments;
        const real_t c0 = (real_t)std::cos(a0) * radius;
        const real_t s0 = (real_t)std::sin(a0) * radius;
        const real_t c1 = (real_t)std::cos(a1) * radius;
        const real_t s1 = (real_t)std::sin(a1) * radius;
        Vector3 p0, p1;
        if (plane == 0) {
            p0 = centre + Vector3(c0, 0.0f, s0);
            p1 = centre + Vector3(c1, 0.0f, s1);
        } else {
            p0 = centre + Vector3(c0, s0, 0.0f);
            p1 = centre + Vector3(c1, s1, 0.0f);
        }
        mesh->surface_set_color(col);
        mesh->surface_add_vertex(p0);
        mesh->surface_set_color(col);
        mesh->surface_add_vertex(p1);
    }
}

void draw_marker(ImmediateMesh* mesh, const Vector3& p, real_t half_ext,
                 const Color& col) {
    const Vector3 axes[3] = {
        Vector3(half_ext, 0.0f, 0.0f),
        Vector3(0.0f, half_ext, 0.0f),
        Vector3(0.0f, 0.0f, half_ext),
    };
    for (int k = 0; k < 3; ++k) {
        mesh->surface_set_color(col);
        mesh->surface_add_vertex(p - axes[k]);
        mesh->surface_set_color(col);
        mesh->surface_add_vertex(p + axes[k]);
    }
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
    ClassDB::bind_method(D_METHOD("set_lut_path", "p"), &MagnetoField::set_lut_path);
    ClassDB::bind_method(D_METHOD("get_lut_path"), &MagnetoField::get_lut_path);
    ClassDB::bind_method(D_METHOD("get_lut_loaded"), &MagnetoField::get_lut_loaded);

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
    ClassDB::bind_method(D_METHOD("set_pairwise_enabled", "v"),
                         &MagnetoField::set_pairwise_enabled);
    ClassDB::bind_method(D_METHOD("get_pairwise_enabled"),
                         &MagnetoField::get_pairwise_enabled);
    ClassDB::bind_method(D_METHOD("get_pairwise_active"),
                         &MagnetoField::get_pairwise_active);
    ClassDB::bind_method(D_METHOD("get_pairwise_culled"),
                         &MagnetoField::get_pairwise_culled);
    ClassDB::bind_method(D_METHOD("set_com_trim_assist", "v"),
                         &MagnetoField::set_com_trim_assist);
    ClassDB::bind_method(D_METHOD("get_com_trim_assist"),
                         &MagnetoField::get_com_trim_assist);
    ClassDB::bind_method(D_METHOD("get_assembly_mass"),
                         &MagnetoField::get_assembly_mass);
    ClassDB::bind_method(D_METHOD("get_assembly_com_local"),
                         &MagnetoField::get_assembly_com_local);
    ClassDB::bind_method(D_METHOD("set_debug_draw_enabled", "v"),
                         &MagnetoField::set_debug_draw_enabled);
    ClassDB::bind_method(D_METHOD("get_debug_draw_enabled"),
                         &MagnetoField::get_debug_draw_enabled);

    ClassDB::bind_method(D_METHOD("set_r_core", "v"), &MagnetoField::set_r_core);
    ClassDB::bind_method(D_METHOD("get_r_core"), &MagnetoField::get_r_core);
    ClassDB::bind_method(D_METHOD("get_r_latch"), &MagnetoField::get_r_latch);
    ClassDB::bind_method(D_METHOD("get_r_phys"), &MagnetoField::get_r_phys);
    ClassDB::bind_method(D_METHOD("get_r_near"), &MagnetoField::get_r_near);
    ClassDB::bind_method(D_METHOD("get_r_field"), &MagnetoField::get_r_field);
    ClassDB::bind_method(D_METHOD("get_f_max"), &MagnetoField::get_f_max);
    ClassDB::bind_method(D_METHOD("get_tau_max"), &MagnetoField::get_tau_max);
    ClassDB::bind_method(D_METHOD("fit_parameters"), &MagnetoField::fit_parameters);

    ClassDB::bind_method(D_METHOD("get_clamped_count"), &MagnetoField::get_clamped_count);
    ClassDB::bind_method(D_METHOD("get_last_eval_usec"),
                         &MagnetoField::get_last_eval_usec);
    ClassDB::bind_method(D_METHOD("get_last_apply_usec"),
                         &MagnetoField::get_last_apply_usec);
    ClassDB::bind_method(D_METHOD("get_applied_force", "i"),
                         &MagnetoField::get_applied_force);
    ClassDB::bind_method(D_METHOD("get_step_force", "i"), &MagnetoField::get_step_force);
    ClassDB::bind_method(D_METHOD("get_step_torque", "i"), &MagnetoField::get_step_torque);
    ClassDB::bind_method(D_METHOD("get_body_position", "i"),
                         &MagnetoField::get_body_position);
    ClassDB::bind_method(D_METHOD("get_body_latch_state", "i"),
                         &MagnetoField::get_body_latch_state);
    ClassDB::bind_method(D_METHOD("get_body_material", "i"),
                         &MagnetoField::get_body_material);
    ClassDB::bind_method(D_METHOD("get_body_clamped", "i"),
                         &MagnetoField::get_body_clamped);
    ClassDB::bind_method(D_METHOD("get_total_force_magnitude"),
                         &MagnetoField::get_total_force_magnitude);
    ClassDB::bind_method(D_METHOD("sample_field_at", "world_pos"),
                         &MagnetoField::sample_field_at);

    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength"), "set_strength", "get_strength");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "polarity"), "set_polarity", "get_polarity");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "field_enabled"), "set_field_enabled",
                 "get_field_enabled");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "apply_path", PROPERTY_HINT_ENUM,
                              "ServerDirect,NodeCallback"),
                 "set_apply_path", "get_apply_path");
    ADD_PROPERTY(PropertyInfo(Variant::STRING, "params_path"), "set_params_path",
                 "get_params_path");
    ADD_PROPERTY(PropertyInfo(Variant::STRING, "lut_path"), "set_lut_path",
                 "get_lut_path");
    ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "core_body"), "set_core_body",
                 "get_core_body");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "latching_enabled"),
                 "set_latching_enabled", "get_latching_enabled");
    ADD_PROPERTY(PropertyInfo(Variant::INT, "attach_mode", PROPERTY_HINT_ENUM,
                              "Constraint,Compound"),
                 "set_attach_mode", "get_attach_mode");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "pairwise_enabled"),
                 "set_pairwise_enabled", "get_pairwise_enabled");
    ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "com_trim_assist", PROPERTY_HINT_RANGE,
                              "0.0,1.0,0.01"),
                 "set_com_trim_assist", "get_com_trim_assist");
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "debug_draw_enabled"),
                 "set_debug_draw_enabled", "get_debug_draw_enabled");

    ADD_SIGNAL(MethodInfo(
        "body_latched",
        PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, "RigidBody3D"),
        PropertyInfo(Variant::FLOAT, "impact_speed")));
    ADD_SIGNAL(MethodInfo(
        "body_broken",
        PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, "RigidBody3D"),
        PropertyInfo(Variant::FLOAT, "break_impulse")));
    ADD_SIGNAL(MethodInfo(
        "emitter_budget_culled",
        PropertyInfo(Variant::OBJECT, "body", PROPERTY_HINT_RESOURCE_TYPE, "Node3D")));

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

void MagnetoField::set_lut_path(const String& p) {
    lut_path_ = p;
    if (is_inside_tree()) load_lut();
}

void MagnetoField::set_core_body(const NodePath& p) { core_body_path_ = p; }
NodePath MagnetoField::get_core_body() const { return core_body_path_; }
void MagnetoField::set_latching_enabled(bool v) { latching_enabled_ = v; }
bool MagnetoField::get_latching_enabled() const { return latching_enabled_; }

void MagnetoField::set_attach_mode(int v) {
    if (v == attach_mode_) return;
    if (is_inside_tree() && (!compound_order_.empty() || !joints_.empty())) {
        while (!compound_order_.empty()) {
            detach_compound(compound_order_.back());
        }
        free_all_joints();
        for (auto& kv : latch_state_) {
            if (kv.second == mf::Latch::Latched) {
                kv.second = mf::Latch::Released;
                latch_dwell_[kv.first] = 0;
            }
        }
        rebuild_core_mass();
    }
    attach_mode_ = v;
}

void MagnetoField::set_debug_draw_enabled(bool v) {
    debug_draw_enabled_ = v;
    if (!debug_draw_enabled_ && debug_mesh_.is_valid()) {
        debug_mesh_->clear_surfaces();
    }
}

void MagnetoField::set_pairwise_enabled(bool v) { pairwise_enabled_ = v; }

void MagnetoField::set_com_trim_assist(double v) {
    com_trim_assist_ = std::clamp(v, 0.0, 1.0);
    if (is_inside_tree()) rebuild_core_mass();
}

double MagnetoField::get_assembly_mass() const {
    return core_base_mass_ + get_latched_mass();
}

Vector3 MagnetoField::get_assembly_com_local() const {
    double total_m = core_base_mass_;
    Vector3 weighted = Vector3();
    for (const auto& kv : absorbed_state_) {
        total_m += kv.second.mass;
        weighted += kv.second.local_xf.origin * (real_t)kv.second.mass;
    }
    if (attach_mode_ == ATTACH_CONSTRAINT) {
        const Transform3D core_inv = get_core_transform().affine_inverse();
        for (const auto& kv : joints_) {
            if (absorbed_state_.find(kv.first) != absorbed_state_.end()) continue;
            RigidBody3D* rb =
                Object::cast_to<RigidBody3D>(ObjectDB::get_instance(kv.first));
            if (rb != nullptr) {
                const double m = (double)rb->get_mass();
                total_m += m;
                weighted += core_inv.xform(rb->get_global_position()) * (real_t)m;
            }
        }
    }
    if (total_m <= 1e-9) return Vector3();
    return weighted / (real_t)total_m;
}

void MagnetoField::set_r_core(double v) {
    if (v <= params_.delta) return;
    params_.r_core = v;
    if (params_.R_latch <= params_.r_core) {
        params_.R_latch = 1.5 * params_.r_core;
    }
    fit_parameters();
}

void MagnetoField::fit_parameters() {
    mf::FitParams(params_);
    if (query_shape_.is_valid()) {
        query_shape_->set_radius((real_t)params_.R_field);
    }
}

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

Vector3 MagnetoField::get_step_torque(int i) const {
    if (i < 0 || i >= (int)torque_.size()) return Vector3();
    return to_gd(torque_[i]);
}

Vector3 MagnetoField::get_body_position(int i) const {
    if (i < 0 || i >= (int)pos_.size()) return Vector3();
    return to_gd(pos_[i]);
}

int MagnetoField::get_body_latch_state(int i) const {
    if (i < 0 || i >= (int)st_.size()) return (int)mf::Latch::Free;
    return (int)st_[i];
}

int MagnetoField::get_body_material(int i) const {
    if (i < 0 || i >= (int)mat_.size()) return (int)mf::Material::Inert;
    return (int)mat_[i];
}

bool MagnetoField::get_body_clamped(int i) const {
    if (i < 0 || i >= (int)clamped_.size()) return false;
    return clamped_[i] != 0;
}

double MagnetoField::get_total_force_magnitude() const {
    double t = 0.0;
    for (const mf::Vec3& f : force_) {
        t += std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    }
    return t;
}

Vector3 MagnetoField::sample_field_at(const Vector3& world_pos) const {
    const Transform3D core_xf = get_core_transform();
    mf::Core core;
    core.position = to_mf(core_xf.origin);
    const Vector3 axis = core_xf.basis.get_column(1).normalized();
    core.axis = to_mf(axis);
    core.moment = enabled_ ? (params_.moment_max * strength_ * (double)polarity_) : 0.0;
    core.mode = mode_;
    core.time_s = mode_time_;
    core.ac_freq_hz = ac_freq_;
    core.lut = lut_loaded_ ? &lut_ : nullptr;

    mf::Emitters E;
    E.items = emitters_.empty() ? nullptr : emitters_.data();
    E.count = emitters_.size();

    mf::Bodies b;
    b.position = pos_.empty() ? nullptr : pos_.data();
    b.material = mat_.empty() ? nullptr : mat_.data();
    b.radius   = rad_.empty() ? nullptr : rad_.data();
    b.moment   = moment_.empty() ? nullptr : moment_.data();
    b.count    = pos_.size();

    mf::Params step_params = params_;
    if (!pairwise_enabled_) step_params.pairwise_gain = 0.0;
    return to_gd(mf::FieldAt(core, &E, &b, st_.empty() ? nullptr : st_.data(),
                             step_params, to_mf(world_pos)));
}

Transform3D MagnetoField::get_core_transform() const {
    if (is_inside_tree() && !core_body_path_.is_empty()) {
        Node3D* cn = Object::cast_to<Node3D>(get_node_or_null(core_body_path_));
        if (cn != nullptr) return cn->get_global_transform();
    }
    return get_global_transform();
}

Vector3 MagnetoField::get_core_origin() const {
    return get_core_transform().origin;
}

bool MagnetoField::load_lut() {
    lut_loaded_ = false;
    lut_ = mf::Lut{};
    if (lut_path_.is_empty()) return true;

    Ref<FileAccess> f = FileAccess::open(lut_path_, FileAccess::READ);
    if (f.is_null()) {
        UtilityFunctions::push_error(
            String("[MagnetoField] LUT file UNREADABLE: ") + lut_path_);
        return false;
    }
    const int64_t len = (int64_t)f->get_length();
    const PackedByteArray bytes = f->get_buffer(len);
    f->close();

    char err[256] = {0};
    const CharString path_utf8 = lut_path_.utf8();
    if (!mf::LoadLutFromBytes(bytes.ptr(), (size_t)bytes.size(), path_utf8.get_data(),
                              lut_, err, sizeof(err))) {
        UtilityFunctions::push_error(
            String("[MagnetoField] LUT file REJECTED: ") + String(err));
        return false;
    }
    lut_loaded_ = true;
    UtilityFunctions::print(String("[MagnetoField] LUT loaded: ") + lut_path_);
    return true;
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

    if (!lut_path_.is_empty()) {
        load_lut();
    }

    // The physical core body the constraints attach to (ATT-5).
    // Also auto-resolve if MagnetoField was placed as a child of the Core PhysicsBody3D.
    Node* cb = get_node_or_null(core_body_path_);
    PhysicsBody3D* core_body = Object::cast_to<PhysicsBody3D>(cb);
    if (core_body == nullptr) {
        PhysicsBody3D* parent_body = Object::cast_to<PhysicsBody3D>(get_parent());
        if (parent_body != nullptr) {
            core_body_path_ = NodePath("..");
            core_body = parent_body;
        }
    }

    if (core_body != nullptr) {
        core_rid_ = core_body->get_rid();
        RigidBody3D* crb = Object::cast_to<RigidBody3D>(core_body);
        core_base_mass_ = (crb != nullptr) ? (double)crb->get_mass() : 0.0;
        if (crb != nullptr) {
            // Enable contact monitoring on a dynamic core so compound-absorbed shapes
            // report external collision impulses on core_rid_ (ATT-7).
            crb->set_contact_monitor(true);
            if (crb->get_max_contacts_reported() < 16) {
                crb->set_max_contacts_reported(16);
            }
        }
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
    if (core_rid_.is_valid()) {
        TypedArray<RID> exclude;
        exclude.push_back(core_rid_);
        query_params_->set_exclude(exclude);
    }

    // Reserve the mirror once so steady-state ticks never reallocate.
    const size_t cap = 256;
    pos_.reserve(cap); vel_.reserve(cap); mat_.reserve(cap);
    vol_.reserve(cap); rad_.reserve(cap); ids_.reserve(cap);
    objs_.reserve(cap); contacting_.reserve(cap);
    force_.reserve(cap); torque_.reserve(cap);
    suppressed_.reserve(cap); clamped_.reserve(cap); applied_.reserve(cap);
}

void MagnetoField::prune_freed_bodies() {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    bool mass_dirty = false;

    for (size_t idx = 0; idx < compound_order_.size();) {
        const uint64_t key = compound_order_[idx];
        if (ObjectDB::get_instance(key) == nullptr) {
            const int shape_idx = core_own_shapes_ + (int)idx;
            if (core_rid_.is_valid()) {
                const int have = (int)ps->body_get_shape_count(core_rid_);
                if (shape_idx >= 0 && shape_idx < have) {
                    ps->body_remove_shape(core_rid_, shape_idx);
                }
            }
            compound_order_.erase(compound_order_.begin() + (ptrdiff_t)idx);
            absorbed_shapes_.erase(key);
            absorbed_state_.erase(key);
            latch_state_.erase(key);
            latch_dwell_.erase(key);
            mass_dirty = true;
        } else {
            ++idx;
        }
    }

    for (auto it = joints_.begin(); it != joints_.end();) {
        if (ObjectDB::get_instance(it->first) == nullptr) {
            if (it->second.is_valid()) ps->free_rid(it->second);
            latch_state_.erase(it->first);
            latch_dwell_.erase(it->first);
            it = joints_.erase(it);
            mass_dirty = true;
        } else {
            ++it;
        }
    }

    for (auto it = latch_state_.begin(); it != latch_state_.end();) {
        if (ObjectDB::get_instance(it->first) == nullptr) {
            latch_dwell_.erase(it->first);
            it = latch_state_.erase(it);
        } else {
            ++it;
        }
    }

    if (mass_dirty) rebuild_core_mass();
}

// Feed the SoA mirror from the physics broadphase (FS-9: no second broadphase).
// A sphere query around the core is exactly the overlap list the field needs.
void MagnetoField::refresh_mirror() {
    prune_freed_bodies();

    ids_.clear(); objs_.clear();
    pos_.clear(); vel_.clear(); mat_.clear(); vol_.clear(); rad_.clear();
    contacting_.clear(); mass_.clear(); impulse_.clear(); moment_.clear();
    can_latch_.clear(); break_scale_.clear(); anisotropy_.clear();
    standalone_emitters_.clear();

    PhysicsDirectSpaceState3D* space = get_world_3d()->get_direct_space_state();
    if (space == nullptr || query_params_.is_null()) return;

    Transform3D xf;
    xf.origin = get_core_origin();
    query_params_->set_transform(xf);

    const TypedArray<Dictionary> hits = space->intersect_shape(query_params_, 256);
    for (int i = 0; i < hits.size(); ++i) {
        const Dictionary d = hits[i];
        const uint64_t key = (uint64_t)(int64_t)d.get("collider_id", 0);
        if (key == 0) continue;
        // Deduplicate multi-shape colliders and skip already-absorbed bodies.
        if (std::find(objs_.begin(), objs_.end(), key) != objs_.end()) continue;
        if (absorbed_state_.find(key) != absorbed_state_.end()) continue;

        Object* obj = ObjectDB::get_instance(key);
        PhysicsBody3D* pb = Object::cast_to<PhysicsBody3D>(obj);
        if (pb == nullptr || pb->get_rid() == core_rid_) continue;

        // If the body carries a MagnetoBody child node and has not yet synced its
        // metadata, sync it now so any scene tree ordering works cleanly.
        if (!pb->has_meta("magneto_material") && !pb->has_meta("magneto_emitter")) {
            for (int c = 0; c < pb->get_child_count(); ++c) {
                MagnetoBody* mb = Object::cast_to<MagnetoBody>(pb->get_child(c));
                if (mb != nullptr) {
                    mb->sync_to_body(pb);
                    break;
                }
            }
        }

        // v0.2: StaticBody3D / AnimatableBody3D or explicitly flagged standalone
        // emitters emit field in the level without needing to latch to the Core.
        if (pb->has_meta("magneto_emitter") &&
            (bool)pb->get_meta("magneto_emitter_standalone", false)) {
            if (std::find(standalone_emitters_.begin(), standalone_emitters_.end(),
                          key) == standalone_emitters_.end()) {
                standalone_emitters_.push_back(key);
            }
        }

        RigidBody3D* rb = Object::cast_to<RigidBody3D>(pb);
        if (rb == nullptr) continue;

        // Default untagged RigidBody3Ds to Inert (MAT-8) so non-magnetic props,
        // players, and debris in an existing scene are never unexpectedly pulled.
        int m = (int)mf::Material::Inert;
        if (rb->has_meta("magneto_material")) {
            m = (int)rb->get_meta("magneto_material");
        }
        if ((mf::Material)m == mf::Material::Inert) continue;  // MAT-8 early-out

        // Auto-enable contact_monitor on magnetic RigidBody3Ds when latching is active
        // so users never hit the silent Jolt contact_count()==0 trap.
        if (latching_enabled_) {
            if (!rb->is_contact_monitor_enabled()) {
                rb->set_contact_monitor(true);
            }
            if (rb->get_max_contacts_reported() < 8) {
                rb->set_max_contacts_reported(8);
            }
        }

        double volume = 0.027, radius = params_.r_obj_ref;
        if (rb->has_meta("magneto_volume")) volume = (double)rb->get_meta("magneto_volume");
        if (rb->has_meta("magneto_radius")) radius = (double)rb->get_meta("magneto_radius");

        ids_.push_back(rb->get_rid());
        objs_.push_back(key);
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
        // v0.3 (E-5): for elongated Ferromagnetic bodies with anisotropy > 0, we also
        // store the rotated unit easy axis in moment_ so MagnetoStep can apply
        // bi-directional shape-anisotropy alignment torque.
        double aniso = 0.0;
        if (rb->has_meta("magneto_anisotropy")) {
            aniso = std::clamp((double)rb->get_meta("magneto_anisotropy"), 0.0, 1.0);
        }
        anisotropy_.push_back(aniso);

        bool can_l = ((mf::Material)m == mf::Material::Ferro ||
                      (mf::Material)m == mf::Material::PermanentMagnet);
        if (rb->has_meta("magneto_can_latch")) {
            can_l = (bool)rb->get_meta("magneto_can_latch");
        }
        can_latch_.push_back(can_l ? 1 : 0);

        double bscale = 1.0;
        if (rb->has_meta("magneto_break_scale")) {
            bscale = std::fmax(0.01, (double)rb->get_meta("magneto_break_scale"));
        }
        break_scale_.push_back(bscale);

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
        } else if ((mf::Material)m == mf::Material::Ferro && aniso > 0.0) {
            Vector3 local(0, 1, 0);
            if (rb->has_meta("magneto_moment_axis"))
                local = (Vector3)rb->get_meta("magneto_moment_axis");
            const Vector3 w =
                rb->get_global_transform().basis.xform(local.normalized());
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
    PhysicsDirectBodyState3D* core_st =
        (core_rid_.is_valid() && !compound_order_.empty())
            ? PhysicsServer3D::get_singleton()->body_get_direct_state(core_rid_)
            : nullptr;

    for (auto& kv : absorbed_state_) {
        RigidBody3D* rb =
            Object::cast_to<RigidBody3D>(ObjectDB::get_instance(kv.first));
        if (rb == nullptr) continue;
        kv.second.pos = to_mf(rb->get_global_position());
        ids_.push_back(rb->get_rid());
        objs_.push_back(kv.first);
        pos_.push_back(kv.second.pos);
        vel_.push_back(mf::Vec3{});
        mat_.push_back(kv.second.mat);
        vol_.push_back(kv.second.vol);
        rad_.push_back(kv.second.rad);
        contacting_.push_back(1);        // rigidly attached: permanently in contact
        mass_.push_back(kv.second.mass);
        can_latch_.push_back(1);
        break_scale_.push_back(kv.second.break_scale);
        anisotropy_.push_back(0.0);

        // Attribute external/inert/static contact impulses on the compound shape back
        // to the absorbed body that owns that shape (ATT-7).
        double imp = 0.0;
        if (core_st != nullptr) {
            auto it_ord = std::find(compound_order_.begin(), compound_order_.end(), kv.first);
            if (it_ord != compound_order_.end()) {
                const int target_shape =
                    core_own_shapes_ + (int)(it_ord - compound_order_.begin());
                const int nc = core_st->get_contact_count();
                for (int c = 0; c < nc; ++c) {
                    if (core_st->get_contact_local_shape(c) != target_shape) continue;
                    Object* col_obj =
                        ObjectDB::get_instance((uint64_t)core_st->get_contact_collider_id(c));
                    RigidBody3D* col_rb = Object::cast_to<RigidBody3D>(col_obj);
                    const bool is_magnetic_peer =
                        (col_rb != nullptr && col_rb->has_meta("magneto_material") &&
                         (int)col_rb->get_meta("magneto_material") != (int)mf::Material::Inert);
                    const Vector3 n = core_st->get_contact_local_normal(c);
                    const bool is_floor_support = (col_rb == nullptr && std::fabs(n.y) > 0.75f);
                    if (!is_magnetic_peer && !is_floor_support) {
                        imp += (double)core_st->get_contact_impulse(c).length();
                    }
                }
            }
        }
        impulse_.push_back(imp);

        mf::Vec3 wm{};
        if (kv.second.mat == mf::Material::PermanentMagnet) {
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

// ATT-5, CONSTRAINT path. A 6DOF joint with linear and angular limits enabled and
// left at their zero defaults is a fixed constraint. Kept as the reference and for
// anything that must break individually — but it does NOT scale (I-24).
void MagnetoField::attach_constraint(size_t i, uint64_t key, RigidBody3D* rb) {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    if (joints_.find(key) != joints_.end() || !core_rid_.is_valid()) return;
    const Transform3D core_xf = get_core_transform();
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
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    if (!core_rid_.is_valid()) return;
    if (absorbed_shapes_.find(key) != absorbed_shapes_.end()) return;

    CollisionShape3D* cs = nullptr;
    for (int k = 0; k < rb->get_child_count(); ++k) {
        cs = Object::cast_to<CollisionShape3D>(rb->get_child(k));
        if (cs != nullptr) break;
    }
    if (cs == nullptr || cs->get_shape().is_null()) return;

    const Transform3D core_xf = get_core_transform();
    const Transform3D local = core_xf.affine_inverse() * rb->get_global_transform() *
                              cs->get_transform();

    Ref<Shape3D> shape = cs->get_shape();
    ps->body_add_shape(core_rid_, shape->get_rid(), local);
    absorbed_shapes_[key] = shape;      // keep the RID alive
    compound_order_.push_back(key);     // shape index == position here
    // Retain enough state to keep feeding this body to the state machine after it
    // leaves the broadphase, so ATT-7 break detection still applies to it (I-27).
    Absorbed a;
    a.pos = to_mf(rb->get_global_position());
    a.mat = (i < mat_.size()) ? mat_[i] : mf::Material::Ferro;
    a.vol = (i < vol_.size()) ? vol_[i] : 0.027;
    a.rad = (i < rad_.size()) ? rad_[i] : params_.r_obj_ref;
    a.mass = (double)rb->get_mass();
    a.break_scale = (i < break_scale_.size()) ? break_scale_[i] : 1.0;
    a.local_xf = core_xf.affine_inverse() * rb->get_global_transform();
    absorbed_state_[key] = a;

    // Take the source body out of the simulation. Disable through the NODE, not
    // body_clear_shapes on the server: clearing behind the node's back desyncs its
    // shape indices from the server's, and Godot later calls body_remove_shape on an
    // already-empty body (activity_log I-29).
    // Keep the node visible so its MeshInstance3D children continue to render as part
    // of the visual clump while carry_absorbed_bodies() updates its transform.
    cs->set_disabled(true);
    rb->set_linear_velocity(Vector3());
    rb->set_angular_velocity(Vector3());
    rb->set_freeze_enabled(true);
}

// ATT-7 break, COMPOUND path. Removing a shape shifts every later index down by one,
// so compound_order_ is kept as the mirror of the core's shape list.
void MagnetoField::detach_compound(uint64_t key) {
    PhysicsServer3D* ps = PhysicsServer3D::get_singleton();
    auto it = std::find(compound_order_.begin(), compound_order_.end(), key);
    if (it == compound_order_.end()) return;
    // Offset past the core's own shapes — index 0 is the core's collider, not ours.
    const int idx = core_own_shapes_ + (int)(it - compound_order_.begin());

    Node* cn = get_node_or_null(core_body_path_);
    const Transform3D core_xf = get_core_transform();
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
        // v0.3 (E-4 / R-2): optional Center-of-Mass trim assist damps off-axis CoM
        // drift while preserving compound mass and shape inertia.
        if (com_trim_assist_ > 0.0 && (!absorbed_state_.empty() || !joints_.empty())) {
            const Vector3 raw_com = get_assembly_com_local();
            crb->set_center_of_mass_mode(RigidBody3D::CENTER_OF_MASS_MODE_CUSTOM);
            crb->set_center_of_mass(raw_com * (real_t)(1.0 - com_trim_assist_));
        } else {
            crb->set_center_of_mass_mode(RigidBody3D::CENTER_OF_MASS_MODE_AUTO);
        }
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
    for (auto& kv : absorbed_state_) {
        RigidBody3D* rb =
            Object::cast_to<RigidBody3D>(ObjectDB::get_instance(kv.first));
        if (rb != nullptr) {
            const Transform3D xf = core_xf * kv.second.local_xf;
            rb->set_global_transform(xf);
            kv.second.pos = to_mf(xf.origin);
        }
    }
}

// PR-9: a latched module tagged as an emitter contributes its own field source.
// Built in stable latch order so the same clump always yields the same active set
// (FS-15); the cap and the culling are the solver's job, not ours.
void MagnetoField::rebuild_emitters() {
    emitters_.clear();
    emitter_keys_.clear();
    auto push_emitter_for_key = [&](uint64_t key, double dial_scale) {
        Node3D* n3d = Object::cast_to<Node3D>(ObjectDB::get_instance(key));
        if (n3d == nullptr || !n3d->has_meta("magneto_emitter")) return;
        const double strength = (double)n3d->get_meta("magneto_emitter");
        if (strength == 0.0) return;
        Vector3 axis(0, 1, 0);
        if (n3d->has_meta("magneto_emitter_axis"))
            axis = (Vector3)n3d->get_meta("magneto_emitter_axis");
        const Vector3 w = n3d->get_global_transform().basis.xform(axis.normalized());
        mf::Emitter e;
        const Vector3 pp = n3d->get_global_position();
        e.position = mf::Vec3{pp.x, pp.y, pp.z};
        e.axis = mf::Vec3{w.x, w.y, w.z};
        e.moment = strength * dial_scale;
        emitters_.push_back(e);
        emitter_keys_.push_back(key);
    };

    // 1. Standalone environmental emitters (StaticBody3D / AnimatableBody3D / flagged
    //    bodies) emit at their authored strength regardless of the player Core dial.
    for (uint64_t key : standalone_emitters_) {
        push_emitter_for_key(key, 1.0);
    }

    // 2. Latched module emitters scale with the player Core dial (PR-9).
    if (attach_mode_ == ATTACH_COMPOUND) {
        for (uint64_t key : compound_order_) {
            push_emitter_for_key(key, enabled_ ? (double)strength_ : 0.0);
        }
    } else {
        for (size_t i = 0; i < objs_.size(); ++i) {
            const uint64_t key = objs_[i];
            auto it = latch_state_.find(key);
            if (it != latch_state_.end() && it->second == mf::Latch::Latched) {
                push_emitter_for_key(key, enabled_ ? (double)strength_ : 0.0);
            }
        }
    }

    // Prune culled_notified_ entries that are no longer in the culled tail.
    const size_t cap = (params_.emitter_max < 0) ? 0 : (size_t)params_.emitter_max;
    for (auto it = culled_notified_.begin(); it != culled_notified_.end();) {
        bool still_culled = false;
        for (size_t idx = cap; idx < emitter_keys_.size(); ++idx) {
            if (emitter_keys_[idx] == *it) {
                still_culled = true;
                break;
            }
        }
        if (!still_culled) it = culled_notified_.erase(it);
        else ++it;
    }
    for (size_t idx = cap; idx < emitter_keys_.size(); ++idx) {
        const uint64_t key = emitter_keys_[idx];
        if (std::find(culled_notified_.begin(), culled_notified_.end(), key) ==
            culled_notified_.end()) {
            culled_notified_.push_back(key);
            Node3D* n3d = Object::cast_to<Node3D>(ObjectDB::get_instance(key));
            if (n3d != nullptr) {
                emit_signal("emitter_budget_culled", n3d);
            }
        }
    }
}

void MagnetoField::execute_latching() {
    bool set_changed = false;
    const Transform3D core_xf = get_core_transform();
    RigidBody3D* core_rb =
        Object::cast_to<RigidBody3D>(get_node_or_null(core_body_path_));
    const Vector3 core_vel =
        (core_rb != nullptr) ? core_rb->get_linear_velocity() : Vector3();

    for (size_t i = 0; i < ids_.size(); ++i) {
        const uint64_t key = objs_[i];
        if (latch_ev_[i]) {
            RigidBody3D* rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(key));
            if (rb != nullptr) {
                const double impact_speed =
                    (double)(to_gd(vel_[i]) - core_vel).length();
                // ATT-6: recentre before freezing the pose, in either mode (I-19).
                const Vector3 centre = core_xf.origin;
                Vector3 d = rb->get_global_position() - centre;
                const real_t dist = d.length();
                const real_t min_sep = (real_t)(params_.r_core + rad_[i]);
                if (dist > 0.0001f && dist < min_sep) {
                    rb->set_global_position(centre + d.normalized() * min_sep);
                    rb->set_linear_velocity(Vector3());
                    rb->set_angular_velocity(Vector3());
                }
                if (attach_mode_ == ATTACH_COMPOUND) attach_compound(i, key, rb);
                else                                 attach_constraint(i, key, rb);
                ++latch_events_;
                set_changed = true;
                emit_signal("body_latched", rb, impact_speed);
            }
        }
        if (break_ev_[i]) {
            RigidBody3D* rb = Object::cast_to<RigidBody3D>(ObjectDB::get_instance(key));
            const double brk_imp = (i < impulse_.size()) ? impulse_[i] : 0.0;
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
            if (rb != nullptr) {
                emit_signal("body_broken", rb, brk_imp);
            }
        }
    }
    if (set_changed) rebuild_core_mass();   // ATT-4
}

void MagnetoField::update_debug_draw(const mf::Core& core) {
    if (!debug_draw_enabled_) return;

    if (debug_mesh_instance_ == nullptr) {
        debug_mesh_.instantiate();
        debug_mat_.instantiate();
        debug_mat_->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
        debug_mat_->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
        debug_mesh_instance_ = memnew(MeshInstance3D);
        debug_mesh_instance_->set_name("MagnetoDebugOverlay");
        debug_mesh_instance_->set_as_top_level(true);
        debug_mesh_instance_->set_mesh(debug_mesh_);
        debug_mesh_instance_->set_material_override(debug_mat_);
        add_child(debug_mesh_instance_);
    }

    debug_mesh_->clear_surfaces();
    debug_mesh_->surface_begin(Mesh::PRIMITIVE_LINES);

    const Vector3 centre = to_gd(core.position);
    const Vector3 axis = to_gd(core.axis).normalized();
    const double mod_m = mf::ModulatedMoment(core, params_);
    const real_t dial = (params_.moment_max > 0.0)
                            ? (real_t)(mod_m / params_.moment_max)
                            : 0.0f;

    // 1. Core axis & polarity arrow (cyan for +polarity, red-magenta for -polarity).
    const Color pol_col = (mod_m >= 0.0) ? Color(0.1f, 0.95f, 1.0f)
                                         : Color(1.0f, 0.25f, 0.55f);
    const Vector3 tip = centre + axis * (real_t)(params_.r_core + 0.9 * std::fabs((double)dial));
    debug_mesh_->surface_set_color(pol_col);
    debug_mesh_->surface_add_vertex(centre - axis * (real_t)params_.r_core);
    debug_mesh_->surface_set_color(pol_col);
    debug_mesh_->surface_add_vertex(tip);

    // 2. Radius rings: R_latch (green), R_phys (yellow), R_near (orange), R_field (blue).
    draw_ring(debug_mesh_.ptr(), centre, (real_t)params_.R_latch,
              Color(0.2f, 0.95f, 0.35f), 0);
    draw_ring(debug_mesh_.ptr(), centre, (real_t)params_.R_phys,
              Color(0.95f, 0.85f, 0.2f), 0);
    draw_ring(debug_mesh_.ptr(), centre, (real_t)params_.R_near,
              Color(0.95f, 0.55f, 0.15f), 0);
    draw_ring(debug_mesh_.ptr(), centre, (real_t)params_.R_field,
              Color(0.25f, 0.6f, 1.0f), 0);
    draw_ring(debug_mesh_.ptr(), centre, (real_t)params_.R_field,
              Color(0.25f, 0.6f, 1.0f, 0.5f), 1);

    // 3. Per-body force, torque, clamp indicator, and latch-state marker.
    const real_t force_scale = (params_.F_max > 0.0) ? (real_t)(1.2 / params_.F_max) : 0.02f;
    const real_t torque_scale =
        (params_.tau_max > 0.0) ? (real_t)(0.8 / params_.tau_max) : 0.05f;
    for (size_t i = 0; i < pos_.size(); ++i) {
        const Vector3 bp = to_gd(pos_[i]);
        const Vector3 fv = to_gd(force_[i]);
        const Vector3 tv = to_gd(torque_[i]);

        if (fv.length_squared() > 1e-6f) {
            const Color fcol = (i < clamped_.size() && clamped_[i])
                                   ? Color(1.0f, 0.15f, 0.15f)
                                   : Color(1.0f, 0.9f, 0.2f);
            debug_mesh_->surface_set_color(fcol);
            debug_mesh_->surface_add_vertex(bp);
            debug_mesh_->surface_set_color(fcol);
            debug_mesh_->surface_add_vertex(bp + fv * force_scale);
        }
        if (tv.length_squared() > 1e-6f) {
            const Color tcol(0.8f, 0.35f, 1.0f);
            debug_mesh_->surface_set_color(tcol);
            debug_mesh_->surface_add_vertex(bp);
            debug_mesh_->surface_set_color(tcol);
            debug_mesh_->surface_add_vertex(bp + tv * torque_scale);
        }

        Color scol(0.6f, 0.6f, 0.6f);
        if (i < st_.size()) {
            switch (st_[i]) {
                case mf::Latch::Free:       scol = Color(0.55f, 0.55f, 0.55f); break;
                case mf::Latch::Captured:   scol = Color(0.95f, 0.85f, 0.2f);  break;
                case mf::Latch::Contacting: scol = Color(1.0f, 0.55f, 0.15f);  break;
                case mf::Latch::Latched:    scol = Color(0.15f, 1.0f, 0.35f);  break;
                case mf::Latch::Released:   scol = Color(0.2f, 0.9f, 1.0f);    break;
            }
        }
        draw_marker(debug_mesh_.ptr(), bp, 0.12f, scol);
    }

    // 4. Module emitters: active (gold arrow) vs culled (dim red marker, FS-14).
    for (size_t e = 0; e < emitters_.size(); ++e) {
        const Vector3 ep = to_gd(emitters_[e].position);
        const Vector3 ea = to_gd(emitters_[e].axis).normalized();
        if ((int)e < emitters_active_) {
            const Color acol(1.0f, 0.8f, 0.1f);
            debug_mesh_->surface_set_color(acol);
            debug_mesh_->surface_add_vertex(ep);
            debug_mesh_->surface_set_color(acol);
            debug_mesh_->surface_add_vertex(ep + ea * 0.45f);
        } else {
            draw_marker(debug_mesh_.ptr(), ep, 0.18f, Color(0.85f, 0.2f, 0.2f));
        }
    }

    debug_mesh_->surface_end();
}

void MagnetoField::_physics_process(double delta) {
    if (Engine::get_singleton()->is_editor_hint()) return;

    refresh_mirror();

    const Transform3D core_xf = get_core_transform();
    mf::Core core;
    core.position = to_mf(core_xf.origin);
    const Vector3 axis = core_xf.basis.get_column(1).normalized();
    core.axis = to_mf(axis);
    core.moment = enabled_ ? (params_.moment_max * strength_ * (double)polarity_) : 0.0;
    // FS-16: the host owns the clock; the solver stays pure.
    mode_time_ += delta;
    core.mode = mode_;
    core.time_s = mode_time_;
    core.ac_freq_hz = ac_freq_;
    core.lut = lut_loaded_ ? &lut_ : nullptr;

    if (ids_.empty()) {
        last_eval_usec_ = 0.0;
        last_apply_usec_ = 0.0;
        if (debug_draw_enabled_) update_debug_draw(core);
        return;
    }

    mf::Bodies b;
    b.position    = pos_.data();
    b.velocity    = vel_.data();
    b.material    = mat_.data();
    b.volume      = vol_.data();
    b.radius      = rad_.data();
    b.contacting  = contacting_.data();
    b.mass        = mass_.data();
    b.moment      = moment_.data();
    b.can_latch   = can_latch_.data();
    b.break_scale = break_scale_.data();
    b.anisotropy  = anisotropy_.data();
    b.count       = ids_.size();

    mf::Out o;
    o.force = force_.data();
    o.torque = torque_.data();
    o.suppressed = reinterpret_cast<bool*>(suppressed_.data());
    o.clamped = reinterpret_cast<bool*>(clamped_.data());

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
    mf::Params step_params = params_;
    if (!pairwise_enabled_) step_params.pairwise_gain = 0.0;
    mf::MagnetoStep(delta, core, step_params, b, o,
                    latching_enabled_ ? &L : nullptr, &E);
    emitters_active_ = o.emitters_active;
    emitters_culled_ = o.emitters_culled;
    pairwise_active_ = o.pairwise_active;
    pairwise_culled_ = o.pairwise_culled;

    if (latching_enabled_) {
        for (size_t i = 0; i < ids_.size(); ++i) {
            if (st_[i] == mf::Latch::Free && dwell_[i] == 0) {
                latch_state_.erase(objs_[i]);
                latch_dwell_.erase(objs_[i]);
            } else {
                latch_state_[objs_[i]] = st_[i];
                latch_dwell_[objs_[i]] = dwell_[i];
            }
        }
        // Prune unlatched entries that have left R_field (not in this tick's mirror).
        for (auto it = latch_state_.begin(); it != latch_state_.end();) {
            if (it->second != mf::Latch::Latched &&
                std::find(objs_.begin(), objs_.end(), it->first) == objs_.end()) {
                latch_dwell_.erase(it->first);
                it = latch_state_.erase(it);
            } else {
                ++it;
            }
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

    if (debug_draw_enabled_) {
        update_debug_draw(core);
    }
}
