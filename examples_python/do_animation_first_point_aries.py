#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_first_point_aries.py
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
Render an animation of the sky area around the vernal equinox (RA=0) as the epoch of the RA/Dec grid changes. This
point is called the First Point of Aries even when it doesn't lie in Aries.

The path of the ecliptic is also labeled with the position of the Sun on the first day of each month of the year.
For dates before 1752, the Julian calendar is used, and the positions of the equinoxes precesses through the year; for
later years the Gregorian calendar is used and the dates of the equinoxes are much more stable, albeit with a four-year
oscillation.
"""

from typing import Dict, List, Union

import chart_templates
from chart_render import AnimationBuilder
from dcf_ast import julian_day


class AnimationBuilderRa0(AnimationBuilder):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        self.chart_settings: Dict[str, Union[str, float, int]] = {
            **chart_templates.chart_template,
            "coords": "ra_dec",
            "grid_coords": "ra_dec",
            "ra_central": 0,
            "dec_central": 0,
            "angular_width": 80.0,
            "width": 12.0,
            "aspect": 0.7,
            "projection": "stereographic",
            "mag_min": 4,
            "star_label_mag_min": 2.8,
            "font_size": 0.7,
            "constellation_sticks": 1,
            "star_names": 1,
            "maximum_star_label_count": 10,
            "star_catalogue_numbers": 0,
            "constellation_names": 1,
            "plot_equator": 1,
            "plot_ecliptic": 1,
            "label_ecliptic": 1,
            "plot_galactic_plane": 1,
            "plot_dso": 0,
            "plot_galaxy_map": 1,
            "show_solar_system": 0,
            "dso_symbol_key": 0,
            "great_circle_key": 0,
            "magnitude_key": 0
        }

        # Time span of animation
        self.epoch_start: float = julian_day(-3000, 1, 1, 12, 0, 0)
        self.epoch_end: float = julian_day(4000, 1, 1, 12, 0, 0)
        self.epoch_step: float = 50 * self.julian_year

        # Show every frame on 1 January, so that the date in the title doesn't change width from one frame to the
        # next, which would make it jitter
        self.preserve_day_of_year = True

        # Colour scheme
        self.colour_scheme: str = 'pastel'

        # Target directory
        self.output_dir: str = "output/animation_first_point_aries"

        # Title to place at the top of the animation
        self.title: str = "The First Point of Aries"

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
    a: AnimationBuilderRa0 = AnimationBuilderRa0()
    a.create_renderer()
    a.create_animation()
