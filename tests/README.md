# Which test runs when

Every script under `tests/` that can be started stands here once, under the
heading that says who runs it. `python3 tools/ci/check-test-list.py` fails for a
script that is missing, that stands here twice, or that its heading names
wrongly; it is one of the regular checks. What a test covers is in its first
lines and in the README of its folder; the commands are in
[CONTRIBUTING.md](../CONTRIBUTING.md) and in the workflow.

A new test belongs under the first heading when it needs no game files, no
original program, no window and less than about a minute.

## The regular checks

Before every merge. The commands are the lines of
[ci.yml](../.github/workflows/ci.yml), most of them for the original game and for
CoD2x.

- `audio/`: `output.py`, `run.py`
- `browser/`: `mod_aliases.py`, `shock_fields.py`, `start_values.py`
- `camera/`: `run.py`, `run_active_frame.py`, `run_entity_animation.py`, `run_events.py`, `run_items.py`, `run_prediction.py`, `run_server_commands.py`, `run_snapshot.py`
- `cod2x/`: `animation_stance.py`, `host_lifecycle.py`, `run_full.sh`, `run_host_protocol.py`, `run_mouse_sensitivity.py`, `run_native.sh`, `run_player_broadcast.py`, `run_shotgun_spread.py`, `stop_gametype.py`, `stop_gametype_vm.py`, `test_inactive_gates.py`, `udp_operations.py`
- `collision/`: `run.py`
- `fidelity/`: `run.py`, `scalar_rounding.py`, `test_math_reference.py`
- `fixes13/`: `build_flags.py`, `run.py`, `script_number_text.py`
- `fuzz/`: `run.sh`
- `hardening/`: `format_calls.py`, `run.py`, `web_download.py`
- `hud/`: `ownerdraw.py`, `run.py`, `scoreboard.py`
- `input/`: `run.py`, `run_scheduling.py`, `run_stance.py`, `test_driver.py`
- `launcher/`: `engine_import_persistence.py`, `test_snapshots_script.py`
- `lp64/dvar/`: `f1_run.py`
- `lp64/game/`: `active_module.py`, `client_end_frame.py`, `client_events.py`, `client_lifecycle.py`, `client_module.py`, `combat_table.py`, `f1_damage.py`, `f1_items.py`, `f1_missile.py`, `f1_mover.py`, `guns.py`, `hud_module.py`, `item_drop.py`, `item_pickup.py`, `item_registry.py`, `killcam.py`, `load_utils.py`, `main_frame.py`, `main_init.py`, `main_register.py`, `main_script_load.py`, `main_shutdown.py`, `main_votes.py`, `misc_fire.py`, `misc_spawn.py`, `misc_use.py`, `run.py`, `scr_main.py`, `scr_mover.py`, `spawn_fields.py`, `svcmds.py`, `tie_order.py`, `trigger_fields.py`, `votes.py`
- `lp64/network/`: `f1_msg.py`, `f1_transport.py`
- `lp64/renderer/`: `image_files.py`, `run.sh`, `run_cubemap.py`, `run_font_icons.py`, `run_imagefilter.py`, `run_light_loader.py`, `run_lights.py`, `run_model.py`, `run_player_skeleton.py`, `run_post_effects.py`, `run_screenshot.py`, `run_sun.py`, `run_utils.py`, `run_water.py`, `test_wine_draw_trace.py`
- `lp64/script/`: `f1_compiler.py`, `f1_compiler_arrays.py`, `f1_error_recovery.py`, `f1_runtime.py`, `f1_services.py`, `f1_variable.py`, `f1_variable_vm.py`, `f1_vm.py`, `identity_methods.py`, `run.py`, `vm_host.py`
- `lp64/server/`: `f1_contact.py`, `point_trace.py`
- `lp64/ui/`: `run.py`
- `lp64/universal/`: `f1_parse.py`, `text_steps.py`
- `lp64/xanim/`: `model_files.py`
- `matches/`: `last_minute.py`, `run.py`
- `movement/`: `f1_animation.py`, `f1_misc.py`, `f1_weapons.py`, `run.py`, `weapons.py`
- `online/`: `run.py`, `run_browser_packets.py`, `run_client_time.py`, `sdk_identity.sh`
- `perf/`: `run.py`
- `platform/`: `directx_escalation.py`, `run_dedicated_fx.sh`, `run_fx_cloud.py`, `run_fx_events.py`, `run_fx_primitives.py`, `run_hud_matrices.py`, `run_impact_marks.py`
- `rendering/`: `shader_setup.py`, `test_visibility_luma.py`
- `voice/`: `capture_device.py`, `playback_init.py`, `recording_queue.py`, `run.py`
- `xanim/`: `run.py`, `run_sync_notify.py`

