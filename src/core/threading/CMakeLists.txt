sparkle_add_interface_module(sparkle_core_threading core::threading)

sparkle_link_libraries(sparkle_core_threading INTERFACE sparkle_core_base)

sparkle_add_module_headers(sparkle_core_threading
    "include/core/threading/task.hpp"
    "include/core/threading/task_group.hpp"
    "include/core/threading/worker_pool.hpp"
)

sparkle_register_module_tests(sparkle_core_threading)
