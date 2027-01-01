#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_ra_dec_grid_j2000.py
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
Render an animation of a grid of RA/Dec J2000 coordinates at midday (local mean time; UTC) on 1 January over time.

The pole of the J2000 coordinate grid lies close to local north around the year 2000, but drifts away from it in the
far past and future.
"""

from typing import Dict, List, Union

import chart_templates
from chart_render import AnimationBuilder
from dcf_ast import julian_day


class AnimationBuilderJ2000(AnimationBuilder):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        self.chart_settings: Dict[str, Union[str, float, int]] = {
            **chart_templates.chart_template,
            "coords": "alt_az",
            "grid_coords": "ra_dec",
            "time_standard": "utc",
            "show_horizon": 1,
            "horizon_graphic": "../data/horizon_graphics/desert.png",
            "horizon_cardinal_points_marker_count": 16,
            "az_central": 0,  # Face north
            "alt_central": 42,
            "angular_width": 120.0,
            "width": 12.0,
            "aspect": 0.7,
            "projection": "stereographic",
            "mag_min": 4,
            "dso_mag_min": 3,
            "star_label_mag_min": 2.8,
            "horizon_latitude": 52,
            "horizon_longitude": 0,
            "shade_twilight": 1,
            "font_size": 0.7,
            "constellation_sticks": 1,
            "star_names": 1,
            "maximum_star_label_count": 10,
            "must_label_objects": "Polaris",
            "star_catalogue_numbers": 0,
            "constellation_names": 1,
            "show_poles": 1,
            "plot_equator": 1,
            "plot_ecliptic": 1,
            "plot_galactic_plane": 1,
            "plot_dso": 0,
            "plot_galaxy_map": 1,
            "show_solar_system": 0,
            "dso_symbol_key": 0,
            "great_circle_key": 0,
            "magnitude_key": 0,
            "label_ecliptic": 1,
        }

        # Time span of animation
        self.epoch_start: float = julian_day(-3000, 1, 1, 12, 0, 0)
        self.epoch_end: float = julian_day(4000, 1, 1, 12, 0, 0)
        self.epoch_step: float = 100 * self.julian_year
        self.preserve_time_of_day: bool = True

        # Colour scheme
        self.colour_scheme: str = 'pastel'

        # Target directory
        self.output_dir: str = "output/animation_ra_dec_grid_j2000"

        # Title to place at the top of the animation
        self.title: str = "Grid of J2000 RA/Dec"

    def create_animation(self) -> None:
        """
        Render a sequence of animation frames.
        """
        jd_list: List[float] = self.jd_raster()
        self.renderer.render_animation({
            'julian_date': jd_list,
            'title': [self.title_with_date(jd=x) for x in jd_list]
        })


if __name__ == "__main__":
    a: AnimationBuilderJ2000 = AnimationBuilderJ2000()
    a.create_renderer()
    a.create_animation()
