# Demonstration configuration file which produces a close-up view of the Sun during the solar eclipse of 2 August 2027,
# as seen from Gibraltar around 20 minutes before totality, with the Sun and Moon drawn at their true sizes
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

# Orient the chart as the sky appears to an observer in Gibraltar, looking towards the Sun
coords=alt_az
grid_coords=alt_az
show_grid_lines=0
horizon_latitude=36.14
horizon_longitude=-5.35
az_central=92.0
alt_central=33.92
projection=stereographic
angular_width=1.5
width=16.0
aspect=0.75
shade_twilight=1
axis_tick_labels=0

# The sky is too bright to see any stars during the partial phases of the eclipse, so show only the Sun and Moon
plot_stars=0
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

# Show the Sun and Moon at their actual sizes. Topocentric correction is essential here, since parallax displaces the
# Moon by up to a degree, depending on the observer's location.
show_solar_system=1
solar_system_ids=SUN
solar_system_labels=Sun
solar_system_ids=P301
solar_system_labels=Moon
solar_system_label_bold=1
solar_system_label_col=1,1,1
solar_system_sun_actual_size=1
solar_system_sun_actual_size_scaling=1
solar_system_show_moon_phase=1
solar_system_topocentric_correction=1

# Draw the Moon as an opaque dark disc, silhouetted against the Sun. Its unilluminated side is drawn in the colour
# <solar_system_moon_colour>, with opacity <solar_system_moon_earthshine_intensity>.
solar_system_sun_col=1,0.9,0.3
solar_system_moon_colour=0.12,0.14,0.2
solar_system_moon_earthshine_intensity=1

title=
text=page,0.02,0.03,-1,-1,1.4,0,0,1,1,1,Monday, 2 August 2027
text=page,0.02,0.08,-1,-1,1.4,0,0,1,1,1,10:25 CEST, Gibraltar

julian_date=2461619.85069  # 2027 Aug 2 08:25 UTC (10:25 CEST)

CHART
output_filename=output/solar_eclipse_20270802.png
