sdk_generate_library()

sdk_add_include_directories(include)
sdk_add_private_include_directories(src)

sdk_library_add_sources(
    src/dma_mgr.c
    src/dma_mgr_config.c
)
