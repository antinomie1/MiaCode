cmake_minimum_required(VERSION 3.22)
project(MiaCodeWeb LANGUAGES CXX)
if(NOT EMSCRIPTEN)
  message(FATAL_ERROR "Configure using the wasm_singlethread Qt installation's qt-cmake")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTORCC ON)
find_package(Qt6 6.10 REQUIRED COMPONENTS Core)
set(src "${CMAKE_CURRENT_SOURCE_DIR}/../src")
# The four SimaiParser.*.cpp parts are included by SimaiParser.cpp.
file(GLOB alpha CONFIGURE_DEPENDS "${src}/core/chart/alpha/*.cpp")
file(GLOB analysis CONFIGURE_DEPENDS "${src}/core/analysis/Muri*.cpp")
add_executable(miacode bridge.cpp
  ${alpha} ${analysis}
  ${src}/common/DebugLog.cpp ${src}/common/OperationLog.cpp
  ${src}/core/chart/SlideReferenceData.cpp
  ${src}/core/chart/document/SimaiDocument.cpp ${src}/core/chart/document/SimaiTimingMetadata.cpp
  ${src}/core/chart/parser/SimaiParser.cpp ${src}/core/chart/parser/SimaiCommentScan.cpp
  ${src}/core/chart/transform/ChartNormalization.cpp
  ${src}/core/chart/transform/ChartNormalizationSegmentPolicy.cpp
  ${src}/core/chart/transform/Non384SnapTable.cpp
  ../resources/slide_data.qrc)
target_include_directories(miacode PRIVATE "${src}")
target_link_libraries(miacode PRIVATE Qt6::Core)
set_target_properties(miacode PROPERTIES SUFFIX ".mjs")
target_link_options(miacode PRIVATE --no-entry -lembind -sMODULARIZE=1 -sEXPORT_ES6=1
  -sEXPORT_NAME=createMiaCode -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=worker
  "-sEXPORTED_RUNTIME_METHODS=['UTF8ToString','stringToUTF8','lengthBytesUTF8']" "-sEXPORTED_FUNCTIONS=['_mia_request','_malloc','_free']" -sSTACK_SIZE=4194304)
