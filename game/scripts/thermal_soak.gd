# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node
## PERF-11 thermal soak — the 20-minute sustained-load measurement.
##
## PERF-3 wants the number taken *after* the device has throttled, and PERF-11 fixes the
## load at 20 minutes before anything may be recorded. A single post-soak snapshot would
## satisfy the letter of that and tell us nothing about the shape, so this buckets the
## whole run into 60 s windows and reports every one. The VERDICT comes from the LAST
## bucket (post-throttle); the earlier buckets are what make a regression legible — a
## device that holds 2.8 ms for four minutes and then settles at 4.9 ms has passed and is
## one body away from failing, and only the curve says so.
##
## Reuses scenes/gate_0d.tscn at the 64-body design point rather than rebuilding the
## world: that scene already sets can_sleep = false on every body (PERF-13), and a
## fixture that measures a sleeping scene measures nothing (activity_log I-11).
##
## NOTE ON ITS OWN INSTRUMENTATION (activity_log I-73): bucket lines are printed from
## _process, never _physics_process. On device print() is a flash write to user://logs/,
## and inside the physics tick that write lands in TIME_PHYSICS_PROCESS — which is the
## metric. 6 in-tick prints per run cost gate_0d a 17.88 ms max and 60 breaching samples.
## Printing from the render frame keeps the write out of the measured step.

const SCENE := "res://scenes/gate_0d.tscn"

const PHYS_BUDGET_MS := 5.0
const MF_BUDGET_US := 1000.0

## Exported so the same scene serves the real 20-minute gate and a seconds-long smoke
## test of the reporting path, which otherwise only executes after 20 minutes and so
## would first run for real on the device, unverified.
@export var bodies: int = 64          # the design point PERF-1 is written against
@export var bucket_steps: int = 3600  # 60 s at 60 Hz
@export var buckets: int = 20         # 20 minutes (PERF-11)

## Read by the device suite to tell "reported" from "ran out of budget".
var suite_done: bool = false

var _inst: Node = null
var _field: Node = null
var _step: int = 0
var _phys_ms: PackedFloat32Array = PackedFloat32Array()
var _mf_us: PackedFloat32Array = PackedFloat32Array()
var _rows: Array[Dictionary] = []
var _pending_print: String = ""
var _done: bool = false


func _ready() -> void:
	print("\n================================================================")
	print("[soak] PERF-11 thermal soak — %d bodies, %d x %.0f s = %.1f min" % [
		bodies, buckets, _bucket_secs(), _total_secs() / 60.0])
	print("================================================================")
	print("[soak] platform=%s model=%s engine=%s" % [
		OS.get_name(), OS.get_model_name(), Engine.get_version_info()["string"]])
	print("[soak] physics=%s  tick=%d Hz" % [
		ProjectSettings.get_setting("physics/3d/physics_engine"),
		Engine.physics_ticks_per_second])
	print("[soak] VERDICT comes from the LAST bucket (post-throttle, PERF-3).")
	print("[soak] Earlier buckets are the thermal curve, not the gate.")

	var packed: PackedScene = load(SCENE)
	if packed == null:
		print("[soak] *** cannot load %s — no measurement possible" % SCENE)
		_finish_early()
		return
	_inst = packed.instantiate()

	# run_steps is set past the soak length so the inner scene never self-reports a
	# whole-run p95 across cold AND hot samples, which would average away the only
	# thing this run exists to show.
	_inst.set("cube_count", bodies)
	_inst.set("run_steps", bucket_steps * buckets + 600)
	# get() returns null when the inner scene has no such property - including when its
	# SCRIPT FAILED TO PARSE, which is how this first failed: int(null) threw inside
	# _ready, so _done was never set, and _physics_process just returned forever on a
	# null field. The run hung instead of ending, which on device is worse than a crash
	# because the log simply stops (activity_log I-74). Check for null explicitly.
	var got: Variant = _inst.get("cube_count")
	if got == null:
		print("[soak] *** %s exposes no cube_count - its script likely failed to parse" % SCENE)
		_finish_early()
		return
	if int(got) != bodies:
		# Same read-back rule as the suite: a soak that silently ran at 40 bodies would
		# look perfectly healthy and answer a different question.
		print("[soak] *** cube_count override DID NOT TAKE (read back %s) — aborting" % [
			str(got)])
		_finish_early()
		return
	add_child(_inst)
	_field = _find_field(_inst)
	if _field == null:
		print("[soak] *** no MagnetoField in %s — aborting" % SCENE)
		_finish_early()
		return
	if _field.has_method("get_params_loaded") and not _field.get_params_loaded():
		print("[soak] *** parameter sheet not loaded — numbers would be INVALID (I-65)")
		_finish_early()
		return
	print("[soak] %d bodies, can_sleep=false (PERF-13), starting." % bodies)


