add_executable(ecu_sim main.cpp)
target_link_libraries(ecu_sim PRIVATE diag_uds)
diag_apply_warnings(ecu_sim)
diag_apply_sanitizers(ecu_sim)
