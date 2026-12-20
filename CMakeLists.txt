cmake_minimum_required(VERSION 3.16)
project(MusteriTakip LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Türkçe karakterli kaynak dosyalar UTF-8 okunsun (Windows/MSVC için)
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql)

add_executable(MusteriTakip
    main.cpp
    mainwindow.cpp mainwindow.h
    ledgerpage.cpp ledgerpage.h
    monthlyreport.cpp monthlyreport.h)
target_link_libraries(MusteriTakip PRIVATE Qt6::Widgets Qt6::Sql)