## Run by another script

The first script on each line starts or loads the others.

- `browser/`: `run_c.py`, `archive_check.py`, `archive_reads.py`, `archive_resume.py`, `download_blocks.py`, `download_no_room.py`, `entity_events.py`, `fx_attachment.py`, `host_rules.py`, `key_wait.py`, `map_files.py`, `model_files.py`, `netchan.py`, `outside_text.py`, `script_errors.py`, `script_log.py`, `server_commands.py`, `server_downloads.py`, `server_list.py`, `spectator.py`, `usercmds.py`, `voice_playback.py`
- `cod2x/`: `run_full.sh`, `run.sh`, `run_menu147.sh`, `test_language147.py`, `test_demo_https.py`, `test_extract_iwd.py`
- `collision/`: `run.py`, `kernel.py`, `load.py`
- `fidelity/`: `test_math_reference.py`, `math_reference.py`
- `fuzz/`: `run.sh`, `build.py`, `make_seeds.py`
- `hardening/`: `run.py`, `../platform/run_files.py`
- `hardening/`: `web_download.py`, `web_fault_server.py`
- `input/`: `test_driver.py`, `scenarios.py`, `servers.py`
- `lp64/game/`: `trigger_fields.py`, `production_unit.py`
- `lp64/renderer/`: `run.sh`, `run_shadow_cookie.py`
- `lp64/script/`: `run.py`, `compiler_checks.py`, `vm_semantics.py`
- `lp64/ui/`: `run.py`, `browser_filter.py`, `build_harness.py`, `favorites.py`, `input_routes.py`, `join_gametype.py`, `run_menufiles.sh`, `version_test.py`
- `movement/`: `run.py`, `policy_build.py`
- `voice/`: `run.py`, `contracts.py`

## Run by CTest

The programs of `tests/platform/CMakeLists.txt`, with and without sanitizers.

- `platform/`: `check_crash.py`

## The launcher

`sh tests/launcher/run.sh`, when the launcher changes: it opens windows and takes
about an hour and a half. While working on one part, run that part's script.

- `launcher/`: `run.sh`, `artwork.sh`, `config_bindings.sh`, `config_catalog.sh`, `config_chains.sh`, `config_checker.sh`, `config_checkup.sh`, `config_directory.sh`, `config_discover.sh`, `config_document.sh`, `config_import.sh`, `config_import_session.sh`, `config_launch.sh`, `config_profiles.sh`, `config_ready_check.sh`, `config_rules.sh`, `config_share.sh`, `config_studio.sh`, `game_files.sh`, `game_link.sh`, `hosting.sh`, `input_devices.sh`, `launch_setup.sh`, `match_summaries.sh`, `network.py`, `player_report.sh`, `problem_report.sh`, `recording_page.sh`, `server_refresh.sh`, `snapshots.py`, `steam_download.sh`, `uninstall.sh`, `usage_data.sh`

## Parts of the launcher's tests

Loaded or started by the scripts above, and by `core_parity.sh`, which compares the
Mac's rules with the Windows launcher's when either changes
([dotnet/README.md](../dotnet/README.md)).

