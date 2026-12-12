project(Order)

cmake_minimum_required (VERSION 2.6)

find_package(CGAL QUIET COMPONENTS Core )
  include( ${CGAL_USE_FILE} )
include_directories(${CGAL_INCLUDE_DIR})

find_package(OpenCV REQUIRED)

find_package(OpenGL REQUIRED)
include_directories(${OPENGL_INCLUDE_DIR})

find_package(GLUT REQUIRED)
include_directories(${GLUT_INCLUDE_DIR})

add_executable(Order order.cpp)
target_link_libraries(Order ${GLUT_LIBRARY} ${OPENGL_LIBRARY})   
target_link_libraries(Order ${CGAL_LIBRARIES} ${CGAL_3RD_PARTY_LIBRARIES})        
target_link_libraries(Order ${OpenCV_LIBS} )                   
