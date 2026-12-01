cmake_minimum_required(VERSION 3.15)


find_package(bouffalo_sdk REQUIRED HINTS $ENV{BL_SDK_BASE})

set(coremark_sources
    core_list_join.c
    core_main.c
    core_matrix.c
    core_portme.c
    core_state.c
    core_util.c)
target_sources(app PRIVATE ${coremark_sources})

sdk_set_main_file(main.c)

sdk_add_compile_definitions(
    -DITERATIONS=0
    -DCORE_DEBUG=0
    -DCOMPILER_REQUIRES_SORT_RETURN=0
    -DVALIDATION_RUN=0
    -DPROFILE_RUN=0
    -DPERFORMANCE_RUN=1
)

if(CONFIG_COREMARK_BL618DG_AP_PERFORMANCE)
    # Nuclei SDK: application/baremetal/benchmark/coremark/toolchain_nuclei_gnu.mk
    # The vendor-only -mno-autovec-dsp option is not supported by upstream GCC.
    set(coremark_tuning_flags
        -Ofast -fno-shrink-wrap-separate -fno-tree-partial-pre
        -fno-version-loops-for-strides -mbranch-cost=1 -mstrict-align
        -funroll-all-loops -finline-limit=350 -fno-code-hoisting
        -fno-sched-last-insn-heuristic -fno-toplevel-reorder
        -fno-tree-copy-prop -fno-crossjumping -fno-bit-tests
        -ftree-dominator-opts -funroll-loops -finline-functions
        -falign-functions=4 -fno-ipa-bit-cp -falign-jumps=16
        -falign-loops=8 -fno-if-conversion2 -fno-tree-loop-ivcanon
        -fgcse-las --param=max-loop-header-insns=3
        --param=loop-max-datarefs-for-datadeps=6
        --param=max-jump-thread-duplication-stmts=58
        --param=fsm-scale-path-stmts=3 --param=max-grow-copy-bb-insns=12
        -fjump-tables)
    set_property(SOURCE ${coremark_sources} APPEND
        PROPERTY COMPILE_OPTIONS ${coremark_tuning_flags})
    string(JOIN " " coremark_tuning_description ${coremark_tuning_flags})
    target_compile_definitions(app PRIVATE
        HAS_FLOAT=1
        COMPILER_FLAGS="${CONFIG_GCC_OPTIMISE_LEVEL} ${coremark_tuning_description}")
    # Use the selected board template and reuse its startup copy section.
    get_property(coremark_linker_template GLOBAL PROPERTY LINKER_SCRIPT_IN)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${coremark_linker_template}")
    file(READ "${coremark_linker_template}" coremark_linker_contents)
    set(coremark_ram_marker "        *(.tcm_code*)")
    string(FIND "${coremark_linker_contents}" "${coremark_ram_marker}" coremark_ram_marker_pos)
    if(coremark_ram_marker_pos EQUAL -1)
        message(FATAL_ERROR "The selected board linker template has no CoreMark RAM insertion point")
    endif()
    set(coremark_ram_rules "")
    foreach(source IN LISTS coremark_sources)
        string(APPEND coremark_ram_rules
            "        *libapp.a:${source}.o*(.text* .rodata* .srodata*)\n")
    endforeach()
    string(REPLACE "${coremark_ram_marker}" "${coremark_ram_rules}${coremark_ram_marker}"
        coremark_linker_contents "${coremark_linker_contents}")
    set(coremark_linker_script "${CMAKE_BINARY_DIR}/coremark_ram.ld.in")
    file(WRITE "${coremark_linker_script}" "${coremark_linker_contents}")
    sdk_set_linker_script_macro("${coremark_linker_script}")
endif()

project(coremark)
