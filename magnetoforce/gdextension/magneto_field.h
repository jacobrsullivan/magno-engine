// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// MagnetoField — the Godot-facing GDExtension node (0c.1).
//
// Owns the SoA mirror, feeds it from the Jolt broadphase, calls the pure
// MagnetoStep(), then applies the results. Architecture: docs/architecture.md §4.
//
// The split this class exists to demonstrate:
//   EVALUATION  — pure, contiguous, no Godot types. Lives in magnetoforce.cpp.
//   APPLICATION — a flat loop of server-level writes. Lives here.
// The two are separable, so the application path is swappable (D-1).
#ifndef MAGNETO_FIELD_H
#define MAGNETO_FIELD_H

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/immediate_mesh.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/physics_direct_space_state3d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters3d.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/classes/sphere_shape3d.hpp>
#include <godot_cpp/classes/standard_material3d.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <unordered_map>
#include <vector>

#include "magnetoforce/magnetoforce.h"

namespace godot {

class RigidBody3D;

class MagnetoField : public Node3D {
    GDCLASS(MagnetoField, Node3D)

public:
    // D-1: the two application paths. SERVER_DIRECT is the recommended one; the
    // NODE_CALLBACK path is kept as a reference implementation to A/B against
    // (0c.2). The pure-function boundary is what makes this swap cheap.
    enum ApplyPath {
        SERVER_DIRECT = 0,
        NODE_CALLBACK = 1,
    };

    // ATT-Q1, answered on measured cost. Fixed constraints do not scale: 40 bodies
    // joined to the core form one solver island at 12.55 ms p95 against a 5 ms budget.
    // COMPOUND absorbs the latched body's shape into the core body instead, so the
    // island collapses to a single body. See activity_log I-24, I-26.
    enum AttachMode {
        ATTACH_CONSTRAINT = 0,
        ATTACH_COMPOUND   = 1,
    };

    MagnetoField();
    ~MagnetoField();

    void _ready() override;
    void _exit_tree() override;
    void _physics_process(double delta) override;

    // --- player controls (PR-2) ---
    void set_strength(double v);
    double get_strength() const;
    void set_polarity(int v);
    int get_polarity() const;
    void set_field_enabled(bool v);
    bool get_field_enabled() const;

    void set_apply_path(int v);
    int get_apply_path() const;

    void set_params_path(const String& p);
    String get_params_path() const;
    // False when the sheet could not be read or parsed. _ready() then runs on compiled
    // struct defaults, so a measurement harness must treat the run as invalid rather
    // than record its numbers (activity_log I-65).
    bool   get_params_loaded() const { return params_loaded_; }

    // PR-14 / TWIN-3: optional baked near-field LUT path. Empty uses the analytic
    // two-pole model everywhere.
    void set_lut_path(const String& p);
    String get_lut_path() const { return lut_path_; }
    bool get_lut_loaded() const { return lut_loaded_; }

    void set_core_body(const NodePath& p);
    NodePath get_core_body() const;
    void set_latching_enabled(bool v);
    bool get_latching_enabled() const;
    void set_attach_mode(int v);
    int get_attach_mode() const;
    int get_compound_shape_count() const { return (int)compound_order_.size(); }
    int get_core_shape_count() const;
    void set_mode(int m);
    int get_mode() const { return (int)mode_; }
    void set_ac_freq(double hz);
    double get_ac_freq() const { return ac_freq_; }
    void trigger_pulse();                 // FS-16: the "throw" verb
    double get_modulated_moment() const;  // what the player is actually emitting
    int get_emitters_active() const { return emitters_active_; }
    int get_emitters_culled() const { return emitters_culled_; }

    // --- v0.2 pairwise body-to-body magnetism ---
    void set_pairwise_enabled(bool v);
    bool get_pairwise_enabled() const { return pairwise_enabled_; }
    int get_pairwise_active() const { return pairwise_active_; }
    int get_pairwise_culled() const { return pairwise_culled_; }

