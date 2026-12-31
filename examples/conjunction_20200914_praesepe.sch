# Demonstration configuration file which produces a simulated 10x50 binocular view of the dawn sky on 14 September
# 2020, as the waning crescent Moon and Venus flank the Praesepe cluster (M44) in Cancer, seen from central UK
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
INCLUDE include_files/colour_scheme_pastel.sch

# Orient the chart as the sky appears to an observer in central UK, looking east just above Praesepe
coords=alt_az
grid_coords=alt_az
show_grid_lines=0
horizon_latitude=52.5
horizon_longitude=-1.5
az_central=87.0
alt_central=22.3
projection=stereographic
angular_width=6.7
width=16.0
aspect=0.75
shade_twilight=1

# Show stars down to roughly the limit of 10x50 binoculars, labelling only the brightest with Greek letters
mag_min=9.0
star_names=0
star_bayer_labels=1
star_flamsteed_labels=0
star_label_mag_min=4.7
mag_size_norm=0.5

# Label the constellation name, but draw no other overlays. Praesepe's stars are drawn individually, so the cluster
# is labelled with a text overlay rather than a deep-sky object marker.
plot_dso=0
plot_galaxy_map=0
plot_ecliptic=0
plot_equator=0
plot_galactic_plane=0
constellation_sticks=0
constellation_boundaries=0
constellation_names=1
magnitude_key=0
great_circle_key=0
dso_symbol_key=0

# Show the Moon at its actual size and phase, plus Venus
show_solar_system=1
solar_system_ids=P301
solar_system_labels=25.9-day-old Moon
solar_system_ids=P2
solar_system_labels=Venus
solar_system_label_bold=1
solar_system_sun_actual_size=1
solar_system_show_moon_phase=1
must_label_objects=P301,P2
highlight_objects=Venus

# Captions in the top-left corner of the chart, in place of a title, and a one-degree scale bar in the top-right corner
title=
text=page,0.02,0.03,-1,-1,1.4,0,0,1,1,1,Monday, 14 September 2020
text=page,0.02,0.08,-1,-1,1.4,0,0,1,1,1,5am BST, Central UK
text=ra_dec,8.672,19.25,0,0,1.0,0,1,1,1,1,Praesepe
scale_bar=0.88,0.07,90,1
scale_bar_col=1,1,1

julian_date=2459106.66667  # 2020 Sep 14 04:00 UTC (05:00 BST)

CHART
output_filename=output/conjunction_20200914_praesepe.png
