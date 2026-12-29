campaign_target(campaign_vehicle_test host.c world.c vehicle.c vehicle_ride.c vehicle_damage.c vehicle_drive.c turret.c calls_turret.c turret_player.c actor.c combat.c inventory.c calls_chain.c nav_route.c vehicle_test.c ${pc}/universal/com_math.c)
campaign_target(campaign_vehicle_clip_test host.c world.c vehicle_clip_test.c calls_vehicle.c vehicle_collision.c)
target_link_libraries(campaign_vehicle_clip_test PRIVATE campaign_vm)
add_test(NAME vehicles COMMAND campaign_vehicle_test)
add_test(NAME vehicle_scripts COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/vehicle_test.py" "$<TARGET_FILE_DIR:campaign_map>")
add_test(NAME vehicle_checkpoints COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/vehicle_checkpoint.py" "$<TARGET_FILE_DIR:campaign_map>")
