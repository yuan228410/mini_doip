add_executable(doipctl main.cpp)
target_link_libraries(doipctl PRIVATE diag_uds diag_pcap)
diag_apply_warnings(doipctl)
diag_apply_sanitizers(doipctl)
