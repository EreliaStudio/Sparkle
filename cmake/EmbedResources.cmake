# Embeds a named set of resources into any existing CMake target.
#
#   sparkle_embed_resources(
#       TARGET <target>
#       NAME <unique-cpp-identifier>
#       ROOT <resource-root>
#       [PUBLIC]
#       FILES <relative-resource>...
#   )
#
# The generated API lives in namespace spk::resources::<NAME> with
# find(), get(), contains() and text() functions. By default the generated
# header spk_<NAME>_resources.hpp is private implementation detail; PUBLIC
# exposes it to consumers and installs it into the include directory.
# Resource set names must be unique across the linked targets.
function(sparkle_embed_resources)
    set(oneValueArgs TARGET NAME ROOT)
    set(multiValueArgs FILES)
    cmake_parse_arguments(ARG "PUBLIC" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT ARG_TARGET OR NOT TARGET "${ARG_TARGET}")
        message(FATAL_ERROR "sparkle_embed_resources requires an existing TARGET")
    endif()
    if(NOT ARG_NAME)
        message(FATAL_ERROR "sparkle_embed_resources requires NAME (used as the resource namespace spk::resources::<NAME>)")
    endif()
    if(NOT ARG_NAME MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
        message(FATAL_ERROR "sparkle_embed_resources NAME must be a valid C++ identifier: ${ARG_NAME}")
    endif()
    get_property(used_names GLOBAL PROPERTY SPARKLE_EMBEDDED_RESOURCE_NAMES)
    if(ARG_NAME IN_LIST used_names)
        message(FATAL_ERROR "sparkle_embed_resources NAME '${ARG_NAME}' is already used by another resource set")
    endif()
    set_property(GLOBAL APPEND PROPERTY SPARKLE_EMBEDDED_RESOURCE_NAMES "${ARG_NAME}")

    if(NOT ARG_ROOT OR NOT IS_DIRECTORY "${ARG_ROOT}")
        message(FATAL_ERROR "sparkle_embed_resources ROOT must be an existing directory")
    endif()
    if(NOT TARGET sparkleResourceBuilder)
        message(FATAL_ERROR "sparkle_embed_resources requires sparkleResourceBuilder")
    endif()
    if(NOT ARG_FILES)
        message(FATAL_ERROR "sparkle_embed_resources requires at least one resource in FILES")
    endif()
    list(SORT ARG_FILES)

    set(resource_dependencies)
    set(seen_resources)
    foreach(resource IN LISTS ARG_FILES)
        if(IS_ABSOLUTE "${resource}")
            message(FATAL_ERROR "Resource paths must be relative to ROOT: ${resource}")
        endif()
        if(resource MATCHES "(^|/)\\.\\.(/|$)")
            message(FATAL_ERROR "Resource paths must stay inside ROOT: ${resource}")
        endif()
        if(resource IN_LIST seen_resources)
            message(FATAL_ERROR "Duplicate resource path in sparkle_embed_resources(${ARG_NAME}): ${resource}")
        endif()
        list(APPEND seen_resources "${resource}")
        set(resource_path "${ARG_ROOT}/${resource}")
        if(NOT EXISTS "${resource_path}" OR IS_DIRECTORY "${resource_path}")
            message(FATAL_ERROR "Resource file does not exist under ROOT: ${resource_path}")
        endif()
        list(APPEND resource_dependencies "${resource_path}")
    endforeach()

    set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(generated_header "${generated_dir}/spk_${ARG_NAME}_resources.hpp")
    set(generated_source "${generated_dir}/spk_${ARG_NAME}_resources.cpp")
    add_custom_command(
        OUTPUT "${generated_header}" "${generated_source}"
        COMMAND $<TARGET_FILE:sparkleResourceBuilder>
            "${ARG_NAME}"
            "${ARG_ROOT}"
            "${generated_source}"
            "${generated_header}"
            ${ARG_FILES}
        DEPENDS sparkleResourceBuilder ${resource_dependencies}
        COMMENT "Embedding Sparkle resource set '${ARG_NAME}'"
        VERBATIM
    )

    set_source_files_properties("${generated_header}" "${generated_source}" PROPERTIES GENERATED TRUE)
    target_sources("${ARG_TARGET}" PRIVATE
        "${generated_header}"
        "${generated_source}"
        ${resource_dependencies}
    )
    if(ARG_PUBLIC)
        target_include_directories("${ARG_TARGET}" PUBLIC
            $<BUILD_INTERFACE:${generated_dir}>
        )
        install(FILES "${generated_header}" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    else()
        target_include_directories("${ARG_TARGET}" PRIVATE
            $<BUILD_INTERFACE:${generated_dir}>
        )
    endif()
    source_group("resources" FILES ${resource_dependencies})
endfunction()
