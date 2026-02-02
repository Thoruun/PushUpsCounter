add_library(st7735 src/ST7735_TFT.c src/hw.c)
target_link_libraries(st7735 pico_stdlib hardware_spi)
target_include_directories(st7735 PUBLIC ${CMAKE_CURRENT_LIST_DIR}/include)
