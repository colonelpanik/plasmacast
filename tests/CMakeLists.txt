function(plasmacast_add_test name src)
    add_executable(${name} ${src})
    target_link_libraries(${name}
        PRIVATE
            plasmacastcore
            Qt6::Test
    )
    add_test(NAME ${name} COMMAND ${name})
endfunction()

plasmacast_add_test(test_projection test_projection.cpp)
plasmacast_add_test(test_providers test_providers.cpp)
plasmacast_add_test(test_radar test_radar.cpp)
