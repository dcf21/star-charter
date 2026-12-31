# Demonstration configuration file which produces a map of the dusk sky on 17-18 May 2018, as the crescent Moon
# passes Venus, with Betelgeuse setting in the west-northwest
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
show_grid_lines=0
show_horizon=1
horizon_graphic=../data/horizon_graphics/desert.png
az_central=270
alt_central=16
angular_width=55.0
width=16.0
aspect=0.633
projection=stereographic
horizon_latitude=40
horizon_longitude=-90
shade_twilight=1

# Show only the brighter stars, and label only Betelgeuse
mag_min=3
star_names=1
star_label_mag_min=-5
must_label_objects=Betelgeuse

# Remove everything except stars, the Moon and Venus
plot_dso=0
plot_galaxy_map=0
plot_ecliptic=0
plot_equator=0
plot_galactic_plane=0
constellation_sticks=0
constellation_boundaries=0
constellation_names=0
magnitude_key=0
great_circle_key=0
dso_symbol_key=0

# Show Venus, highlighted as a sparkle
show_solar_system=1
solar_system_ids=P2
solar_system_labels=Venus
highlight_objects=Venus

# Show the Moon's phase one hour after sunset on each of the two evenings
draw_ephemeris=P301,2458256.4,2458257.8
ephemeris_style=side_by_side
ephemeris_epochs=2458256.587  # 2018 May 18 02:05 UTC (21:05 CDT on 17 May)
ephemeris_epoch_labels=May 17
ephemeris_epochs=2458257.587  # 2018 May 19 02:05 UTC (21:05 CDT on 18 May)
ephemeris_epoch_labels=May 18
must_show_all_ephemeris_labels=1
solar_system_sun_actual_size_scaling=3

title=Dusk, 17-18 May 2018, 1 hour after sunset
julian_date=2458256.587  # 2018 May 18 02:05 UTC (21:05 CDT on 17 May)

CHART
output_filename=output/conjunction_20180517.png
