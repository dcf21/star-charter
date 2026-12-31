# Demonstration configuration file which produces a chart of the lunar eclipse of 31 December 2028, as the Moon moves
# into the Earth's umbra among the stars of Gemini, with the outlines of the umbra and penumbra drawn and labelled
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

# Use a darker sky than the default, to make the eclipsed Moon stand out
galaxy_col=0.18,0.22,0.38
galaxy_col0=0.06,0.08,0.18

# Centre the chart on the Earth's shadow, with north up
coords=ra_dec
ra_central=6.7325
dec_central=23.05
projection=stereographic
angular_width=6.0
width=16.0
aspect=0.75
show_grid_lines=0
axis_tick_labels=0

# Show stars down to roughly the limit of small binoculars, labelling only the brightest
mag_min=8
star_names=1
star_label_mag_min=4
mag_size_norm=0.5

plot_galaxy_map=1
plot_dso=0
plot_ecliptic=0
plot_equator=0
plot_galactic_plane=0
constellation_sticks=0
constellation_boundaries=0
constellation_names=0
magnitude_key=0
great_circle_key=0
dso_symbol_key=0

# Show the Moon at its actual size, shading the part of its disc within the Earth's shadow
show_solar_system=1
solar_system_ids=P301
solar_system_labels=Moon
must_label_objects=P301
solar_system_label_bold=1
solar_system_show_moon_phase=1
solar_system_sun_actual_size_scaling=1
solar_system_moon_earth_shadow=1
solar_system_moon_umbra_colour=0.7,0.28,0.12

# Draw the outlines of the umbra (solid line) and penumbra (dashed line)
solar_system_earth_shadow_outline=1
solar_system_earth_shadow_outline_col=1,0.6,0.45

# Label the umbra and penumbra, just inside the southern edge of each
text=ra_dec,6.7325,22.52,0,0,1.4,0,1,1,0.6,0.45,Umbra
text=ra_dec,6.7325,22.07,0,0,1.4,0,1,1,0.6,0.45,Penumbra

# Captions in the top-left corner of the chart, in place of a title, and a one-degree scale bar in the top-right corner
title=
text=page,0.02,0.03,-1,-1,1.4,0,0,1,1,1,Sunday, 31 December 2028
text=page,0.02,0.08,-1,-1,1.4,0,0,1,1,1,15:50 UTC
scale_bar=0.88,0.07,90,1
scale_bar_col=1,1,1

julian_date=2462137.15972  # 2028 Dec 31 15:50 UTC

CHART
output_filename=output/lunar_eclipse_20281231.png