    // --- v0.3 center-of-mass telemetry & trim assist (R-2 / ATT-6) ---
    void set_com_trim_assist(double v);
    double get_com_trim_assist() const { return com_trim_assist_; }
    double get_assembly_mass() const;
    Vector3 get_assembly_com_local() const;

    // --- 3D debug overlay (PR-12, AUTH-5, AUTH-7) ---
    void set_debug_draw_enabled(bool v);
    bool get_debug_draw_enabled() const { return debug_draw_enabled_; }

    // --- parameter access & runtime fitting ---
    void set_r_core(double v);
    double get_r_core() const { return params_.r_core; }
    double get_r_latch() const { return params_.R_latch; }
    double get_r_phys() const { return params_.R_phys; }
    double get_r_near() const { return params_.R_near; }
    double get_r_field() const { return params_.R_field; }
    double get_f_max() const { return params_.F_max; }
    double get_tau_max() const { return params_.tau_max; }
    void fit_parameters();

    // --- introspection, for tests and the debug overlay ---
    int get_body_count() const { return (int)ids_.size(); }
    int get_suppressed_count() const;
    int get_latched_count() const;
    int get_latch_events() const { return latch_events_; }
    int get_break_events() const { return break_events_; }
    double get_latched_mass() const;
    int get_clamped_count() const;
    double get_last_eval_usec() const { return last_eval_usec_; }
    double get_last_apply_usec() const { return last_apply_usec_; }
    // 0c.1's assert: the force actually handed to the solver for body i.
    Vector3 get_applied_force(int i) const;
    Vector3 get_step_force(int i) const;
    Vector3 get_step_torque(int i) const;
    Vector3 get_body_position(int i) const;
    int get_body_latch_state(int i) const;
    int get_body_material(int i) const;
    bool get_body_clamped(int i) const;
    double get_total_force_magnitude() const;
    Vector3 sample_field_at(const Vector3& world_pos) const;

protected:
    static void _bind_methods();

private:
    Transform3D get_core_transform() const;
    Vector3 get_core_origin() const;
    bool load_lut();
    void prune_freed_bodies();
    void refresh_mirror();
    void apply_server_direct();
    void apply_node_callback();
    void execute_latching();
    void free_all_joints();
    void attach_constraint(size_t i, uint64_t key, RigidBody3D* rb);
    void attach_compound(size_t i, uint64_t key, RigidBody3D* rb);
    void detach_compound(uint64_t key);
    void rebuild_core_mass();
    void carry_absorbed_bodies();
    void rebuild_emitters();
    void update_debug_draw(const mf::Core& core);

    // --- SoA mirror. Allocated once, reused every tick (FS-12). ---
    std::vector<mf::Vec3>     pos_;
    std::vector<mf::Vec3>     vel_;
    std::vector<mf::Material> mat_;
    std::vector<double>       vol_;
    std::vector<double>       rad_;
    std::vector<mf::Vec3>     force_;
    std::vector<mf::Vec3>     torque_;
    std::vector<uint8_t>      suppressed_;
    std::vector<uint8_t>      clamped_;
    std::vector<uint8_t>      contacting_;
    std::vector<RID>          ids_;
    std::vector<uint64_t>     objs_;
    std::vector<Vector3>      applied_;
    std::vector<double>       mass_;
    std::vector<double>       impulse_;
    std::vector<mf::Vec3>     moment_;   // world-space, permanent magnets (MAT-6) or anisotropic axis (E-5)
    std::vector<uint8_t>      can_latch_;
    std::vector<double>       break_scale_;
    std::vector<double>       anisotropy_;
    // PR-9: latched modules that contribute field. Rebuilt each tick from the latched
    // set, in stable order (FS-15). The core applies the cap; overflow is reported.
    std::vector<mf::Emitter>  emitters_;
    std::vector<uint64_t>     emitter_keys_;
    std::vector<uint64_t>     culled_notified_;
    std::vector<uint64_t>     standalone_emitters_;
    mf::Mode mode_ = mf::Mode::DC;
    double mode_time_ = 0.0;
    double ac_freq_ = 4.0;
    int emitters_active_ = 0;
    int emitters_culled_ = 0;
    bool pairwise_enabled_ = true;
    int pairwise_active_ = 0;
    int pairwise_culled_ = 0;
    double com_trim_assist_ = 0.0;
    double core_base_mass_ = 0.0;        // ATT-4: mass before anything latched
    // The core owns collision shapes of its own (its sphere). Absorbed shapes are
    // appended AFTER them, so a compound index must be offset or removal deletes the
    // core's own collider (activity_log I-30).
    int core_own_shapes_ = 0;

