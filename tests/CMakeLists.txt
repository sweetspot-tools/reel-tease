add_executable(reel_tease_tests
    test_smoke.cpp
    test_project_model.cpp
    test_arrangement.cpp
    test_audio_file_inspector.cpp)
target_link_libraries(reel_tease_tests PRIVATE reel_tease_core reel_tease_files Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(reel_tease_tests)
