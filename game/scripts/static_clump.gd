# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node3D
## 0a.3 — STATIC CLUMP (Phase 0 exit criterion 2).
##
## A hand-authored 32-body compound plus 40 free cubes must hold 60 FPS on the pinned
## device. This needs NO latch system and NO field code — that is the entire point
## (implementation-plan.md D-4a). It measures the solver cost that the original budget
## never modelled (risks.md R-5).
##
## Kept permanently as the performance regression fixture (PERF-12).
##
## STATUS: written, NEVER RUN. No Godot install and no device (activity_log I-1).

@export var compound_bodies: int = 32
@export var free_cubes: int = 40
@export var cube_size: float = 0.3
@export var measure_after_seconds: float = 20.0  ## PERF-3 thermal soak

var _phys_times: PackedFloat32Array = PackedFloat32Array()
var _frame_times: PackedFloat32Array = PackedFloat32Array()
var _elapsed: float = 0.0
var _reported: bool = false


## Set true by this scene's own report, and read by the device-suite runner. A scene
## that never sets it was cut short by its wall-clock budget, and MUST NOT be read as
## a pass (activity_log I-61).
var suite_done: bool = false


func _ready() -> void:
	_build_compound()
	_build_free_cubes()
	print("[0a.3] static clump: %d-body compound + %d free cubes" % [
		compound_bodies, free_cubes])
	print("[0a.3] engine=%s  physics_engine=%s" % [
		Engine.get_version_info().string,
		ProjectSettings.get_setting("physics/3d/physics_engine")])
	print("[0a.3] measuring p95 after %.0f s thermal soak (PERF-3, PERF-4)" %
		measure_after_seconds)


## One rigid body carrying N box shapes — the cheap end of the compound-vs-constraints
## question (ATT-Q1). Phase 1 settles that on measured cost, not preference.
func _build_compound() -> void:
	var body := RigidBody3D.new()
	body.mass = compound_bodies * 2.0
	body.position = Vector3(0.0, 5.0, 0.0)
	# In the real game the field applies force every tick, so nothing ever sleeps.
	# A sleeping scene measures nothing — the first run of this probe reported
	# 0.638 ms p95 with ZERO active objects (activity_log I-11).
	body.can_sleep = false
	body.continuous_cd = true
	var per_side := int(ceil(pow(compound_bodies, 1.0 / 3.0)))
	var placed := 0
	for x in per_side:
		for y in per_side:
			for z in per_side:
				if placed >= compound_bodies:
					break
				var shape := CollisionShape3D.new()
				var box := BoxShape3D.new()
				box.size = Vector3.ONE * cube_size
				shape.shape = box
				shape.position = Vector3(x, y, z) * cube_size
				body.add_child(shape)
				placed += 1
	add_child(body)


func _build_free_cubes() -> void:
	for i in free_cubes:
		var body := RigidBody3D.new()
		body.mass = 2.0
		body.can_sleep = false
		body.continuous_cd = true
		var shape := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = Vector3.ONE * cube_size
		shape.shape = box
		body.add_child(shape)
		body.position = Vector3(
			randf_range(-3.0, 3.0), randf_range(6.0, 12.0), randf_range(-3.0, 3.0))
		add_child(body)


func _process(delta: float) -> void:
	_elapsed += delta
	if _elapsed < measure_after_seconds:
		return
	# Reports once. Standalone this quit()s immediately so it never mattered; under
	# the suite the quit is suppressed, so without this it re-reports every frame.
	if suite_done:
		return
	# TIME_PHYSICS_PROCESS is the solver cost the 5 ms budget refers to
	# (docs/performance.md §1). Frame delta is meaningless headless — no vsync,
	# no render — so measure the physics step directly.
	_phys_times.append(float(
		Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS)) * 1000.0)
	_frame_times.append(delta * 1000.0)
	if _reported or _phys_times.size() < 600:
		return
	_reported = true
	var sorted := _phys_times.duplicate()
	sorted.sort()
	var p95: float = sorted[int(sorted.size() * 0.95)]
	var p50: float = sorted[int(sorted.size() * 0.50)]
	print("[0a.3] RESULT: physics step p50 %.3f ms | p95 %.3f ms over %d samples" % [
		p50, p95, sorted.size()])
	print("[0a.3] rigid-body solver budget is 5.0 ms; %s" % [
		"WITHIN BUDGET" if p95 <= 5.0 else "OVER BUDGET"])
	# PERF-4 fixes the metric at p95 and spikes are failures, so these do NOT filter
	# anything - they only make an OVER BUDGET verdict interpretable. A p95 over 600
	# samples cannot distinguish one host stall from sustained pressure: a desktop run
	# reported p95 8.317 ms with p50 flat at 0.597 ms, which was a single stall on a
	# busy machine, and alone the same scene gave 0.758 ms (activity_log I-68). Few
	# breaching samples with a huge max = interference; many = a real breach.
	var over: int = 0
	for v in sorted:
		if v > 5.0:
			over += 1
	print("[0a.3] spread: max %.3f ms | %d of %d samples over the 5.0 ms budget (%.1f%%)" % [
		sorted[sorted.size() - 1], over, sorted.size(),
		100.0 * float(over) / float(sorted.size())])
	# PHYSICS_3D_ACTIVE_OBJECTS reads 0 under Jolt in Godot 4.7 even while the solver
	# is demonstrably working (activity_log I-11). Count sleep state directly instead
	# of trusting a monitor that contradicts the timing evidence.
	var awake := 0
	var total := 0
	for child in get_children():
		if child is RigidBody3D:
			total += 1
			if not (child as RigidBody3D).sleeping:
				awake += 1
	print("[0a.3] rigid bodies: %d (1 compound of %d shapes + %d free) | AWAKE: %d/%d" % [
		total, compound_bodies, free_cubes, awake, total])
	print("[0a.3] monitor PHYSICS_3D_ACTIVE_OBJECTS reports %d (unreliable under Jolt)" %
		int(Performance.get_monitor(Performance.PHYSICS_3D_ACTIVE_OBJECTS)))
	if awake == 0:
		print("[0a.3] *** INVALID: every body is asleep. This measured nothing. ***")
	if p95 > 5.0:
		print("[0a.3] Per implementation-plan.md §4: cap clump size (ATT-Q3) and")
		print("[0a.3] bias ATT-Q1 toward compound-over-constraints.")
	suite_done = true
	# The device suite runs every scene in a single launch, so a scene must not
	# take the whole app down with it. Standalone behaviour is unchanged (I-61).
	if not Engine.has_meta("magno_suite"):
		# Standalone, this scene IS the app and quitting is how it ends, carrying a
		# pass/fail exit code. Under the device suite it must not take the whole process
		# down - every scene after it would be lost (activity_log I-61).
		if not Engine.has_meta("magno_suite"):
			get_tree().quit()
