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
project(starcharter)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O3 -Wall -fopenmp -std=gnu99 -I${CMAKE_SOURCE_DIR}/src -D SRCDIR='\"${CMAKE_SOURCE_DIR}/src/\"' -D DCFVERSION='\"11.0\"' -D DEBUG=1 -D MEMDEBUG1=0 -D MEMDEBUG2=0")

set(SOURCE_FILES
        src/argparse/argparse.c
        src/argparse/argparse.h
        src/astroGraphics/constellations.c
        src/astroGraphics/constellations.h
        src/astroGraphics/deepSky.c
        src/astroGraphics/deepSky.h
        src/astroGraphics/deepSkyOutlines.c
        src/astroGraphics/deepSkyOutlines.h
        src/astroGraphics/ephemeris.c
        src/astroGraphics/ephemeris.h
        src/astroGraphics/galaxyMap.c
        src/astroGraphics/galaxyMap.h
        src/astroGraphics/greatCircles.c
        src/astroGraphics/greatCircles.h
        src/astroGraphics/gridLines.c
        src/astroGraphics/gridLines.h
        src/astroGraphics/horizon.c
        src/astroGraphics/horizon.h
        src/astroGraphics/horizonGraphic.c
        src/astroGraphics/horizonGraphic.h
        src/astroGraphics/meteorShower.c
        src/astroGraphics/meteorShower.h
        src/astroGraphics/solarSystem.c
        src/astroGraphics/solarSystem.h
        src/astroGraphics/starListReader.c
        src/astroGraphics/starListReader.h
        src/astroGraphics/scaleBars.c
        src/astroGraphics/scaleBars.h
        src/astroGraphics/stars.c
        src/astroGraphics/stars.h
        src/astroGraphics/stars_ancient.h
        src/astroGraphics/stars_ancient.c
        src/astroGraphics/textAnnotations.c
        src/astroGraphics/textAnnotations.h
        src/astroGraphics/zenith.c
        src/astroGraphics/zenith.h
        src/coreUtils/asciiDouble.c
        src/coreUtils/asciiDouble.h
        src/coreUtils/binaryCache.c
        src/coreUtils/binaryCache.h
        src/coreUtils/errorReport.c
        src/coreUtils/errorReport.h
        src/coreUtils/makeRasters.c
        src/coreUtils/makeRasters.h
        src/coreUtils/strConstants.h
        src/ephemCalc/alias.h
        src/ephemCalc/constellations.c
        src/ephemCalc/constellations.h
        src/ephemCalc/jpl.c
        src/ephemCalc/jpl.h
        src/ephemCalc/magnitudeEstimate.c
        src/ephemCalc/magnitudeEstimate.h
        src/ephemCalc/meeus.c
        src/ephemCalc/meeus.h
        src/ephemCalc/meeus_vsop87.h
        src/ephemCalc/orbitalElements.c
        src/ephemCalc/orbitalElements.h
        src/mathsTools/deltaT.c
        src/mathsTools/deltaT.h
        src/mathsTools/julianDate.c
        src/mathsTools/julianDate.h
        src/mathsTools/precession.c
        src/mathsTools/precession.h
        src/mathsTools/projection.c
        src/mathsTools/projection.h
        src/mathsTools/sphericalTrig.c
        src/mathsTools/sphericalTrig.h
        src/png/image.h
        src/png/image_in.c
        src/settings/chart_config.c
        src/settings/chart_config.h
        src/settings/read_config.c
        src/settings/read_config.h
        src/settings/render_chart.c
        src/settings/render_chart.h
        src/vectorGraphics/arrowDraw.c
        src/vectorGraphics/arrowDraw.h
        src/vectorGraphics/cairo_page.c
        src/vectorGraphics/cairo_page.h
        src/vectorGraphics/label_arranger.c
        src/vectorGraphics/label_arranger.h
        src/vectorGraphics/lineDraw.c
        src/vectorGraphics/lineDraw.h
        src/main.c)

add_executable(starcharter ${SOURCE_FILES})

target_link_libraries(starcharter gsl gslcblas png z cairo m)
