# SPDX-FileCopyrightText: 2026 Jacob Sullivan
# SPDX-License-Identifier: Apache-2.0
extends Node
## Device suite runner — the PERF-7 / I-14 measurement harness.
##
## WHY THIS EXISTS. Signing an iOS build requires the Xcode GUI, because the login
## keychain cannot be unlocked over SSH (activity_log I-51). So every rebuild costs a
## human a button press. PERF-7 needs six scenes plus a four-point cube_count sweep;
## driven one scene per build that is ten rebuilds and ten interruptions. This walks the
## whole suite in ONE launch and writes every verdict to user://logs/magno.log, which
## `devicectl device copy from` pulls with no console attached — the only output path
## that was ever shown to work on device (I-58).
##
## CONTRACT WITH THE SCENES. They are self-contained (no absolute node paths), they are
## self-driving (nothing reads Input), and they print their own verdicts. Each sets
## `suite_done = true` when its report runs. Scenes are instantiated and re-parented
## under this node, which is safe for exactly those reasons — check them again before
## adding a scene here.
##
## HONESTY RULE, and the whole reason the flag exists: a scene that hits its wall-clock
## budget without setting `suite_done` was CUT SHORT. Its numbers are partial and its
## printed verdict may never have run. This logs that as TRUNCATED, loudly, because a
## truncated scene that looks like a passing one would silently corrupt the PERF-7
## record — and the budgets below are estimates, so this will eventually happen.

const SUITE: Array[Dictionary] = [
	# Budgets are each scene's own run length (from its exported step counts) plus
	# margin for load and settle. Generous on purpose: overrunning wastes seconds,
	# truncating wastes a whole build-and-sign round trip through a human.
	{
		"id": "0a.3",
		"label": "static clump — PERF-3/4, includes a 20 s thermal soak",
		"scene": "res://scenes/static_clump.tscn",
		"budget": 90.0,
		"props": {},
	},
	{
		"id": "0d",
		"label": "vertical slice — Phase 0 exit criterion 1, 40 cubes, 3600 steps",
		"scene": "res://scenes/gate_0d.tscn",
		"budget": 100.0,
		"props": {},
	},
	{
		"id": "0c.3",
		"label": "PR-5 soak — 48 bodies, max field, 3600 steps",
		"scene": "res://scenes/soak_0c3.tscn",
		"budget": 100.0,
		"props": {},
	},
	{
		"id": "P1",
		"label": "phase 1 playable — build / heavier / reverse / throw",
		"scene": "res://scenes/phase1_playable.tscn",
		"budget": 120.0,
		"props": {},
	},
	{
		"id": "P2",
		"label": "phase 2 modules — material classes, 600 steps",
		"scene": "res://scenes/phase2_modules.tscn",
		"budget": 60.0,
		"props": {},
	},
	{
		"id": "P3",
		"label": "phase 3 verbs — pulse / AC reversals",
		"scene": "res://scenes/phase3_verbs.tscn",
		"budget": 90.0,
		"props": {},
	},
	# PERF-8 sweep: the same scene at four body counts. This is the measurement that
	# shows how cost scales with body count, so it must be the SAME scene and the same
	# run_steps each time — only cube_count varies.
	{
		"id": "PERF-8 n=8",
		"label": "cube_count sweep 8",
		"scene": "res://scenes/gate_0d.tscn",
		"budget": 100.0,
		"props": {"cube_count": 8},
	},
	{
		"id": "PERF-8 n=16",
		"label": "cube_count sweep 16",
		"scene": "res://scenes/gate_0d.tscn",
		"budget": 100.0,
		"props": {"cube_count": 16},
	},
	{
		"id": "PERF-8 n=32",
		"label": "cube_count sweep 32",
		"scene": "res://scenes/gate_0d.tscn",
		"budget": 100.0,
		"props": {"cube_count": 32},
	},
	{
		"id": "PERF-8 n=64",
		"label": "cube_count sweep 64",
		"scene": "res://scenes/gate_0d.tscn",
		"budget": 100.0,
		"props": {"cube_count": 64},
	},
]

var _completed: Array[String] = []
var _truncated: Array[String] = []


func _ready() -> void:
	# static_clump calls get_tree().quit() when it is the main scene. This flag tells it
	# a suite is driving, so it reports and yields instead of taking the app down (I-61).
	Engine.set_meta("magno_suite", true)
	_run_suite()


func _banner(text: String) -> void:
	print("\n================================================================")
	print(text)
	print("================================================================")