func _finish_early() -> void:
	_done = true
	suite_done = true
	if not Engine.has_meta("magno_suite"):
		get_tree().quit(1)


func _find_field(root: Node) -> Node:
	if root.has_method("get_last_eval_usec"):
		return root
	for c in root.get_children():
		var f := _find_field(c)
		if f != null:
			return f
	return null


func _physics_process(_delta: float) -> void:
	if _done:
		return
	if _field == null:
		# Setup never completed. End the run rather than spinning forever with nothing
		# to measure and nothing to report (I-74).
		print("[soak] *** no field to sample - setup did not complete, ending")
		_finish_early()
		return
	_step += 1
	_phys_ms.append(float(
		Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS)) * 1000.0)
	_mf_us.append(float(_field.get_last_eval_usec() + _field.get_last_apply_usec()))

	if _step % bucket_steps != 0:
		return

	var idx := _step / bucket_steps
	var row := {
		"min": idx,
		"p50": _pct(_phys_ms, 0.50),
		"p95": _pct(_phys_ms, 0.95),
		"max": _pct(_phys_ms, 1.0),
		"over": _count_over(_phys_ms, PHYS_BUDGET_MS),
		"n": _phys_ms.size(),
		"mf50": _pct(_mf_us, 0.50),
		"mf95": _pct(_mf_us, 0.95),
		"mfmax": _pct(_mf_us, 1.0),
	}
	_rows.append(row)
	# Queued, not printed: see the instrumentation note at the top of this file.
	_pending_print = "[soak] t=%4d s | phys p50 %5.2f p95 %5.2f max %6.2f ms | over %d/%d | MF p50 %5.1f p95 %5.1f us" % [
		int(idx * _bucket_secs()), row["p50"], row["p95"], row["max"], row["over"],
		row["n"], row["mf50"], row["mf95"]]
	_phys_ms = PackedFloat32Array()
	_mf_us = PackedFloat32Array()

	if _rows.size() >= buckets:
		_report()


func _process(_delta: float) -> void:
	if _pending_print == "":
		return
	print(_pending_print)
	_pending_print = ""


func _bucket_secs() -> float:
	return float(bucket_steps) / float(Engine.physics_ticks_per_second)


func _total_secs() -> float:
	return _bucket_secs() * float(buckets)


func _pct(a: PackedFloat32Array, q: float) -> float:
	if a.is_empty():
		return 0.0
	var s := a.duplicate()
	s.sort()
	return s[mini(int(s.size() * q), s.size() - 1)]


func _count_over(a: PackedFloat32Array, limit: float) -> int:
	var n := 0
	for v in a:
		if v > limit:
			n += 1
	return n


