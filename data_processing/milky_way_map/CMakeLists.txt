# CMakeLists.txt
#
# -------------------------------------------------
# Copyright 2015-2027 Dominic Ford
#
# This file is part of StarCharter.
#
# StarCharter is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# StarCharter is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with StarCharter.  If not, see <https://www.gnu.org/licenses/>.
# -------------------------------------------------

cmake_minimum_required(VERSION 3.6)
project(galaxyMap)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O3 -Wall -fopenmp -std=gnu99 -I${CMAKE_SOURCE_DIR}/src -DSRCDIR='\"${CMAKE_SOURCE_DIR}/src/\"' -DDCFVERSION='\"x\"' -DDEBUG=0 -D MEMDEBUG1=0 -D MEMDEBUG2=0 -D NORISESET=0")

set(SOURCE_FILES
    src/coreUtils/asciiDouble.c
    src/coreUtils/asciiDouble.h
    src/coreUtils/errorReport.c
    src/coreUtils/errorReport.h
    src/coreUtils/strConstants.h
    src/image.h
    src/image_in.c
    src/image_out.c
    src/main.c
    src/main.h)

add_executable(galaxyMap ${SOURCE_FILES})

target_link_libraries(galaxyMap gsl gslcblas png z m)
