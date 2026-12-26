# Registers a resource under a layer or a layer module.
#
#   sparkle_add_resource(<relative-path> <layer> [<module>])
#
# Resources are embedded into a generated header and source per layer
# (spk_<layer>_resources.hpp, namespace spk::resources::<layer>) or per
# module (spk_<layer>_<module>_resources.hpp,
# namespace spk::resources::<layer>::<module>). Call
# sparkle_finalize_resources() after all declarations.
function(sparkle_add_resource path layer)
    if(ARGC LESS 2 OR ARGC GREATER 3)
        message(FATAL_ERROR "sparkle_add_resource expects <path> <layer> [<module>]")
    endif()
    set(module "")
    if(ARGC EQUAL 3)
        set(module "${ARGV2}")
    endif()
    if(NOT layer MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
        message(FATAL_ERROR "Resource layer must be a valid C++ identifier: ${layer}")
    endif()
    if(module AND NOT module MATCHES "^[A-Za-z_][A-Za-z0-9_]*$")
        message(FATAL_ERROR "Resource module must be a valid C++ identifier: ${module}")
    endif()
    if(IS_ABSOLUTE "${path}")
        message(FATAL_ERROR "Resource paths must be relative to the resource root: ${path}")
    endif()
    if(path MATCHES "(^|/)\\.\\.(/|$)")
        message(FATAL_ERROR "Resource paths must stay inside the resource root: ${path}")
    endif()
    if(NOT EXISTS "${SPARKLE_RESOURCE_DIR}/${path}" OR IS_DIRECTORY "${SPARKLE_RESOURCE_DIR}/${path}")
        message(FATAL_ERROR "Resource file does not exist under ${SPARKLE_RESOURCE_DIR}: ${path}")
    endif()

    if(module)
        set(group "${layer}::${module}")
    else()
        set(group "${layer}")
    endif()
    get_property(files GLOBAL PROPERTY "SPARKLE_RESOURCE_FILES_${group}")
    if(path IN_LIST files)
        message(FATAL_ERROR "Duplicate resource '${path}' for '${group}'")
    endif()
    set_property(GLOBAL APPEND PROPERTY "SPARKLE_RESOURCE_FILES_${group}" "${path}")
    set_property(GLOBAL APPEND PROPERTY SPARKLE_RESOURCE_GROUPS "${group}")
endfunction()

function(sparkle_finalize_resources)
    get_property(groups GLOBAL PROPERTY SPARKLE_RESOURCE_GROUPS)
    if(NOT groups)
        return()
    endif()
    if(NOT TARGET sparkleResourceBuilder)
        message(FATAL_ERROR "sparkle_finalize_resources requires sparkleResourceBuilder")
    endif()
    list(REMOVE_DUPLICATES groups)
    get_property(finalized_groups GLOBAL PROPERTY SPARKLE_FINALIZED_RESOURCE_GROUPS)
    if(NOT finalized_groups)
        set(finalized_groups "")
    endif()

    foreach(group IN LISTS groups)
        if(group IN_LIST finalized_groups)
            continue()
        endif()
        set_property(GLOBAL APPEND PROPERTY SPARKLE_FINALIZED_RESOURCE_GROUPS "${group}")
        if(group MATCHES "^([^:]+)::([^:]+)$")
            set(layer "${CMAKE_MATCH_1}")
            set(module "${CMAKE_MATCH_2}")
            set(identifier "${layer}_${module}")
            set(namespace "${layer}::${module}")
        else()
            set(layer "${group}")
            set(module "")
            set(identifier "${layer}")
            set(namespace "${layer}")
        endif()

        get_property(files GLOBAL PROPERTY "SPARKLE_RESOURCE_FILES_${group}")
        list(SORT files)
        set(resource_dependencies)
        foreach(resource IN LISTS files)
            list(APPEND resource_dependencies "${SPARKLE_RESOURCE_DIR}/${resource}")
        endforeach()

        set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/${identifier}")
        set(generated_header "${generated_dir}/spk_${identifier}_resources.hpp")
        set(generated_source "${generated_dir}/spk_${identifier}_resources.cpp")
        add_custom_command(
            OUTPUT "${generated_header}" "${generated_source}"
            COMMAND $<TARGET_FILE:sparkleResourceBuilder>
                "${namespace}"
                "${SPARKLE_RESOURCE_DIR}"
                "${generated_source}"
                "${generated_header}"
                ${files}
            DEPENDS sparkleResourceBuilder ${resource_dependencies}
            COMMENT "Embedding Sparkle resource set '${group}'"
            VERBATIM
        )
        set_source_files_properties("${generated_header}" "${generated_source}" PROPERTIES GENERATED TRUE)

        if(module)
            set(target "sparkle_${layer}_${module}")
            if(NOT TARGET "${target}")
                message(FATAL_ERROR "Resource target does not exist: sparkle::${layer}::${module}")
            endif()
            get_target_property(target_prebuilt "${target}" SPARKLE_PREBUILT)
            if(target_prebuilt)
                target_include_directories("${target}" INTERFACE
                    $<BUILD_INTERFACE:${generated_dir}>
                )
            else()
                target_sources("${target}" PRIVATE
                    "${generated_header}"
                    "${generated_source}"
                    ${resource_dependencies}
                )
                target_include_directories("${target}" PUBLIC
                    $<BUILD_INTERFACE:${generated_dir}>
                )
            endif()
        else()
            set(target "sparkle_resources_${layer}")
            if(NOT TARGET "${target}")
                sparkle_add_static_module(${target} resources::${layer}
                    "${generated_header}"
                    "${generated_source}"
                    ${resource_dependencies}
                )
                if(layer STREQUAL "gpu")
                    set_target_properties(${target} PROPERTIES SPARKLE_MODULE_GRAPHICS TRUE)
                endif()
                sparkle_link_libraries(${target} PUBLIC sparkle_core_asset)
                get_target_property(target_prebuilt "${target}" SPARKLE_PREBUILT)
                if(target_prebuilt)
                    target_include_directories("${target}" INTERFACE
                        $<BUILD_INTERFACE:${generated_dir}>
                    )
                else()
                    target_include_directories("${target}" PUBLIC
                        $<BUILD_INTERFACE:${generated_dir}>
                    )
                endif()
                set_property(GLOBAL APPEND PROPERTY SPARKLE_RESOURCE_TARGETS "${target}")
                if(TARGET "sparkle_${layer}")
                    sparkle_link_libraries("sparkle_${layer}" INTERFACE "${target}")
                endif()
                if(TARGET "sparkle_${layer}_resources")
                    sparkle_link_libraries("sparkle_${layer}_resources" PUBLIC "${target}")
                endif()
            endif()
        endif()

        install(FILES "${generated_header}" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
        source_group("resources" FILES ${resource_dependencies})
    endforeach()
endfunction()
