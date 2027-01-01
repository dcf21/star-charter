#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_constellation_grid.py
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

"""
Render an animation of the boundaries between the constellations, in RA/Dec, as the coordinate system precesses due to
the precession of the equinoxes.

The constellation boundaries follow exact vertical and horizontal lines at the epoch B1875, which was the coordinate
system chosen by Eugene Delporte (1930) when the constellation boundaries were defined. The boundary lines become
increasingly curved at distant epochs from 1875.

The path of the ecliptic is also labeled with the position of the Sun on the first day of each month of the year.
For dates before 1752, the Julian calendar is used, and the positions of the equinoxes precesses through the year; for
later years the Gregorian calendar is used and the dates of the equinoxes are much more stable, albeit with a four-year
oscillation.
"""

from typing import Dict, List, Union

import chart_templates
from chart_render import AnimationBuilder
from dcf_ast import julian_day


class AnimationBuilderConstellationGrid(AnimationBuilder):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        self.chart_settings: Dict[str, Union[str, float, int]] = {
            **chart_templates.chart_template,
            "coords": "ra_dec",
            "projection": "flat",
            "angular_width": 359.9,
            "mag_min": 4,
            "width": 16.0,
            "font_size": 0.7,
            "constellation_boundaries": 1,
            "show_horizon": 0,
            "constellation_sticks": 1,
            "star_names": 1,
            "maximum_star_label_count": 10,
            "star_catalogue_numbers": 0,
            "constellation_names": 0,
            "shade_twilight": 0,
            "shade_not_observable": 0,
            "plot_equator": 1,
            "plot_ecliptic": 1,
            "plot_galactic_plane": 1,
            "plot_dso": 0,
            "plot_galaxy_map": 1,
            "show_solar_system": 0,
            "show_zenith": 0,
            "dso_symbol_key": 0,
            "great_circle_key": 0,
            "magnitude_key": 0,
            "label_ecliptic": 1,
        }

        # Time span of animation
        self.epoch_start: float = julian_day(-5025, 1, 1, 0, 0, 0)
        self.epoch_end: float = julian_day(9075, 1, 1, 0, 0, 0)
        self.epoch_step: float = 100 * self.julian_year
        self.preserve_time_of_day: bool = True

        # Colour scheme
        self.colour_scheme: str = 'dark'

        # Target directory
        self.output_dir: str = "output/animation_constellation_grid"

        # Chart title
        self.title: str = "Grid of RA/Dec for epoch"

    def create_animation(self) -> None:
        """
        Render a sequence of animation frames.
        """
        jd_list: List[float] = self.jd_raster()
        self.renderer.render_animation({
            'julian_date': jd_list,
            'ra_dec_epoch': jd_list,
            'title': [self.title_with_date(jd=x) for x in jd_list]
        })


if __name__ == "__main__":
    a: AnimationBuilderConstellationGrid = AnimationBuilderConstellationGrid()
    a.create_renderer()
    a.create_animation()