func _report() -> void:
	if _done:
		return
	_done = true
	suite_done = true
	# Print the final bucket's queued line HERE rather than dropping it. Dropping it to
	# avoid a data row appearing after RESULT cost the entire final bucket when the log
	# truncated mid-table: the live lines were the only other copy, and bucket 20 - the
	# PERF-3 verdict bucket - was the one row that existed nowhere else (I-76).
	if _pending_print != "":
		print(_pending_print)
		_pending_print = ""

	var first: Dictionary = _rows[0]
	var last: Dictionary = _rows[_rows.size() - 1]

	print("\n[soak] ===== PERF-11 THERMAL SOAK: %d bodies, %.1f min =====" % [
		bodies, _total_secs() / 60.0])
	print("[soak] bucket |    t s | phys p50 | phys p95 | phys max | over 5ms | MF p50 | MF p95")
	for r in _rows:
		print("[soak] %6d | %6d | %8.2f | %8.2f | %8.2f | %4d/%d | %6.1f | %6.1f" % [
			r["min"], int(int(r["min"]) * _bucket_secs()), r["p50"], r["p95"], r["max"],
			r["over"], r["n"], r["mf50"], r["mf95"]])

	# PERF-3: the post-throttle number is the one that counts.
	var phys_ok: bool = float(last["p95"]) <= PHYS_BUDGET_MS
	var mf_ok: bool = float(last["mf95"]) <= MF_BUDGET_US
	print("\n[soak] --- POST-SOAK (final %.0f s, the PERF-3 measurement) ---" % _bucket_secs())
	print("[soak] physics step p95 %.2f ms  (budget %.1f ms)  %s" % [
		last["p95"], PHYS_BUDGET_MS, "WITHIN" if phys_ok else "OVER"])
	print("[soak] MagnetoForce  p95 %.1f us  (budget %.0f us)  %s" % [
		last["mf95"], MF_BUDGET_US, "WITHIN" if mf_ok else "OVER"])
	print("[soak] combined      %.2f ms of the 6.0 ms frame budget" % [
		float(last["p95"]) + float(last["mf95"]) / 1000.0])

	# Thermal drift is the whole point of the 20 minutes. Report it as a ratio, because
	# "2.8 -> 4.9 ms" and "passed" are both true and only one of them is useful.
	var drift: float = 0.0
	if float(first["p95"]) > 0.0:
		drift = float(last["p95"]) / float(first["p95"])
	print("[soak] thermal drift: p95 %.2f -> %.2f ms over %.1f min (%.2fx)" % [
		first["p95"], last["p95"], _total_secs() / 60.0, drift])
	print("[soak] headroom left at the design point: %.1f%% of the 5.0 ms solver budget" % [
		100.0 * (1.0 - float(last["p95"]) / PHYS_BUDGET_MS)])

	print("[soak] RESULT: %s (%s)" % [
		"PASS" if (phys_ok and mf_ok) else "FAIL", OS.get_name()])

	_write_durable_report(last, phys_ok, mf_ok, drift)

	if not Engine.has_meta("magno_suite"):
		get_tree().quit(0 if (phys_ok and mf_ok) else 1)


## Write the report again to its own file, flushed explicitly.
##
## Godot's file logger buffers, and on iOS get_tree().quit() does NOT terminate the
## process - so the final buffer can simply never reach disk. That is exactly how the
## first 20-minute run was lost: 20 minutes of load completed, the report was generated,
## and the log stopped mid-table at row 15 with no verdict (I-76). A 21-minute
## measurement must not depend on the engine's flush timing.
func _write_durable_report(last: Dictionary, phys_ok: bool, mf_ok: bool,
		drift: float) -> void:
	var path := "user://logs/soak_report.txt"
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		print("[soak] *** could not open %s - relying on the engine log alone" % path)
		return
	f.store_line("MagnetoCore PERF-11 thermal soak")
	f.store_line("platform=%s model=%s engine=%s" % [
		OS.get_name(), OS.get_model_name(), Engine.get_version_info()["string"]])
	f.store_line("bodies=%d buckets=%d bucket_steps=%d total=%.1f min" % [
		bodies, buckets, bucket_steps, _total_secs() / 60.0])
	f.store_line("bucket,t_s,phys_p50_ms,phys_p95_ms,phys_max_ms,over_5ms,samples,mf_p50_us,mf_p95_us")
	for r in _rows:
		f.store_line("%d,%d,%.3f,%.3f,%.3f,%d,%d,%.1f,%.1f" % [
			r["min"], int(int(r["min"]) * _bucket_secs()), r["p50"], r["p95"],
			r["max"], r["over"], r["n"], r["mf50"], r["mf95"]])
	f.store_line("post_soak_phys_p95_ms=%.3f budget=%.1f %s" % [
		last["p95"], PHYS_BUDGET_MS, "WITHIN" if phys_ok else "OVER"])
	f.store_line("post_soak_mf_p95_us=%.1f budget=%.0f %s" % [
		last["mf95"], MF_BUDGET_US, "WITHIN" if mf_ok else "OVER"])
	f.store_line("thermal_drift_ratio=%.3f" % drift)
	f.store_line("RESULT=%s" % ["PASS" if (phys_ok and mf_ok) else "FAIL"])
	f.flush()
	f.close()
	print("[soak] durable report written to %s" % path)
