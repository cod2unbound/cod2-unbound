target_sources(campaign_vm PRIVATE combat.c actor_vm.c actor.c calls_chain.c nav.c nav_route.c)
target_compile_definitions(campaign_vm PRIVATE CAMPAIGN_ACTOR_BINDINGS=1)
target_link_libraries(campaign_map PRIVATE campaign_vm)
target_sources(campaign_map PRIVATE nav.c nav_probe.c nav_route.c nav_collision.c actor.c calls_chain.c actor_bench.c)