    // Attachment state, keyed by body instance id so it survives the mirror being
    // rebuilt every tick from the broadphase.
    std::unordered_map<uint64_t, mf::Latch> latch_state_;
    std::unordered_map<uint64_t, int>       latch_dwell_;
    std::unordered_map<uint64_t, RID>       joints_;
    // COMPOUND bookkeeping. compound_order_ mirrors the core body's shape list, so a
    // body's shape index is its position here; removing keeps the two in step.
    std::vector<uint64_t>                  compound_order_;
    std::unordered_map<uint64_t, Ref<Shape3D>> absorbed_shapes_;
    // An absorbed body leaves the broadphase, so the field would stop seeing it and
    // could never break it (PR-7, ATT-7). Keep enough state to re-inject it into the
    // mirror each tick. See activity_log I-27.
    struct Absorbed {
        mf::Vec3 pos; mf::Material mat; double vol; double rad; double mass;
        double break_scale = 1.0;
        // Pose relative to the core at absorption. The source node is frozen, so it
        // must be carried along explicitly or the debris stays behind when the core
        // moves — and is then released with no momentum (activity_log I-31).
        Transform3D local_xf;
    };
    std::unordered_map<uint64_t, Absorbed> absorbed_state_;
    int attach_mode_ = ATTACH_COMPOUND;
    std::vector<mf::Latch>    st_;
    std::vector<int>          dwell_;
    std::vector<unsigned char> latch_ev_;
    std::vector<unsigned char> break_ev_;
    int latch_events_ = 0;
    int break_events_ = 0;
    bool latching_enabled_ = true;
    NodePath core_body_path_ = NodePath("../Core");
    RID core_rid_;

    // Query objects are built ONCE in _ready(), not per tick. Instantiating Refs
    // inside _physics_process both violated FS-12 (no allocation in the hot loop)
    // and crashed Godot at shutdown — see activity_log I-16.
    Ref<SphereShape3D> query_shape_;
    Ref<PhysicsShapeQueryParameters3D> query_params_;

    mf::Params params_;
    // In-project path, so the sheet is exported into the .pck and reachable on device.
    // The old value was "res://../magnetoforce/params/default.params", which escapes
    // the project root - nothing above res:// can be exported, so on iOS it resolved to
    // a file that was not there (activity_log I-65). SConstruct copies the canonical
    // sheet from magnetoforce/params/ into the addon as a build output, so there is
    // still exactly one source of truth.
    String     params_path_ = "res://addons/magnetoforce/default.params";
    bool       params_loaded_ = false;

    String     lut_path_ = "";
    mf::Lut    lut_;
    bool       lut_loaded_ = false;

    bool       debug_draw_enabled_ = false;
    MeshInstance3D* debug_mesh_instance_ = nullptr;
    Ref<ImmediateMesh> debug_mesh_;
    Ref<StandardMaterial3D> debug_mat_;

    double strength_ = 1.0;   // 0..1 player dial
    int    polarity_ = 1;     // +1 / -1
    bool   enabled_  = true;
    int    apply_path_ = SERVER_DIRECT;

    double last_eval_usec_ = 0.0;
    double last_apply_usec_ = 0.0;
};

}  // namespace godot

VARIANT_ENUM_CAST(godot::MagnetoField::ApplyPath);
VARIANT_ENUM_CAST(godot::MagnetoField::AttachMode);

#endif  // MAGNETO_FIELD_H