func _run_suite() -> void:
	var started_unix := Time.get_unix_time_from_system()
	_banner("[suite] MagnetoCore device suite — %d entries" % SUITE.size())

	# If the GDExtension did not load, instantiating the first field-bearing scene
	# ABORTS the engine. That abort is not catchable from GDScript, so the "scene
	# failed to load" path below never runs: the suite prints an entry banner and the
	# process simply ends, which looks like the run finishing early for no reason.
	# Observed exactly that way running the exported pck on a host the iOS extension
	# cannot load on (activity_log I-69). Say so up front instead.
	if not ClassDB.class_exists("MagnetoField"):
		_banner("[suite] ABORT — MagnetoForce did not load. No measurement is possible.")
		print("[suite] ClassDB has no MagnetoField, so every scene that builds a field")
		print("[suite] would abort the engine on instantiation rather than report.")
		print("[suite] This is a BUILD problem, not a measurement result: check that the")
		print("[suite] .xcframework for this platform is present and that .gdextension")
		print("[suite] names it (activity_log I-43, I-44, I-45).")
		get_tree().quit(1)
		return
	print("[suite] platform   : %s" % OS.get_name())
	print("[suite] model      : %s" % OS.get_model_name())
	print("[suite] engine     : %s" % Engine.get_version_info()["string"])
	print("[suite] physics    : %s  @ %d Hz" % [
		ProjectSettings.get_setting("physics/3d/physics_engine"),
		Engine.physics_ticks_per_second])
	print("[suite] renderer   : %s" % ProjectSettings.get_setting(
		"rendering/renderer/rendering_method"))
	print("[suite] processors : %d" % OS.get_processor_count())
	print("[suite] NOTE: p95 numbers are only comparable to the budget when the device")
	print("[suite]       has thermally soaked. The suite's own runtime provides some of")
	print("[suite]       that load, but it is NOT the 20-minute soak PERF-1..5 specify.")

	for entry in SUITE:
		await _run_one(entry)

	var elapsed := Time.get_unix_time_from_system() - started_unix
	_banner("[suite] COMPLETE — %.1f s total" % elapsed)
	print("[suite] completed : %d  %s" % [_completed.size(), ", ".join(_completed)])
	if _truncated.is_empty():
		print("[suite] not recorded : 0")
	else:
		# Entries land here for several different reasons - budget overrun, a scene that
		# would not load, an override that did not take, a parameter sheet that did not
		# load - and each carries its own reason in parentheses. This block used to
		# assert they had all "hit their wall-clock budget", which misattributes every
		# cause but one and sends you to tune a budget that was never the problem.
		print("[suite] *** NOT RECORDED: %d — %s ***" % [
			_truncated.size(), ", ".join(_truncated)])
		print("[suite] *** Each entry above names its own cause. Whatever the cause,")
		print("[suite] *** their numbers are PARTIAL or came from the wrong inputs.")
		print("[suite] *** Do not record them as results.")
	print("[suite] log: %s" % ProjectSettings.get_setting("debug/file_logging/log_path"))

	# Quit cleanly rather than leaving the app running. A normal exit also flushes and
	# closes the log file, so the copy off the device cannot catch a partial write.
	await get_tree().process_frame
	get_tree().quit()


func _run_one(entry: Dictionary) -> void:
	var id: String = entry["id"]
	_banner("[suite] >>> %s — %s" % [id, entry["label"]])

	var packed: PackedScene = load(entry["scene"])
	if packed == null:
		print("[suite] *** %s: FAILED TO LOAD %s ***" % [id, entry["scene"]])
		_truncated.append(id + "(load failed)")
		return

	var inst: Node = packed.instantiate()

	# Overrides must be applied BEFORE the node enters the tree, because the scenes read
	# their exported values in _ready() to build their bodies.
	for key in entry["props"]:
		var want: Variant = entry["props"][key]
		inst.set(key, want)
		var got: Variant = inst.get(key)
		if got != want:
			# Never let a sweep point silently run at the default body count: that would
			# produce four identical-looking rows and a meaningless scaling curve.
			print("[suite] *** %s: override %s=%s DID NOT TAKE (read back %s) ***" % [
				id, key, str(want), str(got)])
			_truncated.append("%s(override %s failed)" % [id, key])
			inst.free()
			return
		print("[suite] override: %s = %s" % [key, str(got)])

	add_child(inst)

	# A MagnetoField that could not read its parameter sheet falls back to compiled
	# struct defaults, so its numbers describe whatever the C++ initialisers happen to
	# say rather than the authored tune. On device this went unnoticed for a whole run
	# (activity_log I-65): the values matched by coincidence, so the output looked
	# perfect. Refuse the entry instead of recording it.
	await get_tree().process_frame
	var unloaded := _find_unloaded_field(inst)
	if unloaded != "":
		print("[suite] *** %s: parameter sheet NOT LOADED by %s ***" % [id, unloaded])
		print("[suite] *** Running on compiled defaults. Numbers would be INVALID." % [])
		_truncated.append("%s(params not loaded)" % id)
		inst.queue_free()
		await get_tree().process_frame
		return

	var t0 := Time.get_ticks_msec()
	var budget_ms: float = float(entry["budget"]) * 1000.0
	var done := false
	while true:
		await get_tree().process_frame
		if not is_instance_valid(inst):
			break
		if inst.get("suite_done") == true:
			done = true
			break
		if float(Time.get_ticks_msec() - t0) >= budget_ms:
			break

	var secs := float(Time.get_ticks_msec() - t0) / 1000.0
	if done:
		print("[suite] <<< %s reported and completed in %.1f s" % [id, secs])
		_completed.append(id)
	else:
		print("[suite] *** <<< %s TRUNCATED at its %.0f s budget without reporting." % [
			id, float(entry["budget"])])
		print("[suite] *** Numbers above for %s are PARTIAL. Do not record them." % id)
		_truncated.append(id)

	if is_instance_valid(inst):
		inst.queue_free()
	# Let the free actually happen, and let physics settle, before the next scene builds
	# its bodies - otherwise two scenes' bodies briefly coexist and the next scene's
	# first frames measure the wrong world.
	await get_tree().process_frame
	await get_tree().physics_frame
	await get_tree().physics_frame
	print("[suite] --- %s torn down, advancing" % id)


## Returns the path of the first MagnetoField in the subtree whose parameter sheet did
## not load, or "" if every one of them loaded. Checked by method name rather than class
## so the harness keeps working for scenes that have no field at all.
func _find_unloaded_field(root: Node) -> String:
	if root.has_method("get_params_loaded") and not root.get_params_loaded():
		return str(root.get_path())
	for c in root.get_children():
		var found := _find_unloaded_field(c)
		if found != "":
			return found
	return ""
