campaign_target(campaign_vehicle_test host.c world.c vehicle.c vehicle_ride.c vehicle_test.c ${pc}/universal/com_math.c)
add_test(NAME vehicles COMMAND campaign_vehicle_test)
add_test(NAME vehicle_scripts COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/vehicle_test.py" "$<TARGET_FILE_DIR:campaign_map>")
