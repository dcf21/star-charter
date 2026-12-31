# Demonstration configuration file which produces a map of the dusk sky on 1 March 2012, with Venus and Jupiter
# highlighted as they approach their conjunction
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

DEFAULTS
INCLUDE include_files/colour_scheme_dusk.sch
coords=alt_az
grid_coords=alt_az
show_horizon=1
horizon_graphic=../data/horizon_graphics/desert.png
az_central=262
alt_central=19.3
angular_width=60.0
width=14.0
aspect=1.2
projection=stereographic
plot_ecliptic=0
plot_equator=0
constellation_boundaries=0
mag_min=3
dso_mag_min=3
star_label_mag_min=2
horizon_latitude=40
horizon_longitude=-75
shade_twilight=1
show_solar_system=1
show_sun_in_front_of_ground=1
highlight_objects=Venus,Jupiter
title=Dusk, 1 March 2012, looking west-southwest
julian_date=2455988.497  # 2012 Mar 1 23:55 UTC (about 1 hour after sunset, US east coast)

CHART
output_filename=output/conjunction_20120301.png