- `launcher/`: `core_parity.sh`, `artwork_fixtures.py`, `custom_content_fixture.py`, `engine_chains.py`, `engine_keymap.py`, `hosted_update_fixture.py`, `recording_map_fixture.py`, `report_service.py`, `snapshot_phases.py`

## The browser version

When the browser version, or a file it shares, changes. The page tests are started
one by one with `node --test`, the C tests with `run_c.py` in the emscripten
container. `call_types.py` is also part of `tools/web/check_release_input.py`.
`release_files.py`, `steam_relay.py`, `test_lan_site.py` and `voice_transport.py` need
aiohttp. `sun.py` needs a browser build beside the container.

- `browser/`: `*.mjs`, `run_c.py`, `call_types.py`, `pair_site.py`, `release_files.py`, `steam_relay.py`, `sun.py`, `test_lan_site.py`, `test_safari_workers.py`, `test_site_policy.py`, `test_site_server.py`, `voice_transport.py`

## By hand before a release

With the built app, the player's own game files and a free screen.

- `cod2x/`: `check_inactive_gates.py`, `stop_gametype_live.py`
- `fixes13/`: `legacy.py`
- `hardening/`: `web_download_live.py`
- `launcher/`: `real_app.sh`, `cold_url.py`, `lifecycle.py`, `real_handoff.py`
- `packaging/`: `first_run.py`, `launcher_bundle.py`, `release_smoke.py`
- `rendering/`: `menu_sweep.py`

## On the Linux machine

Run the [Linux checks](../docs/linux.md#check-the-packages) in a private
test account before release. Keep network traffic on loopback. Use the
built clients and servers with a read-only copy of the player's stock
files for the match and audio checks.

- `linux/` checks the system disk on synthetic mounts with `cod2x_disk.py`.
- `linux/` runs the game and server checks with `server.py`, `client.py`, `client_outcomes.py`, `desktop_match.py` and `audio.py`.
- `linux/` checks the launcher and desktop integration with `launcher.py`, `desktop.py`, `archive_update.sh` and `portal.sh`.
- `linux/` checks graphics and frame timing with `vulkan.sh`, `vertex_colors.py`, `frame_cap.py`, `present_latency.py`, `gamma.sh` and `window.py`.
- `linux/` checks input on a private display with `input.sh` and in a guest without host devices with `gamepad.sh`.

## On the Windows machine

- `hardening/`: `custom_mod_server.py`

## By hand when that part changes: needs a graphics card

A private OpenGL or Metal context, no window; hosted runners have none.
`run_metal_stencil_clear.sh` also needs the Metal library that
`scripts/build-d3d9metal.sh` makes.

- `lp64/renderer/`: `run_depth_surface.py`, `run_metal_stencil_clear.sh`, `run_shader_raster.sh`, `run_texture_mips.sh`, `run_volume_upload.sh`

## By hand when that part changes: needs the original program or its files

Private inputs that never enter the repository.

- `cod2x/`: `movie_packs.py` ([recording archive comparison](cod2x/movie_packs.md))
- `collision/`: `maps.py`
- `fixes13/`: `reference.py`
- `hud/`: `ownerdraw-reference.py`, `reference.py`
- `launcher/`: `input_reference.py`
- `lp64/game/`: `check_layouts.py`
- `movement/`: `run_reference.py`
- `packaging/`: `shaders.py`
- `platform/`: `focus_visibility.py`
- `rendering/`: `server_browser.py`, `toujane_rgb.py`, `visibility_sweep.py`
- `voice/`: `mac_reference.py`

## Nobody runs these: tools, not tests

Measurements, listings of compiler output, helpers, and the scripts that made the
recorded inputs of a test.

- `browser/`: `relay_load.py`
- `lp64/game/`: `replay.py`, `source_function.py`
- `lp64/renderer/`: `diagnostics.py`
- `voice/`: `regenerate.py`, `regenerate_windows_crt.py`, `tone_packets.py`
