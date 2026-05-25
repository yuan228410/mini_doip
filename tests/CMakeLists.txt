# tests/CMakeLists.txt

function(diag_add_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE diag_uds diag_pcap)
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/tests)
    diag_apply_warnings(${name})
    diag_apply_sanitizers(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

diag_add_test(core_test       core_test.cpp)
diag_add_test(reactor_test    reactor_test.cpp)
diag_add_test(doip_codec_test doip_codec_test.cpp)
diag_add_test(uds_test        uds_test.cpp)
diag_add_test(pcap_test       pcap_test.cpp)
diag_add_test(integration_loopback integration_loopback.cpp)
