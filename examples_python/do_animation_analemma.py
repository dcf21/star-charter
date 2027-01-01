#!/usr/bin/python3
# -*- coding: utf-8 -*-
# do_animation_analemma.py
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
Render an animation of the position of the Sun on the prime meridian at midday (local mean time) on each day of the
year.

In this animation, the Sun follows the figure-of-eight path of an analemma, changing altitude as the Earth's season's
change, and changing its left/right position due to the Equation of Time.
"""

from typing import List

from dcf_ast import julian_day
from do_animation_ra_dec_grid_j2000 import AnimationBuilderJ2000


class AnimationBuilderAnalemma(AnimationBuilderJ2000):
    def __init__(self) -> None:
        """
        Configure animation settings.
        """
        super().__init__()

        self.chart_settings = {
            **self.chart_settings,
            "grid_coords": "alt_az",
            "az_central": 180,  # Face south
            "alt_central": 35,
            "angular_width": 110.0,
            "show_solar_system": 1,
            "solar_system_ids": "sun",
            "solar_system_labels": "Sun",
            "solar_system_col": "1,0,1",
            "solar_system_label_size": 1.5,
            "solar_system_label_bold": 1,
            "must_show_all_ephemeris_labels": 1,  # Always show the Sun's label, even if it collides
            "time_standard": "utc",
            "star_names": 0,
            "mag_size_norm": 0.5,
            "mag_min": 4,
            "constellation_boundaries": 0,
        }
        self.epoch_start = julian_day(2026, 1, 1, 12, 0, 0)
        self.epoch_end = julian_day(2027, 1, 1, 12, 0, 0)
        self.epoch_step = 2

        # Chart title
        self.title = "The Sun's position at midday (local mean time)"

        # Target directory
        self.output_dir: str = "output/animation_analemma"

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
    a: AnimationBuilderAnalemma = AnimationBuilderAnalemma()
    a.create_renderer()
    a.create_animation()
