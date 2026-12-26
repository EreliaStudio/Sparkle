sparkle_add_static_module(sparkle_engine_network engine::network
    "${PROJECT_SOURCE_DIR}/src/engine/network/client.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/connection.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/acknowledgment_deadlines.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/client_handshake.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/client_reception.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/client_session.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/client_transmission.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/command_budget.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/exception_reporting.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/handshake.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/handshake_deadline.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/outgoing_reservation.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/page_reassembler.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/page_scheduler.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/reassembly_budget.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/retired_transfer_ids.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/server_backend.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/server_backend_epoll.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/server_backend_iocp.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/server_handshake.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/server_send_batch.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/transfer_reception.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/transfer_response.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/internal/transfer_sender.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/local_node.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/message.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/node_router.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/remote_node.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/remote_node_endpoint.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/server.cpp"
    "${PROJECT_SOURCE_DIR}/src/engine/network/transfer.cpp"
)

sparkle_link_libraries(sparkle_engine_network PUBLIC sparkle_core_base sparkle_core_container sparkle_core_runtime sparkle_kernel_network)

if(WIN32)
    sparkle_link_libraries(sparkle_engine_network PRIVATE ws2_32)
endif()

sparkle_register_module_tests()
