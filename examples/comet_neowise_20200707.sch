# Demonstration configuration file which produces a map of the dawn sky in early July 2020, showing the position of
# comet C/2020 F3 (NEOWISE) low in the north-east on several mornings, as seen from London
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
INCLUDE include_files/colour_scheme_dusk_tweak_comet.sch
coords=alt_az
grid_coords=alt_az
show_grid_lines=0
show_horizon=1
horizon_graphic=../data/horizon_graphics/desert.png
az_central=45
alt_central=9
angular_width=50.0
width=16.0
aspect=0.633
projection=stereographic
horizon_latitude=51.5
horizon_longitude=0
shade_twilight=1

# Show only the brighter stars, and label only the brightest
mag_min=4
star_names=1
star_label_mag_min=2
mag_size_norm=0.7

# Remove everything except stars, constellation stick figures, the Sun and the comet
plot_dso=0
plot_galaxy_map=0
plot_ecliptic=0
plot_equator=0
plot_galactic_plane=0
constellation_sticks=1
constellation_boundaries=0
constellation_names=1
magnitude_key=0
great_circle_key=0
dso_symbol_key=0

# Show the Sun at its actual size, a few degrees below the north-eastern horizon. Note that the Sun must be referred
# to by the ID <sun> (not <P1>) for it to be drawn in front of the ground.
show_solar_system=1
solar_system_ids=sun
solar_system_labels=Sun
solar_system_sun_actual_size=1
show_sun_in_front_of_ground=1

# Show the comet's position at the same time on each of five mornings. The comet's positions are drawn relative to
# the Sun, as if the Sun had stayed at its position at <julian_date>, so that each point shows where the comet sits
# relative to the horizon at the same stage of morning twilight.
draw_ephemeris=C/2020 F3,2459035.6,2459039.7
ephemeris_style=side_by_side
ephemeris_coords=solar
ephemeris_epochs=2459035.6389  # 2020 Jul 5 03:20 UTC (04:20 BST)
ephemeris_epoch_labels=5 Jul
ephemeris_epochs=2459036.6389  # 2020 Jul 6 03:20 UTC
ephemeris_epoch_labels=6 Jul
ephemeris_epochs=2459037.6389  # 2020 Jul 7 03:20 UTC
ephemeris_epoch_labels=7 Jul
ephemeris_epochs=2459038.6389  # 2020 Jul 8 03:20 UTC
ephemeris_epoch_labels=8 Jul
ephemeris_epochs=2459039.6389  # 2020 Jul 9 03:20 UTC
ephemeris_epoch_labels=9 Jul
must_show_all_ephemeris_labels=1

title=Comet C/2020 F3 (NEOWISE) at dawn, 5-9 July 2020, 04:20 BST from London
julian_date=2459037.6389  # 2020 Jul 7 03:20 UTC (04:20 BST)

CHART
output_filename=output/comet_neowise_20200707.png
